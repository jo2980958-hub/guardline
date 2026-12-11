/*
 * sensorwatch: keeps the file camera's playback threads above the user cap.
 *
 * When zonewatch reopens camera 2, the sensor service recreates the file
 * camera's playback threads (viewfinder_writer, mp4_readerN,
 * eueN@EncodedVideoOut) at 10r/11r, whatever its -p map says, and no event
 * announces it. Below the -P 20 cap a uid-1000 19f burst can starve them,
 * frames stop, and estopd stops the machine on its heartbeat deadline: safe,
 * but a login user should not be able to stop a running cell that way.
 *
 * This process finds the sensor service by its executable name, reads its
 * threads with DCMD_PROC_TIDSTATUS on /proc/<pid>/ctl every few milliseconds, and raises a thread
 * with SchedSet() only when its name matches one of the playback threads and
 * it sits below the target priority. Other sensor threads are never touched.
 * Thread names are read with DCMD_PROC_THREADCTL (_NTO_TCTL_NAME) and cached
 * by thread id and start time; a thread that does not match yet is re-read for
 * its first 2 s, because a new thread names itself after it starts. A quiet
 * scan is one devctl per thread and no other kernel work.
 *
 * It is resident (mlockall) and never forks, so a burst that starves the disk
 * driver cannot stall it on a page-in. It logs to slog2 only (RAM).
 *
 * Copyright 2026 guardline authors. MIT licence.
 */
#include <dirent.h>
#include <devctl.h>
#include <errno.h>
#include <fcntl.h>
#include <fnmatch.h>
#include <sched.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/neutrino.h>
#include <sys/procfs.h>
#include <sys/slog2.h>
#include <time.h>
#include <unistd.h>

#define MAX_THREADS 256

static slog2_buffer_t slog;
static int verbose;

static const char *const default_patterns[] = {"viewfinder_writer", "mp4_reader*", "*@EncodedVideoOut"};

static uint64_t now_ns(clockid_t c)
{
    struct timespec ts;
    clock_gettime(c, &ts);
    return (uint64_t)ts.tv_sec * 1000000000u + (uint64_t)ts.tv_nsec;
}

/* what we know about one thread of the watched process */
struct seen {
    pthread_t tid;
    uint64_t start;  /* start time: a reused tid is a new thread */
    int match;       /* name matched a playback pattern */
    uint64_t named_until; /* keep re-reading the name until then (a new thread names itself late) */
    char name[48];
};

static struct seen table[MAX_THREADS];
static int ntable;

static void say(int level, const char *fmt, ...) __attribute__((format(printf, 2, 3)));
static void say(int level, const char *fmt, ...)
{
    char line[256];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(line, sizeof line, fmt, ap);
    va_end(ap);
    if (slog)
        slog2c(slog, 0, (uint8_t)level, line);
    if (verbose || level <= SLOG2_WARNING)
        fprintf(stderr, "sensorwatch: %s\n", line);
}

/* pid of the first process whose executable's base name is `want`, or -1 */
static pid_t find_process(const char *want)
{
    DIR *d = opendir("/proc");
    if (!d)
        return -1;
    pid_t found = -1;
    struct dirent *e;
    while (found == -1 && (e = readdir(d)) != NULL) {
        char *end;
        long pid = strtol(e->d_name, &end, 10);
        if (*end || pid <= 1 || pid == getpid())
            continue;
        char path[64], exe[256];
        /* cmdline is world-readable; exefile and as are 0600 to the owner, and
         * this type has no iofunc ability to bypass that */
        snprintf(path, sizeof path, "/proc/%ld/cmdline", pid);
        int fd = open(path, O_RDONLY);
        if (fd == -1)
            continue;
        ssize_t n = read(fd, exe, sizeof exe - 1);
        close(fd);
        if (n <= 0)
            continue;
        exe[n] = '\0'; /* argv[0] ends at the first NUL */
        const char *base = strrchr(exe, '/');
        if (strcmp(base ? base + 1 : exe, want) == 0)
            found = (pid_t)pid;
    }
    closedir(d);
    return found;
}

static int name_matches(const char *name, const char *const *pat, int npat)
{
    for (int i = 0; i < npat; i++)
        if (fnmatch(pat[i], name, 0) == 0)
            return 1;
    return 0;
}

static void read_name(int fd, struct seen *s, const char *const *pat, int npat)
{
    procfs_threadctl tc;
    memset(&tc, 0, sizeof tc);
    tc.tid = (uint32_t)s->tid;
    tc.cmd = _NTO_TCTL_NAME;
    struct _thread_name *tn = (struct _thread_name *)tc.data;
    tn->new_name_len = -1; /* read, do not set */
    tn->name_buf_len = (int)(sizeof tc.data - sizeof *tn);
    if (devctl(fd, DCMD_PROC_THREADCTL, &tc, sizeof tc, NULL) == EOK) {
        snprintf(s->name, sizeof s->name, "%s", tn->name_buf);
        s->match = name_matches(s->name, pat, npat);
    }
}

static struct seen *lookup(int fd, const procfs_status *st, const char *const *pat, int npat)
{
    for (int i = 0; i < ntable; i++)
        if (table[i].tid == st->tid && table[i].start == st->start_time) {
            struct seen *s = &table[i];
            if (!s->match && now_ns(CLOCK_MONOTONIC) < s->named_until)
                read_name(fd, s, pat, npat);
            return s;
        }
    struct seen *s = NULL;
    for (int i = 0; i < ntable; i++)
        if (table[i].tid == st->tid) { /* tid reused: forget the old thread */
            s = &table[i];
            break;
        }
    if (!s) {
        if (ntable == MAX_THREADS)
            return NULL;
        s = &table[ntable++];
    }
    memset(s, 0, sizeof *s);
    s->tid = st->tid;
    s->start = st->start_time;
    s->named_until = now_ns(CLOCK_MONOTONIC) + 2000000000u;
    read_name(fd, s, pat, npat);
    return s;
}

int main(int argc, char **argv)
{
    const char *proc_name = "sensor";
    int target = 25;
    long period_ms = 20;
    const char *pat[16];
    int npat = 0;
    int opt;
    while ((opt = getopt(argc, argv, "n:p:t:m:v")) != -1) {
        switch (opt) {
        case 'n': proc_name = optarg; break;
        case 'p': target = atoi(optarg); break;
        case 't': period_ms = atol(optarg); break;
        case 'm':
            if (npat < (int)(sizeof pat / sizeof pat[0]))
                pat[npat++] = optarg;
            break;
        case 'v': verbose = 1; break;
        default:
            fprintf(stderr, "usage: sensorwatch [-n process] [-p prio] [-t period_ms] [-m pattern]... [-v]\n");
            return EXIT_FAILURE;
        }
    }
    if (npat == 0)
        for (size_t i = 0; i < sizeof default_patterns / sizeof default_patterns[0]; i++)
            pat[npat++] = default_patterns[i];
    if (target < 1 || target > 254 || period_ms < 1 || period_ms > 1000) {
        fprintf(stderr, "sensorwatch: priority 1..254, period 1..1000 ms\n");
        return EXIT_FAILURE;
    }

    slog2_buffer_set_config_t sc;
    memset(&sc, 0, sizeof sc);
    sc.buffer_set_name = "sensorwatch";
    sc.num_buffers = 1;
    sc.verbosity_level = SLOG2_INFO;
    sc.buffer_config[0].buffer_name = "sensorwatch";
    sc.buffer_config[0].num_pages = 2;
    if (slog2_register(&sc, &slog, 0) == -1)
        slog = 0;

    /* resident from here on: a 19f burst can starve the disk driver */
    if (mlockall(MCL_CURRENT | MCL_FUTURE) == -1) {
        say(SLOG2_ERROR, "mlockall: %s", strerror(errno));
        return EXIT_FAILURE;
    }

    struct timespec period = {period_ms / 1000, (period_ms % 1000) * 1000000L};
    pid_t pid = -1;
    int fd = -1, missing_said = 0;
    unsigned long raised = 0;
    say(SLOG2_INFO, "watching '%s', target %dr, every %ld ms, %d patterns", proc_name, target,
        period_ms, npat);
    for (;; nanosleep(&period, NULL)) {
        if (fd == -1) {
            pid = find_process(proc_name);
            char ctl[64];
            snprintf(ctl, sizeof ctl, "/proc/%d/ctl", pid);
            if (pid == -1 || (fd = open(ctl, O_RDONLY | O_CLOEXEC)) == -1) {
                if (!missing_said)
                    say(SLOG2_WARNING, "no readable '%s' process yet (%s)", proc_name,
                        pid == -1 ? "not running" : strerror(errno));
                missing_said = 1;
                fd = -1;
                continue;
            }
            missing_said = 0;
            ntable = 0;
            say(SLOG2_INFO, "found %s pid %d", proc_name, pid);
        }
        debug_process_t info;
        if (devctl(fd, DCMD_PROC_INFO, &info, sizeof info, NULL) != EOK) {
            say(SLOG2_WARNING, "%s pid %d is gone; looking for it again", proc_name, pid);
            close(fd);
            fd = -1;
            continue;
        }
        /* DCMD_PROC_TIDSTATUS returns the first thread whose id is >= st.tid,
         * and fails once there is none left */
        procfs_status st;
        memset(&st, 0, sizeof st);
        st.tid = 1;
        while (devctl(fd, DCMD_PROC_TIDSTATUS, &st, sizeof st, NULL) == EOK) {
            if (st.priority < target && st.state != STATE_DEAD) {
                struct seen *s = lookup(fd, &st, pat, npat);
                if (s && s->match) {
                    struct sched_param sp;
                    memset(&sp, 0, sizeof sp);
                    sp.sched_priority = target;
                    int policy = st.policy == SCHED_FIFO ? SCHED_FIFO : SCHED_RR;
                    if (SchedSet(pid, (int)st.tid, policy, &sp) == -1)
                        say(SLOG2_WARNING, "raise %s tid %d: %s", s->name, (int)st.tid, strerror(errno));
                    else
                        say(SLOG2_INFO, "raised %s tid %d %u -> %d, %.1f ms after it started, mono %llu (#%lu)",
                            s->name, (int)st.tid, st.priority, target,
                            (double)(now_ns(CLOCK_REALTIME) - st.start_time) / 1e6,
                            (unsigned long long)now_ns(CLOCK_MONOTONIC), ++raised);
                }
            }
            st.tid++;
        }
    }
}
