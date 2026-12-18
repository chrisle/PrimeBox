#ifndef PRIMEBOX_MIXER_H
#define PRIMEBOX_MIXER_H

#include <stdint.h>

#define PRIMEBOX_MIXER_PATH  "/tmp/.primebox_mixer"
#define PRIMEBOX_MIXER_MAGIC 0x50424D31u /* "PBM1" */

/* Shared software-mixer state written by knobshim2.so and read by audioshim.so
 * when mixing XDJ-XZ's 2 raw stereo deck streams onto Prime 4 / Prime GO ALSA. */
struct primebox_mixer_state {
     uint32_t magic;
     uint32_t version;
     uint32_t seq;

     /* 4 hardware mixer strips (0..3). On 2-deck players strips 0..1 default active. */
     uint8_t trim[4];       /* 0..127, center 64 (0 dB) */
     uint8_t eq_h[4];       /* 0..127, center 64 */
     uint8_t eq_m[4];       /* 0..127, center 64 */
     uint8_t eq_l[4];       /* 0..127, center 64 */
     uint8_t fader[4];      /* 0..127, default 127 */
     uint8_t color[4];      /* 0..127, center 64 */
     uint8_t pfl[4];        /* 0 or 1 */
     uint8_t xf_assign[4];  /* 0=THRU, 1=A, 2=B */

     uint8_t left_strip;    /* active strip for standalone Deck 1 (0 or 2) */
     uint8_t right_strip;   /* active strip for standalone Deck 2 (1 or 3) */
     uint8_t xfader;        /* 0..127, center 64 */
     uint8_t cue_mix;       /* 0..127, 0=CUE .. 127=MST */
     uint8_t cue_gain;      /* 0..127, default 100 */
     uint8_t split_cue;     /* 0 or 1 */
     uint8_t cfx_idx;       /* 0..5 */
     uint8_t cfx_on;        /* 0 or 1 */
     uint8_t master_lvl;    /* 0..127, default 127 (hardware master knob controls DAC) */
     uint8_t reserved[7];
};

static inline void primebox_mixer_init_defaults(struct primebox_mixer_state *st)
{
     for (int i = 0; i < 4; i++) {
          st->trim[i] = 64;
          st->eq_h[i] = 64;
          st->eq_m[i] = 64;
          st->eq_l[i] = 64;
          st->fader[i] = 127;
          st->color[i] = 64;
          st->pfl[i] = 0;
          st->xf_assign[i] = (i == 0 || i == 2) ? 1 : 2;
     }
     st->left_strip = 0;
     st->right_strip = 1;
     st->xfader = 64;
     st->cue_mix = 64;
     st->cue_gain = 100;
     st->split_cue = 0;
     st->cfx_idx = 0;
     st->cfx_on = 1;
     st->master_lvl = 127;
     st->version = 1;
     st->seq = 1;
     st->magic = PRIMEBOX_MIXER_MAGIC;
}

#endif
