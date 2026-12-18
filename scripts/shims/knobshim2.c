/*
 * knobshim2.c — LD_PRELOAD shim mapping Denon Prime GO (JP11) AND Denon
 * Prime 4 1st Gen (JC11) control surfaces (ALSA sequencer) onto the
 * XDJ-RX3's rekordbox player (rbp) key space, plus LED & FX OLED feedback.
 *
 * Device auto-detection:
 *   Reads PRIMEBOX_DEVICE env ("JC11"/"prime4" or "JP11"/"primego") or falls
 *   back to /sys/firmware/devicetree/base/inmusic,product-code (default JP11).
 *
 * Prime 4 (JC11 — Engine OS JC11_Controller_Assignments.qml & Mixxx):
 *   Global  (ch 15): Back n3, FWD n4, Browse push n6/CC5, View n7, Eject n20,
 *                    Load1/2 n1/2, CueMix CC9, CueGain CC10, Split n11,
 *                    SweepFX Filter/Echo/Wash/Noise n12..15, XFader CC14,
 *                    DeckAssign n28..31
 *   Decks   (ch 4/5): Load/Censor n1, Skip n4/5, BeatJump n6/7, Sync n8,
 *                    Cue n9, Play n10, Modes n11..14, Pads n15..22,
 *                    Shift n28, PitchBend n29/30, JogTouch n33, KeyLock n34,
 *                    Vinyl n35, Slip n36, LoopIn/Out n37/38, AutoLoop n39/CC32,
 *                    Jog CC 0x37/0x4D (14-bit), Pitch CC 0x1F/0x4B (14-bit)
 *   Mixer   (ch 0..3): Trim CC3, High CC4, Mid CC6, Low CC8, Sweep CC11,
 *                    PFL n13, Fader CC14, XFaderAssign n15, FX1 Assign n1
 *   FX1     (ch 6):   Beat FX: Select CC1 (Shift+CC1 OLED resync), Time CC2,
 *                    Route CC3 (CH1/CH2/MST/MIC), Wet/Dry CC4, On n6, Tap n7,
 *                    Reset n8, Beat< n9, Beat> n10
 *   FX2     (ch 7):   Sound Color FX & Monitor: CFX Select CC1 (all 6 modes),
 *                    Time CC2, Route CC3, Wet/Dry CC4, CFX On/Off n6,
 *                    Quantize n7, Reset CFX n8, Beat< n9, Beat> n10
 *   OLEDs   (0..7):   FX1 strip (0..3): BeatFX Name / Time / Route / Beat+Depth
 *                    FX2 strip (4..7): ColorFX Mode / Ch1 Color / Ch2 Color / Summary
 *
 * Prime GO (JP11 — Engine OS JP11_Controller_Assignments.qml):
 *   Global  (ch 15): Back n3, FWD n4, Browse n6/CC5, View n7, Shift n8,
 *                    Media n20, CueMix CC12, CueGain CC13, XFader CC14
 *   Decks   (ch 2/3): Load n1/2, Sync n8, Cue n9, Play n10, Modes n11..13,
 *                    Pads n15..22, PitchBend n29/30, JogTouch n33,
 *                    Jog CC 0x37/0x4D, Vinyl n35, AutoLoop n39/CC32,
 *                    Pitch CC 0x1F/0x4B
 *   Mixer   (ch 0/1): Trim CC3, High CC4, Mid CC6, Low CC8, Sweep CC11,
 *                    PFL n13, Fader CC14, SweepSelect n14/15
 *   FX      (ch 4):   On/Off n6, Select n7, Tap n8, Assign n11/12, Wet/Dry CC4,
 *                    Time CC34
 */
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <pthread.h>
#include <poll.h>
#include <stdint.h>
#include <time.h>
#include <sys/ioctl.h>
#include <sys/syscall.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <sys/mman.h>
#include <stdarg.h>
#include <sound/asequencer.h>
#include "primebox_mixer.h"

/* ---- real syscalls (bypass libc interposition) ---- */
static int real_open(const char *p, int flags)
{
     return syscall(SYS_openat, AT_FDCWD, p, flags, 0);
}
static int real_ioctl(int fd, unsigned long req, void *arg)
{
     return syscall(SYS_ioctl, fd, req, arg);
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

/* ---- rbp integration ---- */
static int is_rbp_process(void)
{
     char cmd[128];
     int fd;
     ssize_t n;
     fd = real_open("/proc/self/cmdline", O_RDONLY);
     if (fd < 0)
          return 0;
     n = real_read(fd, cmd, sizeof(cmd) - 1);
     real_close(fd);
     if (n <= 0)
          return 0;
     cmd[n] = '\0';
     for (ssize_t i = 0; i < n; i++)
          if (cmd[i] == '\0')
               cmd[i] = ' ';
     return strstr(cmd, "rbp") != NULL;
}

enum target_model {
     MODEL_RX3 = 0,
     MODEL_XZ  = 1
};

static enum target_model g_model = MODEL_RX3;

struct model_keys {
     unsigned long ui_obj_mgr_global;
     int ch_global;       /* 1 on RX3, 0 on XZ */
     int ch_browse_side;  /* 1 on both (Left selector/back/source) */
     int bfx_ch_master;   /* 5 on RX3, 6 on XZ */
     int k_selector;
     int k_browse;
     int k_source;
     int k_usb1;
     int k_usb2;
     int k_link;
     int k_rekordbox;
     int k_taglist;
     int k_menu;
     int k_info;
     int k_back;
     int k_deckselect;
     int k_load;
     int k_play;
     int k_cue;
     int k_shift;
     int k_sync;
     int k_vinyl;
     int k_jog_touch;
     int k_jog_rot;
     int k_tempo_range;
     int k_mt;
     int k_tempo_slider;
     int k_aloop;
     int k_hotcue;
     int k_sliploop;
     int k_beatjump;
     int k_pad1;
     int k_loopin;
     int k_loopout;
     int k_reloop;
     int k_rev;
     int k_slip;
     int k_master;
     int k_mastercue;
     int k_trim;
     int k_eqh;
     int k_eqm;
     int k_eql;
     int k_fader;
     int k_xfader;
     int k_hpmix;
     int k_hplevel;
     int k_color;
     int k_filter;
     int k_dubecho;
     int k_sweep;
     int k_noise;
     int k_space;
     int k_crush;
     int k_bfxtype;
     int k_bfxch;
     int k_bfx;
     int k_time;
     int k_depth;
     int k_beatprev;
     int k_beatnext;
     int k_tap;
     int k_effectquant;
     int k_mic;
     int k_callfwd;
     int k_callrev;
     int k_trfwd;
     int k_trrev;
     int k_deckquant;
     int k_tagtrack;
};

static const struct model_keys k_keys_rx3 = {
     .ui_obj_mgr_global = 0x2685f2cUL,
     .ch_global         = 1,
     .ch_browse_side    = 1,
     .bfx_ch_master     = 5,
     .k_selector        = 0x420c,
     .k_browse          = 0x0202,
     .k_source          = 0x0201,
     .k_usb1            = 0x0209,
     .k_usb2            = 0x020a,
     .k_link            = 0x0207,
     .k_rekordbox       = 0x0208,
     .k_taglist         = 0x0203,
     .k_menu            = 0x0206,
     .k_info            = 0x020b,
     .k_back            = 0x420d,
     .k_deckselect      = 0,
     .k_load            = 0x4311,
     .k_play            = 0x4101,
     .k_cue             = 0x4102,
     .k_shift           = 0x4103,
     .k_sync            = 0x4112,
     .k_vinyl           = 0x4104,
     .k_jog_touch       = 0x4306,
     .k_jog_rot         = 0x4305,
     .k_tempo_range     = 0x4107,
     .k_mt              = 0x4108,
     .k_tempo_slider    = 0x4109,
     .k_aloop           = 0x4114,
     .k_hotcue          = 0x4113,
     .k_sliploop        = 0x4115,
     .k_beatjump        = 0x4116,
     .k_pad1            = 0x4117,
     .k_loopin          = 0x410c,
     .k_loopout         = 0x410d,
     .k_reloop          = 0x410e,
     .k_rev             = 0x410f,
     .k_slip            = 0x4110,
     .k_master          = 0x4111,
     .k_mastercue       = 0x4407,
     .k_trim            = 0x5019,
     .k_eqh             = 0x501a,
     .k_eqm             = 0x501b,
     .k_eql             = 0x501c,
     .k_fader           = 0x501e,
     .k_xfader          = 0x6017,
     .k_hpmix           = 0x4405,
     .k_hplevel         = 0x4406,
     .k_color           = 0x509d,
     .k_filter          = 0x50a6,
     .k_dubecho         = 0x50a2,
     .k_sweep           = 0x50a3,
     .k_noise           = 0x50a4,
     .k_space           = 0x50a5,
     .k_crush           = 0x50a1,
     .k_bfxtype         = 0x448b,
     .k_bfxch           = 0x448c,
     .k_bfx             = 0x448d,
     .k_time            = 0x448e,
     .k_depth           = 0x448f,
     .k_beatprev        = 0x4490,
     .k_beatnext        = 0x4491,
     .k_tap             = 0x4492,
     .k_effectquant     = 0x0493,
     .k_mic             = 0x0814,
     .k_callfwd         = 0,
     .k_callrev         = 0,
     .k_trfwd           = 0,
     .k_trrev           = 0,
     .k_deckquant       = 0,
     .k_tagtrack        = 0,
};

static const struct model_keys k_keys_xz = {
     .ui_obj_mgr_global = 0x01c8a308UL,
     .ch_global         = 0,
     .ch_browse_side    = 1,
     .bfx_ch_master     = 6,
     .k_selector        = 0x4207,
     .k_browse          = 0x0209,
     .k_source          = 0x0201,
     .k_usb1            = 0x0203,
     .k_usb2            = 0x0204,
     .k_link            = 0x0205,
     .k_rekordbox       = 0x0202,
     .k_taglist         = 0x020a,
     .k_menu            = 0x020b,
     .k_info            = 0x0206,
     .k_back            = 0x4208,
     .k_deckselect      = 0x4210,
     .k_load            = 0x430f,
     .k_play            = 0x4101,
     .k_cue             = 0x4102,
     .k_shift           = 0x4103,
     .k_sync            = 0x4313,
     .k_vinyl           = 0x4104,
     .k_jog_touch       = 0x4306,
     .k_jog_rot         = 0x4305,
     .k_tempo_range     = 0x4107,
     .k_mt              = 0x4108,
     .k_tempo_slider    = 0x410a,
     .k_aloop           = 0x4115,
     .k_hotcue          = 0x4114,
     .k_sliploop        = 0x4116,
     .k_beatjump        = 0x4117,
     .k_pad1            = 0x4119,
     .k_loopin          = 0x410d,
     .k_loopout         = 0x410e,
     .k_reloop          = 0x410f,
     .k_rev             = 0x4110,
     .k_slip            = 0x4111,
     .k_master          = 0x4312,
     .k_mastercue       = 0x5007,
     .k_trim            = 0x5022,
     .k_eqh             = 0x5023,
     .k_eqm             = 0x5024,
     .k_eql             = 0x5025,
     .k_fader           = 0x5027,
     .k_xfader          = 0x6020,
     .k_hpmix           = 0x4405,
     .k_hplevel         = 0x4406,
     .k_color           = 0x50a6,
     .k_filter          = 0x50af,
     .k_dubecho         = 0x50ab,
     .k_sweep           = 0x50ac,
     .k_noise           = 0x50ad,
     .k_space           = 0x50aa,
     .k_crush           = 0x50ae,
     .k_bfxtype         = 0x448d,
     .k_bfxch           = 0x448e,
     .k_bfx             = 0x448f,
     .k_time            = 0x4490,
     .k_depth           = 0x4491,
     .k_beatprev        = 0x4492,
     .k_beatnext        = 0x4493,
     .k_tap             = 0x4494,
     .k_effectquant     = 0x0495,
     .k_mic             = 0x081a,
     .k_callfwd         = 0x4324,
     .k_callrev         = 0x4325,
     .k_trfwd           = 0x4212,
     .k_trrev           = 0x4213,
     .k_deckquant       = 0x430c,
     .k_tagtrack        = 0x420c,
};

static struct model_keys g_keys;
static struct primebox_mixer_state *g_mixer = NULL;
static struct primebox_mixer_state  g_mixer_local;

static void detect_target_model(void)
{
     const char *m = getenv("PRIMEBOX_MODEL");
     if (m && (strcasecmp(m, "xz") == 0 || strcasecmp(m, "xdj-xz") == 0 ||
               strcasecmp(m, "xdjxz") == 0)) {
          g_model = MODEL_XZ;
          g_keys = k_keys_xz;
     } else {
          g_model = MODEL_RX3;
          g_keys = k_keys_rx3;
     }
}

#define KEY_MANAGER_OFF   100
#define SENDKEY_VTABLE_WORD 2

#define OP_PRESS      0
#define OP_RELEASE    2
#define OP_ROTATE     4
#define OP_VALUE      5        /* absolute value: payload is the float f arg */

#define CH_GLOBAL      (g_keys.ch_global)
#define CH_BROWSE_SIDE (g_keys.ch_browse_side)

static int is_rbp_checked = -1;

static void *get_key_manager(void)
{
     void **p;
     void *mgr;
     if (is_rbp_checked < 0)
          is_rbp_checked = is_rbp_process();
     if (!is_rbp_checked)
          return NULL;
     p = (void **)(uintptr_t)g_keys.ui_obj_mgr_global;
     if (!p)
          return NULL;
     mgr = *p;
     if (!mgr)
          return NULL;
     return *(void **)((char *)mgr + KEY_MANAGER_OFF);
}

typedef void (*sendkey_fn)(void *km, int keycode, int op, int ch,
                           long param, float f, long l);

static void send_rx_key_fl(int keycode, int op, int ch, long param,
                           float fval, long lval)
{
     void *km = get_key_manager();
     if (!km)
          return;
     void **vt = *(void ***)km;
     sendkey_fn fn = (sendkey_fn)vt[SENDKEY_VTABLE_WORD];
     if (!fn)
          return;
     fn(km, keycode, op, ch, param, fval, lval);
}

static void send_rx_key_f(int keycode, int op, int ch, long param, float fval)
{
     send_rx_key_fl(keycode, op, ch, param, fval, 0);
}

static void send_rx_key(int keycode, int op, int ch, long param)
{
     send_rx_key_fl(keycode, op, ch, param, 0.0f, 0);
}

#define LOG_PATH "/tmp/knobshim.log"
static void klog(const char *fmt, ...)
{
     char buf[256];
     va_list ap;
     va_start(ap, fmt);
     int n = vsnprintf(buf, sizeof(buf), fmt, ap);
     va_end(ap);
     if (n > 0) {
          int fd = real_open(LOG_PATH, O_WRONLY | O_CREAT | O_APPEND);
          if (fd >= 0) {
               (void)real_write(fd, buf, (size_t)(n < (int)sizeof(buf) ? n : (int)sizeof(buf) - 1));
               real_close(fd);
          }
     }
}

/* ---- Device Profile ---- */
enum device_profile {
     PROF_PRIMEGO = 0,
     PROF_PRIME4  = 1
};

static enum device_profile g_profile = PROF_PRIMEGO;
static int g_deck_rch[2] = { 2, 3 };
static int g_mixer_rch[2] = { 0, 1 };
static int g_enable_led = 0;
static int g_enable_oled = 0;
static int g_enable_mixer_sysex = 0;
static int g_oled_idle_s = 600;
static volatile int g_bfx_user_routed = 0;

static void detect_device_profile(void)
{
     const char *env = getenv("PRIMEBOX_DEVICE");
     if (env && env[0]) {
          if (strcasecmp(env, "JC11") == 0 || strcasecmp(env, "prime4") == 0 ||
              strcasecmp(env, "PRIME4") == 0 || strcasecmp(env, "jc11") == 0) {
               g_profile = PROF_PRIME4;
          } else {
               g_profile = PROF_PRIMEGO;
          }
     } else {
          int fd = real_open("/sys/firmware/devicetree/base/inmusic,product-code", O_RDONLY);
          if (fd >= 0) {
               char prod[32];
               ssize_t n = real_read(fd, prod, sizeof(prod) - 1);
               real_close(fd);
               if (n > 0) {
                    prod[n] = '\0';
                    if (strstr(prod, "JC11") || strstr(prod, "jc11"))
                         g_profile = PROF_PRIME4;
               }
          }
     }

     if (g_profile == PROF_PRIME4) {
          g_deck_rch[0] = 4; /* JC11 Left deck */
          g_deck_rch[1] = 5; /* JC11 Right deck */
          g_mixer_rch[0] = 0;
          g_mixer_rch[1] = 1;
          const char *m1 = getenv("PRIME4_MIXER_CH1");
          const char *m2 = getenv("PRIME4_MIXER_CH2");
          if (m1) g_mixer_rch[0] = atoi(m1) & 3;
          if (m2) g_mixer_rch[1] = atoi(m2) & 3;
          g_enable_led = getenv("PRIME4_LED") ? atoi(getenv("PRIME4_LED")) : 1;
          g_enable_oled = getenv("PRIME4_OLED") ? atoi(getenv("PRIME4_OLED")) : 1;
          g_enable_mixer_sysex = getenv("PRIME4_MIXER_SYSEX") ? atoi(getenv("PRIME4_MIXER_SYSEX")) : 1;
          if (getenv("PRIME4_OLED_IDLE_S"))
               g_oled_idle_s = atoi(getenv("PRIME4_OLED_IDLE_S"));
          if (g_oled_idle_s < 0) g_oled_idle_s = 0;
     } else {
          g_deck_rch[0] = 2;
          g_deck_rch[1] = 3;
          g_mixer_rch[0] = 0;
          g_mixer_rch[1] = 1;
     }

     klog("knobshim2: model=%s profile=%s deck_rch=[%d,%d] mixer_rch=[%d,%d] led=%d oled=%d\n",
          g_model == MODEL_XZ ? "XDJ-XZ" : "XDJ-RX3",
          g_profile == PROF_PRIME4 ? "JC11(Prime4)" : "JP11(PrimeGO)",
          g_deck_rch[0], g_deck_rch[1], g_mixer_rch[0], g_mixer_rch[1],
          g_enable_led, g_enable_oled);
}

/* ---- ALSA sequencer ---- */
#define SEQ_DEV        "/dev/snd/seq"
#define SURFACE_CLIENT 16
#define SURFACE_PORT   0
#define MAX_OUT_PORTS  8

static int seq_fd = -1;
static int seq_client = -1;
static int seq_in_port = -1;
static int seq_out_port = -1;

struct seq_dest {
     int client;
     int port;
     char name[64];
};
static struct seq_dest out_dests[MAX_OUT_PORTS];
static int out_dests_n = 0;

static int knob_scale = 1;
static int jog_scale = 1;
static int verbose = 0;

static int is_denon_seq_name(const char *name)
{
     if (!name) return 0;
     return strstr(name, "PRIME") != NULL ||
            strstr(name, "Prime") != NULL ||
            strstr(name, "Control Surface") != NULL ||
            strstr(name, "Mixer") != NULL ||
            strstr(name, "JC11") != NULL ||
            strstr(name, "JP11") != NULL;
}

static void seq_send_note(int ch, int note, int vel)
{
     if (seq_fd < 0 || seq_out_port < 0 || out_dests_n == 0)
          return;
     struct snd_seq_event ev;
     memset(&ev, 0, sizeof(ev));
     ev.queue = SNDRV_SEQ_QUEUE_DIRECT;
     ev.flags = SNDRV_SEQ_EVENT_LENGTH_FIXED;
     ev.type = vel > 0 ? SNDRV_SEQ_EVENT_NOTEON : SNDRV_SEQ_EVENT_NOTEOFF;
     ev.source.client = seq_client;
     ev.source.port = seq_out_port;
     ev.data.note.channel = (unsigned char)ch;
     ev.data.note.note = (unsigned char)note;
     ev.data.note.velocity = (unsigned char)vel;
     for (int i = 0; i < out_dests_n; i++) {
          ev.dest.client = out_dests[i].client;
          ev.dest.port = out_dests[i].port;
          (void)real_write(seq_fd, &ev, sizeof(ev));
     }
}

static void seq_send_cc(int ch, int cc, int val)
{
     if (seq_fd < 0 || seq_out_port < 0 || out_dests_n == 0)
          return;
     struct snd_seq_event ev;
     memset(&ev, 0, sizeof(ev));
     ev.queue = SNDRV_SEQ_QUEUE_DIRECT;
     ev.flags = SNDRV_SEQ_EVENT_LENGTH_FIXED;
     ev.type = SNDRV_SEQ_EVENT_CONTROLLER;
     ev.source.client = seq_client;
     ev.source.port = seq_out_port;
     ev.data.control.channel = (unsigned char)ch;
     ev.data.control.param = (unsigned int)cc;
     ev.data.control.value = val;
     for (int i = 0; i < out_dests_n; i++) {
          ev.dest.client = out_dests[i].client;
          ev.dest.port = out_dests[i].port;
          (void)real_write(seq_fd, &ev, sizeof(ev));
     }
}

static void seq_send_sysex(const uint8_t *data, size_t len)
{
     if (seq_fd < 0 || seq_out_port < 0 || out_dests_n == 0 || !data || len == 0 || len > 256)
          return;
     uint8_t buf[sizeof(struct snd_seq_event) + 256];
     struct snd_seq_event *ev = (struct snd_seq_event *)buf;
     memset(ev, 0, sizeof(*ev));
     ev->queue = SNDRV_SEQ_QUEUE_DIRECT;
     ev->flags = SNDRV_SEQ_EVENT_LENGTH_VARIABLE;
     ev->type = SNDRV_SEQ_EVENT_SYSEX;
     ev->source.client = seq_client;
     ev->source.port = seq_out_port;
     ev->data.ext.len = (unsigned int)len;
     ev->data.ext.ptr = NULL;
     memcpy(buf + sizeof(*ev), data, len);
     for (int i = 0; i < out_dests_n; i++) {
          ev->dest.client = out_dests[i].client;
          ev->dest.port = out_dests[i].port;
          (void)real_write(seq_fd, buf, sizeof(*ev) + len);
     }
}

static void prime4_send_rgb(int ch, int idx, int r, int g, int b)
{
     if (!g_enable_led) return;
     uint8_t msg[15] = {
          0xF0, 0x00, 0x02, 0x0B, 0x7F, 0x08, 0x03, 0x00, 0x05,
          (uint8_t)(ch & 0x7F), (uint8_t)(idx & 0x7F),
          (uint8_t)(r & 0x7F), (uint8_t)(g & 0x7F), (uint8_t)(b & 0x7F),
          0xF7
     };
     seq_send_sysex(msg, sizeof(msg));
}

static void prime4_send_fx_text_opts(int screen, const char *text, int size, int align, int pos)
{
     if (!g_enable_oled) return;
     size_t tlen = text ? strlen(text) : 0;
     if (tlen > 32) tlen = 32;
     uint8_t msg[64];
     /* F0 00 02 0B 00 08 08 00 <len> <screen> <size> <align> <pos> <ascii...> F7 */
     msg[0] = 0xF0;
     msg[1] = 0x00;
     msg[2] = 0x02;
     msg[3] = 0x0B;
     msg[4] = 0x00;
     msg[5] = 0x08;
     msg[6] = 0x08;
     msg[7] = 0x00;
     msg[8] = (uint8_t)(tlen + 4);
     msg[9] = (uint8_t)(screen & 0x07);
     msg[10] = (uint8_t)(size & 0x7F);
     msg[11] = (uint8_t)(align & 0x7F);
     msg[12] = (uint8_t)(pos & 0x7F);
     if (tlen > 0)
          memcpy(&msg[13], text, tlen);
     msg[13 + tlen] = 0xF7;
     seq_send_sysex(msg, 14 + tlen);
}

static void prime4_send_fx_clear(int screen)
{
     prime4_send_fx_text_opts(screen, "", 0x03, 0x01, 0x00);
}

static void prime4_send_fx_meter(int screen, int start, int end)
{
     if (!g_enable_oled) return;
     if (start < 0) start = 0;
     if (start > 127) start = 127;
     if (end < 0) end = 0;
     if (end > 127) end = 127;
     if (start > end) {
          int tmp = start;
          start = end;
          end = tmp;
     }
     uint8_t msg[19] = {
          0xF0, 0x00, 0x02, 0x0B, 0x00, 0x08, 0x09, 0x00, 0x09,
          (uint8_t)(screen & 0x07),
          0x7F, /* full width */
          0x00, /* height */
          0x01,
          0x01, /* fill */
          0x00, /* empty */
          0x03, /* bottom meter row */
          (uint8_t)start,
          (uint8_t)end,
          0xF7
     };
     seq_send_sysex(msg, sizeof(msg));
}

/* ---- Prime 4 FX & 8-OLED Dynamic State Machine ---- */
static const char *const k_bfx_names[14] = {
     "DELAY", "ECHO", "PING PONG", "SPIRAL", "REVERB",
     "TRANS", "FILTER", "FLANGER", "PHASER", "PITCH",
     "SLIP ROLL", "ROLL", "VINYL BRK", "HELIX"
};

static const char *const k_beat_names[9] = {
     "1/16", "1/8", "1/4", "1/2", "3/4", "1/1", "2/1", "4/1", "8/1"
};

static const char *const k_cfx_names[6] = {
     "FILTER", "ECHO", "SWEEP", "NOISE", "SPACE", "CRUSH"
};

static int g_cfx_keys[6];

static const char *const k_bfx_ch_names[6] = {
     "CH 1", "CH 2", "CH 3", "CH 4", "MST", "MIC"
};

static int g_bfx_ch_vals[6] = { 0, 1, 0, 1, 5, 2 };

struct prime4_fx_ui {
     int bfx_idx;       /* 0..13 */
     int bfx_on;        /* 0/1 */
     int beat_idx;      /* 0..8 -> default 5 ("1/1") */
     int bfx_ch_idx;    /* 0=CH1, 1=CH2, 2=CH3, 3=CH4, 4=MST, 5=MIC -> default 4 (MST) */
     int bfx_depth;     /* 0..127 */
     int bfx_time;      /* 0..127 -> default 64 */
     int cfx_idx;       /* 0..5 -> default 0 (FILTER) */
     int cfx_on;        /* 0/1 -> default 1 */
     int ch_color[4];   /* 0..127 -> default 64 (center) */
     int left_alt_deck; /* 0=Deck1, 1=Deck3 */
     int right_alt_deck;/* 0=Deck2, 1=Deck4 */
     int quant_on;      /* 0/1 */
     int tap_flash;     /* 0/1 */

     char last_text[8][24];
     int last_m_start[8];
     int last_m_end[8];
     uint8_t dirty_mask;
     int blanked;
     unsigned long long last_flush_ms;
     unsigned long long last_midi_ms;
};

static struct prime4_fx_ui p4_fx = {
     0, 0, 5, 4, 64, 64, 0, 1, { 64, 64, 64, 64 }, 0, 0, 0, 0,
     { {0} }, { -1,-1,-1,-1,-1,-1,-1,-1 }, { -1,-1,-1,-1,-1,-1,-1,-1 },
     0xFF, 0, 0, 0
};

static unsigned long long now_ms(void);

static void prime4_mark_oled(int screen)
{
     if (g_profile == PROF_PRIME4 && g_enable_oled)
          p4_fx.dirty_mask |= (uint8_t)(1u << (screen & 7));
}

static void prime4_invalidate_oleds(void)
{
     for (int s = 0; s < 8; s++) {
          p4_fx.last_text[s][0] = '\0';
          p4_fx.last_m_start[s] = -1;
          p4_fx.last_m_end[s] = -1;
     }
     p4_fx.dirty_mask = 0xFF;
}

static void prime4_sync_fx_leds(void)
{
     if (g_profile != PROF_PRIME4 || !g_enable_led || out_dests_n == 0)
          return;
     /* FX1 steady LEDs (EngineX prime4-steady-leds pattern: 127 active, 1 dim) */
     seq_send_note(6, 6, p4_fx.bfx_on ? 127 : 1);
     seq_send_note(6, 7, p4_fx.tap_flash ? 127 : 1);
     seq_send_note(6, 9, p4_fx.beat_idx > 0 ? 127 : 1);
     seq_send_note(6, 10, p4_fx.beat_idx < 8 ? 127 : 1);

     /* FX2 steady LEDs: Sound Color FX enable, Quantize, synced Beat -/+ */
     seq_send_note(7, 6, p4_fx.cfx_on ? 127 : 1);
     seq_send_note(7, 7, p4_fx.quant_on ? 127 : 1);
     seq_send_note(7, 9, p4_fx.beat_idx > 0 ? 127 : 1);
     seq_send_note(7, 10, p4_fx.beat_idx < 8 ? 127 : 1);

     /* Global Sweep FX buttons (ch 15 Note 12..15) */
     for (int i = 0; i < 4; i++) {
          int active = (p4_fx.cfx_on && p4_fx.cfx_idx == i);
          seq_send_note(15, 12 + i, active ? 127 : 1);
     }

     /* Mixer Ch1..Ch4 FX1 Assign buttons (Note 1) */
     for (int c = 0; c < 4; c++)
          seq_send_note(c, 1, (p4_fx.bfx_ch_idx == c) ? 127 : 1);

     /* Deck Select RGB LEDs (ch 15 Note 28..31) */
     prime4_send_rgb(15, 28, p4_fx.left_alt_deck  ? 127 : 0, p4_fx.left_alt_deck  ? 48 : 127, 24);
     prime4_send_rgb(15, 29, p4_fx.right_alt_deck ? 127 : 0, p4_fx.right_alt_deck ? 24 : 64,  127);
     prime4_send_rgb(15, 30, p4_fx.left_alt_deck  ? 127 : 8, p4_fx.left_alt_deck  ? 48 : 8,   16);
     prime4_send_rgb(15, 31, p4_fx.right_alt_deck ? 127 : 8, p4_fx.right_alt_deck ? 24 : 8,   32);
}

static void prime4_format_oled(int screen, char *text_out, size_t cap, int *m_start, int *m_end)
{
     switch (screen) {
     case 0: /* FX1 SELECT: Beat FX Name + slot gauge */
          snprintf(text_out, cap, "%s", k_bfx_names[p4_fx.bfx_idx]);
          *m_start = (p4_fx.bfx_idx * 120) / 14;
          *m_end = ((p4_fx.bfx_idx + 1) * 120) / 14 + 7;
          break;
     case 1: { /* FX1 PARAM: Time + bar (or TAP indicator) */
          int pct = (p4_fx.bfx_time * 100) / 127;
          snprintf(text_out, cap, p4_fx.tap_flash ? "TAP!" : "TIME %d%%", pct);
          *m_start = 0;
          *m_end = p4_fx.bfx_time;
          break;
     }
     case 2: /* FX1 FREQ: Beat FX Route (CH1..CH4 / MST / MIC) */
          snprintf(text_out, cap, "TO: %s", k_bfx_ch_names[p4_fx.bfx_ch_idx]);
          *m_start = (p4_fx.bfx_ch_idx * 127) / 6;
          *m_end = ((p4_fx.bfx_ch_idx + 1) * 127) / 6;
          break;
     case 3: /* FX1 WET/DRY: Beat Fraction + ON/OFF + Wet/Dry meter */
          snprintf(text_out, cap, "%s %s", k_beat_names[p4_fx.beat_idx], p4_fx.bfx_on ? "ON" : "OFF");
          *m_start = 0;
          *m_end = p4_fx.bfx_depth;
          break;
     case 4: /* FX2 SELECT: Sound Color FX mode (all 6 RX3 modes!) */
          if (!p4_fx.cfx_on) {
               snprintf(text_out, cap, "CFX: OFF");
               *m_start = 0;
               *m_end = 0;
          } else {
               snprintf(text_out, cap, "CFX:%s", k_cfx_names[p4_fx.cfx_idx]);
               *m_start = p4_fx.cfx_idx * 21;
               *m_end = p4_fx.cfx_idx * 21 + 21;
          }
          break;
     case 5: { /* FX2 PARAM: Left Deck Color FX knob + bipolar meter */
          int ls = g_mixer ? g_mixer->left_strip : 0;
          int cv = p4_fx.ch_color[ls & 3];
          int d = cv - 64;
          if (d >= -4 && d <= 4)
               snprintf(text_out, cap, "D%d: C%s", (ls == 2) ? 3 : 1, p4_fx.quant_on ? " Q" : "");
          else
               snprintf(text_out, cap, "D%d:%+d", (ls == 2) ? 3 : 1, d);
          *m_start = (cv < 64) ? cv : 64;
          *m_end = (cv > 64) ? cv : 64;
          if (*m_end - *m_start < 4) { *m_start = 62; *m_end = 66; }
          break;
     }
     case 6: { /* FX2 FREQ: Right Deck Color FX knob + bipolar meter */
          int rs = g_mixer ? g_mixer->right_strip : 1;
          int cv = p4_fx.ch_color[rs & 3];
          int d = cv - 64;
          if (d >= -4 && d <= 4)
               snprintf(text_out, cap, "D%d: C", (rs == 3) ? 4 : 2);
          else
               snprintf(text_out, cap, "D%d:%+d", (rs == 3) ? 4 : 2, d);
          *m_start = (cv < 64) ? cv : 64;
          *m_end = (cv > 64) ? cv : 64;
          if (*m_end - *m_start < 4) { *m_start = 62; *m_end = 66; }
          break;
     }
     case 7: /* FX2 WET/DRY: Beat FX Route + Beat + Active summary + Wet/Dry meter */
          snprintf(text_out, cap, "%s %s%s",
                   k_bfx_ch_names[p4_fx.bfx_ch_idx],
                   k_beat_names[p4_fx.beat_idx],
                   p4_fx.bfx_on ? "*" : "");
          *m_start = 0;
          *m_end = p4_fx.bfx_depth;
          break;
     default:
          text_out[0] = '\0';
          *m_start = 0;
          *m_end = 0;
          break;
     }
}

static void prime4_oled_flush(int force)
{
     if (g_profile != PROF_PRIME4 || !g_enable_oled || out_dests_n == 0)
          return;
     unsigned long long t = now_ms();

     /* Idle burn-in blanking (default 10 minutes, matches EngineX / JC11 QML) */
     if (g_oled_idle_s > 0 && p4_fx.last_midi_ms > 0 && !p4_fx.blanked) {
          if ((unsigned long long)(long long)(t - p4_fx.last_midi_ms) >=
              (unsigned long long)g_oled_idle_s * 1000ULL) {
               for (int s = 0; s < 8; s++)
                    prime4_send_fx_clear(s);
               p4_fx.blanked = 1;
               p4_fx.dirty_mask = 0;
               return;
          }
     }
     if (p4_fx.blanked)
          return;

     if (!force && p4_fx.dirty_mask == 0)
          return;
     if (!force && (unsigned long long)(long long)(t - p4_fx.last_flush_ms) < 35ULL)
          return;

     p4_fx.last_flush_ms = t;
     for (int s = 0; s < 8; s++) {
          if (!force && !(p4_fx.dirty_mask & (1u << s)))
               continue;
          char txt[24];
          int ms = 0, me = 0;
          prime4_format_oled(s, txt, sizeof(txt), &ms, &me);
          int text_changed = (strcmp(txt, p4_fx.last_text[s]) != 0);
          int meter_changed = (ms != p4_fx.last_m_start[s] || me != p4_fx.last_m_end[s]);
          if (text_changed || force) {
               prime4_send_fx_clear(s);
               prime4_send_fx_text_opts(s, txt, 0x02, 0x01, 0x00);
               snprintf(p4_fx.last_text[s], sizeof(p4_fx.last_text[s]), "%s", txt);
               meter_changed = 1; /* clear wipes meter bar too */
          }
          if (meter_changed) {
               prime4_send_fx_meter(s, ms, me);
               p4_fx.last_m_start[s] = ms;
               p4_fx.last_m_end[s] = me;
          }
          p4_fx.dirty_mask &= (uint8_t)~(1u << s);
     }
}

static void prime4_hw_init(void)
{
     if (g_profile != PROF_PRIME4 || out_dests_n == 0)
          return;

     /* Controller surface initialization (JC11_Controller_Device.qml) */
     static const uint8_t ctrl_init[] = {
          0xF0, 0x00, 0x02, 0x0B, 0x7F, 0x08, 0x60, 0x00, 0x04, 0x04, 0x01, 0x01, 0x03, 0xF7
     };
     seq_send_sysex(ctrl_init, sizeof(ctrl_init));

     if (g_enable_mixer_sysex) {
          /* JC11_Mixer_Device.qml: enable mixer LED control & normal standalone USB mode */
          static const uint8_t mix_led[] = {
               0xF0, 0x00, 0x02, 0x0B, 0x00, 0x08, 0x65, 0x00, 0x01, 0x01, 0xF7
          };
          static const uint8_t mix_usb_normal[] = {
               0xF0, 0x00, 0x02, 0x0B, 0x00, 0x08, 0x63, 0x00, 0x01, 0x00, 0xF7
          };
          static const uint8_t mix_zone[] = {
               0xF0, 0x00, 0x02, 0x0B, 0x00, 0x08, 0x64, 0x00, 0x01, 0x01, 0xF7
          };
          seq_send_sysex(mix_led, sizeof(mix_led));
          seq_send_sysex(mix_usb_normal, sizeof(mix_usb_normal));
          seq_send_sysex(mix_zone, sizeof(mix_zone));
          for (int c = 0; c < 4; c++)
               seq_send_cc(c, 0x48, c);
     }

     if (g_enable_led) {
          /* Light Split Cue & baseline FX indicators */
          seq_send_note(15, 11, 1);
          /* Deck 1 (Left, Green) and Deck 2 (Right, Blue) cues/loads */
          prime4_send_rgb(g_deck_rch[0], 1, 0, 127, 32);
          prime4_send_rgb(g_deck_rch[1], 2, 0, 64, 127);
          prime4_send_rgb(15, 28, 0, 127, 32);  /* Deck 1 select */
          prime4_send_rgb(15, 29, 0, 64, 127);  /* Deck 2 select */
          /* Dim pad baseline on both decks */
          for (int p = 15; p <= 22; p++) {
               prime4_send_rgb(g_deck_rch[0], p, 16, 48, 16);
               prime4_send_rgb(g_deck_rch[1], p, 16, 24, 48);
          }
          seq_send_note(g_deck_rch[0], 10, 1);
          seq_send_note(g_deck_rch[0], 9, 1);
          seq_send_note(g_deck_rch[1], 10, 1);
          seq_send_note(g_deck_rch[1], 9, 1);
     }

     p4_fx.last_midi_ms = now_ms();
     prime4_sync_fx_leds();
     prime4_invalidate_oleds();
     prime4_oled_flush(1);

     klog("knobshim2: Prime 4 SysEx/LED/8-OLED dynamic FX UI initialized (%d dests)\n", out_dests_n);
}

static void seq_setup(void)
{
     struct snd_seq_client_info cinfo;
     struct snd_seq_port_info pinfo;
     struct snd_seq_port_subscribe sub;
     int ver;
     int subscribed = 0;

     seq_fd = real_open(SEQ_DEV, O_RDWR | O_NONBLOCK);
     if (seq_fd < 0) {
          klog("knobshim2: open %s failed: %s\n", SEQ_DEV, strerror(errno));
          return;
     }
     if (real_ioctl(seq_fd, SNDRV_SEQ_IOCTL_PVERSION, &ver) < 0) {
          klog("knobshim2: PVERSION failed: %s\n", strerror(errno));
          real_close(seq_fd); seq_fd = -1; return;
     }
     if (real_ioctl(seq_fd, SNDRV_SEQ_IOCTL_CLIENT_ID, &seq_client) < 0) {
          klog("knobshim2: CLIENT_ID failed: %s\n", strerror(errno));
          real_close(seq_fd); seq_fd = -1; return;
     }

     memset(&cinfo, 0, sizeof(cinfo));
     cinfo.client = seq_client;
     cinfo.type = USER_CLIENT;
     snprintf(cinfo.name, sizeof(cinfo.name), "rbp-knob2");
     if (real_ioctl(seq_fd, SNDRV_SEQ_IOCTL_SET_CLIENT_INFO, &cinfo) < 0) {
          klog("knobshim2: SET_CLIENT_INFO failed: %s\n", strerror(errno));
          real_close(seq_fd); seq_fd = -1; return;
     }

     memset(&pinfo, 0, sizeof(pinfo));
     pinfo.addr.client = seq_client;
     snprintf(pinfo.name, sizeof(pinfo.name), "rbp-knob2-in");
     pinfo.capability = SNDRV_SEQ_PORT_CAP_WRITE | SNDRV_SEQ_PORT_CAP_SUBS_WRITE;
     pinfo.type = SNDRV_SEQ_PORT_TYPE_MIDI_GENERIC | SNDRV_SEQ_PORT_TYPE_APPLICATION;
     pinfo.midi_channels = 16;
     if (real_ioctl(seq_fd, SNDRV_SEQ_IOCTL_CREATE_PORT, &pinfo) < 0) {
          klog("knobshim2: CREATE_PORT in failed: %s\n", strerror(errno));
          real_close(seq_fd); seq_fd = -1; return;
     }
     seq_in_port = pinfo.addr.port;

     memset(&pinfo, 0, sizeof(pinfo));
     pinfo.addr.client = seq_client;
     snprintf(pinfo.name, sizeof(pinfo.name), "rbp-knob2-out");
     pinfo.capability = SNDRV_SEQ_PORT_CAP_READ | SNDRV_SEQ_PORT_CAP_SUBS_READ;
     pinfo.type = SNDRV_SEQ_PORT_TYPE_MIDI_GENERIC | SNDRV_SEQ_PORT_TYPE_APPLICATION;
     pinfo.midi_channels = 16;
     if (real_ioctl(seq_fd, SNDRV_SEQ_IOCTL_CREATE_PORT, &pinfo) == 0)
          seq_out_port = pinfo.addr.port;

     /* Dynamically scan ALSA sequencer clients for Denon Control Surface / Mixer ports */
     memset(&cinfo, 0, sizeof(cinfo));
     cinfo.client = -1;
     while (real_ioctl(seq_fd, SNDRV_SEQ_IOCTL_QUERY_NEXT_CLIENT, &cinfo) == 0) {
          if (cinfo.client == seq_client || cinfo.client == 0)
               continue;
          int match = is_denon_seq_name(cinfo.name) || cinfo.client == SURFACE_CLIENT;
          if (!match)
               continue;

          memset(&pinfo, 0, sizeof(pinfo));
          pinfo.addr.client = cinfo.client;
          pinfo.addr.port = -1;
          while (real_ioctl(seq_fd, SNDRV_SEQ_IOCTL_QUERY_NEXT_PORT, &pinfo) == 0) {
               if (pinfo.capability & SNDRV_SEQ_PORT_CAP_READ) {
                    memset(&sub, 0, sizeof(sub));
                    sub.sender = pinfo.addr;
                    sub.dest.client = seq_client;
                    sub.dest.port = seq_in_port;
                    sub.queue = SNDRV_SEQ_QUEUE_DIRECT;
                    if (real_ioctl(seq_fd, SNDRV_SEQ_IOCTL_SUBSCRIBE_PORT, &sub) == 0) {
                         subscribed++;
                         klog("knobshim2: subscribed %d:%d ('%s' / '%s') -> %d:%d\n",
                              pinfo.addr.client, pinfo.addr.port,
                              cinfo.name, pinfo.name, seq_client, seq_in_port);
                    }
               }
               if ((pinfo.capability & SNDRV_SEQ_PORT_CAP_WRITE) &&
                   seq_out_port >= 0 && out_dests_n < MAX_OUT_PORTS) {
                    memset(&sub, 0, sizeof(sub));
                    sub.sender.client = seq_client;
                    sub.sender.port = seq_out_port;
                    sub.dest = pinfo.addr;
                    sub.queue = SNDRV_SEQ_QUEUE_DIRECT;
                    if (real_ioctl(seq_fd, SNDRV_SEQ_IOCTL_SUBSCRIBE_PORT, &sub) == 0) {
                         out_dests[out_dests_n].client = pinfo.addr.client;
                         out_dests[out_dests_n].port = pinfo.addr.port;
                         snprintf(out_dests[out_dests_n].name,
                                  sizeof(out_dests[out_dests_n].name), "%s", cinfo.name);
                         out_dests_n++;
                    }
               }
          }
     }

     /* Fallback to legacy 16:0 if dynamic scan found nothing */
     if (subscribed == 0) {
          memset(&sub, 0, sizeof(sub));
          sub.sender.client = SURFACE_CLIENT;
          sub.sender.port = SURFACE_PORT;
          sub.dest.client = seq_client;
          sub.dest.port = seq_in_port;
          sub.queue = SNDRV_SEQ_QUEUE_DIRECT;
          if (real_ioctl(seq_fd, SNDRV_SEQ_IOCTL_SUBSCRIBE_PORT, &sub) < 0) {
               klog("knobshim2: fallback SUBSCRIBE %d:%d -> %d:%d failed: %s\n",
                    SURFACE_CLIENT, SURFACE_PORT, seq_client, seq_in_port,
                    strerror(errno));
               real_close(seq_fd); seq_fd = -1; return;
          }
          klog("knobshim2: seq fallback subscribed to %d:%d\n", SURFACE_CLIENT, SURFACE_PORT);
     }

     prime4_hw_init();
}

/* ---------- generic helpers ---------- */

static int cc_to_10bit(int v)
{
     if (v < 0) v = 0;
     if (v > 127) v = 127;
     return (v << 3) | (v >> 4);
}

static void rot_clamped(int key, int ch, int n)
{
     if (n > 16) n = 16;
     if (n < -16) n = -16;
     for (int i = 0; i < (n < 0 ? -n : n); i++)
          send_rx_key(key, OP_ROTATE, ch, (n < 0) ? -1 : 1);
}

/* ---------- per-control state ---------- */
#define NKEYS 160
static struct {
     int rch;
     int note;
     int key;
     int sch;
     int pressed;
} note_map[NKEYS];
static int note_map_n = 0;

static void add_note(int rch, int note, int key, int sch)
{
     if (note_map_n >= NKEYS) return;
     note_map[note_map_n].rch = rch;
     note_map[note_map_n].note = note;
     note_map[note_map_n].key = key;
     note_map[note_map_n].sch = sch;
     note_map[note_map_n].pressed = 0;
     note_map_n++;
}

#define NABS 64
static struct {
     int rch, cc, key, sch;
     int last;
} abs_map[NABS];
static int abs_map_n = 0;

static void add_abs(int rch, int cc, int key, int sch)
{
     if (abs_map_n >= NABS) return;
     abs_map[abs_map_n].rch = rch;
     abs_map[abs_map_n].cc = cc;
     abs_map[abs_map_n].key = key;
     abs_map[abs_map_n].sch = sch;
     abs_map[abs_map_n].last = -1;
     abs_map_n++;
}

struct jog_ctrl {
     int rch;
     int pos;
     int have_hi;
     int have_lo;
     int prev;
     int ready;
     unsigned long long last_ms;
     unsigned int vpos;
     int moving;
     float speed;
     int sch;
};
static struct jog_ctrl jog_state[2] = { {2,0,0,0,0,0,0,0,0,0.0f,1},
                                        {3,0,0,0,0,0,0,0,0,0.0f,2} };

static int jog_ppr = 128;
static int jog_rev = 0;
static int jog_idle_ms = 120;
static int jog_verbose = 0;

struct pitch_ctrl {
     int rch;
     int pos;
     int have_hi;
     int have_lo;
     int ready;
     int sch;
};
static struct pitch_ctrl pitch_state[2] = { {2,0,0,0,0,1}, {3,0,0,0,0,2} };
static int tempo_verbose = 0;

static unsigned long long now_ms(void)
{
     struct timespec ts;
     clock_gettime(CLOCK_MONOTONIC, &ts);
     return (unsigned long long)ts.tv_sec * 1000ULL +
            (unsigned long long)ts.tv_nsec / 1000000ULL;
}

static int shift_down = 0;

/* ---------- event handlers ---------- */

static int source_menu_with_usb1(void)
{
     uint32_t mode = (g_model == MODEL_XZ)
          ? *(volatile uint32_t *)0x0224e5f4
          : *(volatile uint32_t *)0x326f8b8;
     if (mode != 12)   /* browseMode != 12 (Source screen) */
          return 0;
     if (access("/media/usb1/sda1/PIONEER/rekordbox/export.pdb", F_OK) != 0)
          return 0;
     return 1;
}

static void prime4_set_bfx_route(int new_idx)
{
     if (new_idx < 0) new_idx = 0;
     if (new_idx > 5) new_idx = 5;
     p4_fx.bfx_ch_idx = new_idx;
     g_bfx_user_routed = 1;
     send_rx_key(g_keys.k_bfxch, OP_VALUE, CH_GLOBAL, g_bfx_ch_vals[new_idx]);
     prime4_mark_oled(2);
     prime4_mark_oled(7);
     prime4_sync_fx_leds();
}

static void prime4_select_cfx(int idx, int allow_toggle)
{
     if (idx < 0) idx = 0;
     if (idx > 5) idx = 5;
     if (allow_toggle && p4_fx.cfx_on && p4_fx.cfx_idx == idx) {
          int fxkey = g_cfx_keys[idx];
          send_rx_key(fxkey, OP_PRESS, 1, 0);
          send_rx_key(fxkey, OP_RELEASE, 1, 0);
          send_rx_key(fxkey, OP_PRESS, 2, 0);
          send_rx_key(fxkey, OP_RELEASE, 2, 0);
          p4_fx.cfx_on = 0;
     } else {
          int fxkey = g_cfx_keys[idx];
          send_rx_key(fxkey, OP_PRESS, 1, 0);
          send_rx_key(fxkey, OP_RELEASE, 1, 0);
          send_rx_key(fxkey, OP_PRESS, 2, 0);
          send_rx_key(fxkey, OP_RELEASE, 2, 0);
          p4_fx.cfx_idx = idx;
          p4_fx.cfx_on = 1;
     }
     if (g_mixer) {
          g_mixer->cfx_idx = (uint8_t)p4_fx.cfx_idx;
          g_mixer->cfx_on = (uint8_t)p4_fx.cfx_on;
          g_mixer->seq++;
     }
     prime4_mark_oled(4);
     prime4_sync_fx_leds();
}

static void update_mixer_note(int ch, int note, int on)
{
     if (!g_mixer) return;
     if (ch == 15 && note == 11 && on) {
          g_mixer->split_cue = !g_mixer->split_cue;
          g_mixer->seq++;
          if (g_profile == PROF_PRIME4 && g_enable_led)
               seq_send_note(15, 11, g_mixer->split_cue ? 127 : 1);
          return;
     }
     if (ch >= 0 && ch < 4) {
          if (note == 13 && on) {
               g_mixer->pfl[ch] = !g_mixer->pfl[ch];
               g_mixer->seq++;
               if (g_profile == PROF_PRIME4 && g_enable_led)
                    seq_send_note(ch, 13, g_mixer->pfl[ch] ? 127 : 1);
          } else if (note == 15 && on) {
               uint8_t cur = g_mixer->xf_assign[ch];
               g_mixer->xf_assign[ch] = (cur == 1) ? 0 : (cur == 0 ? 2 : 1);
               g_mixer->seq++;
               if (g_profile == PROF_PRIME4 && g_enable_led)
                    seq_send_note(ch, 15, g_mixer->xf_assign[ch] ? 127 : 1);
          }
     }
}

static void update_mixer_cc(int ch, int cc, int val)
{
     if (!g_mixer) return;
     uint8_t u7 = (uint8_t)((val < 0) ? 0 : (val > 127 ? 127 : val));
     if (ch == 15) {
          if (cc == 14) { g_mixer->xfader = u7; g_mixer->seq++; }
          else if ((g_profile == PROF_PRIME4 && cc == 9) ||
                   (g_profile == PROF_PRIMEGO && cc == 12)) {
               g_mixer->cue_mix = u7; g_mixer->seq++;
          } else if ((g_profile == PROF_PRIME4 && cc == 10) ||
                     (g_profile == PROF_PRIMEGO && cc == 13)) {
               g_mixer->cue_gain = u7; g_mixer->seq++;
          }
          return;
     }
     if (ch >= 0 && ch < 4) {
          switch (cc) {
          case 3:  g_mixer->trim[ch] = u7;  g_mixer->seq++; break;
          case 4:  g_mixer->eq_h[ch] = u7;  g_mixer->seq++; break;
          case 6:  g_mixer->eq_m[ch] = u7;  g_mixer->seq++; break;
          case 8:  g_mixer->eq_l[ch] = u7;  g_mixer->seq++; break;
          case 11: g_mixer->color[ch] = u7; g_mixer->seq++; break;
          case 14: g_mixer->fader[ch] = u7; g_mixer->seq++; break;
          default: break;
          }
     }
}

static void handle_note(int ch, int note, int on)
{
     if ((ch == 15 && note == 8) ||
         (g_profile == PROF_PRIME4 && (ch == g_deck_rch[0] || ch == g_deck_rch[1]) && note == 28))
          shift_down = on;

     update_mixer_note(ch, note, on);

     if (ch == 15 && (note == 4 || note == 6)) {
          if (source_menu_with_usb1()) {
               send_rx_key(g_keys.k_usb1, on ? OP_PRESS : OP_RELEASE, CH_BROWSE_SIDE, 0);
               if (verbose)
                    klog("knobshim2: ch15 note%d %s -> USB1 select 0x%04x\n",
                         note, on ? "on" : "off", g_keys.k_usb1);
               return;
          }
     }

     /* Prime 4 Deck Select (ch 15 Note 28..31 or deck ch 4/5 Note 31) */
     if (g_profile == PROF_PRIME4 &&
         ((ch == 15 && note >= 28 && note <= 31) ||
          ((ch == g_deck_rch[0] || ch == g_deck_rch[1]) && note == 31))) {
          if (on) {
               int is_right = (ch == 15) ? (note == 29 || note == 31) : (ch == g_deck_rch[1]);
               int want_alt = (ch == 15) ? (note >= 30) : (is_right ? !p4_fx.right_alt_deck : !p4_fx.left_alt_deck);
               if (!is_right) {
                    p4_fx.left_alt_deck = want_alt;
                    if (g_mixer) { g_mixer->left_strip = want_alt ? 2 : 0; g_mixer->seq++; }
                    if (g_keys.k_deckselect) {
                         send_rx_key(g_keys.k_deckselect, OP_PRESS, 1, 0);
                         send_rx_key(g_keys.k_deckselect, OP_RELEASE, 1, 0);
                    }
                    prime4_mark_oled(5);
               } else {
                    p4_fx.right_alt_deck = want_alt;
                    if (g_mixer) { g_mixer->right_strip = want_alt ? 3 : 1; g_mixer->seq++; }
                    if (g_keys.k_deckselect) {
                         send_rx_key(g_keys.k_deckselect, OP_PRESS, 2, 0);
                         send_rx_key(g_keys.k_deckselect, OP_RELEASE, 2, 0);
                    }
                    prime4_mark_oled(6);
               }
               prime4_sync_fx_leds();
               klog("knobshim2: DeckSelect side=%s alt=%d\n", is_right ? "R" : "L", want_alt);
          }
          return;
     }

     /* Prime 4 global Sweep FX buttons (ch 15 notes 12..15) apply to both channels */
     if (g_profile == PROF_PRIME4 && ch == 15 && note >= 12 && note <= 15) {
          if (on) {
               prime4_select_cfx(note - 12, 1);
               if (verbose)
                    klog("knobshim2: Prime4 global SweepFX note%d -> idx=%d on=%d\n",
                         note, p4_fx.cfx_idx, p4_fx.cfx_on);
          }
          return;
     }

     /* Prime 4 Mixer Ch1..Ch4 FX1 Assign buttons (ch 0..3 Note 1) route Beat FX */
     if (g_profile == PROF_PRIME4 && note == 1 && ch >= 0 && ch <= 3) {
          if (on) {
               int target = ch;
               prime4_set_bfx_route((p4_fx.bfx_ch_idx == target) ? 4 : target);
          }
          return;
     }

     /* Prime 4 FX1 (ch 6) & FX2 (ch 7) enhanced controls */
     if (g_profile == PROF_PRIME4 && (ch == 6 || ch == 7)) {
          if (note == 6) {
               if (ch == 6) {
                    send_rx_key(g_keys.k_bfx, on ? OP_PRESS : OP_RELEASE, CH_GLOBAL, 0);
                    if (on) {
                         p4_fx.bfx_on = !p4_fx.bfx_on;
                         prime4_mark_oled(3);
                         prime4_mark_oled(7);
                         prime4_sync_fx_leds();
                    }
               } else if (on) {
                    prime4_select_cfx(p4_fx.cfx_idx, 1);
               }
               return;
          }
          if (note == 7) {
               if (ch == 6) {
                    send_rx_key(g_keys.k_tap, on ? OP_PRESS : OP_RELEASE, CH_GLOBAL, 0);
                    p4_fx.tap_flash = on ? 1 : 0;
                    prime4_mark_oled(1);
                    prime4_sync_fx_leds();
               } else {
                    send_rx_key(g_keys.k_effectquant, on ? OP_PRESS : OP_RELEASE, CH_GLOBAL, 0);
                    if (on) {
                         p4_fx.quant_on = !p4_fx.quant_on;
                         prime4_mark_oled(5);
                         prime4_sync_fx_leds();
                    }
               }
               return;
          }
          if (note == 8 && on) {
               if (ch == 6) {
                    p4_fx.bfx_time = 64;
                    prime4_set_bfx_route(4);
                    prime4_mark_oled(1);
               } else {
                    prime4_select_cfx(0, 0);
               }
               return;
          }
          if (note == 9 || note == 10) {
               int dir = (note == 10) ? 1 : -1;
               if (!shift_down)
                    send_rx_key((dir > 0) ? g_keys.k_beatnext : g_keys.k_beatprev,
                                on ? OP_PRESS : OP_RELEASE, CH_GLOBAL, 0);
               if (on) {
                    int nb = p4_fx.beat_idx + dir;
                    if (nb < 0) nb = 0;
                    if (nb > 8) nb = 8;
                    p4_fx.beat_idx = nb;
                    prime4_mark_oled(3);
                    prime4_mark_oled(7);
                    prime4_sync_fx_leds();
               }
               return;
          }
     }

     for (int i = 0; i < note_map_n; i++) {
          if (note_map[i].rch == ch && note_map[i].note == note) {
               if (note_map[i].key == 0) {
                    if (verbose)
                         klog("knobshim2: ch%d note%d (mixer-only)\n", ch, note);
                    return;
               }
               int key = note_map[i].key;
               int *p = &note_map[i].pressed;
               if (on && !*p) {
                    *p = 1;
                    send_rx_key(key, OP_PRESS, note_map[i].sch, 0);
                    if (g_profile == PROF_PRIME4 && g_enable_led &&
                        (key == g_keys.k_play || key == g_keys.k_cue ||
                         key == g_keys.k_sync || key == g_keys.k_bfx)) {
                         seq_send_note(ch, note, 127);
                    }
                    if (verbose || key == g_keys.k_filter || key == g_keys.k_sweep ||
                        key == g_keys.k_bfx || key == g_keys.k_beatprev || key == g_keys.k_beatnext)
                         klog("knobshim2: ch%d note%d -> 0x%04x press (sch%d)\n",
                              ch, note, key, note_map[i].sch);
               } else if (!on && *p) {
                    *p = 0;
                    send_rx_key(key, OP_RELEASE, note_map[i].sch, 0);
                    if (verbose || key == g_keys.k_filter || key == g_keys.k_sweep ||
                        key == g_keys.k_bfx || key == g_keys.k_beatprev || key == g_keys.k_beatnext)
                         klog("knobshim2: ch%d note%d -> 0x%04x release (sch%d)\n",
                              ch, note, key, note_map[i].sch);
               }
               return;
          }
     }
     if (verbose)
          klog("knobshim2: unmapped ch%d note%d %s\n", ch, note, on ? "on" : "off");
}

static void handle_cc_abs(int ch, int cc, int val)
{
     update_mixer_cc(ch, cc, val);

     /* Prime 4 FX1 (ch 6) & FX2 (ch 7) relative encoders: CC1 Select, CC2 Time, CC3 Route */
     if (g_profile == PROF_PRIME4 && (ch == 6 || ch == 7) && (cc >= 1 && cc <= 3)) {
          int delta = (val >= 64) ? (val - 128) : val;
          if (delta == 0)
               return;
          int step = (delta > 0) ? 1 : -1;
          if (cc == 1) {
               if (ch == 6) {
                    if (!shift_down)
                         rot_clamped(g_keys.k_bfxtype, CH_GLOBAL, step);
                    p4_fx.bfx_idx = (p4_fx.bfx_idx + step + 14) % 14;
                    prime4_mark_oled(0);
               } else {
                    int next_cfx = (p4_fx.cfx_idx + step + 6) % 6;
                    prime4_select_cfx(next_cfx, 0);
               }
          } else if (cc == 2) {
               rot_clamped(g_keys.k_time, CH_GLOBAL, delta);
               int nt = p4_fx.bfx_time + delta * 4;
               if (nt < 0) nt = 0;
               if (nt > 127) nt = 127;
               p4_fx.bfx_time = nt;
               prime4_mark_oled(1);
          } else {
               prime4_set_bfx_route(p4_fx.bfx_ch_idx + step);
          }
          if (verbose)
               klog("knobshim2: Prime4 FX ch%d cc%d delta=%d\n", ch, cc, delta);
          return;
     }

     for (int i = 0; i < abs_map_n; i++) {
          if (abs_map[i].rch == ch && abs_map[i].cc == cc) {
               int v = cc_to_10bit(val);
               if (v != abs_map[i].last) {
                    abs_map[i].last = v;
                    float fval = (float)v / 1023.0f;
                    int op = (abs_map[i].key == g_keys.k_color || abs_map[i].key == g_keys.k_depth) ? OP_VALUE : OP_ROTATE;
                    send_rx_key_f(abs_map[i].key, op, abs_map[i].sch, v, fval);
                    if (g_profile == PROF_PRIME4) {
                         if (abs_map[i].key == g_keys.k_depth) {
                              p4_fx.bfx_depth = (val < 0) ? 0 : (val > 127 ? 127 : val);
                              prime4_mark_oled(3);
                              prime4_mark_oled(7);
                         } else if (abs_map[i].key == g_keys.k_color &&
                                    ch >= 0 && ch < 4) {
                              p4_fx.ch_color[ch] = (val < 0) ? 0 : (val > 127 ? 127 : val);
                              prime4_mark_oled((ch & 1) ? 6 : 5);
                         }
                    }
                    if (verbose || (abs_map[i].key == g_keys.k_color && tempo_verbose) || abs_map[i].key == g_keys.k_depth)
                         klog("knobshim2: ch%d cc%d -> 0x%04x val=%d f=%.3f (sch%d)\n",
                              ch, cc, abs_map[i].key, v, (double)fval, abs_map[i].sch);
               }
               return;
          }
     }
     if (verbose)
          klog("knobshim2: unmapped ch%d cc%d val=%d\n", ch, cc, val);
}

static void handle_knob_pos(int v)
{
     if (v < 0 || v > 127)
          return;
     int delta = (v >= 64) ? (v - 128) : v;
     if (delta == 0)
          return;
     rot_clamped(g_keys.k_selector, CH_BROWSE_SIDE, delta * knob_scale);
     if (verbose)
          klog("knobshim2: browse knob v=%d delta=%d\n", v, delta);
}

static void handle_jog(int ch, int cc, int val)
{
     int idx = -1;
     for (int i = 0; i < 2; i++)
          if (jog_state[i].rch == ch) { idx = i; break; }
     if (idx < 0)
          return;
     struct jog_ctrl *s = &jog_state[idx];
     if (cc == 0x37) {
          s->have_hi = 1;
          s->pos = (s->pos & 0x7f) | (val << 7);
     } else if (cc == 0x4D) {
          s->have_lo = 1;
          s->pos = (s->pos & 0x3f80) | val;
     } else {
          return;
     }
     if (!s->have_hi || !s->have_lo)
          return;
     int pos = s->pos;
     s->have_hi = s->have_lo = 0;
     if (!s->ready) {
          s->ready = 1;
          s->prev = pos;
          s->last_ms = now_ms();
          return;
     }
     int d = pos - s->prev;
     s->prev = pos;
     if (d > 8192) d -= 16384;
     if (d < -8192) d += 16384;
     if (d == 0) {
          s->last_ms = now_ms();
          return;
     }
     unsigned long long t = now_ms();
     float dt = (float)(long long)(t - s->last_ms) / 1000.0f;
     s->last_ms = t;
     if (dt < 0.0005f) dt = 0.0005f;
     if (jog_rev)
          d = -d;
     int dp = d * jog_scale;
     if (dp > 4096) dp = 4096;
     if (dp < -4096) dp = -4096;
     s->vpos = (unsigned int)(s->vpos + (unsigned int)dp) & 0xFFFFu;
     float speed = (float)dp / (float)(jog_ppr * jog_scale) / dt;
     if (speed > 8.0f) speed = 8.0f;
     if (speed < -8.0f) speed = -8.0f;
     s->moving = 1;
     s->speed = speed;
     send_rx_key_fl(g_keys.k_jog_rot, OP_ROTATE, s->sch, 0, speed, (long)s->vpos);
     if (jog_verbose)
          klog("knobshim2: jog ch%d delta=%d speed=%.2f pos=%u (sch%d)\n",
               ch, d, (double)speed, s->vpos, s->sch);
}

static void *jog_idle_thread(void *arg)
{
     (void)arg;
     for (;;) {
          usleep(30000);
          unsigned long long t = now_ms();
          for (int i = 0; i < 2; i++) {
               struct jog_ctrl *s = &jog_state[i];
               if (!s->ready || !s->moving)
                    continue;
               if ((unsigned long long)(long long)(t - s->last_ms) <
                   (unsigned long long)jog_idle_ms)
                    continue;
               s->moving = 0;
               s->speed = 0.0f;
               send_rx_key_fl(g_keys.k_jog_rot, OP_ROTATE, s->sch, 0, 0.0f, (long)s->vpos);
               if (jog_verbose)
                    klog("knobshim2: jog ch%d idle -> speed 0\n", s->rch);
          }
     }
     return NULL;
}

static int tempo_rev = 0;

static void handle_pitch(int ch, int cc, int val)
{
     int idx = -1;
     for (int i = 0; i < 2; i++)
          if (pitch_state[i].rch == ch) { idx = i; break; }
     if (idx < 0)
          return;
     struct pitch_ctrl *s = &pitch_state[idx];
     if (cc == 0x1F) {
          s->have_hi = 1;
          s->pos = (s->pos & 0x7f) | (val << 7);
     } else if (cc == 0x4B) {
          s->have_lo = 1;
          s->pos = (s->pos & 0x3f80) | val;
     } else {
          return;
     }
     if (!s->ready) {
          if (s->have_hi && s->have_lo)
               s->ready = 1;
          else
               return;
     }
     if (cc != 0x4B)
          return;

     int pos = s->pos;
     if (pos < 0) pos = 0;
     if (pos > 0x3FFF) pos = 0x3FFF;

     float norm = ((float)0x2000 - (float)pos) / 8192.0f;
     if (norm > 1.0f) norm = 1.0f;
     if (norm < -1.0f) norm = -1.0f;
     if (tempo_rev)
          norm = -norm;

     int sch = s->sch;
     int v10 = (int)((norm + 1.0f) * 511.5f);
     if (v10 < 0) v10 = 0;
     if (v10 > 1023) v10 = 1023;

     send_rx_key_fl(g_keys.k_tempo_slider, OP_VALUE, sch, (long)v10, norm, (long)pos);
     if (tempo_verbose)
          klog("knobshim2: pitch ch%d (deck %d) pos=%d -> tempo norm=%.3f v10=0x%03x\n",
               ch, sch, pos, (double)norm, v10);
}

static void handle_event(const struct snd_seq_event *ev)
{
     if (!get_key_manager())
          return;
     if (g_profile == PROF_PRIME4) {
          p4_fx.last_midi_ms = now_ms();
          if (p4_fx.blanked) {
               p4_fx.blanked = 0;
               prime4_invalidate_oleds();
               prime4_oled_flush(1);
          }
     }
     switch (ev->type) {
     case SNDRV_SEQ_EVENT_CONTROLLER: {
          int ch = ev->data.control.channel;
          int cc = ev->data.control.param;
          int val = ev->data.control.value;
          if (ch == 15 && cc == 5)
               handle_knob_pos(val);
          else if (cc == 0x37 || cc == 0x4D)
               handle_jog(ch, cc, val);
          else if (cc == 0x1F || cc == 0x4B)
               handle_pitch(ch, cc, val);
          else
               handle_cc_abs(ch, cc, val);
          break;
     }
     case SNDRV_SEQ_EVENT_NOTEON: {
          int on = ev->data.note.velocity > 0;
          handle_note(ev->data.note.channel, ev->data.note.note, on);
          break;
     }
     case SNDRV_SEQ_EVENT_NOTEOFF:
          handle_note(ev->data.note.channel, ev->data.note.note, 0);
          break;
     default:
          break;
     }
}

static void *bfx_init_thread(void *arg)
{
     (void)arg;
     for (int i = 0; i < 6; i++) {
          usleep(500000);
          if (g_bfx_user_routed)
               break;
          send_rx_key(g_keys.k_bfxch, OP_VALUE, CH_GLOBAL, g_keys.bfx_ch_master);
     }
     klog("knobshim2: Beat FX Channel master enforcement complete\n");
     return NULL;
}

static void init_model_tables(void)
{
     g_cfx_keys[0] = g_keys.k_filter;
     g_cfx_keys[1] = g_keys.k_dubecho;
     g_cfx_keys[2] = g_keys.k_sweep;
     g_cfx_keys[3] = g_keys.k_noise;
     g_cfx_keys[4] = g_keys.k_space;
     g_cfx_keys[5] = g_keys.k_crush;

     if (g_model == MODEL_XZ) {
          /* XDJ-XZ BeatFxCh enum: CH1=3, CH2=0, CH3=1, CH4=2, MST=6, MIC=4 */
          g_bfx_ch_vals[0] = 3;
          g_bfx_ch_vals[1] = 0;
          g_bfx_ch_vals[2] = 1;
          g_bfx_ch_vals[3] = 2;
          g_bfx_ch_vals[4] = 6;
          g_bfx_ch_vals[5] = 4;
     } else {
          g_bfx_ch_vals[0] = 0;
          g_bfx_ch_vals[1] = 1;
          g_bfx_ch_vals[2] = 0;
          g_bfx_ch_vals[3] = 1;
          g_bfx_ch_vals[4] = 5;
          g_bfx_ch_vals[5] = 2;
     }
}

static void init_shared_mixer(void)
{
     int mfd = real_open(PRIMEBOX_MIXER_PATH, O_RDWR | O_CREAT);
     if (mfd >= 0) {
          (void)chmod(PRIMEBOX_MIXER_PATH, 0666);
          if (ftruncate(mfd, 4096) == 0) {
               void *p = mmap(NULL, 4096, PROT_READ | PROT_WRITE, MAP_SHARED, mfd, 0);
               if (p && p != MAP_FAILED) {
                    g_mixer = (struct primebox_mixer_state *)p;
                    primebox_mixer_init_defaults(g_mixer);
                    real_close(mfd);
                    return;
               }
          }
          real_close(mfd);
     }
     primebox_mixer_init_defaults(&g_mixer_local);
     g_mixer = &g_mixer_local;
}

static void build_maps(void)
{
     init_model_tables();

     /* Sync jog & pitch state receive channels with active hardware profile */
     for (int d = 0; d < 2; d++) {
          jog_state[d].rch = g_deck_rch[d];
          jog_state[d].sch = 1 + d;
          pitch_state[d].rch = g_deck_rch[d];
          pitch_state[d].sch = 1 + d;
     }

     /* ---- global (ch 15) ---- */
     add_note(15, 3,  g_keys.k_back, CH_BROWSE_SIDE);
     add_note(15, 4,  g_keys.k_source, CH_BROWSE_SIDE);
     add_note(15, 5,  g_keys.k_link, CH_BROWSE_SIDE);
     add_note(15, 6,  g_keys.k_selector, CH_BROWSE_SIDE);
     add_note(15, 7,  g_keys.k_browse, CH_GLOBAL);
     add_note(15, 8,  g_keys.k_taglist, CH_GLOBAL);
     add_note(15, 19, g_keys.k_info, CH_GLOBAL);
     add_note(15, 20, g_keys.k_menu, CH_GLOBAL);
     add_note(15, 1,  g_keys.k_load, 1);
     add_note(15, 2,  g_keys.k_load, 2);
     add_abs(15, 14, g_keys.k_xfader, CH_GLOBAL);

     if (g_profile == PROF_PRIME4) {
          add_abs(15, 9,  g_keys.k_hpmix, CH_GLOBAL);     /* JC11 Cue Mix (0xBF 0x09) */
          add_abs(15, 10, g_keys.k_hplevel, CH_GLOBAL);   /* JC11 Headphone Gain (0xBF 0x0A) */
          add_note(15, 11, g_keys.k_mastercue, CH_GLOBAL);/* JC11 Split Cue */
     } else {
          add_abs(15, 12, g_keys.k_hpmix, CH_GLOBAL);     /* JP11 Cue Mix */
          add_abs(15, 13, g_keys.k_hplevel, CH_GLOBAL);   /* JP11 Cue Gain */
     }

     /* ---- decks (Prime GO: 2/3, Prime 4: 4/5 -> deck 1/2) ---- */
     for (int d = 0; d < 2; d++) {
          int rch = g_deck_rch[d];
          int sch = 1 + d;
          if (g_profile == PROF_PRIME4) {
               add_note(rch, 1,  g_keys.k_rev, sch);         /* Censor -> Reverse */
               if (g_keys.k_trrev) add_note(rch, 4, g_keys.k_trrev, sch); /* Track < */
               if (g_keys.k_trfwd) add_note(rch, 5, g_keys.k_trfwd, sch); /* Track > */
               if (g_keys.k_callrev) add_note(rch, 6, g_keys.k_callrev, sch); /* Search/Beat < */
               if (g_keys.k_callfwd) add_note(rch, 7, g_keys.k_callfwd, sch); /* Search/Beat > */
               add_note(rch, 14, g_keys.k_beatjump, sch);    /* Slicer mode -> BeatJump */
               add_note(rch, 28, g_keys.k_shift, sch);       /* Shift */
               add_note(rch, 34, g_keys.k_mt, sch);          /* Dedicated Key Lock */
               add_note(rch, 36, g_keys.k_slip, sch);        /* Slip mode */
               add_note(rch, 37, g_keys.k_loopin, sch);      /* Loop In */
               add_note(rch, 38, g_keys.k_loopout, sch);     /* Loop Out */
               add_note(rch, 30, g_keys.k_master, sch);      /* Pitch Bend + / Master */
          } else {
               add_note(rch, (d == 0) ? 1 : 2, g_keys.k_load, sch);
               add_note(rch, 30, g_keys.k_mt, sch);
          }
          add_note(rch, 8,  g_keys.k_sync, sch);
          add_note(rch, 9,  g_keys.k_cue, sch);
          add_note(rch, 10, g_keys.k_play, sch);
          add_note(rch, 11, g_keys.k_hotcue, sch);
          add_note(rch, 12, g_keys.k_aloop, sch);
          add_note(rch, 13, g_keys.k_sliploop, sch);
          for (int p = 0; p < 8; p++)
               add_note(rch, 15 + p, g_keys.k_pad1 + p, sch);
          add_note(rch, 29, g_keys.k_tempo_range, sch);
          add_note(rch, 33, g_keys.k_jog_touch, sch);
          add_note(rch, 35, g_keys.k_vinyl, sch);
          add_note(rch, 39, g_keys.k_aloop, sch);
          add_abs(rch, 32, g_keys.k_aloop, sch);
     }

     /* ---- mixer channels (Prime GO: 0/1, Prime 4: all 4 strips ch 0..3) ---- */
     int max_m = (g_profile == PROF_PRIME4) ? 4 : 2;
     for (int m = 0; m < max_m; m++) {
          int rch = (m < 2) ? g_mixer_rch[m] : m;
          int sch = (g_model == MODEL_XZ) ? (1 + m) : ((m & 1) + 1);
          add_abs(rch, 3,  g_keys.k_trim, sch);
          add_abs(rch, 4,  g_keys.k_eqh, sch);
          add_abs(rch, 6,  g_keys.k_eqm, sch);
          add_abs(rch, 8,  g_keys.k_eql, sch);
          add_abs(rch, 14, g_keys.k_fader, sch);
          add_abs(rch, 11, g_keys.k_color, sch);
          add_note(rch, 13, 0, sch); /* PFL (handled in update_mixer_note) */
          if (g_profile == PROF_PRIMEGO) {
               add_note(rch, 14, g_keys.k_filter, sch);
               add_note(rch, 15, g_keys.k_sweep, sch);
          }
     }

     /* ---- FX ---- */
     if (g_profile == PROF_PRIME4) {
          add_abs(6, 4, g_keys.k_depth, CH_GLOBAL);
          add_abs(7, 4, g_keys.k_depth, CH_GLOBAL);
     } else {
          add_note(4, 6,  g_keys.k_bfx, CH_GLOBAL);
          add_abs(4, 4,   g_keys.k_depth, CH_GLOBAL);
          add_note(4, 11, g_keys.k_beatprev, CH_GLOBAL);
          add_note(4, 12, g_keys.k_beatnext, CH_GLOBAL);
          add_note(4, 7,  g_keys.k_bfxtype, CH_GLOBAL);
          add_note(4, 8,  g_keys.k_tap, CH_GLOBAL);
          add_abs(4, 34,  g_keys.k_time, CH_GLOBAL);
     }
}

static void *midi_thread(void *arg)
{
     struct snd_seq_event ev;
     const char *s;
     (void)arg;

     if (!is_rbp_process())
          return NULL;

     detect_target_model();
     detect_device_profile();
     init_shared_mixer();

     s = getenv("KNOB_SCALE");
     if (s) knob_scale = atoi(s);
     if (knob_scale < 1) knob_scale = 1;
     s = getenv("JOG_SCALE");
     if (s) jog_scale = atoi(s);
     if (jog_scale < 1) jog_scale = 1;
     jog_ppr = (g_profile == PROF_PRIME4) ? 512 : 128;
     s = getenv("JOG_PPR");
     if (s) jog_ppr = atoi(s);
     if (jog_ppr < 1) jog_ppr = 1;
     jog_rev = getenv("JOG_REV") != NULL;
     s = getenv("JOG_IDLE_MS");
     if (s) jog_idle_ms = atoi(s);
     if (jog_idle_ms < 10) jog_idle_ms = 10;
     jog_verbose = getenv("JOG_VERBOSE") != NULL;
     tempo_verbose = getenv("TEMPO_VERBOSE") != NULL;
     tempo_rev = getenv("TEMPO_REV") != NULL;
     verbose = getenv("KNOB_VERBOSE") != NULL;

     build_maps();
     klog("knobshim2: thread started (model=%s, maps: %d notes, %d abs knobs)\n",
          g_model == MODEL_XZ ? "xz" : "rx3", note_map_n, abs_map_n);

     for (int i = 0; i < 300; i++) {
          if (get_key_manager())
               break;
          usleep(100000);
     }
     if (!get_key_manager()) {
          klog("knobshim2: KeyManager never became ready\n");
          return NULL;
     }
     klog("knobshim2: KeyManager ready, opening sequencer...\n");

     if (g_model == MODEL_RX3) {
          *(volatile uint32_t *)0x01149f50 = 0x01149f08; /* Input 0 -> Player 0 */
          *(volatile uint32_t *)0x01149f54 = 0x01149f10; /* Input 1 -> Player 1 */
          klog("knobshim2: routed RX3 Mixer Ch1 -> Deck1, Ch2 -> Deck2\n");
     }

     send_rx_key(g_keys.k_filter, OP_PRESS, 1, 0);
     send_rx_key(g_keys.k_filter, OP_RELEASE, 1, 0);
     send_rx_key(g_keys.k_filter, OP_PRESS, 2, 0);
     send_rx_key(g_keys.k_filter, OP_RELEASE, 2, 0);
     send_rx_key_f(g_keys.k_color, OP_VALUE, 1, 512, 0.5f);
     send_rx_key_f(g_keys.k_color, OP_VALUE, 2, 512, 0.5f);
     klog("knobshim2: Sound Color FX initialized to Filter on Ch1 & Ch2\n");

     send_rx_key(g_keys.k_bfxch, OP_VALUE, CH_GLOBAL, g_keys.bfx_ch_master);
     klog("knobshim2: Beat FX Channel set to MASTER (%d)\n", g_keys.bfx_ch_master);

     pthread_t bfx_tid;
     pthread_create(&bfx_tid, NULL, bfx_init_thread, NULL);
     pthread_detach(bfx_tid);

     seq_setup();
     if (seq_fd < 0) {
          klog("knobshim2: sequencer setup failed, giving up\n");
          return NULL;
     }
     klog("knobshim2: reading sequencer events\n");

     for (;;) {
          struct pollfd pfd;
          pfd.fd = seq_fd;
          pfd.events = POLLIN;
          int pr = poll(&pfd, 1, (g_profile == PROF_PRIME4 && g_enable_oled) ? 40 : 1000);
          if (pr > 0) {
               int batch = 0;
               while (batch < 32) {
                    ssize_t n = real_read(seq_fd, &ev, sizeof(ev));
                    if (n == (ssize_t)sizeof(ev)) {
                         handle_event(&ev);
                         batch++;
                    } else {
                         break;
                    }
               }
          }
          if (g_profile == PROF_PRIME4 && g_enable_oled)
               prime4_oled_flush(0);
     }
     return NULL;
}

void _ZN3uif13IPowerManager23notifyPermissionChangedEv(void *this) { (void)this; }
void _ZN3uif13IPowerManager23notifyPreparedToStandbyEi(void *this, int a) { (void)this; (void)a; }
void _ZN3uif13IPowerManager21notifyAutoStandbyTimeEii(void *this, int a, int b) { (void)this; (void)a; (void)b; }
void _ZN3uif13IPowerManager22notifyScreenSaverModeEb(void *this, int a) { (void)this; (void)a; }
void _ZN3uif13IPowerManager12regPermitterEPNS_21IAutoStandbyPermitterE(void *this, void *a) { (void)this; (void)a; }
void _ZN3uif13IPowerManager15removePermitterEPNS_21IAutoStandbyPermitterE(void *this, void *a) { (void)this; (void)a; }
void _ZN3uif13IPowerManager12reqStandbyOnEv(void *this) { (void)this; }
void _ZN3uif13IPowerManager16prepareToStandyEv(void *this) { (void)this; }

static void *usb_auto_thread(void *arg)
{
     (void)arg;
     int last_mounted = 0;
     for (;;) {
          usleep(150000);
          if (!get_key_manager())
               continue;

          int mounted = access("/media/usb1/sda1/PIONEER/rekordbox/export.pdb", F_OK) == 0;
          if (g_model == MODEL_XZ) {
               volatile uint32_t *p_mode = (volatile uint32_t *)0x0224e5f4;
               volatile uint32_t *p_dev  = (volatile uint32_t *)0x0224e5f8;
               if (mounted && (!last_mounted || (*p_mode == 12 && *p_dev == 0))) {
                    send_rx_key(g_keys.k_usb1, OP_PRESS, CH_BROWSE_SIDE, 0);
                    send_rx_key(g_keys.k_usb1, OP_RELEASE, CH_BROWSE_SIDE, 0);
                    klog("knobshim2: XZ USB1 detected -> sent K_USB1\n");
               }
               last_mounted = mounted;
               continue;
          }

          if (mounted) {
               volatile uint32_t *p_det_usb1 = (volatile uint32_t *)0x03256888;
               volatile uint32_t *p_det_usb2 = (volatile uint32_t *)0x03256944;
               volatile uint32_t *p_media    = (volatile uint32_t *)0x326f8b4;
               volatile uint32_t *p_mode     = (volatile uint32_t *)0x326f8b8;
               volatile uint32_t *p_dev      = (volatile uint32_t *)0x326f8bc;
               volatile uint32_t *p_refresh  = (volatile uint32_t *)0x326e128;

               if (*p_det_usb2 != 0) {
                    *p_det_usb2 = 0;
                    *p_refresh = 1;
               }

               if (*p_det_usb1 == 2) {
                    if (*p_media != 2) {
                         *p_media = 2;
                         *p_refresh = 1;
                    }
                    volatile uint32_t *p_caution = (volatile uint32_t *)0x05a191fc;
                    if (*p_caution != 0) {
                         *p_caution = 0;
                    }
               }

               if (!last_mounted) {
                    *p_det_usb1 = 2;
                    *p_det_usb2 = 0;
                    *p_media = 2;
                    *p_dev = 3;
                    *p_refresh = 1;
                    klog("knobshim2: USB1 detected -> registered (dev=3)\n");
               } else if (*p_mode == 12 && *p_dev == 0) {
                    *p_media = 2;
                    *p_dev = 3;
                    *p_refresh = 1;
               }
          } else if (last_mounted) {
               *(volatile uint32_t *)0x03256888 = 0;
               *(volatile uint32_t *)0x03256944 = 0;
               *(volatile uint32_t *)0x326f8b4 = 0;
               *(volatile uint32_t *)0x326e128 = 1;
               klog("knobshim2: USB removed\n");
          }
          last_mounted = mounted;
     }
     return NULL;
}

__attribute__((constructor))
static void knobshim2_init(void)
{
     pthread_t tid;
     if (pthread_create(&tid, NULL, midi_thread, NULL) == 0)
          pthread_detach(tid);
     if (pthread_create(&tid, NULL, jog_idle_thread, NULL) == 0)
          pthread_detach(tid);
     if (pthread_create(&tid, NULL, usb_auto_thread, NULL) == 0)
          pthread_detach(tid);
}
