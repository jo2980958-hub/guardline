/* What could code running inside estopd do once it is serving? Loaded into estopd
 * with LD_PRELOAD by tests/qemu/ablation_root.sh; never part of an install.
 * A thread waits GL_PROBE_DELAY_S (default 4 s, past estopd's privilege drop),
 * then tries a few things a compromised driver would want, and writes one line per
 * attempt to GL_PROBE_OUT (default /tmp/estopd-probe.txt). Nothing is modified:
 * files are opened for writing and closed without a byte written.
 * Build: qcc -Vgcc_ntox86_64 -shared -fPIC -Wall -O2 -o probe_preload.so tests/qemu/probe_preload.c */
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static FILE *out;

static void try_open(const char *what, const char *path, int flags)
{
    int fd = open(path, flags);
    int e = errno;
    fprintf(out, "%-44s %s\n", what, fd >= 0 ? "ALLOWED" : strerror(e));
    if (fd >= 0)
        close(fd);
}

static void *probe(void *arg)
{
    (void)arg;
    const char *d = getenv("GL_PROBE_DELAY_S");
    sleep(d ? (unsigned)atoi(d) : 4);
    const char *p = getenv("GL_PROBE_OUT");
    out = fopen(p ? p : "/tmp/estopd-probe.txt", "w");
    if (!out)
        return NULL;
    gid_t g[16];
    int ng = getgroups(16, g);
    fprintf(out, "estopd pid %d uid %d euid %d gid %d groups", (int)getpid(), (int)getuid(), (int)geteuid(),
            (int)getgid());
    for (int i = 0; i < ng; i++)
        fprintf(out, " %d", (int)g[i]);
    fprintf(out, "\n");
    try_open("read /etc/shadow", "/etc/shadow", O_RDONLY);
    try_open("write the vision binary /usr/bin/zonewatch", "/usr/bin/zonewatch", O_WRONLY);
    try_open("write the guarded zone (courtyard-zone.json)", "/usr/share/guardline/zones/courtyard-zone.json",
             O_WRONLY);
    try_open("write its own binary /usr/bin/estopd", "/usr/bin/estopd", O_WRONLY);
    /* a binary can be swapped by creating a new file next to it and renaming it over:
     * try the create (O_EXCL, a name nobody uses) and remove it at once */
    int fd = open("/usr/bin/.gl-probe", O_WRONLY | O_CREAT | O_EXCL, 0555);
    fprintf(out, "%-44s %s\n", "create a file in /usr/bin", fd >= 0 ? "ALLOWED" : strerror(errno));
    if (fd >= 0) {
        close(fd);
        unlink("/usr/bin/.gl-probe");
    }
    try_open("write the SLM config", "/usr/share/guardline/slm-guardline-qemu-secpol.xml", O_WRONLY);
    fclose(out);
    return NULL;
}

__attribute__((constructor)) static void start(void)
{
    pthread_t t;
    if (pthread_create(&t, NULL, probe, NULL) == 0)
        pthread_detach(t);
}
