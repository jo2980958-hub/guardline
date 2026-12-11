/*
 * estopd start-up helpers: usage text, timer pulses, privilege drop, and
 * the per-request ability check.
 *
 * Copyright 2026 guardline authors. MIT licence.
 */
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

#include <sys/dispatch.h>
#include <sys/neutrino.h>
#include <sys/procmgr.h>
#include <secpol/ids.h>
#include <secpol/secpol.h>

#include "estopd_setup.h"

int estopd_client_has(resmgr_context_t *ctp, int able)
{
    struct _client_able a = {.ability = (unsigned)able, .flags = 0, .range_lo = 0, .range_hi = 0};
    if (ConnectClientInfoAble(ctp->info.scoid, NULL, 0, &a, 1) == -1)
        return 0;
    return a.flags != 0;
}

void estopd_usage(void)
{
    fprintf(stderr,
            "usage: estopd [-d /dev/estop] [-g /dev/gpio/msg] [-m pinspec]\n"
            "              [-t hb_ms] [-a frame_age_ms] [-c 0|1] [-r cat1_ms] [-k tick_ms]\n"
            "              [-L cap[:window_ms]] (vision restart cap, default 5:60000, 0 off)\n"
            "              [-D] [-F] [-p prio] [-P pulse_prio] [-i input_prio] [-S sentinel_prio] [-I irq]\n"
            "              [-u user[:group]] [-o] [-v]\n"
            "  -D no door interlock   -F no relay feedback   -o abilities open to\n"
            "  non-root (development only; use a security policy instead)\n");
}

int estopd_make_timer(dispatch_t *dpp, int coid, int prio, timer_t *t,
                      int (*fn)(message_context_t *, int, unsigned, void *))
{
    int code = pulse_attach(dpp, MSG_FLAG_ALLOC_PULSE, 0, fn, NULL);
    if (code == -1)
        return errno;
    struct sigevent ev;
    SIGEV_PULSE_INIT(&ev, coid, prio, code, 0);
    if (timer_create(CLOCK_MONOTONIC, &ev, t) == -1)
        return errno;
    return 0;
}

int estopd_drop_privileges(const char *user, const char **how)
{
    /* 1. Under a security policy the policy decides what estopd keeps
     *    (derive_type estopd_t run estopd_run_t). Per the secpol docs, a
     *    process whose transition succeeds must not change its own
     *    abilities afterwards, and the user comes from the launcher
     *    (<SLM:user>), not from -u. */
    if (secpol_transition_type(NULL, NULL, 0) == 0) {
        if (user) {
            fprintf(stderr, "estopd: -u is not used under a security policy; set the user in the launcher\n");
            errno = EINVAL;
            return -1;
        }
        *how = "security policy: now estopd_run_t";
        return 0;
    }
    /* 2. No policy in force: drop by hand, while still root, because a
     *    non-root process cannot change its abilities (measured on QNX 8.0:
     *    switching user first made procmgr_ability() fail with EPERM).
     *    Keep priority in both domains. With -u also keep setuid/setgid,
     *    but only for the root domain: set_ids_from_arg() below uses them
     *    while still root, and once the process is non-root they are denied
     *    and locked like everything else. Every other ability is denied and
     *    locked for root and non-root alike. */
    unsigned both = PROCMGR_ADN_ROOT | PROCMGR_ADN_NONROOT;
    int rc;
    if (user)
        rc = procmgr_ability(0,
            both | PROCMGR_AOP_ALLOW | PROCMGR_AOP_LOCK | PROCMGR_AID_PRIORITY,
            PROCMGR_ADN_ROOT | PROCMGR_AOP_ALLOW | PROCMGR_AOP_LOCK | PROCMGR_AID_SETUID,
            PROCMGR_ADN_ROOT | PROCMGR_AOP_ALLOW | PROCMGR_AOP_LOCK | PROCMGR_AID_SETGID,
            PROCMGR_ADN_NONROOT | PROCMGR_AOP_DENY | PROCMGR_AOP_LOCK | PROCMGR_AID_SETUID,
            PROCMGR_ADN_NONROOT | PROCMGR_AOP_DENY | PROCMGR_AOP_LOCK | PROCMGR_AID_SETGID,
            both | PROCMGR_AOP_DENY | PROCMGR_AOP_LOCK | PROCMGR_AID_EOL);
    else
        rc = procmgr_ability(0,
            both | PROCMGR_AOP_ALLOW | PROCMGR_AOP_LOCK | PROCMGR_AID_PRIORITY,
            both | PROCMGR_AOP_DENY | PROCMGR_AOP_LOCK | PROCMGR_AID_EOL);
    if (rc != EOK) {
        errno = rc;
        return -1;
    }
    if (user && set_ids_from_arg(user) == -1)
        return -1;
    *how = user ? "no policy: now non-root; every ability except priority denied and locked"
                : "no policy: every ability except priority denied and locked";
    return 0;
}

