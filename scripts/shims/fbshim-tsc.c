/* fbshim-tsc.c — combined LD_PRELOAD shim for Denon Prime GO (JP11) & Prime 4 (JC11).
 *
 * PART 1 (fb): make rbp (and DirectFB) believe the framebuffer is 1280x800 /
 * 16bpp RGB565 (line_length 2560) while the physical fb (800x1280 portrait or
 * 1280x800 32bpp DRM fb) is left untouched — DirectFB fbdev performs the
 * RGB565->RGB32 conversion and optional software rotation.
 *
 * PART 2 (touch): emulate the XDJ-RX3's custom tsc2007 touch device
 * (/dev/tsc2007_2-0048) by dynamically discovering and translating the Linux
 * evdev touchscreen (/dev/input/event*):
 *   ioctl(fd, 0x80046b00, &x) -> return max X (=3)
 *   ioctl(fd, 0x40046b00, &x) -> accept
 *   ioctl(fd, 0x80026b01, &y) -> return max Y (=3900)
 *   ioctl(fd, 0x40026b01, &y) -> accept
 *   read(fd, buf, 6) -> ts_data { u8 flag; u8 pad; u16 x; u16 y }
 * Coordinates are queried via EVIOCGABS and transformed according to
 * TOUCH_ROTATE / DFB_ROTATE / devicetree inmusic,panel-rotation into rbp's
 * 1280x800 logical space (accounting for rbp's invertX=1 calibration).
 *
 * Build: arm-linux-gnueabi-gcc -O2 -march=armv5t -mfloat-abi=soft -fno-stack-protector
 *   -fPIC -shared -o fbshim-tsc.so fbshim-tsc.c -L$RX3/usr/lib -L$RX3/lib
 *   -lc -lpthread -Wl,-rpath-link,$RX3/lib:$RX3/usr/lib
 */
#define _GNU_SOURCE
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#define open     __glibc_redirect_open
#define open64   __glibc_redirect_open64
#define openat   __glibc_redirect_openat
#define openat64 __glibc_redirect_openat64
#include <fcntl.h>
#undef open
#undef open64
#undef openat
#undef openat64
#include <errno.h>
#include <pthread.h>
#include <sys/ioctl.h>
#include <sys/syscall.h>
#include <sys/time.h>
#include <stdint.h>
#include <poll.h>

#ifndef FBIOGET_VSCREENINFO
#define FBIOGET_VSCREENINFO 0x4600
#define FBIOPUT_VSCREENINFO 0x4601
#define FBIOGET_FSCREENINFO 0x4602
#define FBIOPAN_DISPLAY     0x4606
#endif

struct fb_var_screeninfo {
    unsigned int xres, yres, xres_virtual, yres_virtual, xoffset, yoffset;
    unsigned int bits_per_pixel, grayscale;
    struct { unsigned int offset, length, msb_right; } red, green, blue, transp;
    unsigned int nonstd;
    unsigned int activate;
    unsigned int height, width;
    unsigned int accel_flags;
    unsigned int pixclock, left_margin, right_margin, upper_margin, lower_margin;
    unsigned int hsync_len, vsync_len, sync, vmode;
    unsigned int rotate;
    unsigned int colorspace;
    unsigned int reserved[4];
};

struct fb_fix_screeninfo {
    char id[16];
    unsigned long smem_start;
    unsigned int smem_len;
    unsigned int type;
    unsigned int type_aux;
    unsigned int visual;
    unsigned short xpanstep, ypanstep, ywrapstep;
    unsigned int line_length;
    unsigned long mmio_start;
    unsigned int mmio_len;
    unsigned int accel;
    unsigned short capabilities;
    unsigned short reserved[2];
};

/* ============ real syscalls (no libdl) ============ */
static int real_ioctl(int fd, unsigned long request, void *arg)
{
    return syscall(SYS_ioctl, fd, request, arg);
}
static int real_open(const char *p, int flags)
{
    return syscall(SYS_openat, AT_FDCWD, p, flags, 0);
}
static int real_read(int fd, void *buf, size_t n)
{
    return syscall(SYS_read, fd, buf, n);
}
static int real_close(int fd)
{
    return syscall(SYS_close, fd);
}
static int real_poll(struct pollfd *fds, nfds_t nfds, int timeout)
{
    return syscall(SYS_poll, fds, nfds, timeout);
}
static int real_pipe2(int fds[2])
{
    return syscall(SYS_pipe2, fds, 0);
}

/* ============ PART 2: tsc2007 emulation ============ */
#define TSC_DEVICE     "/dev/tsc2007_2-0048"
#define DEFAULT_EVDEV  "/dev/input/event0"
#define DEFAULT_MAX    2048
#define TSC_MAX_X      3
#define TSC_MAX_Y      3900

struct input_event {
    struct { uint32_t sec, usec; } time;
    uint16_t type, code;
    int32_t  value;
};

struct my_input_absinfo {
    int32_t value;
    int32_t minimum;
    int32_t maximum;
    int32_t fuzz;
    int32_t flat;
    int32_t resolution;
};

#define EV_SYN      0x00
#define EV_KEY      0x01
#define EV_ABS      0x03
#define ABS_X       0x00
#define ABS_Y       0x01
#define ABS_MT_X    0x35
#define ABS_MT_Y    0x36
#define ABS_MT_TID  0x39
#define BTN_TOUCH   0x14a
#define SYN_REPORT  0

#define MY_EVIOCGBIT(ev, len) _IOC(_IOC_READ, 'E', 0x20 + (ev), (len))
#define MY_EVIOCGABS(abs)     _IOR('E', 0x40 + (abs), struct my_input_absinfo)
#define TEST_BIT(arr, bit)    (((arr)[(bit) / 8] >> ((bit) % 8)) & 1)

static char g_evdev_path[64] = DEFAULT_EVDEV;
static int  g_xmin = 0, g_xmax = DEFAULT_MAX - 1;
static int  g_ymin = 0, g_ymax = DEFAULT_MAX - 1;
static int  g_touch_rot = 90; /* 0, 90 (left), 180, 270 (right) */
static int  g_touch_swap_xy = 0;
static int  g_touch_inv_x   = 0;
static int  g_touch_inv_y   = 0;
static int  g_phys_w = 800, g_phys_h = 1280;

static int  evfd = -1;
static int  out_pipe[2] = { -1, -1 };   /* [0] read end (dup'd for rbp), [1] write end */
static pthread_t reader_tid;
static int  reader_started = 0;
static int  cur_flag = 0;

static int  fake_pipe_rd[64];
static int  fake_used[64];

#define MAX_GPIO_FDS 256
static char is_gpio_fd[MAX_GPIO_FDS];

static int parse_rot_str(const char *s)
{
    if (!s || !*s) return -1;
    if (strcmp(s, "left") == 0 || strcmp(s, "90") == 0) return 90;
    if (strcmp(s, "right") == 0 || strcmp(s, "270") == 0) return 270;
    if (strcmp(s, "180") == 0) return 180;
    if (strcmp(s, "off") == 0 || strcmp(s, "none") == 0 || strcmp(s, "0") == 0) return 0;
    return atoi(s);
}

static int read_dt_u32_be(const char *path, int *out)
{
    int fd = real_open(path, O_RDONLY);
    if (fd < 0) return -1;
    unsigned char buf[4];
    int n = real_read(fd, buf, sizeof(buf));
    real_close(fd);
    if (n == 4) {
        *out = (int)(((uint32_t)buf[0] << 24) | ((uint32_t)buf[1] << 16) |
                     ((uint32_t)buf[2] << 8)  |  (uint32_t)buf[3]);
        return 0;
    }
    return -1;
}

static void init_touch_geometry(void)
{
    /* Query physical framebuffer dimensions if readable */
    int fbfd = real_open("/dev/fb0", O_RDONLY);
    if (fbfd >= 0) {
        struct fb_var_screeninfo rv;
        memset(&rv, 0, sizeof(rv));
        if (real_ioctl(fbfd, FBIOGET_VSCREENINFO, &rv) == 0 && rv.xres && rv.yres) {
            g_phys_w = (int)rv.xres;
            g_phys_h = (int)rv.yres;
        }
        real_close(fbfd);
    }

    /* Determine rotation: TOUCH_ROTATE > DFB_ROTATE > devicetree > fb geometry */
    int rot = parse_rot_str(getenv("TOUCH_ROTATE"));
    if (rot < 0) rot = parse_rot_str(getenv("DFB_ROTATE"));
    if (rot < 0) {
        int dt_rot = -1;
        if (read_dt_u32_be("/sys/firmware/devicetree/base/inmusic,panel-rotation", &dt_rot) == 0) {
            /* Engine OS maps DT 90 -> left (CCW) or native; keep sane 0/90/180/270 */
            if (dt_rot == 0 || dt_rot == 90 || dt_rot == 180 || dt_rot == 270)
                rot = dt_rot;
        }
    }
    if (rot < 0) {
        rot = (g_phys_w < g_phys_h) ? 90 : 0;
    }
    g_touch_rot = ((rot % 360) + 360) % 360;

    const char *env_swap = getenv("TOUCH_SWAP_XY");
    if (env_swap && atoi(env_swap)) g_touch_swap_xy = 1;
    const char *env_ix = getenv("TOUCH_INVERT_X");
    if (env_ix && atoi(env_ix)) g_touch_inv_x = 1;
    const char *env_iy = getenv("TOUCH_INVERT_Y");
    if (env_iy && atoi(env_iy)) g_touch_inv_y = 1;
}

static int probe_evdev_node(const char *path)
{
    int fd = real_open(path, O_RDWR);
    if (fd < 0) fd = real_open(path, O_RDONLY);
    if (fd < 0) return -1;

    uint8_t evbits[8];
    uint8_t absbits[16];
    memset(evbits, 0, sizeof(evbits));
    memset(absbits, 0, sizeof(absbits));

    if (real_ioctl(fd, MY_EVIOCGBIT(0, sizeof(evbits)), evbits) < 0 ||
        !TEST_BIT(evbits, EV_ABS)) {
        real_close(fd);
        return -1;
    }
    if (real_ioctl(fd, MY_EVIOCGBIT(EV_ABS, sizeof(absbits)), absbits) < 0) {
        real_close(fd);
        return -1;
    }

    int has_mt = TEST_BIT(absbits, ABS_MT_X) && TEST_BIT(absbits, ABS_MT_Y);
    int has_st = TEST_BIT(absbits, ABS_X) && TEST_BIT(absbits, ABS_Y);
    if (!has_mt && !has_st) {
        real_close(fd);
        return -1;
    }

    struct my_input_absinfo ax, ay;
    memset(&ax, 0, sizeof(ax));
    memset(&ay, 0, sizeof(ay));

    if (has_mt) {
        (void)real_ioctl(fd, MY_EVIOCGABS(ABS_MT_X), &ax);
        (void)real_ioctl(fd, MY_EVIOCGABS(ABS_MT_Y), &ay);
    }
    if (ax.maximum <= ax.minimum && has_st)
        (void)real_ioctl(fd, MY_EVIOCGABS(ABS_X), &ax);
    if (ay.maximum <= ay.minimum && has_st)
        (void)real_ioctl(fd, MY_EVIOCGABS(ABS_Y), &ay);

    if (ax.maximum > ax.minimum) {
        g_xmin = ax.minimum;
        g_xmax = ax.maximum;
    } else {
        g_xmin = 0;
        g_xmax = DEFAULT_MAX - 1;
    }
    if (ay.maximum > ay.minimum) {
        g_ymin = ay.minimum;
        g_ymax = ay.maximum;
    } else {
        g_ymin = 0;
        g_ymax = DEFAULT_MAX - 1;
    }

    const char *ex = getenv("TOUCH_MAX_X");
    const char *ey = getenv("TOUCH_MAX_Y");
    if (ex && atoi(ex) > 0) { g_xmin = 0; g_xmax = atoi(ex) - 1; }
    if (ey && atoi(ey) > 0) { g_ymin = 0; g_ymax = atoi(ey) - 1; }

    return fd;
}

static int open_touch_evdev(void)
{
    const char *env_dev = getenv("TOUCH_DEV");
    if (env_dev && *env_dev) {
        snprintf(g_evdev_path, sizeof(g_evdev_path), "%s", env_dev);
        int fd = probe_evdev_node(g_evdev_path);
        if (fd >= 0) return fd;
        return real_open(g_evdev_path, O_RDWR);
    }

    for (int i = 0; i < 16; i++) {
        char candidate[64];
        snprintf(candidate, sizeof(candidate), "/dev/input/event%d", i);
        int fd = probe_evdev_node(candidate);
        if (fd >= 0) {
            snprintf(g_evdev_path, sizeof(g_evdev_path), "%s", candidate);
            return fd;
        }
    }

    snprintf(g_evdev_path, sizeof(g_evdev_path), "%s", DEFAULT_EVDEV);
    return real_open(g_evdev_path, O_RDWR);
}

static void transform(int rx, int ry, int *lx, int *ly)
{
    int span_x = (g_xmax > g_xmin) ? (g_xmax - g_xmin + 1) : DEFAULT_MAX;
    int span_y = (g_ymax > g_ymin) ? (g_ymax - g_ymin + 1) : DEFAULT_MAX;

    if (g_touch_swap_xy) {
        int tmp = rx; rx = ry; ry = tmp;
        tmp = g_xmin; g_xmin = g_ymin; g_ymin = tmp;
        tmp = span_x; span_x = span_y; span_y = tmp;
    }

    int nx = rx - g_xmin;
    int ny = ry - g_ymin;
    if (nx < 0) nx = 0; else if (nx >= span_x) nx = span_x - 1;
    if (ny < 0) ny = 0; else if (ny >= span_y) ny = span_y - 1;
    if (g_touch_inv_x) nx = span_x - 1 - nx;
    if (g_touch_inv_y) ny = span_y - 1 - ny;

    int px = (nx * g_phys_w) / span_x;
    int py = (ny * g_phys_h) / span_y;
    if (px < 0) px = 0; else if (px >= g_phys_w) px = g_phys_w - 1;
    if (py < 0) py = 0; else if (py >= g_phys_h) py = g_phys_h - 1;

    /* Map physical touch (px, py) to logical 1280x800 screen coords */
    int screen_x, screen_y;
    switch (g_touch_rot) {
    case 90:  /* left (CCW) */
        screen_x = 1279 - py;
        screen_y = px;
        break;
    case 180:
        screen_x = 1279 - px;
        screen_y = 799 - py;
        break;
    case 270: /* right (CW) */
        screen_x = py;
        screen_y = 799 - px;
        break;
    case 0:
    default:
        screen_x = (g_phys_w == 1280) ? px : (px * 1280 / g_phys_w);
        screen_y = (g_phys_h == 800)  ? py : (py * 800 / g_phys_h);
        break;
    }

    /* Compensate for Pioneer rbp firmware invertX=1 (calX = 1280 - rawX) */
    int out_x = 1279 - screen_x;
    int out_y = screen_y;
    if (out_x < 0) out_x = 0; else if (out_x > 1279) out_x = 1279;
    if (out_y < 0) out_y = 0; else if (out_y > 799)  out_y = 799;

    *lx = out_x;
    *ly = out_y;
}

static void push_touch(int flag, int x, int y)
{
    unsigned char buf[6];
    buf[0] = (unsigned char)(flag ? 1 : 0);
    buf[1] = 0;
    buf[2] = (unsigned char)(x & 0xff);
    buf[3] = (unsigned char)((x >> 8) & 0xff);
    buf[4] = (unsigned char)(y & 0xff);
    buf[5] = (unsigned char)((y >> 8) & 0xff);
    if (out_pipe[1] >= 0)
        (void)write(out_pipe[1], buf, 6);
}

static void *reader_thread(void *arg)
{
    struct input_event ev;
    int rx = 0, ry = 0;
    int last_flag = -1, last_x = 0, last_y = 0;
    (void)arg;

    for (;;) {
        int n = real_read(evfd, &ev, sizeof(ev));
        if (n != (int)sizeof(ev)) {
            if (n < 0 && (errno == EINTR || errno == EAGAIN))
                continue;
            real_close(evfd);
            evfd = -1;
            while (evfd < 0) {
                evfd = open_touch_evdev();
                if (evfd < 0)
                    usleep(500000);
            }
            continue;
        }
        switch (ev.type) {
        case EV_ABS:
            if (ev.code == ABS_X || ev.code == ABS_MT_X) rx = ev.value;
            else if (ev.code == ABS_Y || ev.code == ABS_MT_Y) ry = ev.value;
            else if (ev.code == ABS_MT_TID) {
                /* ABS_MT_TRACKING_ID: >= 0 is down, -1 is up */
                cur_flag = (ev.value >= 0) ? 1 : 0;
            }
            break;
        case EV_KEY:
            if (ev.code == BTN_TOUCH)
                cur_flag = ev.value ? 1 : 0;
            break;
        case EV_SYN:
            if (ev.code == SYN_REPORT) {
                int lx, ly;
                transform(rx, ry, &lx, &ly);
                if (cur_flag != last_flag || lx != last_x || ly != last_y) {
                    if (cur_flag && !last_flag) {
                        /* Touch down: send burst of 2 frames so TouchAdValueHysteresis
                         * (which zeros the first frame as debounce) transitions 0->1->2 immediately */
                        push_touch(1, lx, ly);
                        push_touch(1, lx, ly);
                    } else {
                        push_touch(cur_flag, lx, ly);
                    }
                    last_flag = cur_flag;
                    last_x = lx;
                    last_y = ly;
                }
            }
            break;
        default:
            break;
        }
    }
    return NULL;
}

static void ensure_reader(void)
{
    if (reader_started)
        return;
    init_touch_geometry();
    evfd = open_touch_evdev();
    if (evfd < 0)
        return;
    if (real_pipe2(out_pipe) < 0) {
        real_close(evfd);
        evfd = -1;
        return;
    }
    if (pthread_create(&reader_tid, NULL, reader_thread, NULL) != 0) {
        real_close(out_pipe[0]);
        real_close(out_pipe[1]);
        out_pipe[0] = out_pipe[1] = -1;
        real_close(evfd);
        evfd = -1;
        return;
    }
    reader_started = 1;
}

static int tsc_open_impl(void)
{
    int i, rd_end;
    ensure_reader();
    if (out_pipe[0] < 0)
        return -1;
    rd_end = dup(out_pipe[0]);
    if (rd_end < 0)
        return -1;
    for (i = 0; i < 64; i++) {
        if (!fake_used[i]) {
            fake_used[i] = 1;
            fake_pipe_rd[i] = rd_end;
            return rd_end;
        }
    }
    real_close(rd_end);
    return -1;
}

/* ============ entry points ============ */

int open(const char *pathname, int flags, ...)
{
    mode_t mode = 0;
    va_list ap;
    if (flags & (O_CREAT | O_TMPFILE)) {
        va_start(ap, flags);
        mode = va_arg(ap, mode_t);
        va_end(ap);
    }
    (void)mode;
    if (pathname && strcmp(pathname, "/dev/mem") == 0) {
        errno = EACCES;
        return -1;
    }
    if (pathname && strcmp(pathname, TSC_DEVICE) == 0)
        return tsc_open_impl();
    int fd = real_open(pathname, flags);
    if (fd >= 0 && fd < MAX_GPIO_FDS && pathname && strstr(pathname, "gpiodrv"))
        is_gpio_fd[fd] = 1;
    return fd;
}

int open64(const char *pathname, int flags, ...)
{
    mode_t mode = 0;
    va_list ap;
    if (flags & (O_CREAT | O_TMPFILE)) {
        va_start(ap, flags);
        mode = va_arg(ap, mode_t);
        va_end(ap);
    }
    (void)mode;
    if (pathname && strcmp(pathname, "/dev/mem") == 0) {
        errno = EACCES;
        return -1;
    }
    if (pathname && strcmp(pathname, TSC_DEVICE) == 0)
        return tsc_open_impl();
    int fd = real_open(pathname, flags | O_LARGEFILE);
    if (fd >= 0 && fd < MAX_GPIO_FDS && pathname && strstr(pathname, "gpiodrv"))
        is_gpio_fd[fd] = 1;
    return fd;
}

ssize_t read(int fd, void *buf, size_t count)
{
    if (fd >= 0 && fd < MAX_GPIO_FDS && is_gpio_fd[fd] && count >= 1) {
        memset(buf, 0, 1);
        return 1;
    }
    if (fd >= 0 && fd < 64 && fake_used[fd] && fake_pipe_rd[fd] == fd)
        return real_read(fake_pipe_rd[fd], buf, count);
    return real_read(fd, buf, count);
}

int close(int fd)
{
    if (fd >= 0 && fd < MAX_GPIO_FDS)
        is_gpio_fd[fd] = 0;
    if (fd >= 0 && fd < 64 && fake_used[fd] && fake_pipe_rd[fd] == fd) {
        fake_used[fd] = 0;
        return real_close(fake_pipe_rd[fd]);
    }
    return real_close(fd);
}

int poll(struct pollfd *fds, nfds_t nfds, int timeout)
{
    if (fds && nfds == 1 && fds[0].fd >= 0 && fds[0].fd < MAX_GPIO_FDS && is_gpio_fd[fds[0].fd]) {
        /* GpioManager is polling /dev/gpiodrv for hardware interrupts that never occur.
         * Without this, polling on a regular file stub spins at 100% CPU under SCHED_FIFO RT priority 98. */
        if (timeout < 0) {
            sleep(3600);
            return 0;
        } else if (timeout > 0) {
            usleep((useconds_t)timeout * 1000);
            return 0;
        } else {
            return 0;
        }
    }
    return real_poll(fds, nfds, timeout);
}

int ioctl(int fd, unsigned long request, ...)
{
    void *arg;
    va_list ap;
    va_start(ap, request);
    arg = va_arg(ap, void *);
    va_end(ap);

    /* tsc2007 emulated ioctls */
    switch (request) {
    case 0x80046b00: {            /* _IOR(0x6b,0,4): read max X */
        unsigned int *p = (unsigned int *)arg;
        if (p) *p = TSC_MAX_X;
        return 0;
    }
    case 0x40046b00:              /* _IOW(0x6b,0,4): write max X */
        return 0;
    case 0x80026b01: {            /* _IOR(0x6b,1,2): read max Y */
        unsigned short *p = (unsigned short *)arg;
        if (p) *p = TSC_MAX_Y;
        return 0;
    }
    case 0x40026b01:              /* _IOW(0x6b,1,2): write max Y */
        return 0;
    default:
        break;
    }

    /* Fast-path non-framebuffer ioctls without locks */
    if ((request & 0xffff) < 0x4600 || (request & 0xffff) > 0x4620) {
        return real_ioctl(fd, request, arg);
    }

    /* Framebuffer ioctls */
    switch (request) {
    case FBIOGET_VSCREENINFO: {
        struct fb_var_screeninfo *v = arg;
        int res = real_ioctl(fd, request, v);
        if (res == 0 && v) {
            if (v->xres && v->yres) {
                g_phys_w = (int)v->xres;
                g_phys_h = (int)v->yres;
            }
            v->xres = 1280; v->yres = 800;
            v->xres_virtual = 1280; v->yres_virtual = 800;
            v->bits_per_pixel = 16;
            v->grayscale = 0; v->nonstd = 0;
            v->red.offset = 11; v->red.length = 5; v->red.msb_right = 0;
            v->green.offset = 5; v->green.length = 6; v->green.msb_right = 0;
            v->blue.offset = 0; v->blue.length = 5; v->blue.msb_right = 0;
            v->transp.offset = 0; v->transp.length = 0; v->transp.msb_right = 0;
            v->rotate = 0;
        }
        return res;
    }
    case FBIOGET_FSCREENINFO: {
        struct fb_fix_screeninfo *f = arg;
        int res = real_ioctl(fd, request, f);
        if (res == 0 && f)
            f->line_length = 2560;
        return res;
    }
    case FBIOPUT_VSCREENINFO:
        return 0;
    case FBIOPAN_DISPLAY: {
        static struct timespec last_pan;
        struct timespec now;
        clock_gettime(CLOCK_MONOTONIC, &now);
        if (last_pan.tv_sec > 0) {
            long elapsed_ns = (now.tv_sec - last_pan.tv_sec) * 1000000000L + (now.tv_nsec - last_pan.tv_nsec);
            if (elapsed_ns > 0 && elapsed_ns < 16666666L) {
                struct timespec req = { 0, 16666666L - elapsed_ns };
                nanosleep(&req, NULL);
            }
        }
        clock_gettime(CLOCK_MONOTONIC, &last_pan);
        return real_ioctl(fd, request, arg);
    }
    default:
        return real_ioctl(fd, request, arg);
    }
}
