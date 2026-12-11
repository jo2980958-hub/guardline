/*
 * The message protocol of QNX's rpi_gpio resource manager (/dev/gpio/msg),
 * the GPIO server shipped in the QNX 8.0 Raspberry Pi quick-start images
 * (source: gitlab.com/qnx/projects/rpi-gpio, public header sys/rpi_gpio.h).
 *
 * estopd is a client of that protocol on a Pi 5, and gpiosim implements
 * it on QEMU. When the real header is installed we use it; otherwise the
 * layout is restated here so x86_64 builds (no rpi-gpio package) compile.
 */
#ifndef GL_RPIGPIO_PROTO_H
#define GL_RPIGPIO_PROTO_H

#include <sys/iomsg.h>
#include <sys/iomgr.h>
#include <sys/siginfo.h>

#if defined(__has_include) && __has_include(<sys/rpi_gpio.h>) && !defined(GL_FORCE_OWN_PROTO)
#include <sys/rpi_gpio.h>
#else
#define RPI_GPIO_IOMGR (_IOMGR_PRIVATE_BASE + 35)
#define RPI_GPIO_NUM 28

enum {
    RPI_GPIO_SET_SELECT,
    RPI_GPIO_GET_SELECT,
    RPI_GPIO_WRITE,
    RPI_GPIO_READ,
    RPI_GPIO_ADD_EVENT,
    RPI_GPIO_PWM_SETUP,
    RPI_GPIO_PWM_DUTY,
    RPI_GPIO_PUD,
};

enum {
    RPI_EVENT_NONE = 0,
    RPI_EVENT_EDGE_RISING = 0x1,
    RPI_EVENT_EDGE_FALLING = 0x2,
    RPI_EVENT_LEVEL_HIGH = 0x4,
    RPI_EVENT_LEVEL_LOW = 0x8
};

enum { RPI_GPIO_FUNC_IN = 0, RPI_GPIO_FUNC_OUT = 1 };
enum { RPI_GPIO_PUD_OFF = 0, RPI_GPIO_PUD_DOWN = 1, RPI_GPIO_PUD_UP = 2 };

typedef struct {
    struct _io_msg hdr;
    unsigned gpio;
    unsigned value;
} rpi_gpio_msg_t;

typedef struct {
    struct _io_msg hdr;
    unsigned gpio;
    unsigned detect;
    struct sigevent event;
    unsigned match;
    unsigned reserved;
} rpi_gpio_event_t;
#endif

#endif
