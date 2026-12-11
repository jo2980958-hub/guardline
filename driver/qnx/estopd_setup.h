#ifndef ESTOPD_SETUP_H
#define ESTOPD_SETUP_H

#include <time.h>
#include <sys/dispatch.h>

void estopd_usage(void);
/* A timer that delivers a pulse with priority prio into the dispatch loop. */
int estopd_make_timer(dispatch_t *dpp, int coid, int prio, timer_t *t,
                      int (*fn)(message_context_t *, int, unsigned, void *));
/* After start-up: enter the policy's run-time type, or, with no policy,
 * switch user (-u) and deny every ability except priority, locked.
 * Returns 0 or -1 with errno; *how says which path was taken. */
int estopd_drop_privileges(const char *user, const char **how);
/* Does the client behind this message hold the ability? Checked only when
 * the request that needs it arrives. */
int estopd_client_has(resmgr_context_t *ctp, int able);

#endif
