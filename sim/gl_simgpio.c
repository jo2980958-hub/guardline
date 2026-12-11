/* Host simulated GPIO bank. Copyright 2026 guardline authors. MIT licence. */
#include "gl_simgpio.h"

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <time.h>
#include <unistd.h>

uint64_t gl_sim_now(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000000000ull + (uint64_t)ts.tv_nsec;
}

const char *gl_sim_rundir(void)
{
    static char dir[108];
    if (!dir[0]) {
        const char *e = getenv("GUARDLINE_RUN");
        if (e && *e && strlen(e) > 90)
            fprintf(stderr, "guardline: GUARDLINE_RUN is over 90 characters, socket "
                            "paths would be cut short; using the default\n");
        if (e && *e && strlen(e) <= 90)
            snprintf(dir, sizeof dir, "%s", e);
        else
            snprintf(dir, sizeof dir, "/tmp/guardline-%u", (unsigned)getuid());
        mkdir(dir, 0700);
    }
    return dir;
}

gl_simgpio_t *gl_sim_map(int create)
{
    char path[160];
    snprintf(path, sizeof path, "%s/gpio.bank", gl_sim_rundir());
    int fd = open(path, create ? O_RDWR | O_CREAT : O_RDWR, 0600);
    if (fd < 0)
        return NULL;
    if (create && ftruncate(fd, sizeof(gl_simgpio_t)) != 0) {
        close(fd);
        return NULL;
    }
    void *m = mmap(NULL, sizeof(gl_simgpio_t), PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    close(fd);
    if (m == MAP_FAILED)
        return NULL;
    gl_simgpio_t *g = m;
    if (create) {
        memset(g, 0, sizeof *g);
        g->version = 1;
        atomic_thread_fence(memory_order_seq_cst);
        g->magic = GL_SIM_MAGIC;
    } else if (g->magic != GL_SIM_MAGIC) {
        munmap(m, sizeof *g);
        errno = ENODEV;
        return NULL;
    }
    return g;
}

void gl_sim_set(gl_simgpio_t *g, int pin, uint32_t level)
{
    if (pin < 0 || pin >= GL_SIM_PINS)
        return;
    level = level ? 1 : 0;
    if (atomic_exchange(&g->level[pin], level) != level)
        atomic_store(&g->changed_ns[pin], gl_sim_now());
}

void gl_sim_irq(void)
{
    struct sockaddr_un a = {.sun_family = AF_UNIX};
    char path[160];
    int n = snprintf(path, sizeof path, "%s/irq.sock", gl_sim_rundir());
    if (n < 0 || (size_t)n >= sizeof a.sun_path)
        return; /* cannot happen: the run directory is limited to 90 characters */
    memcpy(a.sun_path, path, (size_t)n + 1);
    int s = socket(AF_UNIX, SOCK_DGRAM, 0);
    if (s < 0)
        return;
    char b = 1;
    (void)sendto(s, &b, 1, MSG_DONTWAIT, (struct sockaddr *)&a, sizeof a);
    close(s);
}
