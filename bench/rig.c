/* Host rig. Copyright 2026 guardline authors. MIT licence. */
#define _GNU_SOURCE
#include "rig.h"

#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#ifndef GL_BIN_DIR
#define GL_BIN_DIR "."
#endif

void rig_sleep_ms(unsigned ms)
{
    struct timespec ts = {ms / 1000, (long)(ms % 1000) * 1000000L};
    while (nanosleep(&ts, &ts) && errno == EINTR)
        ;
}

/* spawn with stdout on a pipe; wait for a first line ("ready") */
static pid_t spawn_ready(const char *const *argv)
{
    int p[2];
    if (pipe(p)) return -1;
    pid_t pid = fork();
    if (pid == 0) {
        dup2(p[1], 1);
        close(p[0]);
        close(p[1]);
        execv(argv[0], (char *const *)argv);
        _exit(127);
    }
    close(p[1]);
    char buf[256];
    ssize_t n = read(p[0], buf, sizeof buf); /* first line */
    close(p[0]);  /* later output goes nowhere; writes fail quietly */
    if (n <= 0) {
        kill(pid, SIGKILL);
        waitpid(pid, NULL, 0);
        return -1;
    }
    return pid;
}

int rig_start_estopd(rig_t *r)
{
    const char *argv[24];
    int n = 0;
    argv[n++] = GL_BIN_DIR "/estopd_host";
    for (int i = 0; r->estopd_args && r->estopd_args[i] && n < 22; i++)
        argv[n++] = r->estopd_args[i];
    argv[n] = NULL;
    r->estopd = spawn_ready(argv);
    return r->estopd > 0 ? 0 : -1;
}

int rig_start(rig_t *r, const char *const *extra)
{
    memset(r, 0, sizeof *r);
    snprintf(r->dir, sizeof r->dir, "/tmp/gl-rig-%d", (int)getpid());
    setenv("GUARDLINE_RUN", r->dir, 1);
    gl_pins_defaults(&r->pins);
    r->estopd_args = extra;
    const char *cpu = getenv("GL_PLANT_CPU");
    const char *pargv[] = {GL_BIN_DIR "/plantsim", cpu ? "-c" : NULL, cpu, NULL};
    r->plant = spawn_ready(pargv);
    if (r->plant <= 0) return -1;
    r->g = gl_sim_map(0);
    if (!r->g) return -1;
    return rig_start_estopd(r);
}

void rig_kill_estopd(rig_t *r)
{
    if (r->estopd > 0) {
        kill(r->estopd, SIGKILL);
        waitpid(r->estopd, NULL, 0);
        r->estopd = 0;
    }
}

void rig_stop(rig_t *r)
{
    rig_kill_estopd(r);
    if (r->plant > 0) {
        kill(r->plant, SIGTERM);
        waitpid(r->plant, NULL, 0);
        r->plant = 0;
    }
    char p[128];
    const char *files[] = {"estop.sock", "irq.sock", "gpio.bank"};
    for (int i = 0; i < 3; i++) {
        snprintf(p, sizeof p, "%s/%s", r->dir, files[i]);
        unlink(p);
    }
    rmdir(r->dir);
}

int rig_wait_state(gl_client_t *c, uint32_t state, int timeout_ms)
{
    gl_status_t s;
    for (int t = 0; t <= timeout_ms; t += 2) {
        if (glc_status(c, &s) == 0 && s.state == state) return 0;
        rig_sleep_ms(2);
    }
    return -1;
}

void rig_press(rig_t *r, int pin, int level)
{
    gl_sim_set(r->g, pin, (uint32_t)level);
    gl_sim_irq();
}

int rig_bring_up(rig_t *r, gl_channel_t *ch, gl_client_t *ctl)
{
    (void)r;
    const uint32_t clear = GL_PERMIT_ZONE_CLEAR | GL_PERMIT_VIEW_OK;
    for (int i = 0; i < 4; i++) {
        uint64_t t = glch_now();
        if (glch_send(ch, clear, 0, 0, t, t)) return -1;
        rig_sleep_ms(20);
    }
    int err = glc_reset(ctl, GL_SRC_CLI);
    if (err) return err;
    /* let plantsim pull the relays in and feedback settle */
    for (int i = 0; i < 5; i++) {
        uint64_t t = glch_now();
        glch_send(ch, clear, 0, 0, t, t);
        rig_sleep_ms(10);
    }
    return 0;
}
