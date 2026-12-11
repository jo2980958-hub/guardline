/*
 * plantsim: the electrical side of the machine, for host runs only.
 *
 * Models two safety relays K1/K2 whose coil supply passes through a
 * retriggerable monostable fed by estopd's watchdog pin: the relays are
 * energised only while both coil lines are high AND the watchdog toggled
 * within the hold window. Their auxiliary contacts drive the feedback pin.
 * Relay transitions are printed as JSON lines with CLOCK_MONOTONIC times.
 *
 * Copyright 2026 guardline authors. MIT licence.
 */
#define _GNU_SOURCE
#include <sched.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include "gl_pins.h"
#include "gl_simgpio.h"

static volatile sig_atomic_t quit;
static void on_term(int s) { (void)s; quit = 1; }

int main(int argc, char **argv)
{
    gl_pins_t pins;
    gl_pins_defaults(&pins);
    unsigned hold_ms = 50, relay_ms = 0, poll_us = 200;
    int opt;
    while ((opt = getopt(argc, argv, "P:w:d:p:c:")) != -1) {
        switch (opt) {
        case 'P':
            if (gl_pins_parse(&pins, optarg)) { fprintf(stderr, "plantsim: bad pins\n"); return 2; }
            break;
        case 'w': hold_ms = (unsigned)atoi(optarg); break;  /* monostable hold */
        case 'd': relay_ms = (unsigned)atoi(optarg); break; /* contact delay   */
        case 'p': poll_us = (unsigned)atoi(optarg); break;
        case 'c': { /* the model stands in for hardware: keep it off loaded CPUs */
            cpu_set_t set;
            CPU_ZERO(&set);
            CPU_SET(atoi(optarg), &set);
            if (sched_setaffinity(0, sizeof set, &set)) perror("plantsim: affinity");
            break;
        }
        default:
            fprintf(stderr, "usage: plantsim [-P pins] [-w hold_ms] [-d relay_ms] [-p poll_us] [-c cpu]\n");
            return 2;
        }
    }
    gl_simgpio_t *g = gl_sim_map(1);
    if (!g) { perror("plantsim: map"); return 1; }
    /* healthy wiring at power-up: closed safety loops read LOW, the reset
     * button (normally open, pulled up) reads HIGH, relays released */
    gl_sim_set(g, pins.reset, 1);
    gl_sim_set(g, pins.estop_b, gl_estop_b_level(0)); /* antivalent channel: HIGH when healthy */
    signal(SIGINT, on_term);
    signal(SIGTERM, on_term);
    signal(SIGPIPE, SIG_IGN); /* a closed log pipe must never stop the plant model */
    printf("{\"event\":\"ready\",\"t\":%llu}\n", (unsigned long long)gl_sim_now());
    fflush(stdout);

    int energised = 0;
    uint64_t prev_kick = 0;
    uint64_t pending_since = 0;
    int pending = 0;
    while (!quit) {
        uint64_t now = gl_sim_now();
        int coils = atomic_load(&g->level[pins.k1]) && atomic_load(&g->level[pins.k2]);
        uint64_t kick = atomic_load(&g->kick_ns);
        if (kick != prev_kick) {
            /* a late watchdog toggle is the first sign the driver is being starved */
            if (energised && prev_kick && kick - prev_kick > 20000000ull) {
                printf("{\"event\":\"watchdog-gap\",\"t\":%llu,\"gap_ms\":%.1f}\n",
                       (unsigned long long)kick, (double)(kick - prev_kick) / 1e6);
                fflush(stdout);
            }
            prev_kick = kick;
        }
        /* estopd may kick between our clock read and this load: a kick
         * "from the future" is a fresh kick, not a wrapped-around stale one */
        int wd_ok = kick && (kick >= now || now - kick <= (uint64_t)hold_ms * 1000000ull);
        int want = coils && wd_ok;
        if (want != energised) {
            if (!pending || pending_since == 0) { pending = 1; pending_since = now; }
            if (now - pending_since >= (uint64_t)relay_ms * 1000000ull) {
                energised = want;
                pending = 0;
                atomic_store(&g->relay_energised, (uint32_t)energised);
                if (energised) {
                    atomic_store(&g->relay_on_ns, now);
                } else {
                    atomic_store(&g->relay_off_reason, coils ? 2u : 1u);
                    atomic_store(&g->relay_off_ns, now);
                }
                if (pins.fb >= 0) {
                    gl_sim_set(g, pins.fb, (uint32_t)energised);
                    gl_sim_irq();
                }
                printf("{\"event\":\"%s\",\"t\":%llu,\"by\":\"%s\"}\n",
                       energised ? "relays-on" : "relays-off", (unsigned long long)now,
                       energised ? "coil" : (coils ? "watchdog" : "coil"));
                fflush(stdout);
            }
        } else {
            pending = 0;
        }
        struct timespec ts = {0, (long)poll_us * 1000L};
        nanosleep(&ts, NULL);
    }
    return 0;
}
