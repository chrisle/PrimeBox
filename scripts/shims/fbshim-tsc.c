/* fbshim-tsc.c — combined LD_PRELOAD shim for Denon Prime GO (JP11) & Prime 4 (JC11).
 *
 * PART 1 (fb): make rbp (and DirectFB) believe the framebuffer matches the
 * target Pioneer player (1280x800 RGB565 line_length=2560 for XDJ-RX3;
 * 800x480 RGB565 line_length=1600 for XDJ-XZ) while the physical fb (800x1280
 * portrait or 1280x800 32bpp DRM fb) is left untouched — DirectFB fbdev performs
 * RGB565->RGB32 conversion, LUT scaling (fit/fill), and optional rotation.
 *
 * PART 2 (touch): emulate Pioneer's tsc2007 (/dev/tsc2007_2-0048) AND ak4187
 * (/dev/ak4187_2-0048, used by XDJ-XZ) by dynamically discovering and translating
 * the Linux evdev touchscreen (/dev/input/event*):
 *   ioctl(fd, 0x80046b00 / 0x80046a00, &x) -> return max X (=3)
 *   ioctl(fd, 0x40046b00 / 0x40046a00, &x) -> accept
 *   ioctl(fd, 0x80026b01 / 0x80026a01, &y) -> return max Y (=3900)
 *   ioctl(fd, 0x40026b01 / 0x40026a01, &y) -> accept
 *   read(fd, buf, 6) -> ts_data { u8 flag; u8 pad; u16 x; u16 y }
 * Coordinates are queried via EVIOCGABS and transformed according to
 * TOUCH_ROTATE / DFB_ROTATE / devicetree inmusic,panel-rotation and
 * DFB_SCALE_MODE (fit/fill) into rbp's calibrated logical coordinate space.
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
#include <strings.h>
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
static int real_openat(int dirfd, const char *p, int flags, mode_t mode)
{
    return syscall(SYS_openat, dirfd, p, flags, mode);
}
static ssize_t real_read(int fd, void *buf, size_t n)
{
    return syscall(SYS_read, fd, buf, n);
}
static ssize_t real_write(int fd, const void *buf, size_t n)
{
    return syscall(SYS_write, fd, buf, n);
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

static void tlog(const char *fmt, ...)
{
    char buf[256];
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    if (n > 0) {
        int fd = real_open("/tmp/fbshim-tsc.log", O_WRONLY | O_CREAT | O_APPEND);
        if (fd >= 0) {
            size_t len = (size_t)(n < (int)sizeof(buf) ? n : (int)sizeof(buf) - 1);
            (void)real_write(fd, buf, len);
            real_close(fd);
        }
    }
}

/* ============ PART 2: tsc2007 / ak4187 emulation ============ */
#define TSC_DEVICE     "/dev/tsc2007_2-0048"
#define AK_DEVICE      "/dev/ak4187_2-0048"
#define DEFAULT_EVDEV  "/dev/input/event0"
#define DEFAULT_MAX    2048
#define TSC_MAX_X      3
#define TSC_MAX_Y      3900
#define MAX_TRACK_FDS  1024
#define MAX_MT_SLOTS   16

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

#define EV_SYN          0x00
#define EV_KEY          0x01
#define EV_ABS          0x03
#define ABS_X           0x00
#define ABS_Y           0x01
#define ABS_MT_SLOT     0x2f
#define ABS_MT_X        0x35
#define ABS_MT_Y        0x36
#define ABS_MT_TID      0x39
#define BTN_TOUCH       0x14a
#define INPUT_PROP_DIR  0x01
#define SYN_REPORT      0

#define MY_EVIOCGNAME(len)    _IOC(_IOC_READ, 'E', 0x06, (len))
#define MY_EVIOCGPROP(len)    _IOC(_IOC_READ, 'E', 0x09, (len))
#define MY_EVIOCGBIT(ev, len) _IOC(_IOC_READ, 'E', 0x20 + (ev), (len))
#define MY_EVIOCGABS(abs)     _IOR('E', 0x40 + (abs), struct my_input_absinfo)
#define TEST_BIT(arr, bit)    (((arr)[(bit) / 8] >> ((bit) % 8)) & 1)

static char g_evdev_path[64] = DEFAULT_EVDEV;
static char g_evdev_name[128] = "";
static int  g_xmin = 0, g_xmax = DEFAULT_MAX - 1;
static int  g_ymin = 0, g_ymax = DEFAULT_MAX - 1;
static int  g_touch_rot = 90; /* 0, 90 (left), 180, 270 (right) */
static int  g_touch_swap_xy = 0;
static int  g_touch_inv_x   = 0;
static int  g_touch_inv_y   = 0;
static int  g_phys_w = 800, g_phys_h = 1280;
static int  g_log_w = 1280, g_log_h = 800;
static int  g_is_xz = 0;
static int  g_opened_ak = 0;
static int  g_scale_fit = 1;
static int  g_model_inited = 0;
static int  g_touch_verbose = 0;

/* Optional calibration overrides for XDJ-XZ ADC space */
static int  g_xz_ak_minx = 824, g_xz_ak_spanx = 3208, g_xz_ak_miny = 925, g_xz_ak_spany = 3056;
static int  g_xz_tsc_minx = 77, g_xz_tsc_spanx = 3900, g_xz_tsc_miny = 90, g_xz_tsc_spany = 3864;

static int  evfd = -1;
static int  out_pipe[2] = { -1, -1 };   /* [0] read end (dup'd for rbp), [1] write end */
static pthread_t reader_tid;
static int  reader_started = 0;

static unsigned char fake_touch_fd[MAX_TRACK_FDS]; /* 0=none, 1=tsc2007, 2=ak4187 */
static unsigned char is_gpio_fd[MAX_TRACK_FDS];
static pthread_mutex_t g_touch_lock = PTHREAD_MUTEX_INITIALIZER;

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
    ssize_t n = real_read(fd, buf, sizeof(buf));
    real_close(fd);
    if (n == 4) {
        *out = (int)(((uint32_t)buf[0] << 24) | ((uint32_t)buf[1] << 16) |
                     ((uint32_t)buf[2] << 8)  |  (uint32_t)buf[3]);
        return 0;
    }
    return -1;
}

static int env_int_default(const char *name, int defval)
{
    const char *v = getenv(name);
    if (!v || !*v) return defval;
    int parsed = atoi(v);
    return parsed > 0 ? parsed : defval;
}

static void init_model_fb_geom(void)
{
    if (g_model_inited) return;
    g_model_inited = 1;

    const char *m = getenv("DUALBOOT_MODEL");
    if (m && (strcasecmp(m, "xz") == 0 || strcasecmp(m, "XDJ-XZ") == 0 || strcasecmp(m, "xdjxz") == 0)) {
        g_is_xz = 1;
        g_log_w = 800;
        g_log_h = 480;
    } else if (g_opened_ak && (!m || !*m || strcasecmp(m, "auto") == 0)) {
        g_is_xz = 1;
        g_log_w = 800;
        g_log_h = 480;
    } else {
        g_is_xz = 0;
        g_log_w = 1280;
        g_log_h = 800;
    }

    const char *ew = getenv("FB_LOGICAL_W");
    const char *eh = getenv("FB_LOGICAL_H");
    if (ew && atoi(ew) > 0) g_log_w = atoi(ew);
    if (eh && atoi(eh) > 0) g_log_h = atoi(eh);

    const char *sc = getenv("DFB_SCALE_MODE");
    if (sc && strcmp(sc, "fill") == 0)
        g_scale_fit = 0;
    else
        g_scale_fit = 1;
}

static void init_touch_geometry(void)
{
    init_model_fb_geom();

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
    const char *env_vb = getenv("TOUCH_VERBOSE");
    if (env_vb && atoi(env_vb)) g_touch_verbose = 1;

    g_xz_ak_minx   = env_int_default("TOUCH_CALIB_MIN_X", g_xz_ak_minx);
    g_xz_ak_spanx  = env_int_default("TOUCH_CALIB_SPAN_X", g_xz_ak_spanx);
    g_xz_ak_miny   = env_int_default("TOUCH_CALIB_MIN_Y", g_xz_ak_miny);
    g_xz_ak_spany  = env_int_default("TOUCH_CALIB_SPAN_Y", g_xz_ak_spany);
    g_xz_tsc_minx  = env_int_default("TOUCH_CALIB_MIN_X", g_xz_tsc_minx);
    g_xz_tsc_spanx = env_int_default("TOUCH_CALIB_SPAN_X", g_xz_tsc_spanx);
    g_xz_tsc_miny  = env_int_default("TOUCH_CALIB_MIN_Y", g_xz_tsc_miny);
    g_xz_tsc_spany = env_int_default("TOUCH_CALIB_SPAN_Y", g_xz_tsc_spany);
}

static int name_looks_like_touch(const char *name)
{
    if (!name || !*name) return 0;
    return strcasestr(name, "touch") != NULL ||
           strcasestr(name, "goodix") != NULL ||
           strcasestr(name, "gt9") != NULL ||
           strcasestr(name, "ili") != NULL ||
           strcasestr(name, "ft5") != NULL ||
           strcasestr(name, "edt") != NULL ||
           strcasestr(name, "atmel") != NULL ||
           strcasestr(name, "mxt") != NULL ||
           strcasestr(name, "egalax") != NULL ||
           strcasestr(name, "hycon") != NULL ||
           strcasestr(name, "cst") != NULL;
}

static int probe_evdev_node(const char *path, int *score_out,
                            int *xmin_out, int *xmax_out,
                            int *ymin_out, int *ymax_out,
                            char *name_out, size_t name_sz)
{
    int fd = real_open(path, O_RDWR);
    if (fd < 0) fd = real_open(path, O_RDONLY);
    if (fd < 0) return -1;

    uint8_t evbits[8];
    uint8_t absbits[16];
    uint8_t keybits[96];
    uint8_t propbits[4];
    char devname[128];
    memset(evbits, 0, sizeof(evbits));
    memset(absbits, 0, sizeof(absbits));
    memset(keybits, 0, sizeof(keybits));
    memset(propbits, 0, sizeof(propbits));
    memset(devname, 0, sizeof(devname));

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

    (void)real_ioctl(fd, MY_EVIOCGNAME(sizeof(devname) - 1), devname);
    (void)real_ioctl(fd, MY_EVIOCGBIT(EV_KEY, sizeof(keybits)), keybits);
    (void)real_ioctl(fd, MY_EVIOCGPROP(sizeof(propbits)), propbits);

    int has_btn_touch = TEST_BIT(evbits, EV_KEY) && TEST_BIT(keybits, BTN_TOUCH);
    int has_direct = TEST_BIT(propbits, INPUT_PROP_DIR);

    int score = 1;
    if (has_direct) score += 100;
    if (has_btn_touch) score += 50;
    if (has_mt) score += 20;
    if (has_st) score += 10;
    if (name_looks_like_touch(devname)) score += 5;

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

    int xmin = 0, xmax = DEFAULT_MAX - 1;
    int ymin = 0, ymax = DEFAULT_MAX - 1;
    if (ax.maximum > ax.minimum) {
        xmin = ax.minimum;
        xmax = ax.maximum;
    }
    if (ay.maximum > ay.minimum) {
        ymin = ay.minimum;
        ymax = ay.maximum;
    }

    const char *ex = getenv("TOUCH_MAX_X");
    const char *ey = getenv("TOUCH_MAX_Y");
    if (ex && atoi(ex) > 0) { xmin = 0; xmax = atoi(ex) - 1; }
    if (ey && atoi(ey) > 0) { ymin = 0; ymax = atoi(ey) - 1; }

    if (score_out) *score_out = score;
    if (xmin_out) *xmin_out = xmin;
    if (xmax_out) *xmax_out = xmax;
    if (ymin_out) *ymin_out = ymin;
    if (ymax_out) *ymax_out = ymax;
    if (name_out && name_sz > 0) {
        snprintf(name_out, name_sz, "%s", devname);
    }

    return fd;
}

static int open_touch_evdev(void)
{
    const char *env_dev = getenv("TOUCH_DEV");
    if (env_dev && *env_dev) {
        int score = 0;
        snprintf(g_evdev_path, sizeof(g_evdev_path), "%s", env_dev);
        int fd = probe_evdev_node(g_evdev_path, &score,
                                  &g_xmin, &g_xmax, &g_ymin, &g_ymax,
                                  g_evdev_name, sizeof(g_evdev_name));
        if (fd >= 0) return fd;
        return real_open(g_evdev_path, O_RDWR);
    }

    int best_fd = -1;
    int best_score = -1;
    int best_xmin = 0, best_xmax = DEFAULT_MAX - 1;
    int best_ymin = 0, best_ymax = DEFAULT_MAX - 1;
    char best_path[64] = "";
    char best_name[128] = "";

    for (int i = 0; i < 32; i++) {
        char candidate[64];
        char cand_name[128];
        int score = 0, cxmin = 0, cxmax = 0, cymin = 0, cymax = 0;
        snprintf(candidate, sizeof(candidate), "/dev/input/event%d", i);
        int fd = probe_evdev_node(candidate, &score,
                                  &cxmin, &cxmax, &cymin, &cymax,
                                  cand_name, sizeof(cand_name));
        if (fd < 0)
            continue;
        if (score > best_score) {
            if (best_fd >= 0)
                real_close(best_fd);
            best_fd = fd;
            best_score = score;
            best_xmin = cxmin;
            best_xmax = cxmax;
            best_ymin = cymin;
            best_ymax = cymax;
            snprintf(best_path, sizeof(best_path), "%s", candidate);
            snprintf(best_name, sizeof(best_name), "%s", cand_name);
        } else {
            real_close(fd);
        }
    }

    if (best_fd >= 0) {
        g_xmin = best_xmin;
        g_xmax = best_xmax;
        g_ymin = best_ymin;
        g_ymax = best_ymax;
        snprintf(g_evdev_path, sizeof(g_evdev_path), "%s", best_path);
        snprintf(g_evdev_name, sizeof(g_evdev_name), "%s", best_name);
        return best_fd;
    }

    snprintf(g_evdev_path, sizeof(g_evdev_path), "%s", DEFAULT_EVDEV);
    return real_open(g_evdev_path, O_RDWR);
}

static void transform(int rx, int ry, int *lx, int *ly)
{
    int span_x = (g_xmax > g_xmin) ? (g_xmax - g_xmin + 1) : DEFAULT_MAX;
    int span_y = (g_ymax > g_ymin) ? (g_ymax - g_ymin + 1) : DEFAULT_MAX;
    int loc_xmin = g_xmin, loc_ymin = g_ymin;

    if (g_touch_swap_xy) {
        int tmp = rx; rx = ry; ry = tmp;
        tmp = loc_xmin; loc_xmin = loc_ymin; loc_ymin = tmp;
        tmp = span_x; span_x = span_y; span_y = tmp;
    }

    int nx = rx - loc_xmin;
    int ny = ry - loc_ymin;
    if (nx < 0) nx = 0; else if (nx >= span_x) nx = span_x - 1;
    if (ny < 0) ny = 0; else if (ny >= span_y) ny = span_y - 1;
    if (g_touch_inv_x) nx = span_x - 1 - nx;
    if (g_touch_inv_y) ny = span_y - 1 - ny;

    int px = (nx * g_phys_w) / span_x;
    int py = (ny * g_phys_h) / span_y;
    if (px < 0) px = 0; else if (px >= g_phys_w) px = g_phys_w - 1;
    if (py < 0) py = 0; else if (py >= g_phys_h) py = g_phys_h - 1;

    /* Map physical touch (px, py) to oriented landscape canvas (land_w x land_h) */
    int land_w = (g_touch_rot == 90 || g_touch_rot == 270) ? g_phys_h : g_phys_w;
    int land_h = (g_touch_rot == 90 || g_touch_rot == 270) ? g_phys_w : g_phys_h;
    int land_x, land_y;
    switch (g_touch_rot) {
    case 90:  /* left (CCW) */
        land_x = land_w - 1 - py;
        land_y = px;
        break;
    case 180:
        land_x = land_w - 1 - px;
        land_y = land_h - 1 - py;
        break;
    case 270: /* right (CW) */
        land_x = py;
        land_y = land_h - 1 - px;
        break;
    case 0:
    default:
        land_x = px;
        land_y = py;
        break;
    }

    /* Match DirectFB scaling viewport (fit vs fill) */
    int out_w = land_w, out_h = land_h, off_x = 0, off_y = 0;
    if ((g_log_w != land_w || g_log_h != land_h) && g_scale_fit) {
        if (land_w * g_log_h <= land_h * g_log_w) {
            out_w = land_w;
            out_h = (land_w * g_log_h) / g_log_w;
        } else {
            out_h = land_h;
            out_w = (land_h * g_log_w) / g_log_h;
        }
        off_x = (land_w - out_w) / 2;
        off_y = (land_h - out_h) / 2;
    }

    int vx = land_x - off_x;
    int vy = land_y - off_y;
    if (vx < 0) vx = 0; else if (vx >= out_w) vx = out_w - 1;
    if (vy < 0) vy = 0; else if (vy >= out_h) vy = out_h - 1;

    int screen_x = (vx * g_log_w) / out_w;
    int screen_y = (vy * g_log_h) / out_h;
    if (screen_x < 0) screen_x = 0; else if (screen_x >= g_log_w) screen_x = g_log_w - 1;
    if (screen_y < 0) screen_y = 0; else if (screen_y >= g_log_h) screen_y = g_log_h - 1;

    /* Convert logical screen coords into Pioneer's ADC ts_data calibration space.
     * XDJ-XZ v1.26 (ak4187, ti_tsc_=0): invertX=1 minX=822 spanX=3212; invertY=0 minY=923 spanY=3060
     *   commRxDataProc requires raw_x > 822 and raw_y > 923 to register press.
     * XDJ-XZ v1.26 (tsc2007, ti_tsc_=1): invertX=1 minX=75 spanX=3904; invertY=0 minY=88 spanY=3868
     * XDJ-RX3 v1.20: 1280x800, invertX=1, 1:1 range. */
    int out_x, out_y;
    if (g_is_xz || g_opened_ak) {
        if (g_opened_ak) {
            out_x = g_xz_ak_minx + (((g_log_w - 1 - screen_x) * g_xz_ak_spanx) / (g_log_w - 1));
            out_y = g_xz_ak_miny + ((screen_y * g_xz_ak_spany) / (g_log_h - 1));
        } else {
            out_x = g_xz_tsc_minx + (((g_log_w - 1 - screen_x) * g_xz_tsc_spanx) / (g_log_w - 1));
            out_y = g_xz_tsc_miny + ((screen_y * g_xz_tsc_spany) / (g_log_h - 1));
        }
    } else {
        out_x = (g_log_w - 1) - screen_x;
        out_y = screen_y;
        if (out_x < 0) out_x = 0; else if (out_x >= g_log_w) out_x = g_log_w - 1;
        if (out_y < 0) out_y = 0; else if (out_y >= g_log_h) out_y = g_log_h - 1;
    }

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
        (void)real_write(out_pipe[1], buf, 6);
}

static void *reader_thread(void *arg)
{
    struct input_event ev;
    int rx = 0, ry = 0;
    int st_x = 0, st_y = 0;
    int btn_touch_down = 0;
    int cur_slot = 0;
    int active_slot = -1;
    int mt_seen = 0;
    int slot_down[MAX_MT_SLOTS];
    int slot_x[MAX_MT_SLOTS];
    int slot_y[MAX_MT_SLOTS];
    int last_flag = 0, last_x = 0, last_y = 0;
    (void)arg;

    memset(slot_down, 0, sizeof(slot_down));
    memset(slot_x, 0, sizeof(slot_x));
    memset(slot_y, 0, sizeof(slot_y));

    for (;;) {
        ssize_t n = real_read(evfd, &ev, sizeof(ev));
        if (n != (ssize_t)sizeof(ev)) {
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
            if (ev.code == ABS_MT_SLOT) {
                cur_slot = ev.value;
            } else if (ev.code == ABS_MT_X) {
                mt_seen = 1;
                if (cur_slot >= 0 && cur_slot < MAX_MT_SLOTS)
                    slot_x[cur_slot] = ev.value;
            } else if (ev.code == ABS_MT_Y) {
                mt_seen = 1;
                if (cur_slot >= 0 && cur_slot < MAX_MT_SLOTS)
                    slot_y[cur_slot] = ev.value;
            } else if (ev.code == ABS_MT_TID) {
                mt_seen = 1;
                if (cur_slot >= 0 && cur_slot < MAX_MT_SLOTS) {
                    if (ev.value >= 0) {
                        slot_down[cur_slot] = 1;
                        if (active_slot < 0)
                            active_slot = cur_slot;
                    } else {
                        slot_down[cur_slot] = 0;
                        if (cur_slot == active_slot)
                            active_slot = -1;
                    }
                }
            } else if (ev.code == ABS_X) {
                st_x = ev.value;
            } else if (ev.code == ABS_Y) {
                st_y = ev.value;
            }
            break;
        case EV_KEY:
            if (ev.code == BTN_TOUCH)
                btn_touch_down = ev.value ? 1 : 0;
            break;
        case EV_SYN:
            if (ev.code == SYN_REPORT) {
                int cur_flag = 0;
                if (mt_seen) {
                    if (active_slot >= 0 && slot_down[active_slot]) {
                        cur_flag = 1;
                        rx = slot_x[active_slot];
                        ry = slot_y[active_slot];
                    } else {
                        cur_flag = 0;
                    }
                } else {
                    cur_flag = btn_touch_down;
                    rx = st_x;
                    ry = st_y;
                }

                int lx, ly;
                transform(rx, ry, &lx, &ly);
                if (cur_flag != last_flag || (cur_flag && (lx != last_x || ly != last_y))) {
                    if (cur_flag && last_flag <= 0) {
                        /* Touch down: send burst of 2 frames so TouchAdValueHysteresis
                         * (which zeros the first frame as debounce) transitions 0->1->2 immediately */
                        push_touch(1, lx, ly);
                        push_touch(1, lx, ly);
                    } else {
                        push_touch(cur_flag, lx, ly);
                    }
                    if (g_touch_verbose) {
                        tlog("touch: raw=(%d,%d) flag=%d -> out=(%d,%d)\n",
                             rx, ry, cur_flag, lx, ly);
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
    if (evfd < 0) {
        tlog("fbshim-tsc: failed to open evdev touch (%s, errno=%d)\n", g_evdev_path, errno);
        return;
    }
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
    tlog("fbshim-tsc: ready model=%s dev=%s (%s) abs=[%d..%d]x[%d..%d] phys=%dx%d log=%dx%d rot=%d scale=%s proto=%s\n",
         g_is_xz ? "xz" : "rx3",
         g_evdev_path,
         g_evdev_name[0] ? g_evdev_name : "unknown",
         g_xmin, g_xmax, g_ymin, g_ymax,
         g_phys_w, g_phys_h, g_log_w, g_log_h,
         g_touch_rot, g_scale_fit ? "fit" : "fill",
         g_opened_ak ? "ak4187" : "tsc2007");
}

static int tsc_open_impl(int is_ak)
{
    int rd_end;
    pthread_mutex_lock(&g_touch_lock);
    if (is_ak) {
        g_opened_ak = 1;
        const char *m = getenv("DUALBOOT_MODEL");
        if (!m || !*m || strcasecmp(m, "auto") == 0) {
            g_is_xz = 1;
            g_log_w = 800;
            g_log_h = 480;
        }
    }
    ensure_reader();
    if (out_pipe[0] < 0) {
        pthread_mutex_unlock(&g_touch_lock);
        return -1;
    }
    rd_end = dup(out_pipe[0]);
    if (rd_end >= 0 && rd_end < MAX_TRACK_FDS) {
        fake_touch_fd[rd_end] = is_ak ? 2 : 1;
    }
    pthread_mutex_unlock(&g_touch_lock);
    return rd_end;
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
    if (pathname && strcmp(pathname, "/dev/mem") == 0) {
        errno = EACCES;
        return -1;
    }
    if (pathname && strcmp(pathname, TSC_DEVICE) == 0)
        return tsc_open_impl(0);
    if (pathname && strcmp(pathname, AK_DEVICE) == 0)
        return tsc_open_impl(1);
    int fd = real_openat(AT_FDCWD, pathname, flags, mode);
    if (fd >= 0 && fd < MAX_TRACK_FDS && pathname && strstr(pathname, "gpiodrv"))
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
    if (pathname && strcmp(pathname, "/dev/mem") == 0) {
        errno = EACCES;
        return -1;
    }
    if (pathname && strcmp(pathname, TSC_DEVICE) == 0)
        return tsc_open_impl(0);
    if (pathname && strcmp(pathname, AK_DEVICE) == 0)
        return tsc_open_impl(1);
    int fd = real_openat(AT_FDCWD, pathname, flags | O_LARGEFILE, mode);
    if (fd >= 0 && fd < MAX_TRACK_FDS && pathname && strstr(pathname, "gpiodrv"))
        is_gpio_fd[fd] = 1;
    return fd;
}

int openat(int dirfd, const char *pathname, int flags, ...)
{
    mode_t mode = 0;
    va_list ap;
    if (flags & (O_CREAT | O_TMPFILE)) {
        va_start(ap, flags);
        mode = va_arg(ap, mode_t);
        va_end(ap);
    }
    if (pathname && strcmp(pathname, "/dev/mem") == 0) {
        errno = EACCES;
        return -1;
    }
    if (pathname && strcmp(pathname, TSC_DEVICE) == 0)
        return tsc_open_impl(0);
    if (pathname && strcmp(pathname, AK_DEVICE) == 0)
        return tsc_open_impl(1);
    int fd = real_openat(dirfd, pathname, flags, mode);
    if (fd >= 0 && fd < MAX_TRACK_FDS && pathname && strstr(pathname, "gpiodrv"))
        is_gpio_fd[fd] = 1;
    return fd;
}

int openat64(int dirfd, const char *pathname, int flags, ...)
{
    mode_t mode = 0;
    va_list ap;
    if (flags & (O_CREAT | O_TMPFILE)) {
        va_start(ap, flags);
        mode = va_arg(ap, mode_t);
        va_end(ap);
    }
    if (pathname && strcmp(pathname, "/dev/mem") == 0) {
        errno = EACCES;
        return -1;
    }
    if (pathname && strcmp(pathname, TSC_DEVICE) == 0)
        return tsc_open_impl(0);
    if (pathname && strcmp(pathname, AK_DEVICE) == 0)
        return tsc_open_impl(1);
    int fd = real_openat(dirfd, pathname, flags | O_LARGEFILE, mode);
    if (fd >= 0 && fd < MAX_TRACK_FDS && pathname && strstr(pathname, "gpiodrv"))
        is_gpio_fd[fd] = 1;
    return fd;
}

ssize_t read(int fd, void *buf, size_t count)
{
    if (fd >= 0 && fd < MAX_TRACK_FDS && is_gpio_fd[fd] && count >= 1) {
        memset(buf, 0, 1);
        return 1;
    }
    return real_read(fd, buf, count);
}

int close(int fd)
{
    if (fd >= 0 && fd < MAX_TRACK_FDS) {
        is_gpio_fd[fd] = 0;
        fake_touch_fd[fd] = 0;
    }
    return real_close(fd);
}

int poll(struct pollfd *fds, nfds_t nfds, int timeout)
{
    if (fds && nfds == 1 && fds[0].fd >= 0 && fds[0].fd < MAX_TRACK_FDS && is_gpio_fd[fds[0].fd]) {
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

    /* tsc2007 (0x6b) & ak4187 (0x6a) emulated ioctls */
    switch (request) {
    case 0x80046b00:            /* _IOR(0x6b,0,4): read max X */
    case 0x80046a00: {          /* _IOR(0x6a,0,4): read max X */
        unsigned int *p = (unsigned int *)arg;
        if (p) *p = TSC_MAX_X;
        return 0;
    }
    case 0x40046b00:            /* _IOW(0x6b,0,4): write max X */
    case 0x40046a00:            /* _IOW(0x6a,0,4): write max X */
        return 0;
    case 0x80026b01:            /* _IOR(0x6b,1,2): read max Y */
    case 0x80026a01: {          /* _IOR(0x6a,1,2): read max Y */
        unsigned short *p = (unsigned short *)arg;
        if (p) *p = TSC_MAX_Y;
        return 0;
    }
    case 0x40026b01:            /* _IOW(0x6b,1,2): write max Y */
    case 0x40026a01:            /* _IOW(0x6a,1,2): write max Y */
        return 0;
    default:
        break;
    }

    if (fd >= 0 && fd < MAX_TRACK_FDS && fake_touch_fd[fd]) {
        unsigned long type = (request >> 8) & 0xff;
        if (type == 0x6a || type == 0x6b)
            return 0;
    }

    /* Fast-path non-framebuffer ioctls without locks */
    if ((request & 0xffff) < 0x4600 || (request & 0xffff) > 0x4620) {
        return real_ioctl(fd, request, arg);
    }

    init_model_fb_geom();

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
            v->xres = (unsigned int)g_log_w; v->yres = (unsigned int)g_log_h;
            v->xres_virtual = (unsigned int)g_log_w; v->yres_virtual = (unsigned int)g_log_h;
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
            f->line_length = (unsigned int)(g_log_w * 2);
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
