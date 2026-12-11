/* Try to take a pathname from estopd: resmgr_attach() it in a loop.
 *   squat PATH SECONDS
 * Run as the attacker (e.g. qnxuser) while estopd is down for a restart.
 * Prints each distinct result; exit 0 only if no attach ever succeeded.
 * Build: qcc -Vgcc_ntox86_64 -Wall -O2 -o squat tests/qemu/squat.c */
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <sys/dispatch.h>
#include <sys/iofunc.h>

int main(int argc, char **argv)
{
    if (argc != 3) {
        fprintf(stderr, "usage: squat PATH SECONDS\n");
        return 2;
    }
    const char *path = argv[1];
    double secs = atof(argv[2]);
    dispatch_t *dpp = dispatch_create();
    if (!dpp) {
        printf("squat: dispatch_create: %s\n", strerror(errno));
        return 1;
    }
    static resmgr_connect_funcs_t cf;
    static resmgr_io_funcs_t io;
    static iofunc_attr_t attr;
    iofunc_func_init(_RESMGR_CONNECT_NFUNCS, &cf, _RESMGR_IO_NFUNCS, &io);
    iofunc_attr_init(&attr, S_IFCHR | 0666, NULL, NULL);
    struct timespec t0, t;
    clock_gettime(CLOCK_MONOTONIC, &t0);
    long tries = 0, won = 0;
    int last = -1;
    for (;;) {
        int id = resmgr_attach(dpp, NULL, path, _FTYPE_ANY, 0, &cf, &io, &attr);
        int e = id == -1 ? errno : 0;
        tries++;
        if (id != -1) {
            won++;
            printf("squat: ATTACHED %s (try %ld)\n", path, tries);
            resmgr_detach(dpp, id, 0);
        } else if (e != last) {
            printf("squat: try %ld: %s\n", tries, strerror(e));
            last = e;
        }
        clock_gettime(CLOCK_MONOTONIC, &t);
        if ((t.tv_sec - t0.tv_sec) + (t.tv_nsec - t0.tv_nsec) / 1e9 >= secs)
            break;
        usleep(1000);
    }
    printf("squat: uid %d, %ld attempts on %s in %.1f s, %ld succeeded\n", (int)getuid(), tries, path,
           secs, won);
    return won ? 1 : 0;
}
