#define _GNU_SOURCE
#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <stdarg.h>
#include <ctype.h>
#include <sys/mman.h>
#include <sys/syscall.h>
#include "dualboot_mixer.h"

/* Enforce GLIBC_2.4 versioning for libdl on glibc 2.13 */
__asm__(".symver dlsym, dlsym@GLIBC_2.4");
__asm__(".symver dlopen, dlopen@GLIBC_2.4");
__asm__(".symver dlerror, dlerror@GLIBC_2.4");
__asm__(".symver dlclose, dlclose@GLIBC_2.4");

#ifndef SYS_mmap2
#define SYS_mmap2 __NR_mmap2
#endif

/* rbp's user_space_rtc_init() calls mmap(MAP_SHARED, fd=-1) after /dev/mem open
 * fails (we chmod 000 /dev/mem). That mmap returns MAP_FAILED and leaves a
 * dangling RTC pointer (0x10000023) which later causes SIGSEGV loops -> watchdog.
 * Redirect that broken combination to an anonymous private mapping so it succeeds
 * with zeroed memory and sched_clock/v2_get_cycles read 0 instead of crashing. */
void *mmap(void *addr, size_t length, int prot, int flags, int fd, off_t offset)
{
    if (fd < 0 && (flags & MAP_SHARED) && !(flags & MAP_ANONYMOUS)) {
        flags = (flags & ~MAP_SHARED) | MAP_PRIVATE | MAP_ANONYMOUS;
        fd = -1;
        offset = 0;
    }
    return (void *)syscall(SYS_mmap2, addr, length, prot, flags, fd,
                           (unsigned long)offset >> 12);
}

#define LOG_PATH "/tmp/audioshim.log"

static void alog(const char *fmt, ...)
{
    char buf[512];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    int fd = open(LOG_PATH, O_WRONLY | O_CREAT | O_APPEND, 0666);
    if (fd >= 0) {
        (void)write(fd, buf, strlen(buf));
        close(fd);
    }
}

/* Opaque ALSA types */
typedef void snd_pcm_t;
typedef void snd_pcm_hw_params_t;
typedef void snd_pcm_sw_params_t;
typedef unsigned long snd_pcm_uframes_t;
typedef long snd_pcm_sframes_t;

#define SND_PCM_STREAM_PLAYBACK 0
#define SND_PCM_STREAM_CAPTURE  1
#define SND_PCM_ACCESS_RW_INTERLEAVED 3
#define SND_PCM_FORMAT_S16_LE   2
#define SND_PCM_FORMAT_S24_LE   6
#define SND_PCM_FORMAT_S32_LE   10

/* Virtual handles for secondary streams */
static int g_h_hp     = 1;
static int g_h_booth  = 2;
static int g_h_dummy  = 3;
static int g_h_cap    = 4;
static int g_h_deck2  = 5;

static snd_pcm_t *g_real_playback = NULL;
static int g_playback_open_count  = 0;

/* Discovered device & negotiated hardware parameters (Prime GO + Prime 4) */
static char g_alsa_dev[64] = "hw:1,0";
static int  g_card_idx     = 1;
static int  g_hw_channels  = 4;
static int  g_hw_format    = SND_PCM_FORMAT_S24_LE;
static int  g_rbp_format   = SND_PCM_FORMAT_S24_LE;
static int  g_d2_format    = SND_PCM_FORMAT_S24_LE;
static unsigned int g_hw_rate = 44100;
static int  g_master_ch    = 0;
static int  g_hp_ch        = 2;
static int  g_mix_decks    = 0;
static int  g_config_read  = 0;

/* Shared software mixer state (used when AUDIOSHIM_MIX_DECKS=1, e.g. XDJ-XZ) */
static struct dualboot_mixer_state *g_mixer = NULL;
static struct dualboot_mixer_state  g_mixer_fallback;

#define D2_RING_FRAMES 16384 /* power of two */
static float g_d2_ring[D2_RING_FRAMES * 2];
static volatile uint32_t g_d2_wpos = 0;
static volatile uint32_t g_d2_rpos = 0;

struct deck_dsp {
    float lp_l, lp_r;
    float hp_l, hp_r;
    float svf_lp[2];
    float svf_bp[2];
};
static struct deck_dsp g_dsp[2];

/* Real ALSA function pointers */
static int (*real_snd_pcm_open)(snd_pcm_t **, const char *, int, int) = NULL;
static int (*real_snd_pcm_close)(snd_pcm_t *) = NULL;
static int (*real_snd_pcm_hw_params)(snd_pcm_t *, snd_pcm_hw_params_t *) = NULL;
static int (*real_snd_pcm_hw_params_any)(snd_pcm_t *, snd_pcm_hw_params_t *) = NULL;
static int (*real_snd_pcm_hw_params_set_access)(snd_pcm_t *, snd_pcm_hw_params_t *, int) = NULL;
static int (*real_snd_pcm_hw_params_set_format)(snd_pcm_t *, snd_pcm_hw_params_t *, int) = NULL;
static int (*real_snd_pcm_hw_params_set_channels)(snd_pcm_t *, snd_pcm_hw_params_t *, unsigned int) = NULL;
static int (*real_snd_pcm_hw_params_set_rate_near)(snd_pcm_t *, snd_pcm_hw_params_t *, unsigned int *, int *) = NULL;
static int (*real_snd_pcm_hw_params_set_period_size_near)(snd_pcm_t *, snd_pcm_hw_params_t *, snd_pcm_uframes_t *, int *) = NULL;
static int (*real_snd_pcm_hw_params_set_periods_near)(snd_pcm_t *, snd_pcm_hw_params_t *, unsigned int *, int *) = NULL;
static int (*real_snd_pcm_sw_params_current)(snd_pcm_t *, snd_pcm_sw_params_t *) = NULL;
static int (*real_snd_pcm_sw_params_get_boundary)(const snd_pcm_sw_params_t *, snd_pcm_uframes_t *) = NULL;
static int (*real_snd_pcm_sw_params_set_silence_threshold)(snd_pcm_t *, snd_pcm_sw_params_t *, snd_pcm_uframes_t) = NULL;
static int (*real_snd_pcm_sw_params_set_silence_size)(snd_pcm_t *, snd_pcm_sw_params_t *, snd_pcm_uframes_t) = NULL;
static int (*real_snd_pcm_sw_params_set_start_threshold)(snd_pcm_t *, snd_pcm_sw_params_t *, snd_pcm_uframes_t) = NULL;
static int (*real_snd_pcm_sw_params_set_stop_threshold)(snd_pcm_t *, snd_pcm_sw_params_t *, snd_pcm_uframes_t) = NULL;
static int (*real_snd_pcm_sw_params)(snd_pcm_t *, snd_pcm_sw_params_t *) = NULL;
static int (*real_snd_pcm_prepare)(snd_pcm_t *) = NULL;
static snd_pcm_sframes_t (*real_snd_pcm_writei)(snd_pcm_t *, const void *, snd_pcm_uframes_t) = NULL;

/* Control interface types */
typedef void snd_ctl_t;
typedef void snd_pcm_info_t;

static int (*real_snd_ctl_open)(snd_ctl_t **, const char *, int) = NULL;
static int (*real_snd_ctl_close)(snd_ctl_t *) = NULL;

static int str_contains_ci(const char *hay, const char *needle)
{
    if (!hay || !needle || !*needle) return 0;
    size_t nlen = strlen(needle);
    for (const char *p = hay; *p; p++) {
        size_t i = 0;
        while (i < nlen && p[i] &&
               tolower((unsigned char)p[i]) == tolower((unsigned char)needle[i])) {
            i++;
        }
        if (i == nlen) return 1;
    }
    return 0;
}

static void discover_alsa_device(void)
{
    if (g_config_read) return;
    g_config_read = 1;

    const char *env_master = getenv("AUDIOSHIM_MASTER_CH");
    if (env_master && *env_master) g_master_ch = atoi(env_master);

    const char *env_hp = getenv("AUDIOSHIM_HP_CH");
    if (env_hp && *env_hp) g_hp_ch = atoi(env_hp);

    const char *env_mix = getenv("AUDIOSHIM_MIX_DECKS");
    if (env_mix && *env_mix && strcasecmp(env_mix, "auto") != 0) {
        g_mix_decks = (atoi(env_mix) != 0);
    } else {
        const char *m = getenv("DUALBOOT_MODEL");
        g_mix_decks = (m && strcasecmp(m, "xz") == 0) ? 1 : 0;
    }

    const char *env_dev = getenv("AUDIOSHIM_DEV");
    if (env_dev && *env_dev) {
        snprintf(g_alsa_dev, sizeof(g_alsa_dev), "%s", env_dev);
        const char *colon = strchr(env_dev, ':');
        if (colon && isdigit((unsigned char)colon[1]))
            g_card_idx = atoi(colon + 1);
        alog("audioshim: using AUDIOSHIM_DEV='%s' (card=%d, master=%d, hp=%d)\n",
             g_alsa_dev, g_card_idx, g_master_ch, g_hp_ch);
        return;
    }

    FILE *fp = fopen("/proc/asound/cards", "r");
    if (!fp) {
        alog("audioshim: /proc/asound/cards unavailable, defaulting to %s\n", g_alsa_dev);
        return;
    }

    char line[256];
    int best_card = -1;
    int best_score = -1;
    char best_desc[128] = "";

    while (fgets(line, sizeof(line), fp)) {
        char *p = line;
        while (*p == ' ' || *p == '\t') p++;
        if (!isdigit((unsigned char)*p)) continue;

        int card = atoi(p);
        int score = 10;

        /* Skip virtual/HDMI/loopback outputs */
        if (str_contains_ci(line, "Loopback") ||
            str_contains_ci(line, "Dummy") ||
            str_contains_ci(line, "HDMI")) {
            score = 1;
        }
        /* Highest priority: Prime 4 XMOS USB Audio or Prime GO codec */
        if (str_contains_ci(line, "PRIME 4") || str_contains_ci(line, "PRIME4") ||
            str_contains_ci(line, "JC11") || str_contains_ci(line, "XMOS") ||
            str_contains_ci(line, "PRIME GO") || str_contains_ci(line, "JP11") ||
            str_contains_ci(line, "inMusic") || str_contains_ci(line, "Denon")) {
            score = 100;
        } else if (str_contains_ci(line, "USB-Audio") || str_contains_ci(line, "USB Audio")) {
            score = 60;
        } else if (str_contains_ci(line, "rockchip") || str_contains_ci(line, "ak4") ||
                   str_contains_ci(line, "pcm") || str_contains_ci(line, "i2s")) {
            score = 30;
        }

        if (score > best_score) {
            best_score = score;
            best_card = card;
            snprintf(best_desc, sizeof(best_desc), "%s", p);
            char *nl = strchr(best_desc, '\n');
            if (nl) *nl = '\0';
        }
    }
    fclose(fp);

    if (best_card >= 0 && best_score >= 10) {
        g_card_idx = best_card;
        snprintf(g_alsa_dev, sizeof(g_alsa_dev), "hw:%d,0", best_card);
        alog("audioshim: auto-detected ALSA card %d -> '%s' (%s)\n",
             best_card, g_alsa_dev, best_desc);
    } else {
        alog("audioshim: no preferred card in /proc/asound/cards, keeping '%s'\n", g_alsa_dev);
    }
}

static void init_real_alsa(void)
{
    static int initialized = 0;
    if (initialized) return;
    initialized = 1;

    discover_alsa_device();

    void *lib = dlopen("libasound.so.2", RTLD_LAZY | RTLD_GLOBAL);
    if (!lib) {
        alog("audioshim: failed to dlopen libasound.so.2: %s\n", dlerror());
        return;
    }

    real_snd_pcm_open = dlsym(lib, "snd_pcm_open");
    real_snd_pcm_close = dlsym(lib, "snd_pcm_close");
    real_snd_pcm_hw_params = dlsym(lib, "snd_pcm_hw_params");
    real_snd_pcm_hw_params_any = dlsym(lib, "snd_pcm_hw_params_any");
    real_snd_pcm_hw_params_set_access = dlsym(lib, "snd_pcm_hw_params_set_access");
    real_snd_pcm_hw_params_set_format = dlsym(lib, "snd_pcm_hw_params_set_format");
    real_snd_pcm_hw_params_set_channels = dlsym(lib, "snd_pcm_hw_params_set_channels");
    real_snd_pcm_hw_params_set_rate_near = dlsym(lib, "snd_pcm_hw_params_set_rate_near");
    real_snd_pcm_hw_params_set_period_size_near = dlsym(lib, "snd_pcm_hw_params_set_period_size_near");
    real_snd_pcm_hw_params_set_periods_near = dlsym(lib, "snd_pcm_hw_params_set_periods_near");
    real_snd_pcm_sw_params_current = dlsym(lib, "snd_pcm_sw_params_current");
    real_snd_pcm_sw_params_get_boundary = dlsym(lib, "snd_pcm_sw_params_get_boundary");
    real_snd_pcm_sw_params_set_silence_threshold = dlsym(lib, "snd_pcm_sw_params_set_silence_threshold");
    real_snd_pcm_sw_params_set_silence_size = dlsym(lib, "snd_pcm_sw_params_set_silence_size");
    real_snd_pcm_sw_params_set_start_threshold = dlsym(lib, "snd_pcm_sw_params_set_start_threshold");
    real_snd_pcm_sw_params_set_stop_threshold = dlsym(lib, "snd_pcm_sw_params_set_stop_threshold");
    real_snd_pcm_sw_params = dlsym(lib, "snd_pcm_sw_params");
    real_snd_pcm_prepare = dlsym(lib, "snd_pcm_prepare");
    real_snd_pcm_writei = dlsym(lib, "snd_pcm_writei");
    real_snd_ctl_open = dlsym(lib, "snd_ctl_open");
    real_snd_ctl_close = dlsym(lib, "snd_ctl_close");

    if (g_mix_decks && !g_mixer) {
        int mfd = open(DUALBOOT_MIXER_PATH, O_RDWR | O_CREAT, 0666);
        if (mfd >= 0) {
            if (ftruncate(mfd, 4096) == 0) {
                void *p = mmap(NULL, 4096, PROT_READ | PROT_WRITE, MAP_SHARED, mfd, 0);
                if (p && p != MAP_FAILED) {
                    g_mixer = (struct dualboot_mixer_state *)p;
                    if (g_mixer->magic != DUALBOOT_MIXER_MAGIC)
                        dualboot_mixer_init_defaults(g_mixer);
                }
            }
            close(mfd);
        }
        if (!g_mixer) {
            dualboot_mixer_init_defaults(&g_mixer_fallback);
            g_mixer = &g_mixer_fallback;
        }
    }

    alog("audioshim: real ALSA initialized (dev=%s mix_decks=%d)\n", g_alsa_dev, g_mix_decks);
}

/* Multi-channel audio buffer supporting up to 12 interleaved channels
 * (covers Prime GO 4ch and Prime 4 XMOS 4/8/10ch USB Audio) */
#define MAX_FRAMES   4096
#define MAX_HW_CHANS 12
static int32_t g_mix_buf[MAX_FRAMES * MAX_HW_CHANS];
static int16_t g_mix_buf16[MAX_FRAMES * MAX_HW_CHANS];
static unsigned long g_write_count = 0;

static inline int is_real(snd_pcm_t *pcm)
{
    return (pcm && pcm == g_real_playback);
}

int snd_pcm_open(snd_pcm_t **pcm, const char *name, int stream, int mode)
{
    init_real_alsa();
    alog("audioshim: snd_pcm_open(name='%s', stream=%d, mode=%d)\n", name ? name : "null", stream, mode);

    if (stream == SND_PCM_STREAM_PLAYBACK) {
        if (g_playback_open_count == 0) {
            /* Output 0: Master -> Real discovered hw device */
            if (!g_real_playback && real_snd_pcm_open) {
                int real_mode = mode & ~2; /* mask out SND_PCM_NONBLOCK so hardware paces audio clock */
                int err = real_snd_pcm_open(&g_real_playback, g_alsa_dev, SND_PCM_STREAM_PLAYBACK, real_mode);
                alog("audioshim: opened real %s for Master (mode=%d->%d), res=%d handle=%p\n",
                     g_alsa_dev, mode, real_mode, err, g_real_playback);
                if (err < 0 && strcmp(g_alsa_dev, "hw:1,0") != 0) {
                    err = real_snd_pcm_open(&g_real_playback, "hw:1,0", SND_PCM_STREAM_PLAYBACK, real_mode);
                    alog("audioshim: fallback open 'hw:1,0' res=%d handle=%p\n", err, g_real_playback);
                }
                if (err < 0) {
                    err = real_snd_pcm_open(&g_real_playback, "default", SND_PCM_STREAM_PLAYBACK, real_mode);
                    alog("audioshim: fallback open 'default' res=%d handle=%p\n", err, g_real_playback);
                }
            }
            *pcm = g_real_playback;
            g_playback_open_count++;
            return 0;
        } else if (g_playback_open_count == 1) {
            if (g_mix_decks) {
                alog("audioshim: mapped Deck 2 playback device for software mix\n");
                g_d2_wpos = g_d2_rpos = 0;
                *pcm = (snd_pcm_t *)&g_h_deck2;
            } else {
                /* Output 1: Headphone -> Virtual handle */
                alog("audioshim: mapped virtual Headphone device\n");
                *pcm = (snd_pcm_t *)&g_h_hp;
            }
            g_playback_open_count++;
            return 0;
        } else if (g_playback_open_count == 2) {
            /* Output 2: Booth (or HP if virtual) -> Virtual handle */
            alog("audioshim: mapped virtual %s device\n", g_mix_decks ? "Booth" : "Booth/Aux");
            *pcm = (snd_pcm_t *)&g_h_booth;
            g_playback_open_count++;
            return 0;
        } else {
            alog("audioshim: mapped dummy output device %d\n", g_playback_open_count);
            *pcm = (snd_pcm_t *)&g_h_dummy;
            g_playback_open_count++;
            return 0;
        }
    } else {
        /* Capture / Mic -> Always virtual handle to prevent hardware contention */
        alog("audioshim: mapped virtual Capture device\n");
        *pcm = (snd_pcm_t *)&g_h_cap;
        return 0;
    }
}

int snd_pcm_close(snd_pcm_t *pcm)
{
    init_real_alsa();
    alog("audioshim: snd_pcm_close(handle=%p)\n", pcm);

    if (is_real(pcm)) {
        if (g_real_playback && real_snd_pcm_close) {
            real_snd_pcm_close(g_real_playback);
            g_real_playback = NULL;
        }
        g_playback_open_count = 0;
    }
    return 0;
}

int snd_pcm_hw_params_any(snd_pcm_t *pcm, snd_pcm_hw_params_t *params)
{
    init_real_alsa();
    if (is_real(pcm) && real_snd_pcm_hw_params_any)
        return real_snd_pcm_hw_params_any(g_real_playback, params);
    return 0;
}

int snd_pcm_hw_params_set_access(snd_pcm_t *pcm, snd_pcm_hw_params_t *params, int access)
{
    init_real_alsa();
    alog("audioshim: set_access req=%d\n", access);
    if (is_real(pcm) && real_snd_pcm_hw_params_set_access)
        return real_snd_pcm_hw_params_set_access(g_real_playback, params, access);
    return 0;
}

int snd_pcm_hw_params_set_format(snd_pcm_t *pcm, snd_pcm_hw_params_t *params, int format)
{
    init_real_alsa();
    alog("audioshim: set_format req=%d (pcm=%p)\n", format, pcm);
    if (pcm == g_real_playback)
        g_rbp_format = format;
    else if (pcm == (snd_pcm_t *)&g_h_deck2)
        g_d2_format = format;

    if (is_real(pcm) && real_snd_pcm_hw_params_set_format) {
        int candidates[4] = { SND_PCM_FORMAT_S24_LE, SND_PCM_FORMAT_S32_LE, SND_PCM_FORMAT_S16_LE, format };
        const char *env_fmt = getenv("AUDIOSHIM_FMT");
        if (env_fmt) {
            if (strcmp(env_fmt, "S32_LE") == 0) candidates[0] = SND_PCM_FORMAT_S32_LE;
            else if (strcmp(env_fmt, "S16_LE") == 0) candidates[0] = SND_PCM_FORMAT_S16_LE;
            else if (strcmp(env_fmt, "S24_LE") == 0) candidates[0] = SND_PCM_FORMAT_S24_LE;
        }
        int err = -EINVAL;
        for (int i = 0; i < 4; i++) {
            err = real_snd_pcm_hw_params_set_format(g_real_playback, params, candidates[i]);
            if (err == 0) {
                g_hw_format = candidates[i];
                alog("audioshim: real set_format(%d) ok\n", g_hw_format);
                return 0;
            }
        }
        alog("audioshim: real set_format failed res=%d\n", err);
        return err;
    }
    return 0;
}

int snd_pcm_hw_params_set_channels(snd_pcm_t *pcm, snd_pcm_hw_params_t *params, unsigned int val)
{
    init_real_alsa();
    alog("audioshim: set_channels req=%u\n", val);
    if (is_real(pcm) && real_snd_pcm_hw_params_set_channels) {
        unsigned int candidates[5] = { 4, 8, 10, 6, 2 };
        int count = 5;
        const char *env_ch = getenv("AUDIOSHIM_CHANS");
        if (env_ch && atoi(env_ch) > 0) {
            unsigned int c = (unsigned int)atoi(env_ch);
            if (c <= MAX_HW_CHANS) {
                candidates[0] = c;
                candidates[1] = 4;
                candidates[2] = 8;
                candidates[3] = 2;
                count = 4;
            }
        }
        int err = -EINVAL;
        for (int i = 0; i < count; i++) {
            err = real_snd_pcm_hw_params_set_channels(g_real_playback, params, candidates[i]);
            if (err == 0) {
                g_hw_channels = (int)candidates[i];
                alog("audioshim: real set_channels(%d) ok\n", g_hw_channels);
                return 0;
            }
        }
        alog("audioshim: real set_channels failed res=%d\n", err);
        return err;
    }
    return 0;
}

int snd_pcm_hw_params_set_rate_near(snd_pcm_t *pcm, snd_pcm_hw_params_t *params, unsigned int *val, int *dir)
{
    init_real_alsa();
    unsigned int req = val ? *val : 44100;
    const char *env_rate = getenv("AUDIOSHIM_RATE");
    if (env_rate && atoi(env_rate) > 0)
        req = (unsigned int)atoi(env_rate);
    else if (req == 0)
        req = 44100;

    alog("audioshim: set_rate_near req=%u\n", req);
    if (is_real(pcm) && real_snd_pcm_hw_params_set_rate_near) {
        unsigned int rate = req;
        int err = real_snd_pcm_hw_params_set_rate_near(g_real_playback, params, &rate, dir);
        if (err == 0 && rate > 0) g_hw_rate = rate;
        if (val) *val = rate;
        alog("audioshim: real set_rate_near res=%d rate=%u\n", err, rate);
        return err;
    }
    if (val) *val = (pcm == (snd_pcm_t *)&g_h_deck2 && g_hw_rate > 0) ? g_hw_rate : req;
    return 0;
}

int snd_pcm_hw_params_set_period_size_near(snd_pcm_t *pcm, snd_pcm_hw_params_t *params, snd_pcm_uframes_t *val, int *dir)
{
    init_real_alsa();
    alog("audioshim: set_period_size_near req=%lu\n", val ? *val : 0);
    if (is_real(pcm) && real_snd_pcm_hw_params_set_period_size_near) {
        int err = real_snd_pcm_hw_params_set_period_size_near(g_real_playback, params, val, dir);
        alog("audioshim: real set_period_size_near res=%d period=%lu\n", err, val ? *val : 0);
        return err;
    }
    return 0;
}

int snd_pcm_hw_params_set_periods_near(snd_pcm_t *pcm, snd_pcm_hw_params_t *params, unsigned int *val, int *dir)
{
    init_real_alsa();
    alog("audioshim: set_periods_near req=%u\n", val ? *val : 0);
    if (is_real(pcm) && real_snd_pcm_hw_params_set_periods_near) {
        int err = real_snd_pcm_hw_params_set_periods_near(g_real_playback, params, val, dir);
        alog("audioshim: real set_periods_near res=%d periods=%u\n", err, val ? *val : 0);
        return err;
    }
    return 0;
}

int snd_pcm_hw_params_get_channels_min(const snd_pcm_hw_params_t *params, unsigned int *val)
{
    if (val) *val = 2;
    return 0;
}

int snd_pcm_hw_params_get_channels_max(const snd_pcm_hw_params_t *params, unsigned int *val)
{
    if (val) *val = 2;
    return 0;
}

int snd_pcm_hw_params_test_rate(snd_pcm_t *pcm, snd_pcm_hw_params_t *params, unsigned int rate)
{
    return (rate == 44100 || rate == 48000) ? 0 : -EINVAL;
}

int snd_pcm_hw_params(snd_pcm_t *pcm, snd_pcm_hw_params_t *params)
{
    init_real_alsa();
    alog("audioshim: snd_pcm_hw_params(pcm=%p, ch=%d, fmt=%d)\n", pcm, g_hw_channels, g_hw_format);
    if (is_real(pcm) && real_snd_pcm_hw_params) {
        int err = real_snd_pcm_hw_params(g_real_playback, params);
        alog("audioshim: real hw_params res=%d\n", err);
        return err;
    }
    return 0;
}

int snd_pcm_sw_params_current(snd_pcm_t *pcm, snd_pcm_sw_params_t *params)
{
    init_real_alsa();
    int err = 0;
    if (is_real(pcm) && real_snd_pcm_sw_params_current) {
        err = real_snd_pcm_sw_params_current(g_real_playback, params);
    }
    alog("audioshim: snd_pcm_sw_params_current(pcm=%p) res=%d\n", pcm, err);
    return err;
}

int snd_pcm_sw_params_get_boundary(const snd_pcm_sw_params_t *params, snd_pcm_uframes_t *val)
{
    init_real_alsa();
    int err = 0;
    if (real_snd_pcm_sw_params_get_boundary) {
        err = real_snd_pcm_sw_params_get_boundary(params, val);
    }
    if (err != 0 || !val || *val == 0) {
        if (val) *val = 0x40000000;
        err = 0;
    }
    alog("audioshim: get_boundary() res=%d val=%lx\n", err, val ? *val : 0);
    return err;
}

int snd_pcm_sw_params_set_silence_threshold(snd_pcm_t *pcm, snd_pcm_sw_params_t *params, snd_pcm_uframes_t val)
{
    init_real_alsa();
    int err = 0;
    if (is_real(pcm) && real_snd_pcm_sw_params_set_silence_threshold) {
        err = real_snd_pcm_sw_params_set_silence_threshold(g_real_playback, params, val);
    }
    alog("audioshim: set_silence_threshold(%lu) res=%d\n", val, err);
    return 0;
}

int snd_pcm_sw_params_set_silence_size(snd_pcm_t *pcm, snd_pcm_sw_params_t *params, snd_pcm_uframes_t val)
{
    init_real_alsa();
    int err = 0;
    if (is_real(pcm) && real_snd_pcm_sw_params_set_silence_size) {
        err = real_snd_pcm_sw_params_set_silence_size(g_real_playback, params, val);
    }
    alog("audioshim: set_silence_size(%lu) res=%d\n", val, err);
    return 0;
}

int snd_pcm_sw_params_set_start_threshold(snd_pcm_t *pcm, snd_pcm_sw_params_t *params, snd_pcm_uframes_t val)
{
    init_real_alsa();
    int err = 0;
    if (is_real(pcm) && real_snd_pcm_sw_params_set_start_threshold) {
        err = real_snd_pcm_sw_params_set_start_threshold(g_real_playback, params, val);
    }
    alog("audioshim: set_start_threshold(%lu) res=%d\n", val, err);
    return 0;
}

int snd_pcm_sw_params_set_stop_threshold(snd_pcm_t *pcm, snd_pcm_sw_params_t *params, snd_pcm_uframes_t val)
{
    init_real_alsa();
    int err = 0;
    if (is_real(pcm) && real_snd_pcm_sw_params_set_stop_threshold) {
        err = real_snd_pcm_sw_params_set_stop_threshold(g_real_playback, params, val);
    }
    alog("audioshim: set_stop_threshold(%lu) res=%d\n", val, err);
    return 0;
}

int snd_pcm_sw_params(snd_pcm_t *pcm, snd_pcm_sw_params_t *params)
{
    init_real_alsa();
    int err = 0;
    if (is_real(pcm) && real_snd_pcm_sw_params) {
        err = real_snd_pcm_sw_params(g_real_playback, params);
    }
    alog("audioshim: snd_pcm_sw_params(pcm=%p) res=%d\n", pcm, err);
    return 0;
}

int snd_pcm_prepare(snd_pcm_t *pcm)
{
    init_real_alsa();
    int err = 0;
    if (is_real(pcm) && real_snd_pcm_prepare) {
        err = real_snd_pcm_prepare(g_real_playback);
    }
    alog("audioshim: snd_pcm_prepare(pcm=%p) res=%d\n", pcm, err);
    return 0;
}

int snd_pcm_link(snd_pcm_t *pcm1, snd_pcm_t *pcm2)
{
    alog("audioshim: snd_pcm_link intercepted -> success\n");
    return 0;
}

static inline int32_t convert_sample_32(int32_t s)
{
    if (g_hw_format == SND_PCM_FORMAT_S32_LE && g_rbp_format == SND_PCM_FORMAT_S24_LE)
        return s << 8;
    return s;
}

static inline float pcm_read_norm(const void *buf, snd_pcm_uframes_t idx, int fmt)
{
    if (fmt == SND_PCM_FORMAT_S16_LE) {
        const int16_t *p16 = (const int16_t *)buf;
        return (float)p16[idx] * (1.0f / 32768.0f);
    }
    const int32_t *p32 = (const int32_t *)buf;
    int32_t v = p32[idx];
    if (fmt == SND_PCM_FORMAT_S32_LE)
        return (float)v * (1.0f / 2147483648.0f);
    /* S24_LE in 32-bit container */
    if (v > 8388607 || v < -8388608)
        return (float)v * (1.0f / 2147483648.0f);
    return (float)v * (1.0f / 8388608.0f);
}

static inline float clampf_unit(float x)
{
    if (x > 1.0f) return 1.0f;
    if (x < -1.0f) return -1.0f;
    return x;
}

static inline float soft_limit(float x)
{
    float ax = (x < 0.0f) ? -x : x;
    if (ax <= 0.85f) return x;
    float y = x / (1.0f + 0.15f * (ax - 0.85f));
    return clampf_unit(y);
}

static inline void write_hw_sample(int ch, snd_pcm_uframes_t frame, int out_ch, float s)
{
    float c = clampf_unit(s);
    if (g_hw_format == SND_PCM_FORMAT_S16_LE) {
        g_mix_buf16[frame * ch + out_ch] = (int16_t)(c * 32767.0f);
    } else if (g_hw_format == SND_PCM_FORMAT_S32_LE) {
        g_mix_buf[frame * ch + out_ch] = (int32_t)(c * 2147483647.0f);
    } else {
        g_mix_buf[frame * ch + out_ch] = (int32_t)(c * 8388607.0f);
    }
}

static inline float eq_curve(uint8_t v)
{
    if (v == 64) return 1.0f;
    if (v < 64) {
        float t = (float)v * (1.0f / 64.0f);
        return t * t;
    }
    return 1.0f + (float)(v - 64) * (1.0f / 63.0f);
}

static inline float trim_curve(uint8_t v)
{
    if (v == 64) return 1.0f;
    if (v < 64) {
        float t = (float)v * (1.0f / 64.0f);
        return t * t;
    }
    return 1.0f + (float)(v - 64) * (1.2f / 63.0f);
}

static inline float fader_curve(uint8_t v)
{
    if (v == 0) return 0.0f;
    if (v >= 127) return 1.0f;
    float t = (float)v * (1.0f / 127.0f);
    return t * (0.35f + 0.65f * t);
}

static inline float xfader_gain(uint8_t xf, uint8_t assign)
{
    if (assign == 0) return 1.0f; /* THRU */
    float x = (float)xf * (1.0f / 127.0f);
    if (assign == 1) { /* A (Left) */
        if (x <= 0.5f) return 1.0f;
        float t = (1.0f - x) * 2.0f;
        return t * (0.5f + 0.5f * t);
    }
    /* B (Right) */
    if (x >= 0.5f) return 1.0f;
    float t = x * 2.0f;
    return t * (0.5f + 0.5f * t);
}

static void process_strip(int deck_idx, uint8_t strip_idx,
                          const struct dualboot_mixer_state *st,
                          float in_l, float in_r,
                          float a_low, float a_high,
                          float *pre_l, float *pre_r,
                          float *post_l, float *post_r)
{
    struct deck_dsp *d = &g_dsp[deck_idx];
    float tr = trim_curve(st->trim[strip_idx]);
    float xl = in_l * tr;
    float xr = in_r * tr;

    /* 1st-order Linkwitz-style 3-band split: low + mid + high == x identically at unity */
    d->lp_l += a_low * (xl - d->lp_l);
    d->lp_r += a_low * (xr - d->lp_r);
    d->hp_l += a_high * (xl - d->hp_l);
    d->hp_r += a_high * (xr - d->hp_r);

    float low_l = d->lp_l, mid_l = d->hp_l - d->lp_l, hi_l = xl - d->hp_l;
    float low_r = d->lp_r, mid_r = d->hp_r - d->lp_r, hi_r = xr - d->hp_r;

    float gl = eq_curve(st->eq_l[strip_idx]);
    float gm = eq_curve(st->eq_m[strip_idx]);
    float gh = eq_curve(st->eq_h[strip_idx]);

    float eq_ol = low_l * gl + mid_l * gm + hi_l * gh;
    float eq_or = low_r * gl + mid_r * gm + hi_r * gh;

    /* Color / Sweep SVF Filter */
    float col_l = eq_ol;
    float col_r = eq_or;
    int col_raw = (int)st->color[strip_idx] - 64;
    if (st->cfx_on && (col_raw < -2 || col_raw > 2)) {
        float t = (float)col_raw * (1.0f / 63.0f);
        if (t < 0.0f) {
            float u = 1.0f + t; /* 1 down to 0 */
            float f = 0.025f + (u * u) * 0.70f;
            float q = (st->cfx_idx == 2) ? 0.50f : 0.72f;
            float hp0 = eq_ol - d->svf_lp[0] - q * d->svf_bp[0];
            d->svf_bp[0] += f * hp0;
            d->svf_lp[0] += f * d->svf_bp[0];
            float hp1 = eq_or - d->svf_lp[1] - q * d->svf_bp[1];
            d->svf_bp[1] += f * hp1;
            d->svf_lp[1] += f * d->svf_bp[1];
            col_l = d->svf_lp[0];
            col_r = d->svf_lp[1];
        } else {
            float f = 0.012f + (t * t) * 0.58f;
            float q = (st->cfx_idx == 2) ? 0.50f : 0.72f;
            float hp0 = eq_ol - d->svf_lp[0] - q * d->svf_bp[0];
            d->svf_bp[0] += f * hp0;
            d->svf_lp[0] += f * d->svf_bp[0];
            float hp1 = eq_or - d->svf_lp[1] - q * d->svf_bp[1];
            d->svf_bp[1] += f * hp1;
            d->svf_lp[1] += f * d->svf_bp[1];
            col_l = hp0;
            col_r = hp1;
        }
    }

    *pre_l = col_l;
    *pre_r = col_r;

    float fg = fader_curve(st->fader[strip_idx]) *
               xfader_gain(st->xfader, st->xf_assign[strip_idx]);
    *post_l = col_l * fg;
    *post_r = col_r * fg;
}

snd_pcm_sframes_t snd_pcm_writei(snd_pcm_t *pcm, const void *buffer, snd_pcm_uframes_t size)
{
    init_real_alsa();
    if (!buffer || size == 0) return size;

    if (size > MAX_FRAMES)
        size = MAX_FRAMES;

    const int32_t *src = (const int32_t *)buffer;
    static int32_t s_peak_master = 0;
    static int32_t s_peak_hp = 0;
    static int s_has_hp_audio = 0;

    int ch = g_hw_channels;
    if (ch < 2 || ch > MAX_HW_CHANS) ch = 4;

    if (pcm == (snd_pcm_t *)&g_h_deck2 && g_mix_decks) {
        uint32_t wp = g_d2_wpos;
        uint32_t rp = g_d2_rpos;
        uint32_t avail = D2_RING_FRAMES - (wp - rp);
        snd_pcm_uframes_t n = (size < avail) ? size : avail;
        for (snd_pcm_uframes_t i = 0; i < n; i++) {
            uint32_t idx = (wp + i) & (D2_RING_FRAMES - 1);
            g_d2_ring[idx * 2 + 0] = pcm_read_norm(buffer, i * 2 + 0, g_d2_format);
            g_d2_ring[idx * 2 + 1] = pcm_read_norm(buffer, i * 2 + 1, g_d2_format);
        }
        __sync_synchronize();
        g_d2_wpos = wp + (uint32_t)n;
        return size;
    }

    if (pcm == (snd_pcm_t *)&g_h_hp) {
        int hp_off = g_hp_ch;
        if (hp_off + 1 < ch) {
            for (snd_pcm_uframes_t i = 0; i < size; i++) {
                int32_t l = src[i * 2 + 0];
                int32_t r = src[i * 2 + 1];
                int32_t al = (l < 0) ? -l : l;
                int32_t ar = (r < 0) ? -r : r;
                if (al > s_peak_hp) s_peak_hp = al;
                if (ar > s_peak_hp) s_peak_hp = ar;
                if (g_hw_format == SND_PCM_FORMAT_S16_LE) {
                    g_mix_buf16[i * ch + hp_off + 0] = (int16_t)(l >> 8);
                    g_mix_buf16[i * ch + hp_off + 1] = (int16_t)(r >> 8);
                } else {
                    g_mix_buf[i * ch + hp_off + 0] = convert_sample_32(l);
                    g_mix_buf[i * ch + hp_off + 1] = convert_sample_32(r);
                }
            }
            if (s_peak_hp > 100) s_has_hp_audio = 1;
        }
        return size;
    }

    if (pcm == (snd_pcm_t *)&g_h_booth || pcm == (snd_pcm_t *)&g_h_dummy) {
        return size;
    }

    int m_off = g_master_ch;
    int hp_off = g_hp_ch;
    if (m_off + 1 >= ch) m_off = 0;

    if (g_mix_decks && g_mixer) {
        struct dualboot_mixer_state st = *g_mixer;
        uint8_t s0 = (st.left_strip < 4) ? st.left_strip : 0;
        uint8_t s1 = (st.right_strip < 4) ? st.right_strip : 1;
        float a_low  = (g_hw_rate >= 47000) ? 0.036f : 0.039f;
        float a_high = (g_hw_rate >= 47000) ? 0.310f : 0.330f;

        float cue_mix = (float)st.cue_mix * (1.0f / 127.0f);
        float cue_gain = (float)st.cue_gain * (1.25f / 127.0f);
        int pfl0 = st.pfl[s0] ? 1 : 0;
        int pfl1 = st.pfl[s1] ? 1 : 0;

        uint32_t rp = g_d2_rpos;
        uint32_t wp = g_d2_wpos;
        __sync_synchronize();
        uint32_t d2_avail = wp - rp;

        for (snd_pcm_uframes_t i = 0; i < size; i++) {
            float d1_l = pcm_read_norm(buffer, i * 2 + 0, g_rbp_format);
            float d1_r = pcm_read_norm(buffer, i * 2 + 1, g_rbp_format);
            float d2_l = 0.0f, d2_r = 0.0f;
            if (i < d2_avail) {
                uint32_t ridx = (rp + i) & (D2_RING_FRAMES - 1);
                d2_l = g_d2_ring[ridx * 2 + 0];
                d2_r = g_d2_ring[ridx * 2 + 1];
            }

            float pre1_l, pre1_r, post1_l, post1_r;
            float pre2_l, pre2_r, post2_l, post2_r;
            process_strip(0, s0, &st, d1_l, d1_r, a_low, a_high, &pre1_l, &pre1_r, &post1_l, &post1_r);
            process_strip(1, s1, &st, d2_l, d2_r, a_low, a_high, &pre2_l, &pre2_r, &post2_l, &post2_r);

            float ml = soft_limit(post1_l + post2_l);
            float mr = soft_limit(post1_r + post2_r);

            float cl = (pfl0 ? pre1_l : 0.0f) + (pfl1 ? pre2_l : 0.0f);
            float cr = (pfl0 ? pre1_r : 0.0f) + (pfl1 ? pre2_r : 0.0f);
            if (pfl0 && pfl1) { cl *= 0.707f; cr *= 0.707f; }

            float hpl, hpr;
            if (st.split_cue) {
                float c_mono = 0.5f * (cl + cr);
                float m_mono = 0.5f * (ml + mr);
                hpl = soft_limit(c_mono * cue_gain);
                hpr = soft_limit(m_mono * cue_gain);
            } else {
                hpl = soft_limit((cl * (1.0f - cue_mix) + ml * cue_mix) * cue_gain);
                hpr = soft_limit((cr * (1.0f - cue_mix) + mr * cue_mix) * cue_gain);
            }

            if (g_hw_format == SND_PCM_FORMAT_S16_LE) {
                for (int c = 0; c < ch; c++) g_mix_buf16[i * ch + c] = 0;
            } else {
                for (int c = 0; c < ch; c++) g_mix_buf[i * ch + c] = 0;
            }
            write_hw_sample(ch, i, m_off + 0, ml);
            write_hw_sample(ch, i, m_off + 1, mr);
            if (hp_off + 1 < ch) {
                write_hw_sample(ch, i, hp_off + 0, hpl);
                write_hw_sample(ch, i, hp_off + 1, hpr);
            }

            int32_t pm = (int32_t)((ml < 0 ? -ml : ml) * 8388607.0f);
            if (pm > s_peak_master) s_peak_master = pm;
            int32_t ph = (int32_t)((hpl < 0 ? -hpl : hpl) * 8388607.0f);
            if (ph > s_peak_hp) s_peak_hp = ph;
        }
        uint32_t consumed = (size < d2_avail) ? (uint32_t)size : d2_avail;
        /* Keep ring bounded if Deck 2 burst ahead */
        if (d2_avail - consumed > D2_RING_FRAMES / 2)
            consumed = d2_avail - 2048;
        __sync_synchronize();
        g_d2_rpos = rp + consumed;
    } else {
        /* Clear extra channels (e.g. ch 4..9 on 10-channel XMOS) before writing Master (+ optional cue mirror) */
        for (snd_pcm_uframes_t i = 0; i < size; i++) {
            int32_t l = src[i * 2 + 0];
            int32_t r = src[i * 2 + 1];
            int32_t al = (l < 0) ? -l : l;
            int32_t ar = (r < 0) ? -r : r;
            if (al > s_peak_master) s_peak_master = al;
            if (ar > s_peak_master) s_peak_master = ar;

            if (g_hw_format == SND_PCM_FORMAT_S16_LE) {
                for (int c = 0; c < ch; c++) {
                    if (c != hp_off && c != hp_off + 1)
                        g_mix_buf16[i * ch + c] = 0;
                }
                g_mix_buf16[i * ch + m_off + 0] = (int16_t)(l >> 8);
                g_mix_buf16[i * ch + m_off + 1] = (int16_t)(r >> 8);
                if (!s_has_hp_audio && hp_off + 1 < ch) {
                    g_mix_buf16[i * ch + hp_off + 0] = (int16_t)(l >> 8);
                    g_mix_buf16[i * ch + hp_off + 1] = (int16_t)(r >> 8);
                }
            } else {
                int32_t sl = convert_sample_32(l);
                int32_t sr = convert_sample_32(r);
                for (int c = 0; c < ch; c++) {
                    if (c != hp_off && c != hp_off + 1)
                        g_mix_buf[i * ch + c] = 0;
                }
                g_mix_buf[i * ch + m_off + 0] = sl;
                g_mix_buf[i * ch + m_off + 1] = sr;
                if (!s_has_hp_audio && hp_off + 1 < ch) {
                    g_mix_buf[i * ch + hp_off + 0] = sl;
                    g_mix_buf[i * ch + hp_off + 1] = sr;
                }
            }
        }
    }

    const void *out_ptr = (g_hw_format == SND_PCM_FORMAT_S16_LE) ? (const void *)g_mix_buf16 : (const void *)g_mix_buf;

    g_write_count++;
    snd_pcm_sframes_t written = 0;
    if (g_real_playback && real_snd_pcm_writei) {
        written = real_snd_pcm_writei(g_real_playback, out_ptr, size);
        if (written < 0) {
            if (real_snd_pcm_prepare)
                real_snd_pcm_prepare(g_real_playback);
            written = real_snd_pcm_writei(g_real_playback, out_ptr, size);
        }
    } else {
        usleep(size * 1000000 / 44100);
    }

    if ((g_write_count % 500) == 1) {
        alog("audioshim: writei #%lu dev=%s ch=%d fmt=%d mix=%d frames=%lu written=%ld peak_m=%d peak_hp=%d\n",
             g_write_count, g_alsa_dev, ch, g_hw_format, g_mix_decks, size, (long)written, s_peak_master, s_peak_hp);
        s_peak_master = 0;
        s_peak_hp = 0;
    }

    return size;
}

snd_pcm_sframes_t snd_pcm_readi(snd_pcm_t *pcm, void *buffer, snd_pcm_uframes_t size)
{
    if (buffer && size > 0)
        memset(buffer, 0, size * 8);
    return size;
}

/* Control interface stubs */

int snd_ctl_open(snd_ctl_t **ctl, const char *name, int mode)
{
    init_real_alsa();
    alog("audioshim: snd_ctl_open(name='%s', mode=%d)\n", name ? name : "null", mode);
    char hw_match[16];
    snprintf(hw_match, sizeof(hw_match), "hw:%d", g_card_idx);
    if (real_snd_ctl_open && name &&
        (strstr(name, hw_match) || strstr(name, "hw:1") || strstr(name, "hw:0") || strstr(name, "default"))) {
        int err = real_snd_ctl_open(ctl, name, mode);
        if (err == 0) return 0;
    }
    if (ctl) *ctl = (snd_ctl_t *)0x12345;
    return 0;
}

int snd_ctl_close(snd_ctl_t *ctl)
{
    init_real_alsa();
    alog("audioshim: snd_ctl_close(handle=%p)\n", ctl);
    if (ctl != (snd_ctl_t *)0x12345 && real_snd_ctl_close) {
        return real_snd_ctl_close(ctl);
    }
    return 0;
}

int snd_ctl_pcm_info(snd_ctl_t *ctl, snd_pcm_info_t *info)
{
    alog("audioshim: snd_ctl_pcm_info(ctl=%p)\n", ctl);
    return 0;
}

/* Scheduler & Affinity stubs to prevent single-core lockup on Rockchip */
int pthread_setaffinity_np(pthread_t thread, size_t cpusetsize, const void *cpuset)
{
    (void)thread; (void)cpusetsize; (void)cpuset;
    return 0;
}

int sched_setaffinity(pid_t pid, size_t cpusetsize, const void *cpuset)
{
    (void)pid; (void)cpusetsize; (void)cpuset;
    return 0;
}

int sched_setscheduler(pid_t pid, int policy, const void *param)
{
    (void)pid; (void)policy; (void)param;
    return 0;
}

int pthread_setschedparam(pthread_t thread, int policy, const void *param)
{
    (void)thread; (void)policy; (void)param;
    return 0;
}

int pthread_setschedprio(pthread_t thread, int prio)
{
    (void)thread; (void)prio;
    return 0;
}

int pthread_attr_setschedpolicy(void *attr, int policy)
{
    (void)attr; (void)policy;
    return 0;
}

int pthread_attr_setschedparam(void *attr, const void *param)
{
    (void)attr; (void)param;
    return 0;
}
