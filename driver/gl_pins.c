/* Pin map. Copyright 2026 guardline authors. MIT licence. */
#include "gl_pins.h"
#include "guardline/estop.h"

#include <stddef.h>
#include <stdlib.h>
#include <string.h>

void gl_pins_defaults(gl_pins_t *p)
{
    /* BCM numbering on the Raspberry Pi 5 40-pin header */
    p->k1 = 17;      /* header pin 11 */
    p->k2 = 27;      /* header pin 13 */
    p->stopreq = 22; /* header pin 15 */
    p->wdog = 23;    /* header pin 16 */
    p->estop_a = 5;  /* header pin 29 */
    p->estop_b = 6;  /* header pin 31 */
    p->door = 13;    /* header pin 33 */
    p->reset = 26;   /* header pin 37 */
    p->fb = 19;      /* header pin 35 */
}

static int *field(gl_pins_t *p, const char *name, size_t n)
{
    static const struct { const char *k; size_t off; } t[] = {
        {"k1", offsetof(gl_pins_t, k1)},           {"k2", offsetof(gl_pins_t, k2)},
        {"stopreq", offsetof(gl_pins_t, stopreq)}, {"wdog", offsetof(gl_pins_t, wdog)},
        {"estop_a", offsetof(gl_pins_t, estop_a)}, {"estop_b", offsetof(gl_pins_t, estop_b)},
        {"door", offsetof(gl_pins_t, door)},       {"reset", offsetof(gl_pins_t, reset)},
        {"fb", offsetof(gl_pins_t, fb)},
    };
    for (size_t i = 0; i < sizeof t / sizeof t[0]; i++)
        if (strlen(t[i].k) == n && !strncmp(t[i].k, name, n))
            return (int *)((char *)p + t[i].off);
    return 0;
}

int gl_pins_parse(gl_pins_t *p, const char *spec)
{
    const char *s = spec;
    while (*s) {
        const char *eq = strchr(s, '=');
        if (!eq)
            return -1;
        int *f = field(p, s, (size_t)(eq - s));
        if (!f)
            return -1;
        char *end;
        long v = strtol(eq + 1, &end, 10);
        if (end == eq + 1 || v < -1 || v > 27)
            return -1;
        *f = (int)v;
        if (*end == ',')
            end++;
        else if (*end)
            return -1;
        s = end;
    }
    return gl_pins_check(p);
}

int gl_pins_check(const gl_pins_t *p)
{
    int pins[] = {p->k1, p->k2, p->stopreq, p->wdog, p->estop_a,
                  p->estop_b, p->door, p->reset, p->fb};
    int optional[] = {0, 0, 0, 0, 0, 0, 1, 0, 1};
    uint32_t used = 0;
    for (unsigned i = 0; i < sizeof pins / sizeof pins[0]; i++) {
        if (pins[i] == -1 && optional[i])
            continue;
        if (pins[i] < 0 || pins[i] > 27)
            return -1;
        if (used & (1u << pins[i]))
            return -1;
        used |= 1u << pins[i];
    }
    return 0;
}

int gl_pins_read(const gl_pins_t *p, gl_level_fn level, void *ctx, uint32_t *inputs)
{
    uint32_t in = 0, v;
    int err;
#define LOW_MEANS(pin, bit)                                                  \
    do {                                                                     \
        if ((err = level(ctx, (pin), &v)) != 0) return err;                  \
        if (!v) in |= (bit);                                                 \
    } while (0)
    LOW_MEANS(p->estop_a, GL_IN_ESTOP_A_OK);
    /* antivalent: channel B is healthy when HIGH */
    if ((err = level(ctx, p->estop_b, &v)) != 0) return err;
    if (v) in |= GL_IN_ESTOP_B_OK;
    if (p->door >= 0)
        LOW_MEANS(p->door, GL_IN_DOOR_OK);
    else
        in |= GL_IN_DOOR_OK;
    LOW_MEANS(p->reset, GL_IN_RESET);
    if (p->fb >= 0)
        LOW_MEANS(p->fb, GL_IN_FB_OPEN);
#undef LOW_MEANS
    *inputs = in;
    return 0;
}
