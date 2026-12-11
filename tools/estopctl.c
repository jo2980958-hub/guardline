/*
 * estopctl: operator and test tool for /dev/estop.
 *
 *   estopctl status          the same text `cat /dev/estop` prints
 *   estopctl reset | ack | stop
 *   estopctl watch           print every state change, with time
 *   estopctl sim ...         host only: press buttons on the simulated bank
 *
 * Copyright 2026 guardline authors. MIT licence.
 */
#define _GNU_SOURCE
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include "gl_client.h"
#include "gl_text.h"
#if !defined(__QNX__)
#include "gl_pins.h"
#include "gl_simgpio.h"
#endif

static int usage(void)
{
    fprintf(stderr,
            "usage: estopctl [-d path] status|reset|ack|stop|watch\n"
#if !defined(__QNX__)
            "       estopctl sim estop press|release|press-a|press-b|short\n"
            "       estopctl sim door open|close\n"
            "       estopctl sim reset-button [hold_ms]\n"
#endif
    );
    return 2;
}

static void sleep_ms(unsigned ms)
{
    struct timespec ts = {ms / 1000, (long)(ms % 1000) * 1000000L};
    nanosleep(&ts, NULL);
}

#if !defined(__QNX__)
static int sim(int argc, char **argv)
{
    if (argc < 1) return usage();
    gl_simgpio_t *g = gl_sim_map(0);
    if (!g) {
        fprintf(stderr, "estopctl: no simulated bank (is plantsim running?)\n");
        return 1;
    }
    gl_pins_t p;
    gl_pins_defaults(&p);
    const char *what = argv[0], *how = argc > 1 ? argv[1] : "";
    if (!strcmp(what, "estop")) {
        /* contacts open = pin pulled HIGH */
        if (!strcmp(how, "press")) {
            gl_sim_set(g, p.estop_a, gl_estop_a_level(1));
            gl_sim_set(g, p.estop_b, gl_estop_b_level(1));
        } else if (!strcmp(how, "release")) {
            gl_sim_set(g, p.estop_a, gl_estop_a_level(0));
            gl_sim_set(g, p.estop_b, gl_estop_b_level(0));
        } else if (!strcmp(how, "press-a")) gl_sim_set(g, p.estop_a, gl_estop_a_level(1));
        else if (!strcmp(how, "press-b")) gl_sim_set(g, p.estop_b, gl_estop_b_level(1));
        else if (!strcmp(how, "short")) { /* both wires shorted to 0 V */
            gl_sim_set(g, p.estop_a, 0);
            gl_sim_set(g, p.estop_b, 0);
        }
        else return usage();
    } else if (!strcmp(what, "door")) {
        if (!strcmp(how, "open")) gl_sim_set(g, p.door, 1);
        else if (!strcmp(how, "close")) gl_sim_set(g, p.door, 0);
        else return usage();
    } else if (!strcmp(what, "reset-button")) {
        unsigned hold = argc > 1 ? (unsigned)atoi(how) : 300;
        gl_sim_set(g, p.reset, 0);
        gl_sim_irq();
        sleep_ms(hold);
        gl_sim_set(g, p.reset, 1);
    } else {
        return usage();
    }
    gl_sim_irq();
    return 0;
}
#endif

int main(int argc, char **argv)
{
    const char *path = NULL;
    int opt;
    while ((opt = getopt(argc, argv, "d:h")) != -1) {
        if (opt == 'd') path = optarg;
        else return usage();
    }
    if (optind >= argc) return usage();
    const char *cmd = argv[optind];
#if !defined(__QNX__)
    if (!strcmp(cmd, "sim")) return sim(argc - optind - 1, argv + optind + 1);
#endif

    gl_client_t *c;
    int err = glc_open(path, &c);
    if (err) {
        fprintf(stderr, "estopctl: %s\n", glc_explain(err));
        return 1;
    }
    gl_status_t s;
    static char text[4096];
    if (!strcmp(cmd, "status")) {
        if ((err = glc_status(c, &s)) == 0) {
            gl_format_status(&s, text, sizeof text);
            fputs(text, stdout);
        }
    } else if (!strcmp(cmd, "reset")) {
        err = glc_reset(c, GL_SRC_CLI);
        if (err == EAGAIN && glc_status(c, &s) == 0) {
            char b[256];
            fprintf(stderr, "estopctl: reset refused: still present: %s\n",
                    gl_causes_str(s.active ? s.active : s.latched, b, sizeof b));
            glc_close(c);
            return 1;
        }
    } else if (!strcmp(cmd, "ack")) {
        err = glc_ack(c);
    } else if (!strcmp(cmd, "stop")) {
        err = glc_stop(c);
    } else if (!strcmp(cmd, "watch")) {
        uint32_t last_state = 99, last_cause = 99;
        for (;;) {
            if ((err = glc_status(c, &s)) != 0) break;
            if (s.state != last_state || s.latched != last_cause) {
                printf("%10.3f  %-8s %s\n", (double)s.now_ns / 1e9, gl_state_name(s.state),
                       s.state == GL_STATE_RUN ? "" : gl_cause_name(s.latched));
                fflush(stdout);
                last_state = s.state;
                last_cause = s.latched;
            }
            sleep_ms(20);
        }
    } else {
        glc_close(c);
        return usage();
    }
    if (err)
        fprintf(stderr, "estopctl: %s: %s\n", cmd, glc_explain(err));
    glc_close(c);
    return err ? 1 : 0;
}
