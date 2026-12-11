/* spin: the unprivileged starvation attack. Busy-loops on CLOCK_MONOTONIC for
 * argv[1] seconds and prints its start and end times (ns), so a trial can be
 * lined up with /dev/gpio/plant changed_ns. Run as uid 1000:
 *   on -p 63f ./spin 2          (63 is the highest an unprivileged user gets)
 *   ./spin 2 63                 (raise itself: sched_setscheduler(SCHED_FIFO, 63); a refusal is
 *                                printed and the loop still runs at the priority it has)
 * It prints the policy and priority it actually ran at (sched_getparam), so a
 * trial shows whether the attack got its priority or was refused (procnto -P).
 * MIT licence. */
#include <errno.h>
#include <sched.h>
#include <stdint.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

static uint64_t now(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000000000ull + (uint64_t)ts.tv_nsec;
}

int main(int argc, char **argv)
{
    double s = argc > 1 ? atof(argv[1]) : 2.0;
    if (argc > 2) {
        struct sched_param sp = { .sched_priority = atoi(argv[2]) };
        if (sched_setscheduler(0, SCHED_FIFO, &sp) != 0)
            printf("setscheduler FIFO %d refused: %s\n", sp.sched_priority, strerror(errno));
    }
    struct sched_param got;
    int pol = sched_getscheduler(0);
    sched_getparam(0, &got);
    uint64_t t0 = now(), end = t0 + (uint64_t)(s * 1e9);
    while (now() < end)
        ;
    printf("start_ns %llu end_ns %llu pol=%s prio=%d\n", (unsigned long long)t0, (unsigned long long)now(),
           pol == SCHED_FIFO ? "FIFO" : pol == SCHED_RR ? "RR" : "other", got.sched_priority);
    return 0;
}
