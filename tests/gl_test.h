/* Minimal test harness: no dependencies, so it also builds with qcc. */
#ifndef GL_TEST_H
#define GL_TEST_H

#include <stdio.h>
#include <stdlib.h>

static int gl_t_failed, gl_t_run;

#define CHECK(cond)                                                          \
    do {                                                                     \
        if (!(cond)) {                                                       \
            fprintf(stderr, "  %s:%d: CHECK(%s) failed\n", __FILE__,         \
                    __LINE__, #cond);                                        \
            gl_t_failed++;                                                   \
            return;                                                          \
        }                                                                    \
    } while (0)

#define CHECK_EQ(a, b)                                                       \
    do {                                                                     \
        long long a_ = (long long)(a), b_ = (long long)(b);                  \
        if (a_ != b_) {                                                      \
            fprintf(stderr, "  %s:%d: %s == %lld, expected %s == %lld\n",    \
                    __FILE__, __LINE__, #a, a_, #b, b_);                     \
            gl_t_failed++;                                                   \
            return;                                                          \
        }                                                                    \
    } while (0)

#define RUN(fn)                                                              \
    do {                                                                     \
        int before_ = gl_t_failed;                                           \
        gl_t_run++;                                                          \
        fn();                                                                \
        printf("%s %s\n", gl_t_failed == before_ ? "ok  " : "FAIL", #fn);    \
    } while (0)

#define TEST_MAIN_END()                                                      \
    do {                                                                     \
        printf("%d tests, %d failed\n", gl_t_run, gl_t_failed);              \
        return gl_t_failed ? 1 : 0;                                          \
    } while (0)

#endif
