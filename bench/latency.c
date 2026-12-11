/*
 * Stop-latency bench on the host adapter.
 *
 * For each stop path, repeat: bring the machine to RUN, trigger the cause,
 * and time it against the moment the coil line was written LOW (taken from
 * the simulated GPIO bank, stamped by estopd right after the write) and
 * the moment the relay model released.
 *
 *   person     occupied permit sent  -> coil line LOW
 *   heartbeat  deadline (last permit + timeout) -> coil line LOW (overshoot)
 *   vkill      SIGKILL of the vision process -> coil line LOW
 *   estop      e-stop contacts open + edge -> coil line LOW
 *   dkill      SIGKILL of estopd -> relays released by the watchdog monostable
 *
 * Optional load: -H n starts n busy-loop processes. Everything (rig, bench,
 * hogs) is pinned to the CPUs given with -C, so the load contends with the
 * driver without disturbing the rest of the machine.
 *
 * Writes JSON to stdout.
 *
 * Copyright 2026 guardline authors. MIT licence.
 */
#define _GNU_SOURCE
#include <errno.h>
#include <pthread.h>
#include <sched.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/utsname.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#include "rig.h"

#define CLEAR (GL_PERMIT_ZONE_CLEAR | GL_PERMIT_VIEW_OK)
#define MAXN 2000

static rig_t R;
static gl_client_t *ctl;
static gl_channel_t ch;
static int have_ch;
static pthread_mutex_t ch_lock = PTHREAD_MUTEX_INITIALIZER;
static volatile int pump_on;
static unsigned frame_ms = 83; /* 12 fps camera */

static double ms(uint64_t a, uint64_t b) { return ((double)a - (double)b) / 1e6; }
static uint64_t k1_changed(void) { return atomic_load(&R.g->changed_ns[R.pins.k1]); }
static int relays(void) { return (int)atomic_load(&R.g->relay_energised); }

static int wait_relays(int want, int timeout_ms)
{
    for (int t = 0; t < timeout_ms * 4; t++) {
        if (relays() == want) return 0;
        struct timespec ts = {0, 250000};
        nanosleep(&ts, NULL);
    }
    return -1;
}

static int send_permit(uint32_t flags, uint64_t *decided)
{
    pthread_mutex_lock(&ch_lock);
    int err = ENOTCONN;
    if (have_ch) {
        uint64_t t = glch_now();
        if (decided) *decided = t;
        err = glch_send(&ch, flags, flags & GL_PERMIT_ZONE_CLEAR ? 0 : 1, 0, t, t);
    }
    pthread_mutex_unlock(&ch_lock);
    return err;
}

/* the camera: one clear permit per frame while pump_on */
static void *pump(void *arg)
{
    (void)arg;
    for (;;) {
        if (pump_on) send_permit(CLEAR, NULL);
        rig_sleep_ms(frame_ms);
    }
    return NULL;
}

static int open_channel(void)
{
    pthread_mutex_lock(&ch_lock);
    int err = glch_open(&ch, NULL, "bench");
    have_ch = err == 0;
    pthread_mutex_unlock(&ch_lock);
    return err;
}

static void close_channel(void)
{
    pthread_mutex_lock(&ch_lock);
    if (have_ch) glch_close(&ch);
    have_ch = 0;
    pthread_mutex_unlock(&ch_lock);
}

/* back to RUN from any stop */
static int recover(void)
{
    rig_press(&R, R.pins.estop_a, (int)gl_estop_a_level(0));
    rig_press(&R, R.pins.estop_b, (int)gl_estop_b_level(0));
    pump_on = 1;
    for (int attempt = 0; attempt < 50; attempt++) {
        rig_sleep_ms(40);
        int err = glc_reset(ctl, GL_SRC_CLI);
        if (err == EPERM) glc_ack(ctl);
        if (err == 0 || err == EALREADY) {
            if (wait_relays(1, 200) == 0) {
                rig_sleep_ms(20 + (unsigned)(rand() % 60)); /* random phase */
                return 0;
            }
        }
    }
    return -1;
}

typedef struct {
    const char *name;
    const char *what;
    int n;
    double v[MAXN];  /* to the coil-line write */
    double r[MAXN];  /* to the relay model releasing */
} series_t;

static int cmp(const void *a, const void *b)
{
    double x = *(const double *)a, y = *(const double *)b;
    return x < y ? -1 : x > y;
}

static void emit_stats(const char *key, double *v, int n, int last)
{
    double s[MAXN];
    memcpy(s, v, sizeof(double) * (size_t)n);
    qsort(s, (size_t)n, sizeof(double), cmp);
    double sum = 0;
    for (int i = 0; i < n; i++) sum += s[i];
#define Q(p) s[(int)((double)(n - 1) * (p) + 0.5)]
    printf("      \"%s\": {\"n\": %d, \"min\": %.3f, \"median\": %.3f, \"mean\": %.3f, "
           "\"p90\": %.3f, \"p99\": %.3f, \"max\": %.3f}%s\n",
           key, n, s[0], Q(0.5), sum / n, Q(0.9), Q(0.99), s[n - 1], last ? "" : ",");
#undef Q
}

static void emit(series_t *s, int last)
{
    printf("    \"%s\": {\n      \"measures\": \"%s\",\n", s->name, s->what);
    if (s->n == 0) {
        printf("      \"n\": 0\n    }%s\n", last ? "" : ",");
        return;
    }
    if (strcmp(s->name, "dkill") != 0)
        emit_stats("to_coil_line_ms", s->v, s->n, 0);
    emit_stats("to_relays_released_ms", s->r, s->n, 1);
    printf("    }%s\n", last ? "" : ",");
}

static void run_person(series_t *s, int n)
{
    for (int i = 0; i < n && s->n < MAXN; i++) {
        if (recover()) { fprintf(stderr, "person: recover failed\n"); return; }
        uint64_t t0 = 0;
        send_permit(GL_PERMIT_VIEW_OK, &t0); /* a person is in the zone */
        if (wait_relays(0, 300)) continue;
        s->v[s->n] = ms(k1_changed(), t0);
        s->r[s->n] = ms(atomic_load(&R.g->relay_off_ns), t0);
        s->n++;
    }
}

static void run_heartbeat(series_t *s, int n, unsigned hb_ms)
{
    for (int i = 0; i < n && s->n < MAXN; i++) {
        if (recover()) { fprintf(stderr, "heartbeat: recover failed\n"); return; }
        pthread_mutex_lock(&ch_lock); /* freeze the camera mid-stream */
        pump_on = 0;
        pthread_mutex_unlock(&ch_lock);
        if (wait_relays(0, (int)hb_ms + 400)) continue;
        gl_status_t st;
        glc_status(ctl, &st);
        uint64_t deadline = st.last_permit_ns + (uint64_t)hb_ms * 1000000ull;
        s->v[s->n] = ms(k1_changed(), deadline);
        s->r[s->n] = ms(atomic_load(&R.g->relay_off_ns), deadline);
        s->n++;
    }
}

static void run_estop(series_t *s, int n)
{
    for (int i = 0; i < n && s->n < MAXN; i++) {
        if (recover()) {
            gl_status_t st;
            char b[160];
            glc_status(ctl, &st);
            fprintf(stderr, "estop: recover failed: state %s latched %s active %s\n", gl_state_name(st.state),
                    gl_cause_name(st.latched), gl_causes_str(st.active, b, sizeof b));
            return;
        }
        uint64_t t0 = gl_sim_now();
        gl_sim_set(R.g, R.pins.estop_a, gl_estop_a_level(1));
        gl_sim_set(R.g, R.pins.estop_b, gl_estop_b_level(1));
        gl_sim_irq();
        if (wait_relays(0, 300)) continue;
        s->v[s->n] = ms(k1_changed(), t0);
        s->r[s->n] = ms(atomic_load(&R.g->relay_off_ns), t0);
        s->n++;
    }
}

static void child_vision(void)
{
    gl_channel_t c;
    int e0 = glch_open(&c, NULL, "victim");
    if (e0) { fprintf(stderr, "victim %d: open %d\n", getpid(), e0); _exit(1); }
    for (;;) {
        uint64_t t = glch_now();
        int e = glch_send(&c, CLEAR, 0, 0, t, t);
        (void)e;
        rig_sleep_ms(frame_ms);
    }
}

static void run_vkill(series_t *s, int n)
{
    pump_on = 0;
    close_channel();
    for (int i = 0; i < n && s->n < MAXN; i++) {
        pid_t pid = fork();
        if (pid == 0) child_vision();
        int up = -1;
        for (int k = 0; k < 100 && up; k++) {
            rig_sleep_ms(30);
            gl_status_t st;
            if (glc_status(ctl, &st) == 0 && st.channel_owner == (uint32_t)pid && st.permits_ok >= 4) {
                int err = glc_reset(ctl, GL_SRC_CLI);
                if (err == EPERM) glc_ack(ctl);
                if (err == 0 && wait_relays(1, 200) == 0) up = 0;
            }
        }
        if (up) {
            gl_status_t st;
            char b[160];
            glc_status(ctl, &st);
            fprintf(stderr, "vkill: no RUN: state %s owner %u ok %u active %s\n", gl_state_name(st.state),
                    st.channel_owner, st.permits_ok, gl_causes_str(st.active, b, sizeof b));
            kill(pid, SIGKILL);
            waitpid(pid, NULL, 0);
            continue;
        }
        rig_sleep_ms(20 + (unsigned)(rand() % 60));
        uint64_t t0 = gl_sim_now();
        kill(pid, SIGKILL);
        waitpid(pid, NULL, 0);
        if (wait_relays(0, 400)) continue;
        s->v[s->n] = ms(k1_changed(), t0);
        s->r[s->n] = ms(atomic_load(&R.g->relay_off_ns), t0);
        s->n++;
    }
    open_channel();
}

static void run_dkill(series_t *s, int n)
{
    for (int i = 0; i < n && s->n < MAXN; i++) {
        if (recover()) { fprintf(stderr, "dkill: recover failed\n"); return; }
        uint64_t t0 = gl_sim_now();
        rig_kill_estopd(&R);
        if (wait_relays(0, 400) == 0) {
            s->v[s->n] = -1; /* nobody writes the coil line: the driver is dead */
            s->r[s->n] = ms(atomic_load(&R.g->relay_off_ns), t0);
            s->n++;
        }
        close_channel();
        glc_close(ctl);
        if (rig_start_estopd(&R) || glc_open(NULL, &ctl) || open_channel()) {
            fprintf(stderr, "dkill: restart failed\n");
            return;
        }
    }
}

static pid_t hogs[256];
static int nhogs;

static void start_hogs(int n)
{
    for (int i = 0; i < n && i < 256; i++) {
        pid_t p = fork();
        if (p == 0) {
            /* drop inherited descriptors: a copy of the vision socket held
             * here would keep the channel claimed after the bench closes it */
            for (int fd = 3; fd < 1024; fd++) close(fd);
            volatile unsigned long x = 0;
            for (;;) x++;
        }
        hogs[nhogs++] = p;
    }
}

static void stop_hogs(void)
{
    for (int i = 0; i < nhogs; i++) {
        kill(hogs[i], SIGKILL);
        waitpid(hogs[i], NULL, 0);
    }
    nhogs = 0;
}

int main(int argc, char **argv)
{
    const char *cpus = "2,3", *label = "idle", *modes = "person,heartbeat,vkill,estop,dkill";
    int n = 100, H = 0, opt;
    unsigned hb = 200;
    while ((opt = getopt(argc, argv, "n:H:C:L:m:")) != -1) {
        switch (opt) {
        case 'n': n = atoi(optarg); break;
        case 'H': H = atoi(optarg); break;
        case 'C': cpus = optarg; break;
        case 'L': label = optarg; break;
        case 'm': modes = optarg; break;
        default:
            fprintf(stderr, "usage: latency [-n trials] [-H hogs] [-C cpulist] [-L label] [-m modes]\n");
            return 2;
        }
    }
    if (n > MAXN) n = MAXN;
    cpu_set_t set;
    CPU_ZERO(&set);
    char buf[64];
    snprintf(buf, sizeof buf, "%s", cpus);
    int ncpu = 0;
    for (char *t = strtok(buf, ","); t; t = strtok(NULL, ",")) {
        CPU_SET(atoi(t), &set);
        ncpu++;
    }
    if (sched_setaffinity(0, sizeof set, &set)) {
        perror("sched_setaffinity");
        return 1;
    }
    signal(SIGPIPE, SIG_IGN);
    srand(12345);
    /* plantsim models the relays, i.e. hardware: it gets its own CPU */
    const char *pc = getenv("GL_PLANT_CPU");
    if (!pc) setenv("GL_PLANT_CPU", "4", 1);

    if (rig_start(&R, NULL) || glc_open(NULL, &ctl) || open_channel()) {
        fprintf(stderr, "rig failed\n");
        rig_stop(&R);
        return 1;
    }
    pthread_t tp;
    pthread_create(&tp, NULL, pump, NULL);
    pump_on = 1;
    start_hogs(H);
    rig_sleep_ms(300);

    static series_t S[5] = {
        {"person", "occupied permit sent -> coil line written LOW", 0, {0}, {0}},
        {"heartbeat", "heartbeat deadline (last permit + 200 ms) -> coil line LOW; this is the overshoot past the deadline", 0, {0}, {0}},
        {"vkill", "SIGKILL of the vision process -> coil line LOW (closed descriptor, not the deadline)", 0, {0}, {0}},
        {"estop", "e-stop contacts open + edge interrupt -> coil line LOW", 0, {0}, {0}},
        {"dkill", "SIGKILL of estopd -> relays released by the watchdog monostable (no coil write happens)", 0, {0}, {0}},
    };
    uint64_t t_start = gl_sim_now();
    if (strstr(modes, "person")) run_person(&S[0], n);
    if (strstr(modes, "heartbeat")) run_heartbeat(&S[1], n / 2 > 0 ? n / 2 : 1, hb);
    if (strstr(modes, "vkill")) run_vkill(&S[2], n / 2 > 0 ? n / 2 : 1);
    if (strstr(modes, "estop")) run_estop(&S[3], n);
    if (strstr(modes, "dkill")) run_dkill(&S[4], n / 4 > 0 ? n / 4 : 1);
    double secs = ms(gl_sim_now(), t_start) / 1000.0;
    stop_hogs();

    struct utsname u;
    uname(&u);
    char model[128] = "unknown";
    FILE *f = fopen("/proc/cpuinfo", "r");
    if (f) {
        char line[256];
        while (fgets(line, sizeof line, f))
            if (!strncmp(line, "model name", 10)) {
                char *c = strchr(line, ':');
                if (c) snprintf(model, sizeof model, "%s", c + 2);
                model[strcspn(model, "\n")] = 0;
                break;
            }
        fclose(f);
    }
    time_t now = time(NULL);
    char date[32];
    strftime(date, sizeof date, "%Y-%m-%dT%H:%M:%SZ", gmtime(&now));
    printf("{\n  \"label\": \"%s\",\n  \"date\": \"%s\",\n  \"platform\": \"Linux host adapter "
           "(estopd_host + plantsim), NOT QNX\",\n  \"kernel\": \"%s %s\",\n  \"cpu\": \"%s\",\n"
           "  \"cpus_used\": \"%s\",\n  \"hogs\": %d,\n  \"scheduling\": \"SCHED_OTHER (no real-time "
           "priority available to this user)\",\n  \"heartbeat_ms\": %u,\n  \"camera_period_ms\": %u,\n"
           "  \"watchdog\": \"10 ms tick, 50 ms monostable hold\",\n  \"plant_model_cpu\": \"%s\",\n  \"duration_s\": %.1f,\n  \"results\": {\n",
           label, date, u.sysname, u.release, model, cpus, H, hb, frame_ms, getenv("GL_PLANT_CPU"), secs);
    for (int i = 0; i < 5; i++)
        emit(&S[i], i == 4);
    printf("  }\n}\n");

    pump_on = 0;
    close_channel();
    glc_close(ctl);
    rig_stop(&R);
    (void)ncpu;
    return 0;
}
