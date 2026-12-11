/* hbmon: watch the heartbeat gap during an attack. Every 5 ms for argv[1]
 * seconds, reads /dev/estop and /dev/gpio/plant and keeps the largest
 * "last permit N ms ago" seen while the relays were energised. Run as root
 * above the attack (on -p 80f ./hbmon 4): the reads are messages, so estopd
 * and gpiosim serve them at 80 too, which only adds load to the stop path.
 * MIT licence. */
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

static int slurp(const char *p, char *b, int n)
{
    int fd = open(p, O_RDONLY);
    if (fd < 0)
        return -1;
    int k = (int)read(fd, b, (size_t)n - 1);
    close(fd);
    b[k < 0 ? 0 : k] = 0;
    return k;
}

int main(int argc, char **argv)
{
    double s = argc > 1 ? atof(argv[1]) : 4.0;
    char e[2048], g[512];
    long worst = -1, samples = 0, energised = 0;
    struct timespec t0, t, d = {0, 5000000};
    clock_gettime(CLOCK_MONOTONIC, &t0);
    for (;;) {
        clock_gettime(CLOCK_MONOTONIC, &t);
        if ((t.tv_sec - t0.tv_sec) + (t.tv_nsec - t0.tv_nsec) / 1e9 > s)
            break;
        if (slurp("/dev/gpio/plant", g, sizeof g) > 0 && strstr(g, "relays energised") &&
            slurp("/dev/estop", e, sizeof e) > 0) {
            char *p = strstr(e, "last permit ");
            energised++;
            if (p) {
                long ms = atol(p + 12);
                if (ms > worst)
                    worst = ms;
            }
        }
        samples++;
        nanosleep(&d, NULL);
    }
    printf("hbmon samples %ld energised %ld worst_permit_gap_ms_while_energised %ld\n", samples, energised, worst);
    return 0;
}
