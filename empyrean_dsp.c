/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Axo */
/* EMPYREAN — generative ambient worlds for the M-VAVE FM-1
 * The sound engine. Single precision only (the FM-1's FPU has no double), no libm (fastmath.h).
 *
 *   composer --> 4 drone voices + sub ------------------------------\
 *            --> texture (wind / rain / ember / air / sea / deep) ---+--> dry bus --------------------\
 *            --> 6 event voices (bells, plucks, swells, hits) ------/      |                         |
 *   keys / MIDI / bloom arp --> 8 key voices (6 engines) --> chorus -/      +--> tape delay (ping-pong)  +--> DC block
 *                                                                          +--> shimmer FDN reverb -----+    limiter
 *                                                                                                       soft clip
 * Control rate: every CB samples (32: 1378 Hz) the parameters glide, the composer steps, envelopes'
 * coefficients and filters' coefficients are worked out; the inner loops only multiply and add. */
#include <stdint.h>
#include "plat.h"
#include "fastmath.h"
#include "empyrean_dsp.h"

#define SR 44100.0f
#define ISR (1.0f / 44100.0f)
#define CB 32u                        /* control block */
#define CBF 32.0f
#define NKV 8                         /* key voices */
#define NEV 8                         /* event voices: the events, the theme, the pulse, the hits */
#define NV (NKV + NEV)
#define NDR 4                         /* drone voices */
#ifndef REV_IN
#define REV_IN 0.7f
#endif
#ifndef REV_WET
#define REV_WET 1.6f
#endif

/* ======================================================================= worlds === */
const char *const ENGINE_NAME[NENGINES + 2] = {"PAD", "GLASS", "CHOIR", "BOWED", "PLUCK", "TINES", "VIOLIN", "SITAR", "SAX",
                                                "DIDGE", "BOWL", "HANDPAN", "SHAKU", "KALIMBA", "GROWL", "BOOM", "BRAAM"};
const char *const ARC_NAME[4] = {"CALM", "RISING", "PEAK", "FADING"};
const char *const TARGET_NAME[NTARGETS] = {"OFF", "LAYER", "KEYS", "MIX"};
const char *const DIV_NAME[5] = {"1/2", "1/4", "1/8", "1/8T", "1/16"};
const char *const TEXTURE_NAME[NTEXTURES] = {"WIND", "RAIN", "EMBER", "AIR", "SEA", "DEEP"};

/*                 EVO DEN BRI SPA  ENG TON CHR LVL  ATT DEC SUS REL  DRI MOT RAT WID  SHI DLY TIM FBK  SIZ DMP CHO TAP  DRN TEX EVT SUB  ART ASP AGT ACH  GAM GSZ GSP GPI  FCU FRE FGL FTY  VCU VRE VDR VTG  FRI FFA FCV FDP  A1 A2 A3 ART  B1 B2 B3 BRT  TMP DIV CRS LAY */
const world_t WORLDS[NWORLDS] = {
    {"AURORA", "LYDIAN", 7, {0, 2, 4, 6, 7, 9, 11}, 41, {0, 2, 4, 8}, {9, 7, 3, 3, 4, 5, 2}, 41, 65, 70, TX_AIR,
     ENG_GLASS, 72, 96, 60, 40, 0, 20, {7, -5}, 2,
     {50, 33, 80, 95, ENG_PAD, 70, 60, 90, 70, 90, 100, 90, 30, 50, 40, 100, 80, 40, 80, 70, 95, 40, 60, 20, 108, 62, 48, 58, 60, 60, 70, 90, 35, 60, 60, 80, 70, 40, 55, 0, 55, 70, 45, 0, 8, 60, 64, 70, 20, 100, 60, 30, 0, 64, 127, 20, 26, 64, 50, 70}},
    {"HALCYON", "IONIAN", 7, {0, 2, 4, 5, 7, 9, 11}, 39, {0, 2, 4, 8}, {10, 5, 4, 6, 7, 8, 1}, 39, 63, 50, TX_SEA,
     ENG_GLASS, 63, 87, 35, 15, 0, 15, {5, 7}, 0,
     {45, 30, 60, 95, ENG_PAD, 60, 50, 90, 60, 90, 100, 90, 25, 35, 30, 100, 60, 45, 85, 60, 100, 50, 60, 25, 108, 87, 45, 58, 60, 60, 70, 85, 20, 70, 40, 20, 60, 35, 60, 0, 55, 70, 45, 0, 8, 60, 64, 70, 20, 100, 60, 30, 0, 64, 127, 20, 32, 64, 50, 70}},
    {"CATHEDRAL", "DORIAN", 7, {0, 2, 3, 5, 7, 9, 10}, 38, {0, 2, 4, 6}, {10, 4, 5, 7, 7, 3, 4}, 38, 62, 45, TX_AIR,
     ENG_CHOIR, 60, 79, 50, 30, 5, 15, {7, 5}, 1,
     {35, 24, 55, 115, ENG_CHOIR, 50, 40, 90, 80, 90, 110, 100, 25, 40, 30, 100, 55, 25, 110, 60, 120, 55, 50, 10, 113, 52, 45, 63, 50, 50, 80, 85, 30, 90, 40, 50, 50, 45, 70, 0, 55, 70, 45, 0, 8, 60, 64, 70, 20, 100, 60, 30, 0, 64, 127, 20, 16, 64, 50, 70}},
    {"TUNDRA", "AEOLIAN", 7, {0, 2, 3, 5, 7, 8, 10}, 45, {0, 3, 4, 8}, {9, 3, 5, 6, 5, 5, 5}, 40, 64, 55, TX_WIND,
     ENG_PLUCK, 64, 88, 50, 70, 15, 15, {5, -2}, 4,
     {40, 27, 55, 90, ENG_PLUCK, 60, 100, 90, 0, 80, 0, 80, 35, 60, 30, 110, 30, 75, 90, 75, 90, 70, 50, 50, 103, 102, 45, 53, 70, 70, 60, 80, 40, 40, 80, 70, 55, 55, 50, 0, 55, 70, 45, 0, 8, 60, 64, 70, 20, 100, 60, 30, 0, 64, 127, 20, 20, 64, 50, 70}},
    {"MONSOON", "PENTATONIC", 5, {0, 2, 4, 7, 9, 0, 0}, 43, {0, 2, 3, 6}, {8, 4, 5, 6, 6, 0, 0}, 43, 67, 40, TX_RAIN,
     ENG_PLUCK, 67, 91, 70, 55, 5, 10, {5, -5}, 2,
     {45, 51, 65, 85, ENG_TINES, 50, 50, 90, 0, 85, 40, 80, 30, 40, 40, 110, 40, 70, 60, 65, 85, 60, 60, 35, 93, 112, 51, 48, 80, 60, 50, 85, 25, 30, 90, 10, 65, 45, 45, 0, 55, 70, 45, 0, 8, 60, 64, 70, 20, 100, 60, 30, 0, 64, 127, 20, 44, 64, 50, 70}},
    {"EMBER", "MIXOLYDIAN", 7, {0, 2, 4, 5, 7, 9, 10}, 34, {0, 2, 4, 6}, {10, 3, 5, 6, 4, 5, 7}, 41, 65, 60, TX_EMBER,
     ENG_TINES, 58, 82, 45, 35, 10, 10, {5, -2}, 1,
     {40, 30, 45, 80, ENG_TINES, 55, 40, 95, 5, 90, 60, 85, 55, 45, 35, 90, 15, 60, 95, 70, 80, 85, 70, 90, 103, 92, 42, 68, 55, 40, 70, 80, 30, 50, 50, 40, 45, 40, 60, 0, 55, 70, 45, 0, 8, 60, 64, 70, 20, 100, 60, 30, 0, 64, 127, 20, 24, 64, 50, 70}},
    {"NEBULA", "LYDIAN AUG", 7, {0, 2, 4, 6, 8, 9, 11}, 40, {0, 1, 2, 4}, {6, 6, 6, 6, 6, 6, 6}, 40, 70, 90, TX_AIR,
     ENG_GLASS, 76, 100, 90, 85, 0, 30, {2, 4}, 0,
     {65, 45, 85, 105, ENG_GLASS, 60, 75, 85, 0, 100, 30, 100, 60, 80, 55, 127, 110, 60, 70, 70, 115, 30, 80, 30, 93, 57, 51, 38, 85, 95, 50, 70, 55, 50, 90, 90, 75, 60, 40, 0, 55, 70, 45, 0, 8, 60, 64, 70, 20, 100, 60, 30, 0, 64, 127, 20, 50, 64, 50, 70}},
    {"ABYSS", "PHRYGIAN", 7, {0, 1, 3, 5, 7, 8, 10}, 36, {0, 2, 4, 6}, {10, 6, 4, 4, 5, 3, 4}, 30, 55, 25, TX_SEA,
     ENG_TINES, 48, 72, 40, 20, 70, 10, {-1, 5}, 3,
     {30, 18, 40, 100, ENG_BOWED, 50, 40, 85, 90, 90, 110, 100, 50, 70, 25, 90, 20, 50, 100, 80, 110, 80, 40, 40, 118, 82, 42, 98, 40, 40, 90, 70, 35, 100, 40, 45, 35, 55, 80, 0, 55, 70, 45, 0, 8, 60, 64, 70, 20, 100, 60, 30, 0, 64, 127, 20, 14, 64, 50, 70}},
    {"VOID", "PHRYG DOM", 7, {0, 1, 4, 5, 7, 8, 11}, 35, {0, 1, 4, 5}, {10, 7, 3, 3, 5, 6, 3}, 30, 58, 80, TX_DEEP,
     ENG_BOWED, 47, 71, 30, 60, 90, 20, {1, 6}, 3,
     {30, 21, 35, 110, ENG_BOWED, 35, 70, 85, 100, 90, 110, 110, 80, 90, 20, 110, 35, 45, 120, 85, 120, 75, 40, 60, 127, 87, 39, 108, 35, 50, 100, 60, 45, 80, 70, 110, 40, 70, 90, 0, 55, 70, 45, 0, 8, 60, 64, 70, 20, 100, 60, 30, 0, 64, 127, 20, 8, 64, 50, 70}},
    /* RAGA: Kafi on D, the harmony almost always home (Sa and Pa); a tanpura turns under it, the sitar sings the alap */
    {"RAGA", "KAFI", 7, {0, 2, 3, 5, 7, 9, 10}, 38, {0, 4, 7, 11}, {14, 1, 1, 2, 3, 1, 1}, 38, 57, 75, TX_AIR,
     ENG_SITAR, 55, 79, 70, 60, 0, 0, {0, 0}, 1,
     {30, 33, 60, 80, ENG_SITAR, 65, 60, 90, 0, 90, 100, 80, 20, 40, 30, 100, 20, 45, 85, 55, 85, 60, 20, 20, 98, 52, 48, 48, 60, 40, 70, 80, 20, 60, 40, 20, 60, 40, 60, 0, 55, 70, 45, 0, 8, 60, 64, 70, 20, 100, 60, 30, 0, 64, 127, 20, 2, 64, 50, 70}},
    /* OCHRE: red desert, minor pentatonic on E, wind; the didgeridoo low, a kalimba's notes high and far */
    {"OCHRE", "MINOR PENTA", 5, {0, 3, 5, 7, 10, 0, 0}, 40, {0, 3, 5, 8}, {12, 2, 4, 5, 3, 0, 0}, 28, 52, 30, TX_WIND,
     ENG_KALIMBA, 64, 88, 50, 50, 20, 5, {5, -5}, 1,
     {35, 30, 45, 75, ENG_DIDGE, 55, 50, 95, 40, 90, 110, 70, 30, 50, 30, 100, 10, 55, 75, 60, 70, 70, 20, 40, 88, 102, 45, 78, 70, 60, 50, 70, 25, 50, 60, 40, 50, 50, 60, 0, 55, 70, 45, 0, 8, 60, 64, 70, 20, 100, 60, 30, 0, 64, 127, 20, 30, 64, 50, 70}},
    /* LOTUS: a temple garden, the In scale on A; struck bowls, a handpan's pulse, the shakuhachi's theme */
    {"LOTUS", "IN", 5, {0, 1, 5, 7, 8, 0, 0}, 45, {0, 2, 3, 5}, {10, 2, 6, 6, 4, 0, 0}, 40, 64, 20, TX_AIR,
     ENG_BOWL, 52, 76, 50, 70, 0, 10, {5, -5}, 0,
     {25, 24, 55, 110, ENG_SHAKU, 50, 60, 90, 40, 90, 100, 90, 20, 30, 25, 110, 50, 40, 100, 55, 115, 50, 30, 10, 88, 57, 51, 43, 45, 50, 90, 70, 25, 80, 40, 50, 55, 40, 70, 0, 55, 70, 45, 0, 8, 60, 64, 70, 20, 100, 60, 30, 0, 64, 127, 20, 20, 64, 50, 70}},
    /* NOCTURNE: a city at night, F Dorian, rain; a saxophone on the keys, the violin's theme, piano tines */
    {"NOCTURNE", "DORIAN", 7, {0, 2, 3, 5, 7, 9, 10}, 41, {0, 2, 6, 8}, {10, 6, 4, 7, 6, 3, 4}, 41, 65, 35, TX_RAIN,
     ENG_TINES, 60, 84, 45, 30, 0, 25, {5, -2}, 2,
     {45, 27, 50, 90, ENG_SAX, 55, 45, 95, 30, 90, 100, 75, 25, 35, 30, 100, 15, 60, 90, 55, 90, 70, 50, 50, 93, 102, 42, 58, 55, 40, 70, 80, 20, 70, 40, 30, 45, 45, 60, 0, 55, 70, 45, 0, 8, 60, 64, 70, 20, 100, 60, 30, 0, 64, 127, 20, 18, 64, 50, 70}},
    /* RAGNAROK: the end of the world, E Phrygian, fire; gritty drones, bells tolling far off, a dark choir's theme,
     * braams and risers at the peak, the GROWL wobbling on the keys and, at some peaks, on its own */
    {"RAGNAROK", "PHRYGIAN", 7, {0, 1, 3, 5, 7, 8, 10}, 40, {0, 4, 7, 8}, {12, 8, 2, 5, 3, 6, 2}, 28, 52, 118, TX_EMBER,
     ENG_BOWL, 52, 70, 40, 64, 110, 18, {1, 6}, 3,
     {40, 16, 45, 95, ENG_GROWL, 70, 64, 100, 2, 90, 115, 35, 40, 60, 30, 70, 8, 35, 70, 55, 120, 95, 15, 95, 122, 95, 28, 118, 35, 50, 100, 60, 45, 80, 70, 110, 40, 70, 90, 0, 55, 70, 45, 0, 8, 60, 64, 70, 20, 100, 60, 30, 0, 64, 127, 20, 30, 64, 50, 70}},
};

/* ====================================================================== shared === */
volatile uint8_t dsp_param[NPARAM];
dsp_ctl_t dsp_ctl;
dsp_viz_t dsp_viz;

static uint32_t rng = 0x9E3779B9u;
static inline uint32_t rnd(void)
{
    uint32_t x = rng;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    rng = x;
    return x;
}
static inline float frand(void) { return (float)(int32_t)(rnd() >> 8) * (1.0f / 16777216.0f); }   /* 0..1 */
static inline float brand(void) { return (float)(int32_t)rnd() * (1.0f / 2147483648.0f); }          /* -1..1 */
static inline int32_t irand(int32_t n) { return (int32_t)((rnd() >> 16) % (uint32_t)n); }

static float sin_tab[1025];
static inline float sin_t(float ph)                 /* sine of a phase in turns, any sign */
{
    float x = ph * 1024.0f, f;
    int32_t i = (int32_t)x;
    if (x < (float)i)
        i--;
    f = x - (float)i;
    i &= 1023;
    return sin_tab[i] + (sin_tab[i + 1] - sin_tab[i]) * f;
}
static inline float mtof(float n) { return 440.0f * fm_exp2f((n - 69.0f) * (1.0f / 12.0f)); }
static inline float polyblep(float t, float dt, float idt)
{
    if (t < dt) {
        t *= idt;
        return t + t - t * t - 1.0f;
    }
    if (t > 1.0f - dt) {
        t = (t - 1.0f) * idt;
        return t * t + t + t + 1.0f;
    }
    return 0.0f;
}
static inline float saw(float *ph, float dt, float idt)
{
    float p = *ph + dt;
    if (p >= 1.0f)
        p -= 1.0f;
    *ph = p;
    return 2.0f * p - 1.0f - polyblep(p, dt, idt);
}
static inline float pv(int p) { return (float)dsp_param[p] * (1.0f / 127.0f); }
static inline float t2c(float sec) { return 1.0f - fm_expf(-1.0f / (sec * SR)); }   /* one-pole: time constant */
static inline float t2c_cb(float sec) { return 1.0f - fm_expf(-CBF / (sec * SR)); }  /* the same, per control block */

/* the state-variable filter (trapezoidal): coefficients once a control block */
typedef struct {
    float a1, a2, a3, k;
} svfc_t;
static inline void svf_set(svfc_t *c, float fc, float q)
{
    float g, k;
    fc = fm_clampf(fc, 20.0f, 17000.0f);
    g = fm_tanf(FM_PI * fc * ISR);
    k = 1.0f / q;
    c->k = k;
    c->a1 = 1.0f / (1.0f + g * (g + k));
    c->a2 = g * c->a1;
    c->a3 = g * c->a2;
}
/* one step: returns low-pass, *bp the band-pass */
static inline float svf_run(const svfc_t *c, float *ic1, float *ic2, float v0, float *bp)
{
    float v3 = v0 - *ic2, v1 = c->a1 * *ic1 + c->a2 * v3, v2 = *ic2 + c->a2 * *ic1 + c->a3 * v3;
    *ic1 = 2.0f * v1 - *ic1;
    *ic2 = 2.0f * v2 - *ic2;
    *bp = v1;
    return v2;
}

/* ===================================================================== smoothing === */
static float sp[NPARAM];              /* the parameters, glided (0..1) */
static float sp_c;

/* ===================================================================== composer === */
typedef struct {
    const world_t *w;
    uint8_t wi;
    int32_t key;                      /* MIDI of the key's root (drone octave) */
    int32_t deg, prev_deg;
    int32_t chord[4];                 /* chord tones, MIDI */
    float t_chord, chord_len;
    int32_t since_mod;
    float ev_t;                       /* seconds to the next event */
    int32_t phrase_left, phrase_deg;
    float phrase_t;
    float swell, swell_v, swell_tgt;
    float boom_t;                     /* a hit waits this long (s), -1 none */
} comp_t;
static comp_t cp;

/* ===================================================================== the score === */
/* Each world plays as a film cue of its own: an arc over a few minutes (CALM, RISING, PEAK, FADING) that the drones,
 * events, halo, shimmer and sub follow; a theme it composes for itself and keeps returning to; a pulse (an ostinato
 * on the chord) that enters as the arc rises; a halo of octaves high above the chord; risers and reversed swells into
 * the chord changes; and, in the dark worlds, braams at the peak. */
typedef struct {
    uint16_t arc_min, arc_max;       /* the arc's length, seconds (EVOLVE scales it) */
    uint8_t halo;                    /* the high halo's level 0..127 */
    uint8_t pulse_eng, pulse_bpm, pulse_lo, pulse_lvl;   /* the ostinato: engine, tempo (eighths at this bpm), register, level */
    uint8_t braam;                   /* braams at the peak 0..127 */
    uint8_t riser;                   /* risers and reversed swells 0..127 */
    uint8_t theme_eng;               /* the theme's engine */
    uint8_t tanpura;                 /* the pulse is a tanpura: its own figure, always on */
} score_t;
static const score_t SCORE[NWORLDS] = {
    {150, 300, 100, ENG_GLASS, 66, 72, 60, 0, 70, ENG_GLASS, 0},     /* AURORA    */
    {160, 320, 70, ENG_TINES, 72, 60, 75, 0, 50, ENG_TINES, 0},      /* HALCYON   */
    {180, 360, 90, ENG_PLUCK, 56, 62, 0, 25, 60, ENG_CHOIR, 0},      /* CATHEDRAL (no pulse: the choir carries it) */
    {150, 300, 60, ENG_PLUCK, 60, 64, 70, 25, 60, ENG_PLUCK, 0},     /* TUNDRA    */
    {120, 260, 50, ENG_PLUCK, 84, 67, 85, 0, 40, ENG_TINES, 0},      /* MONSOON   */
    {150, 300, 45, ENG_TINES, 64, 55, 80, 10, 40, ENG_TINES, 0},     /* EMBER     */
    {140, 280, 120, ENG_GLASS, 90, 76, 55, 0, 80, ENG_GLASS, 0},     /* NEBULA    */
    {180, 360, 45, ENG_TINES, 54, 48, 60, 90, 80, ENG_BOWED, 0},     /* ABYSS     */
    {160, 340, 55, ENG_TINES, 48, 47, 45, 120, 100, ENG_BOWED, 0},   /* VOID      */
    {200, 400, 30, ENG_SITAR, 42, 38, 70, 0, 20, ENG_SITAR, 1},   /* RAGA: a tanpura under it all */
    {160, 320, 20, ENG_DIDGE, 46, 28, 65, 30, 40, ENG_KALIMBA, 0},   /* OCHRE     */
    {200, 400, 60, ENG_HANDPAN, 60, 57, 70, 0, 30, ENG_SHAKU, 0},    /* LOTUS     */
    {160, 320, 40, ENG_TINES, 58, 55, 55, 0, 40, ENG_VIOLIN, 0},     /* NOCTURNE  */
    {120, 240, 25, ENG_GROWL, 70, 52, 80, 127, 110, ENG_CHOIR, 0},   /* RAGNAROK: the growl at the peak */
};

#define THEME_N 7
typedef struct {
    float arc, arc_len, inten;       /* where the arc is (0..1), its length (s), the intensity now */
    uint8_t stage, peak_hit;
    int8_t theme[THEME_N];           /* scale steps from the chord's root */
    float theme_dur[THEME_N];
    float theme_t;                   /* seconds to the theme's next turn */
    int32_t th_i, th_n, th_base;     /* the theme playing: its step, how many, its root degree */
    float th_next;
    int8_t pulse[8];                 /* the ostinato: chord tone (0..3, +4 an octave up), -1 a rest */
    float pulse_g, pulse_t;
    int32_t pulse_i;
    uint8_t pulse_on, pulse_arc;     /* (pulse_arc: this arc has a pulse at its peak; about half of them do) */
    float halo_ph[3], halo_tr[3], halo_note[3];
    float rz_env, rz_ph;             /* the noise riser */
    int rz_on;
    float rz_ic1, rz_ic2;
    svfc_t rz_f;
    uint8_t rev_sent;                /* the reversed swell for this chord: sent */
} score_state_t;
static score_state_t sc;
static void pulse_make(void);
static void score_enter(void);

/* each world's other mode and texture: an arc may begin in them (the scale keeps its length) */
typedef struct {
    const char *mode;
    uint8_t scale[7];
    uint8_t texture;
} variant_t;
static const variant_t VARIANT[NWORLDS] = {
    {"IONIAN", {0, 2, 4, 5, 7, 9, 11}, TX_SEA},        /* AURORA    */
    {"MIXOLYDIAN", {0, 2, 4, 5, 7, 9, 10}, TX_AIR},    /* HALCYON   */
    {"AEOLIAN", {0, 2, 3, 5, 7, 8, 10}, TX_DEEP},      /* CATHEDRAL */
    {"DORIAN", {0, 2, 3, 5, 7, 9, 10}, TX_AIR},        /* TUNDRA    */
    {"MINOR PENTA", {0, 3, 5, 7, 10, 0, 0}, TX_SEA},   /* MONSOON   */
    {"DORIAN", {0, 2, 3, 5, 7, 9, 10}, TX_RAIN},       /* EMBER     */
    {"LYDIAN", {0, 2, 4, 6, 7, 9, 11}, TX_WIND},       /* NEBULA    */
    {"AEOLIAN", {0, 2, 3, 5, 7, 8, 10}, TX_DEEP},      /* ABYSS     */
    {"LOCRIAN", {0, 1, 3, 5, 6, 8, 10}, TX_WIND},      /* VOID      */
    {"BHAIRAVI", {0, 1, 3, 5, 7, 8, 10}, TX_EMBER},    /* RAGA      */
    {"SUSPENDED", {0, 2, 5, 7, 10, 0, 0}, TX_DEEP},    /* OCHRE     */
    {"HIRAJOSHI", {0, 2, 3, 7, 8, 0, 0}, TX_SEA},      /* LOTUS     */
    {"AEOLIAN", {0, 2, 3, 5, 7, 8, 10}, TX_AIR},       /* NOCTURNE  */
    {"LOCRIAN", {0, 1, 3, 5, 6, 8, 10}, TX_DEEP},      /* RAGNAROK  */
};
static const uint8_t *cur_scale;      /* the mode sounding now (the world's own, or its variant's) */
static uint8_t cur_texture, cur_variant, want_variant = 0;
static float tx_g = 1.0f;             /* the texture's own fade: it crossfades when it changes */

static int32_t deg_note(int32_t deg)  /* scale degree (any integer) to MIDI, from the key */
{
    const world_t *w = cp.w;
    int32_t n = w->nsc, o = 0;
    while (deg < 0) {
        deg += n;
        o--;
    }
    o += deg / n;
    return cp.key + 12 * o + cur_scale[deg % n];
}

int32_t dsp_scale_note(int32_t idx) { return deg_note(idx) + 12; }

/* ======================================================================= tape === */
/* TAPE (the SELECT knob): the world runs as off a tape at another speed. Its pitch (drones, sub, halo, textures,
 * events, theme, pulse, the layer) and its time (the chords, the arc, the textures' motion) move together, as on a
 * tape machine: -12 is an octave down at half speed. The keys and the effects stay at speed. A change glides, like
 * a tape motor finding its speed. */
static float tape_st, tape_r = 1.0f;

/* ====================================================================== voices === */
typedef struct {
    uint8_t on, eng, stage, pool;
    int32_t id;
    float tp;                         /* (the world's voices: the tape's offset when they began) */
    int32_t hold;                     /* samples until an automatic release, < 0: held by a key */
    float note, f;
    float vel, press, press_s;
    float env, ac, dc, sl, rc;        /* the envelope and its per-sample coefficients */
    float ph[4];
    float menv, mdec;                 /* a second, decaying envelope: FM index, a pluck's excitation, a hit's sweep */
    float ic1, ic2, jc1, jc2;
    svfc_t f1, f2;
    float gl, gr;
    float tone, chr, lvl;
    float age;
    float vib;
    /* Karplus-Strong (PLUCK, SITAR) */
    int32_t kw;
    float klen, klp, kfb, kdc, kbz, kdcs;
    /* modal partials (BOWL, HANDPAN, KALIMBA): phase, increment, amplitude, its decay per sample */
    float mph[8], minc[8], ma[8], md[8];
    uint8_t nmodes;
} voice_t;
static voice_t vo[NV];
#define KS_N 512
static float ks_buf[NV][KS_N] PLAT_POOL;
/* the sitar's sympathetic strings: three more strings, tuned to the chord, that the sitars set ringing */
#define NSYM 3
static float sym_buf[NSYM][KS_N] PLAT_POOL;
static float sym_len[NSYM], sym_lp[NSYM], sym_in[CB], sym_e;
static int32_t sym_w;

/* ====================================================================== drones === */
typedef struct {
    float note, tgt;
    float ph[3];
    float ic1, ic2;
    float lvl, lvl_tgt, lvl_t;        /* breathing */
    float wan, wan_tgt, wan_t;        /* cutoff wander */
    float drift, drift_tgt, drift_t;  /* pitch drift (cents) */
    float pan, pan_base, pan_ph;      /* each drifts slowly across the field */
    svfc_t fc;
    float dt[3], idt[3];
} drone_t;
static drone_t dr[NDR];
static float sub_note, sub_ph;

/* ===================================================================== texture === */
typedef struct {
    float ic[4][2];
    svfc_t c[4];
    float gust, gust_tgt, gust_t;
    float wan[2];
    float pink[2][3];
    float wave_ph;
    float dust_env[2];
    float dust_c;
    float lp_l, lp_r;
} texture_t;
static texture_t tx;

/* ===================================================================== effects === */
/* chorus on the keys */
#define CH_N 1024
static float ch_buf[2][CH_N] PLAT_POOL;
static uint32_t ch_w;
static float ch_ph[2];

/* tape delay: int16 lines, 0.5 s each */
#define DL_N 22050
static int16_t dl_buf[2][DL_N] PLAT_POOL;
static uint32_t dl_w;
static float dl_time, dl_lp[2], dl_hp[2], dl_wow, dl_flut, dl_flut_tgt;

/* the grain cloud: eight grains read the tape delay's two lines (its memory: no RAM of their own), each a
 * sine-squared window, scattered, now and then an octave down or up or reversed. With GRAIN up the atmosphere feeds
 * the tape too, so the grains re-sing the whole world; CAPTURE stops the tape taking anything new. */
#define NGR 8
typedef struct {
    float pos, inc, age, len, ilen, gl, gr;
    uint8_t on, ch;
} grain_t;
static grain_t grn[NGR];
static float gr_t, cap_g = 1.0f;

/* the master filter: a state-variable filter over the whole mix (reverb and all), its cutoff and its blend gliding
 * together when the dive engages, low-pass morphing through band-pass to high-pass by TYPE */
static float mf_d, mf_ic[2][2];
static svfc_t mf_c;
static float mf_lpw, mf_bpw, mf_hpw, mf_gain;

/* ============================================================ the modulation === */
/* An overdriven resonant filter (VCF) on one TARGET: a rhythmic LAYER of its own, the KEYS, or the whole MIX. A
 * Maths-style FUNCTION (rise, fall, curve) sweeps it; every step and ratchet of two 3-step sequencers retriggers it
 * (from where it is, as Maths does), so it loops in time. SEQ A runs on the clock and moves the cutoff; SEQ B runs
 * at half speed, picks the layer's note from the chord and accents the FUNCTION. CROSS: each one's step adds
 * ratchets to the other's. */
typedef struct {
    float ic1, ic2;
} vcf_t;
static vcf_t vcf[2];
static svfc_t vcf_c;
static float vcf_drive, vcf_in, vcf_out, mod_g, mix_comp = 1.0f;
static uint8_t mod_tgt;
static struct {
    float phA, phB, lenA, lenB;
    int32_t a_i, b_i, a_rat, b_rat, a_k, b_k;
    float a_val, b_val;
    float lin, peak;                  /* the FUNCTION: its linear ramp, its peak */
    int stage;
    float fn;
    float lay_note, lay_tgt, lay_ph[3];
    float beat_ph, bar_ph;            /* where in the beat, in the bar of four (the GROWL's wobble rides it) */
} md;
static float bus_l[2][CB];
static float pk_d, pk_t, pk_e, pk_s, pk_dl[2], pk_rev, pk_gr;   /* peaks for the pictures, per render */

static inline float vcf_run(vcf_t *f, float x)
{
    float bp, y;
    x *= vcf_drive;                    /* the drive: into a soft clip */
    x = fm_clampf(x, -1.5f, 1.5f);
    if (fm_fabsf(x) > 1e-5f)           /* (below, the curve is a straight line, and x^3 would underflow) */
        x = x - x * x * x * (1.0f / 6.75f);
    else if (fm_fabsf(x) < 1e-15f)
        x = 0.0f;
    y = svf_run(&vcf_c, &f->ic1, &f->ic2, x, &bp);
    f->ic1 = fm_clampf(f->ic1, -2.2f, 2.2f);   /* the resonance saturates instead of running away */
    f->ic2 = fm_clampf(f->ic2, -2.2f, 2.2f);
    return y * vcf_out;
}

static void fn_trigger(float accent)
{
    md.stage = 1;                      /* rise from where it is */
    md.peak = accent;
    dsp_viz.trigs++;
}

/* the clock, the sequencers, the FUNCTION: once a control block */
static void mod_step(float dt)
{
    static const float DIVM[5] = {2.0f, 1.0f, 0.5f, 1.0f / 3.0f, 0.25f};
    float beat = 60.0f / (40.0f + 127.0f * sp[P_TEMPO]), cross = sp[P_CROSS], rise, fall, e, sh;
    int32_t div = (int32_t)(sp[P_DIV] * 4.99f), fired = 0;
    const float A[3] = {sp[P_A1], sp[P_A2], sp[P_A3]}, B[3] = {sp[P_B1], sp[P_B2], sp[P_B3]};
    md.lenA = beat * DIVM[div > 4 ? 4 : div];
    md.lenB = md.lenA * 2.0f;
    md.beat_ph += dt / beat;
    if (md.beat_ph >= 1.0f)
        md.beat_ph -= 1.0f;
    md.bar_ph += dt / (beat * 4.0f);
    if (md.bar_ph >= 1.0f)
        md.bar_ph -= 1.0f;
    dsp_viz.beat = md.beat_ph;
    /* SEQ B: half speed; its step picks the layer's note and the accent */
    md.phB += dt;
    if (md.phB >= md.lenB) {
        md.phB -= md.lenB;
        if (md.phB > md.lenB)
            md.phB = 0.0f;
        md.b_i = (md.b_i + 1) % 3;
        md.b_val = B[md.b_i];
        md.b_rat = 1 + (int32_t)(sp[P_BRAT] * 3.99f + cross * md.a_val * 3.0f);
        if (md.b_rat > 6)
            md.b_rat = 6;
        md.b_k = 0;
        md.lay_tgt = (float)cp.chord[(int32_t)(md.b_val * 3.99f)];
        while (md.lay_tgt > 55.0f)
            md.lay_tgt -= 12.0f;
        while (md.lay_tgt < 36.0f)
            md.lay_tgt += 12.0f;
    }
    while (md.b_k < md.b_rat && md.phB >= md.lenB * (float)md.b_k / (float)md.b_rat) {
        md.b_k++;
        if (!fired) {
            fn_trigger(0.55f + 0.45f * md.b_val);
            fired = 1;
        }
    }
    /* SEQ A: on the clock; its step moves the cutoff; its ratchets retrigger the FUNCTION */
    md.phA += dt;
    if (md.phA >= md.lenA) {
        md.phA -= md.lenA;
        if (md.phA > md.lenA)
            md.phA = 0.0f;
        md.a_i = (md.a_i + 1) % 3;
        md.a_val = A[md.a_i];
        md.a_rat = 1 + (int32_t)(sp[P_ARAT] * 3.99f + cross * md.b_val * 3.0f);
        if (md.a_rat > 6)
            md.a_rat = 6;
        md.a_k = 0;
    }
    while (md.a_k < md.a_rat && md.phA >= md.lenA * (float)md.a_k / (float)md.a_rat) {
        md.a_k++;
        if (!fired) {
            fn_trigger(0.55f + 0.45f * md.b_val);
            fired = 1;
        }
    }
    /* the FUNCTION: rise and fall, the CURVE bends both (log .. linear .. exp) */
    rise = 0.002f * fm_exp2f(sp[P_FRISE] * 11.0f);              /* 2 ms .. 4 s */
    fall = 0.005f * fm_exp2f(sp[P_FFALL] * 10.0f);              /* 5 ms .. 5 s */
    if (md.stage == 1) {
        md.lin += dt / rise;
        if (md.lin >= 1.0f) {
            md.lin = 1.0f;
            md.stage = 2;
        }
    } else if (md.stage == 2) {
        md.lin -= dt / fall;
        if (md.lin <= 0.0f) {
            md.lin = 0.0f;
            md.stage = 0;
        }
    }
    e = fm_exp2f((sp[P_FCURVE] - 0.5f) * 3.0f);
    sh = md.lin > 1e-5f ? fm_powf(md.lin, e) : 0.0f;
    md.fn = sh * md.peak;
    dsp_viz.fn = md.fn;
    dsp_viz.fn_stage = (uint8_t)md.stage;
    dsp_viz.a_i = (uint8_t)md.a_i;
    dsp_viz.b_i = (uint8_t)md.b_i;
    dsp_viz.a_rat = (uint8_t)md.a_rat;
    dsp_viz.b_rat = (uint8_t)md.b_rat;
    dsp_viz.a_k = (uint8_t)md.a_k;
    dsp_viz.b_k = (uint8_t)md.b_k;
    /* the VCF: CUTOFF 48 Hz .. 9 kHz, the FUNCTION up to 5 octaves over it, SEQ A's step +-1.5 octaves */
    {
        float oct = 5.6f + 7.5f * sp[P_VCUT] + sp[P_FDEPTH] * 5.0f * md.fn + (md.a_val - 0.5f) * 3.0f, fc, q;
        fc = fm_exp2f(fm_clampf(oct, 4.5f, 14.0f));
        q = 0.7f + 17.0f * sp[P_VRES] * sp[P_VRES];
        svf_set(&vcf_c, fc, q);
        dsp_viz.vcf_hz = fc;
        vcf_drive = 1.0f + 11.0f * sp[P_VDRIVE] * sp[P_VDRIVE];
        /* level: the soft clip holds peaks near 1, so a harder drive needs less make-up; a sharp resonance more */
        vcf_out = 1.25f / (0.55f + 0.45f * fm_sqrtf(vcf_drive)) / (1.0f + 0.04f * (q - 0.7f));
    }
    /* the target: a change fades the effect out, switches, fades in */
    {
        uint8_t want = (uint8_t)(dsp_param[P_VTARGET] / 32u);
        if (want >= NTARGETS)
            want = NTARGETS - 1;
        if (want != mod_tgt) {
            mod_g -= mod_g * 0.3f;
            if (mod_g < 0.01f) {
                mod_tgt = want;
                mod_g = 0.0f;
                vcf[0].ic1 = vcf[0].ic2 = vcf[1].ic1 = vcf[1].ic2 = 0.0f;
            }
        } else
            mod_g += ((mod_tgt == TG_OFF ? 0.0f : 1.0f) - mod_g) * 0.3f;
        dsp_viz.target = mod_tgt;
        vcf_in = mod_tgt == TG_LAYER ? 1.0f : mod_tgt == TG_KEYS ? 1.6f : 0.9f;
        mix_comp = mod_tgt == TG_MIX ? 0.55f : 1.0f;   /* (the whole mix driven comes out hotter: back to its level) */
    }
    /* the layer's note glides (50 ms) */
    md.lay_note += (md.lay_tgt - md.lay_note) * fm_minf(dt / 0.05f, 1.0f);
    dsp_viz.layer_note = md.lay_note;
}

/* the LAYER: two saws a few cents apart and a sub, at SEQ B's chord tone, its level breathing with the FUNCTION */
static void layer_render(void)
{
    uint32_t i;
    float f = mtof(md.lay_note + tape_st), d0 = f * 1.004f * ISR, d1 = f * 0.996f * ISR, d2 = f * 0.5f * ISR, i0 = 1.0f / d0,
          i1 = 1.0f / d1, i2 = 1.0f / d2, a = 0.35f + 0.65f * md.fn;
    for (i = 0; i < CB; i++) {
        float s0 = saw(&md.lay_ph[0], d0, i0), s1 = saw(&md.lay_ph[1], d1, i1), sub = saw(&md.lay_ph[2], d2, i2);
        bus_l[0][i] = (s0 * 0.7f + s1 * 0.3f + sub * 0.5f) * a * 0.35f;
        bus_l[1][i] = (s1 * 0.7f + s0 * 0.3f + sub * 0.5f) * a * 0.35f;
    }
}   /* (the echoes fade out under CAPTURE, ~10 ms)*/

/* the reverb: 8-line feedback delay network, Hadamard mixed, two lines modulated, shimmer in its loop */
static const uint32_t FDN_LEN[8] = {1559, 1801, 2063, 2333, 2617, 2903, 3209, 3527};
#define FDN_PAD 24u
#define FDN_TOTAL (1559 + 1801 + 2063 + 2333 + 2617 + 2903 + 3209 + 3527 + 8 * 24)
static float fdn_mem[FDN_TOTAL] PLAT_POOL;
static float *fdn_line[8];
static uint32_t fdn_size[8], fdn_w[8];
static float fdn_g[8];
static float fdn_mod_ph[2];
/* input diffusion: two allpasses a side */
static const uint32_t AP_LEN[4] = {142, 379, 151, 367};
static float ap_mem[142 + 379 + 151 + 367] PLAT_POOL;
static float *ap_line[4];
static uint32_t ap_w[4];
/* shimmer: an octave up (two crossfaded heads) */
#define SH_N 4096
#define SH_W 2048.0f
static float sh_buf[SH_N] PLAT_POOL;
static uint32_t sh_w;
static float sh_ph, sh_in, sh_hpz, sh_lp, sh_lp2, sh_env;

/* output */
static float dc_x[2], dc_y[2], lim_env = 0.0f, lim_g = 1.0f, out_gain;
static float atmos_g, atmos_tgt;
static float duck = 1.0f, key_act;
static float klim_env, klim_g = 1.0f;            /* the keys' own limiter: their peaks don't pump the atmosphere */
#ifndef KEY_THR
#define KEY_THR 0.42f
#endif               /* the atmosphere steps back while the keys play */

/* loudness: each world's atmosphere trimmed to the same level (measured), the keys above it */
#ifndef KEY_GAIN
#define KEY_GAIN 2.6f
#endif
#ifndef DUCK_DEPTH
#define DUCK_DEPTH 0.35f                          /* -3.7 dB at most */
#endif
#ifndef OUT_MAKEUP
#define OUT_MAKEUP 1.5f
#endif
#ifndef LIM_THR
#define LIM_THR 0.85f
#endif
static const float WORLD_TRIM[NWORLDS] = {   /* measured: each world's atmosphere at -14.5 dB RMS over 400 s */
    0.8222f /* -1.7 dB */,
    0.8318f /* -1.6 dB */,
    0.7499f /* -2.5 dB */,
    0.8710f /* -1.2 dB */,
    1.0715f /* +0.6 dB */,
    0.9661f /* -0.3 dB */,
    0.8035f /* -1.9 dB */,
    0.5623f /* -5.0 dB */,
    0.4898f /* -6.2 dB */,
    0.9661f /* -0.3 dB */,
    0.8128f /* -1.8 dB */,
    1.0351f /* +0.3 dB */,
    0.9772f /* -0.2 dB */,
    0.5370f /* -5.4 dB */
};
static uint8_t world_cur = 255;
static uint8_t reroll_seen;
static float lfo_ph[2];

/* ================================================================ note queue === */
typedef struct {
    uint8_t type;                     /* 1 on, 2 off, 3 pressure, 4 all off */
    int32_t id, note;
    uint32_t v;
} nev_t;
#define NQ 64u
static nev_t nq[NQ];
static volatile uint32_t nq_w, nq_r;
static void nq_push(uint8_t type, int32_t id, int32_t note, uint32_t v)
{
    uint32_t w = nq_w;
    if (w - nq_r >= NQ)
        return;                       /* full: dropped (the render empties it every 5.8 ms) */
    nq[w % NQ].type = type;
    nq[w % NQ].id = id;
    nq[w % NQ].note = note;
    nq[w % NQ].v = v;
    nq_w = w + 1u;
}
void dsp_note_on(int32_t id, int32_t note, uint32_t vel) { nq_push(1, id, note, vel); }
void dsp_note_off(int32_t id) { nq_push(2, id, 0, 0); }
void dsp_pressure(int32_t id, uint32_t p) { nq_push(3, id, 0, p); }
void dsp_all_off(void) { nq_push(4, 0, 0, 0); }

/* bloom: the held notes the arpeggio picks from */
#define NHELD 16
static int32_t held_id[NHELD], held_note[NHELD];
static uint32_t held_vel[NHELD];
static int32_t nheld;
static float arp_t;

/* ============================================================ voice start/stop === */
static void env_times(voice_t *v, float a, float d, float s, float r)
{
    v->ac = t2c(a * 0.33f);           /* toward 1.25, reached in ~a */
    v->dc = t2c(d * 0.33f);
    v->sl = s;
    v->rc = t2c(r * 0.25f);
}

static void voice_start(voice_t *v, int eng, float note, float vel, float tone, float chr, float pan, float lvl)
{
    int32_t i;
    int stolen = v->on && v->env > 0.001f && v->eng == eng;   /* a sounding voice taken over: no jump in its output */
    v->on = 1;
    v->eng = (uint8_t)eng;
    v->stage = 0;
    v->note = note;
    v->f = mtof(note);
    if (eng == ENG_GROWL)              /* (a bass: an octave down) */
        v->f *= 0.5f;
    v->vel = vel;
    v->press = v->press_s = 0.0f;
    v->tone = tone;
    v->chr = chr;
    v->lvl = lvl;
    v->age = 0.0f;
    v->vib = frand();
    v->menv = 1.0f;
    if (!stolen) {                     /* (stolen: the envelope rises from where it is, the phases and filters go on) */
        v->env = 0.0f;
        for (i = 0; i < 4; i++)
            v->ph[i] = frand();
        v->ic1 = v->ic2 = v->jc1 = v->jc2 = 0.0f;
    }
    pan = fm_clampf(pan, -1.0f, 1.0f);
    v->gl = fm_sqrtf(0.5f * (1.0f - pan));
    v->gr = fm_sqrtf(0.5f * (1.0f + pan));
    switch (eng) {
    case ENG_GLASS:
        v->mdec = t2c(0.25f + 2.5f * (1.0f - tone) * (0.4f + 0.6f * vel));
        if (!stolen)
            v->ph[0] = v->ph[1] = v->ph[2] = 0.0f;
        break;
    case ENG_TINES:
        v->mdec = t2c(0.35f + 0.9f * (1.0f - tone));
        if (!stolen)
            v->ph[0] = v->ph[1] = v->ph[3] = 0.0f;
        break;
    case ENG_BOOM:
        v->mdec = t2c(0.18f);
        break;
    case ENG_SITAR:
    case ENG_PLUCK: {
        float f = v->f, c, lp = 0.0f, t60;
        while (f < 88.0f)
            f *= 2.0f;                /* the line holds 512 samples */
        v->f = f;
        c = 0.5f + 0.47f * tone;      /* the loop's damping: brighter with TONE (and a string that rings) */
        v->klp = 0.0f;
        v->kdcs = 0.0f;
        v->kdc = c;
        v->klen = SR / f - (1.0f - c) / c;   /* the loop filter's own delay taken off */
        if (v->klen > (float)(KS_N - 4))
            v->klen = (float)(KS_N - 4);
        if (v->klen < 4.0f)
            v->klen = 4.0f;
        /* decay to -60 dB: PLUCK 0.6 .. 14 s by CHAR; the sitar rings 7 s, CHAR its bridge's buzz */
        t60 = eng == ENG_SITAR ? 7.0f : 0.6f * fm_exp2f(4.5f * chr);
        v->kbz = eng == ENG_SITAR ? 0.12f + 0.55f * chr : 0.0f;
        v->kfb = fm_exp2f(-9.9658f / (f * t60));
        v->kw = 0;
        {
            float *b = ks_buf[v - vo], bc = 0.08f + 0.55f * tone * (0.4f + 0.6f * vel), mean = 0.0f, pk = 0.0f, g;
            int32_t n = (int32_t)v->klen + 2;
            for (i = 0; i < KS_N; i++)
                b[i] = 0.0f;
            for (i = 0; i < n; i++) {  /* a noise burst, low-passed by TONE and velocity */
                lp += (brand() - lp) * bc;
                b[i] = lp;
                mean += lp;
            }
            mean /= (float)n;          /* (its DC out: a string loop keeps DC for ever) */
            for (i = 0; i < n; i++) {
                b[i] -= mean;
                pk = fm_maxf(pk, fm_fabsf(b[i]));
            }
            g = (0.3f + 0.7f * vel) * 0.8f / (pk > 1e-4f ? pk : 1e-4f);    /* its peak set by velocity, whatever its colour */
            for (i = 0; i < n; i++)
                b[i] *= g;
            v->kw = n % KS_N;
        }
        break;
    }
    case ENG_BOWL:
    case ENG_HANDPAN:
    case ENG_KALIMBA: {
        /* partials: ratio, level, ring (T60 s), a twin a few tenths of a hertz away (its beating) */
        static const float BOWL_R[4] = {1.0f, 2.76f, 5.40f, 8.93f}, BOWL_A[4] = {1.0f, 0.55f, 0.3f, 0.15f},
                           BOWL_T[4] = {16.0f, 9.0f, 4.5f, 2.5f};
        static const float PAN_R[4] = {1.0f, 2.0f, 2.98f, 1.0f}, PAN_A[4] = {1.0f, 0.45f, 0.25f, 0.5f},
                           PAN_T[4] = {4.5f, 2.6f, 1.4f, 4.0f};
        static const float KAL_R[3] = {1.0f, 5.4f, 13.1f}, KAL_A[3] = {1.0f, 0.35f, 0.12f}, KAL_T[3] = {2.6f, 0.45f, 0.14f};
        const float *R, *A, *T;
        int32_t nm, k;
        float ring = 0.6f + 0.8f * chr;
        if (eng == ENG_BOWL) {
            R = BOWL_R;
            A = BOWL_A;
            T = BOWL_T;
            nm = 4;
        } else if (eng == ENG_HANDPAN) {
            R = PAN_R;
            A = PAN_A;
            T = PAN_T;
            nm = 4;
        } else {
            R = KAL_R;
            A = KAL_A;
            T = KAL_T;
            nm = 3;
        }
        v->nmodes = 0;
        for (k = 0; k < nm; k++) {
            float pf = v->f * R[k], a = A[k] * (k ? 0.3f + 1.4f * tone * (0.4f + 0.6f * vel) : 1.0f);
            int32_t twin = eng == ENG_BOWL || (eng == ENG_HANDPAN && k == 3);
            if (eng == ENG_HANDPAN && k == 3)
                pf *= 1.0035f;         /* the handpan's shimmer: a twin of its fundamental */
            if (pf > 16000.0f)
                continue;
            v->minc[v->nmodes] = pf * ISR;
            v->ma[v->nmodes] = a * (twin && eng == ENG_BOWL ? 0.5f : 1.0f);
            v->md[v->nmodes] = fm_exp2f(-9.9658f / (T[k] * ring * SR));
            v->mph[v->nmodes] = 0.0f;
            v->nmodes++;
            if (twin && eng == ENG_BOWL && v->nmodes < 8) {          /* a bowl's partials come in beating pairs */
                v->minc[v->nmodes] = (pf + 0.4f + 1.1f * frand()) * ISR;
                v->ma[v->nmodes] = a * 0.5f;
                v->md[v->nmodes] = v->md[v->nmodes - 1];
                v->mph[v->nmodes] = frand();
                v->nmodes++;
            }
        }
        v->mdec = t2c(eng == ENG_KALIMBA ? 0.004f : 0.012f);           /* the strike's own noise */
        break;
    }
    case ENG_SHAKU:
        v->mdec = t2c(0.09f);                                          /* the breath's chiff, and the bend into the note */
        break;
    case ENG_DIDGE: {
        float f = v->f;
        while (f > 98.0f)
            f *= 0.5f;                 /* the didgeridoo sounds where it does: 50 .. 100 Hz */
        v->f = f;
        if (!stolen)
            v->ph[1] = v->ph[0] + 0.22f;   /* (two saws a fifth of a period apart: the lips' pulse) */
        if (v->ph[1] >= 1.0f)
            v->ph[1] -= 1.0f;
        break;
    }
    default:
        break;
    }
}

static voice_t *voice_alloc(int pool)
{
    int32_t i, lo, hi, best = -1;
    float be = 10.0f;
    if (pool) {
        lo = NKV;
        hi = dsp_ctl.eco ? NKV + 3 : NV;   /* (the CPU guard's last step: fewer events) */
    } else {                           /* the keys: as many as the CPU guard allows */
        lo = 0;
        hi = dsp_ctl.voices >= 2u && dsp_ctl.voices <= NKV ? (int32_t)dsp_ctl.voices : NKV;
        for (i = hi; i < NKV; i++)     /* (voices above the limit fade out) */
            if (vo[i].on && vo[i].stage < 3)
                vo[i].stage = 3;
    }
    for (i = lo; i < hi; i++)
        if (!vo[i].on)
            return &vo[i];
    for (i = lo; i < hi; i++) {        /* steal: the quietest released, else the quietest */
        float e = vo[i].env + (vo[i].stage == 3 ? 0.0f : 1.0f);
        if (e < be) {
            be = e;
            best = i;
        }
    }
    return best >= 0 ? &vo[best] : 0;
}

/* the keys' envelope; a plucked string rings out by its own decay (CHAR), so its envelope only shapes the release */
static void key_env(voice_t *v)
{
    float sus = sp[P_SUSTAIN];
    if ((v->eng == ENG_PLUCK || v->eng == ENG_SITAR || v->eng == ENG_BOWL || v->eng == ENG_HANDPAN ||
         v->eng == ENG_KALIMBA) && sus < 0.9f)
        sus = 0.9f;
    env_times(v, 0.002f * fm_exp2f(sp[P_ATTACK] * 12.0f), 0.02f * fm_exp2f(sp[P_DECAY] * 9.2f), sus,
              0.02f * fm_exp2f(sp[P_RELEASE] * 9.6f));
}

static void key_on(int32_t id, int32_t note, uint32_t velu)
{
    voice_t *v;
    float vel = (float)velu * (1.0f / 127.0f), pan;
    int32_t i;
    for (i = 0; i < NKV; i++)          /* the same id again: release the old one first */
        if (vo[i].on && vo[i].id == id && vo[i].stage < 3)
            vo[i].stage = 3;
    v = voice_alloc(0);
    if (!v)
        return;
    pan = ((float)(note - 64) * (1.0f / 24.0f)) * pv(P_WIDTH);
    voice_start(v, dsp_param[P_ENGINE] % NENGINES, (float)note, vel, sp[P_TONE], sp[P_CHAR], pan, 1.0f);
    v->pool = 0;
    v->id = id;
    v->hold = -1;
    key_env(v);
}

static void key_off(int32_t id)
{
    int32_t i;
    for (i = 0; i < NKV; i++)
        if (vo[i].on && vo[i].id == id && vo[i].hold < 0 && vo[i].stage < 3)
            vo[i].stage = 3;
}

/* a key voice for the bloom arpeggio: released by itself after `gate` seconds */
static void arp_note(int32_t note, uint32_t velu, float gate)
{
    voice_t *v = voice_alloc(0);
    float vel = (float)velu * (1.0f / 127.0f);
    if (!v)
        return;
    voice_start(v, dsp_param[P_ENGINE] % NENGINES, (float)note, vel * (0.6f + 0.4f * frand()), sp[P_TONE], sp[P_CHAR],
                brand() * pv(P_WIDTH), 1.0f);
    dsp_viz.arp_count++;
    v->pool = 0;
    v->id = -1000;
    v->hold = (int32_t)(gate * SR);
    key_env(v);
}

/* an atmosphere event: a bell, a pluck, a swell, a hit */
static void event_note(int32_t note, int eng, float vel, float dur)
{
    voice_t *v = voice_alloc(1);
    const world_t *w = cp.w;
    float tone = (float)w->ev_tone * (1.0f / 127.0f), chr = (float)w->ev_char * (1.0f / 127.0f);
    float pan = brand() * 0.85f;
    uint32_t k;
    if (!v)
        return;
    voice_start(v, eng, (float)note + tape_st, vel, tone, chr, pan, 1.0f);
    v->pool = 1;
    v->tp = tape_st;
    v->id = -2000;
    if (eng == ENG_BOOM)
        dsp_viz.hits++;
    switch (eng) {
    case ENG_PAD:
    case ENG_CHOIR:
    case ENG_VIOLIN:
    case ENG_SAX:
    case ENG_SHAKU:
    case ENG_DIDGE:
    case ENG_GROWL:
    case ENG_BOWED:                    /* swells */
        env_times(v, 1.5f + 2.5f * frand(), 2.0f, 0.8f, 3.0f + 3.0f * frand());
        v->hold = (int32_t)((dur + 2.0f) * SR);
        break;
    case ENG_BOOM:
        env_times(v, 0.004f, 3.5f, 0.0f, 4.0f);
        v->hold = (int32_t)(5.0f * SR);
        break;
    case ENG_BRAAM:
        env_times(v, 0.05f, 2.5f, 0.35f, 3.5f);
        v->hold = (int32_t)(dur * SR);
        break;
    case ENG_BOWL:
    case ENG_HANDPAN:
    case ENG_KALIMBA:
    case ENG_SITAR:                    /* they ring by themselves: the envelope only holds them */
        env_times(v, 0.002f, 1.0f, 1.0f, 4.0f);
        v->hold = (int32_t)((dur + (eng == ENG_BOWL ? 10.0f : 4.0f)) * SR);
        break;
    default:                           /* struck */
        env_times(v, 0.003f, 2.5f + 3.5f * frand(), 0.0f, 3.0f);
        v->hold = (int32_t)(dur * SR);
        break;
    }
    k = dsp_viz.ev_count % VIZ_EV;
    dsp_viz.ev_note[k] = (int8_t)note;
    dsp_viz.ev_pan[k] = pan;
    dsp_viz.ev_seq[k] = ++dsp_viz.ev_count;
}

/* ================================================================ composer ops === */
static int chord_quality(void)
{
    int32_t third = (cp.chord[1] - cp.chord[0] + 120) % 12, fifth = -1, i;
    for (i = 0; i < 4; i++) {          /* (some shapes have no 3rd: their 2nd tone is a 4th or a 2nd) */
        int32_t d = (cp.chord[i] - cp.chord[0] + 120) % 12;
        if (d == 7 || d == 6 || d == 8)
            fifth = d;
    }
    if (third == 4)
        return fifth == 8 ? 3 : 0;
    if (third == 3)
        return fifth == 6 ? 2 : 1;
    return 4;
}

static void chord_build(void)
{
    const world_t *w = cp.w;
    int32_t i;
    for (i = 0; i < 4; i++)
        cp.chord[i] = deg_note(cp.deg + w->shape[i]);
    for (i = 0; i < NDR; i++) {        /* voice-leading: each drone to its tone's octave nearest where it is */
        int32_t pc = cp.chord[i], best = pc, bd = 1000, o;
        for (o = -4; o <= 4; o++) {
            int32_t c = pc + 12 * o, d;
            if (c < w->drone_lo || c > w->drone_hi + 5)
                continue;
            d = c - (int32_t)dr[i].tgt;
            d = d < 0 ? -d : d;
            if (d < bd) {
                bd = d;
                best = c;
            }
        }
        dr[i].tgt = (float)best;
    }
    for (i = 0; i < NSYM; i++) {       /* the sympathetic strings: the chord's first three tones, middle register */
        int32_t n = cp.chord[i];
        while (n < 50)
            n += 12;
        while (n > 74)
            n -= 12;
        sym_len[i] = SR / mtof((float)n) - (1.0f - 0.6f) / 0.6f;
    }
    {                                  /* the sub: the chord's root, low */
        int32_t s = cp.chord[0];
        while (s > 40)
            s -= 12;
        while (s < 28)
            s += 12;
        sub_note = (float)s;
    }
    dsp_viz.degree = (uint8_t)(((cp.deg % w->nsc) + w->nsc) % w->nsc);
    dsp_viz.key = (uint8_t)(cp.key % 12);
    dsp_viz.chord_q = (uint8_t)chord_quality();
    for (i = 0; i < 4; i++)
        dsp_viz.chord[i] = (int8_t)cp.chord[i];
    dsp_viz.scale_root = (int8_t)(deg_note(0) + 12);
}

static void chord_next(int force_key)
{
    const world_t *w = cp.w;
    int32_t i, tot = 0, r, d = 0;
    uint32_t wt[7];
    for (i = 0; i < w->nsc; i++) {     /* the Markov step: the world's weights, a repeat less likely */
        wt[i] = w->degw[i] * 4u + 1u;
        if (i == ((cp.deg % w->nsc) + w->nsc) % w->nsc)
            wt[i] = wt[i] / 4u + 1u;
        tot += (int32_t)wt[i];
    }
    r = irand(tot);
    for (i = 0; i < w->nsc; i++) {
        r -= (int32_t)wt[i];
        if (r < 0) {
            d = i;
            break;
        }
    }
    cp.prev_deg = cp.deg;
    cp.deg = d;
    if (want_variant != cur_variant) {  /* a new mode begins on a chord, never mid-chord */
        cur_variant = want_variant;
        cur_scale = cur_variant ? VARIANT[cp.wi].scale : w->scale;
        dsp_viz.mode = cur_variant ? VARIANT[cp.wi].mode : w->mode;
        dsp_viz.variant = cur_variant;
    }
    cp.since_mod++;
    if (force_key || (cp.since_mod > 3 && frand() * 127.0f < (float)w->modulate * 0.6f)) {
        int32_t k = cp.key + w->mod_step[rnd() & 1u];
        while (k > (int32_t)w->key + 6)
            k -= 12;
        while (k < (int32_t)w->key - 6)
            k += 12;
        cp.key = k;
        cp.since_mod = 0;
    }
    chord_build();
    sc.rev_sent = 0;
    if (cp.since_mod == 0)
        pulse_make();                  /* a new key: the ostinato changes its figure */
    cp.t_chord = 0.0f;
    cp.chord_len = 48.0f * fm_exp2f(-3.6f * sp[P_EVOLVE]) * (0.7f + 0.6f * frand());
    if (frand() < 0.45f) {             /* a cinematic swell rides this chord */
        cp.swell_tgt = 0.5f + 0.5f * frand();
    }
    if (w->boom && frand() * 127.0f < (float)w->boom * 0.45f)
        cp.boom_t = 0.05f + 0.4f * frand();
}

static void world_enter(uint8_t wi, int morph)
{
    int32_t i;
    float inten = sc.inten;
    cp.w = &WORLDS[wi % NWORLDS];
    cp.wi = (uint8_t)(wi % NWORLDS);
    cur_scale = cp.w->scale;
    cur_texture = cp.w->texture;
    cur_variant = want_variant = 0;
    dsp_viz.mode = cp.w->mode;
    dsp_viz.texture = cur_texture;
    dsp_viz.variant = 0;
    cp.key = cp.w->key;
    cp.deg = 0;
    cp.since_mod = 0;
    cp.phrase_left = 0;
    cp.boom_t = -1.0f;
    cp.swell = cp.swell_v = cp.swell_tgt = 0.0f;
    if (!morph)
        for (i = 0; i < NDR; i++)
            dr[i].tgt = (float)(cp.w->drone_lo + 6 * i + 3);
    chord_build();                     /* (a morph: each drone voice-leads from where it is into the new world) */
    if (!morph)
        for (i = 0; i < NDR; i++)      /* (silent: the drones start on their notes) */
            dr[i].note = dr[i].tgt;
    cp.t_chord = 0.0f;
    cp.chord_len = 48.0f * fm_exp2f(-3.6f * sp[P_EVOLVE]);
    cp.ev_t = 1.0f + 2.0f * frand();
    score_enter();
    if (morph) {                       /* the new world takes up the arc about where the old one was */
        sc.inten = inten;
        sc.arc = inten < 0.4f ? fm_maxf(inten - 0.2f, 0.0f) * 1.25f : 0.25f + 0.3f * fm_minf((inten - 0.4f) * 1.67f, 1.0f);
    }
    world_cur = cp.wi;
    dsp_viz.world = cp.wi;
}

/* events: a Poisson stream, sometimes a short stepwise phrase */
static void events_step(float dt)
{
    const world_t *w = cp.w;
    float dens = sp[P_DENSITY], rate;
    if (cp.boom_t >= 0.0f) {
        cp.boom_t -= dt;
        if (cp.boom_t < 0.0f) {
            int32_t n = cp.chord[0];
            while (n > 33)
                n -= 12;
            while (n < 21)
                n += 12;
            event_note(n, ENG_BOOM, 0.9f, 5.0f);
            cp.boom_t = -1.0f;
        }
    }
    if (cp.phrase_left > 0) {
        cp.phrase_t -= dt;
        if (cp.phrase_t <= 0.0f) {
            int32_t n;
            cp.phrase_deg += (int32_t)(rnd() % 5u) - 2;
            n = deg_note(cp.phrase_deg);
            while (n < w->ev_lo)
                n += 12;
            while (n > w->ev_hi)
                n -= 12;
            event_note(n, w->ev_engine, 0.35f + 0.4f * frand(), 1.5f + 2.0f * frand());
            cp.phrase_left--;
            cp.phrase_t = (0.25f + 0.7f * frand()) * (1.4f - dens * 0.8f);
        }
        return;
    }
    if (dens < 0.01f)
        return;
    cp.ev_t -= dt;
    if (cp.ev_t > 0.0f)
        return;
    rate = 0.22f * dens * dens + 0.02f;            /* events a second: 1 a minute .. 14 a minute: room for the keys */
    cp.ev_t = -fm_logf(0.02f + 0.98f * frand()) / rate;
    {
        int32_t n, deg;
        if (frand() < 0.65f)
            n = cp.chord[irand(4)];                 /* a chord tone */
        else {
            deg = cp.deg + irand(w->nsc);           /* a scale tone */
            n = deg_note(deg);
        }
        n += 12 * (int32_t)(rnd() % 3u);
        while (n < w->ev_lo)
            n += 12;
        while (n > w->ev_hi)
            n -= 12;
        event_note(n, w->ev_engine, 0.3f + 0.6f * frand(), 2.0f + 4.0f * frand());
        if (frand() < 0.08f + 0.15f * dens) {       /* and now and then a short phrase follows */
            cp.phrase_left = 1 + irand(2);
            cp.phrase_deg = cp.deg + irand(w->nsc);
            cp.phrase_t = 0.3f + 0.6f * frand();
        }
    }
}

/* ---------------------------------------------------------------- the score --- */
/* how an engine's note lives: 0 struck (its envelope decays it), 1 sung (it swells and holds), 2 rung (it rings
 * out by itself) */
static int eng_kind(int eng)
{
    switch (eng) {
    case ENG_PAD:
    case ENG_CHOIR:
    case ENG_BOWED:
    case ENG_VIOLIN:
    case ENG_SAX:
    case ENG_SHAKU:
    case ENG_DIDGE:
    case ENG_GROWL:
        return 1;
    case ENG_PLUCK:
    case ENG_SITAR:
    case ENG_BOWL:
    case ENG_HANDPAN:
    case ENG_KALIMBA:
        return 2;
    default:
        return 0;
    }
}
/* a score note: an event voice with its own envelope (a: attack, d: decay, s: sustain, r: release, hold: s) */
static voice_t *score_note(int32_t note, int eng, float vel, float a, float d, float sus, float r, float hold, float pan)
{
    voice_t *v = voice_alloc(1);
    const world_t *w = cp.w;
    uint32_t k;
    if (!v)
        return 0;
    voice_start(v, eng, (float)note + tape_st, vel, (float)w->ev_tone * (1.0f / 127.0f),
                (float)w->ev_char * (1.0f / 127.0f), pan, 1.0f);
    v->pool = 1;
    v->tp = tape_st;
    v->id = -3000;
    if (eng == ENG_BOOM || eng == ENG_BRAAM)
        dsp_viz.hits++;
    env_times(v, a, d, sus, r);
    v->hold = (int32_t)(hold * SR);
    k = dsp_viz.ev_count % VIZ_EV;
    dsp_viz.ev_note[k] = (int8_t)note;
    dsp_viz.ev_pan[k] = pan;
    dsp_viz.ev_seq[k] = ++dsp_viz.ev_count;
    return v;
}

static int32_t into(int32_t n, int32_t lo, int32_t hi)   /* a note moved by octaves into [lo, hi] */
{
    while (n < lo)
        n += 12;
    while (n > hi)
        n -= 12;
    return n;
}

static void theme_make(void)          /* the world's theme: a short line that steps more than it leaps */
{
    int32_t i, d = 0;
    static const int8_t STEP[8] = {1, -1, 2, -2, 1, -1, 3, -3};
    static const float DUR[4] = {0.75f, 1.0f, 1.5f, 2.25f};
    sc.theme[0] = 0;
    sc.theme_dur[0] = DUR[1 + irand(3)];
    for (i = 1; i < THEME_N; i++) {
        d += STEP[irand(8)];
        if (d > 5)
            d -= 3;
        if (d < -3)
            d += 3;
        sc.theme[i] = (int8_t)d;
        sc.theme_dur[i] = DUR[irand(4)];
    }
    sc.theme[THEME_N - 1] = (int8_t)(frand() < 0.5f ? 0 : 2);   /* it comes home, or to the third */
    sc.theme_dur[THEME_N - 1] = 3.0f;
}

static void pulse_make(void)          /* the ostinato: eight eighths over the chord's tones */
{
    static const int8_t PATTERNS[6][8] = {
        {0, 2, 4, 2, 1, 2, 4, 2}, {0, -1, 2, 4, 0, -1, 2, 5}, {0, 4, 2, 4, 1, 4, 2, 4},
        {0, 1, 2, 4, 2, 1, -1, 2}, {4, 2, 0, 2, 5, 2, 0, -1}, {0, -1, 4, -1, 2, -1, 5, 1}};
    int32_t i, p = irand(6);
    if (SCORE[cp.wi].tanpura) {        /* Pa, Sa', Sa', Sa: the tanpura's turn, over and over */
        static const int8_t TANPURA[8] = {1, 4, 4, 0, 1, 4, 4, 0};   /* (4: the root an octave up) */
        for (i = 0; i < 8; i++)
            sc.pulse[i] = TANPURA[i];
        return;
    }
    for (i = 0; i < 8; i++)
        sc.pulse[i] = PATTERNS[p][i];
    if (frand() < 0.5f)                /* and a variant: one step changed */
        sc.pulse[1 + irand(7)] = (int8_t)(irand(6) - 1);
}

static void arc_new(void)
{
    const score_t *s = &SCORE[cp.wi];
    float len = (float)s->arc_min + frand() * (float)(s->arc_max - s->arc_min);
    sc.arc = 0.0f;
    sc.arc_len = len * (1.5f - sp[P_EVOLVE]);    /* EVOLVE up: the arcs pass sooner */
    sc.peak_hit = 0;
}

static void score_enter(void)
{
    int32_t i;
    arc_new();
    sc.inten = 0.2f;
    theme_make();
    pulse_make();
    sc.theme_t = 45.0f + 40.0f * frand();   /* (the world opens with drones alone) */
    sc.th_n = 0;
    sc.pulse_arc = (uint8_t)(frand() < 0.45f);
    sc.pulse_g = 0.0f;
    sc.pulse_on = 0;
    sc.pulse_t = 0.0f;
    sc.pulse_i = 0;
    sc.rz_on = 0;
    sc.rz_env = 0.0f;
    sc.rev_sent = 0;
    for (i = 0; i < 3; i++) {
        sc.halo_ph[i] = frand();
        sc.halo_tr[i] = frand();
        sc.halo_note[i] = 0.0f;
    }
}

static float smooth01(float x)
{
    x = fm_clampf(x, 0.0f, 1.0f);
    return x * x * (3.0f - 2.0f * x);
}

static void score_step(float dt)
{
    const score_t *s = &SCORE[cp.wi];
    const world_t *w = cp.w;
    float p, I;
    /* the arc */
    sc.arc += dt / sc.arc_len;
    if (sc.arc >= 1.0f) {
        arc_new();
        if (frand() < 0.5f)            /* a new arc: often a new theme too */
            theme_make();
        sc.pulse_arc = (uint8_t)(frand() < 0.45f);
        if (frand() < 0.4f)            /* and sometimes the world's other mode and texture */
            want_variant = (uint8_t)!cur_variant;
    }
    p = sc.arc;
    if (p < 0.25f) {
        sc.stage = 0;
        I = 0.2f + 0.2f * (p * 4.0f);
    } else if (p < 0.55f) {
        sc.stage = 1;
        I = 0.4f + 0.6f * smooth01((p - 0.25f) * (1.0f / 0.3f));
    } else if (p < 0.72f) {
        sc.stage = 2;
        I = 1.0f;
    } else {
        sc.stage = 3;
        I = 1.0f - 0.8f * smooth01((p - 0.72f) * (1.0f / 0.28f));
    }
    sc.inten += (I - sc.inten) * fm_minf(dt * 0.5f, 1.0f);
    dsp_viz.arc_stage = sc.stage;
    dsp_viz.intensity = sc.inten;
    /* the peak arrives: the dark worlds hit it with a braam, the bright ones with a bloom of the theme */
    if (sc.stage == 2 && !sc.peak_hit) {
        sc.peak_hit = 1;
        if (s->braam && frand() * 127.0f < (float)s->braam) {
            int32_t r = into(cp.chord[0], 33, 44);
            score_note(r, ENG_BRAAM, 0.9f, 0.04f, 2.8f, 0.3f, 4.0f, 3.5f, -0.2f);
            score_note(r + 7, ENG_BRAAM, 0.7f, 0.06f, 2.8f, 0.3f, 4.0f, 3.5f, 0.25f);
        } else
            sc.theme_t = 0.0f;
    }
    /* the theme: every so often, more often as the arc rises; on the chord's root, in the event register */
    if (sc.th_n > 0) {
        sc.th_next -= dt;
        if (sc.th_next <= 0.0f) {
            int32_t i = sc.th_i, d = sc.th_base + sc.theme[i], n;
            if (frand() < 0.15f)       /* a variation */
                d += (rnd() & 1u) ? 1 : -1;
            n = into(deg_note(d), w->ev_lo, w->ev_hi);
            {
                int kind = eng_kind(s->theme_eng);  /* sung, rung, or struck */
                score_note(n, s->theme_eng, 0.32f + 0.2f * sc.inten, kind == 1 ? 0.4f : 0.003f, 2.5f,
                           kind == 1 ? 0.7f : kind == 2 ? 1.0f : 0.0f, kind == 2 ? 3.0f : 2.5f,
                           sc.theme_dur[i] * (kind == 2 ? 2.5f : 1.1f), brand() * 0.4f);
            }
            sc.th_next = sc.theme_dur[i] * (1.0f + 0.15f * brand());
            sc.th_i++;
            sc.th_n--;
        }
    } else if (sp[P_DENSITY] > 0.02f) {
        sc.theme_t -= dt * (0.4f + 1.2f * sc.inten) * (0.3f + sp[P_DENSITY]);
        if (sc.theme_t <= 0.0f) {
            sc.th_i = 0;
            sc.th_n = frand() < 0.8f ? 3 + irand(2) : THEME_N;   /* mostly a fragment, now and then whole */
            sc.th_base = cp.deg;
            sc.th_next = 0.0f;
            sc.theme_t = 70.0f + 80.0f * frand();
        }
    }
    /* the pulse: in with the rise, out as it fades */
    if (s->pulse_lvl) {
        if (s->tanpura)
            sc.pulse_on = 1;
        else if (!sc.pulse_on && sc.inten > 0.88f && sc.pulse_arc)   /* (only at some arcs' peaks: the keys' room) */
            sc.pulse_on = 1;
        else if (sc.pulse_on && sc.inten < 0.7f)
            sc.pulse_on = 0;
        sc.pulse_g += ((sc.pulse_on ? 1.0f : 0.0f) - sc.pulse_g) * fm_minf(dt * 0.15f, 1.0f);
        sc.pulse_t -= dt;
        if (sc.pulse_t <= 0.0f) {
            float step = 30.0f / (float)s->pulse_bpm;                      /* an eighth */
            int32_t v = sc.pulse[sc.pulse_i & 7];
            sc.pulse_t += step * (sc.pulse_i & 1 ? 0.94f : 1.06f);          /* a breath of swing */
            if (v >= 0 && sc.pulse_g > 0.05f && sp[P_DENSITY] > 0.02f && (s->tanpura || !(sc.pulse_i & 1))) {   /* (quarters) */
                int32_t n = into(cp.chord[v & 3] + (v >= 4 ? 12 : 0), s->pulse_lo, s->pulse_lo + 19);
                float vel = (s->tanpura ? 0.6f : (sc.pulse_i & 7) == 0 ? 0.5f : 0.36f) * (float)s->pulse_lvl * (1.0f / 127.0f) *
                            sc.pulse_g;
                if (eng_kind(s->pulse_eng) == 2)  /* (it rings by itself: held, then let go) */
                    score_note(n, s->pulse_eng, vel, 0.002f, 1.0f, 1.0f, 1.2f, s->tanpura ? 2.6f : 0.6f,
                               (sc.pulse_i & 1) ? 0.35f : -0.35f);
                else if (eng_kind(s->pulse_eng) == 1)   /* (a sung engine: short breaths, not overlapping swells) */
                    score_note(n, s->pulse_eng, vel, 0.02f, 0.35f, 0.0f, 0.25f, 0.2f, (sc.pulse_i & 1) ? 0.35f : -0.35f);
                else
                    score_note(n, s->pulse_eng, vel, 0.003f, 1.2f + 0.8f * frand(), 0.0f, 0.8f, 0.35f,
                               (sc.pulse_i & 1) ? 0.35f : -0.35f);
            }
            sc.pulse_i++;
        }
    }
    /* into the chord change: a noise riser and a reversed swell, while the arc is up */
    {
        float left = cp.chord_len - cp.t_chord;
        if (sc.inten > 0.5f && s->riser && left < 3.0f && left > 0.2f && !sc.rev_sent) {
            sc.rev_sent = 1;
            if (frand() * 127.0f < (float)s->riser) {
                sc.rz_on = 1;
                sc.rz_ph = 0.0f;
                score_note(into(cp.chord[2], w->ev_lo - 12, w->ev_hi - 12), ENG_PAD, 0.6f, left * 0.9f, 0.1f, 1.0f, 0.18f,
                           left, brand() * 0.5f);
            }
        }
        if (sc.rz_on) {
            sc.rz_ph += dt / 3.0f;
            sc.rz_env = sc.rz_ph * sc.rz_ph * sc.rz_ph * (float)s->riser * (1.0f / 127.0f);
            svf_set(&sc.rz_f, 300.0f * fm_exp2f(sc.rz_ph * 4.5f), 2.5f);
            if (left <= 0.03f || sc.rz_ph >= 1.0f)
                sc.rz_on = 0;
        } else {
            sc.rz_env *= 0.82f;        /* (out in ~10 ms, not cut: no click) */
            if (sc.rz_env < 1e-6f)     /* (and then zero, not on into denormals) */
                sc.rz_env = 0.0f;
        }
    }
    /* the halo: the chord's upper tones, two octaves up, each with its own slow tremolo */
    {
        int32_t i;
        for (i = 0; i < 3; i++) {
            float t = (float)into(cp.chord[i + 1] + 24, 72, 96);
            sc.halo_note[i] = sc.halo_note[i] < 1.0f ? t : sc.halo_note[i] + (t - sc.halo_note[i]) * fm_minf(dt * 0.6f, 1.0f);
            sc.halo_tr[i] += dt * (0.07f + 0.05f * (float)i);
            if (sc.halo_tr[i] >= 1.0f)
                sc.halo_tr[i] -= 1.0f;
        }
    }
}

static void composer_step(float dt)
{
    uint8_t rr = dsp_ctl.reroll;
    if (rr != reroll_seen) {
        reroll_seen = rr;
        chord_next(frand() < 0.5f);
    }
    cp.t_chord += dt;
    if (cp.t_chord >= cp.chord_len)
        chord_next(0);
    /* the swell: up over a third of the chord, then away */
    if (cp.swell_tgt > 0.0f) {
        cp.swell += (cp.swell_tgt - cp.swell) * dt * 0.25f;
        if (cp.t_chord > cp.chord_len * 0.4f)
            cp.swell_tgt = 0.0f;
    } else
        cp.swell += (0.0f - cp.swell) * dt * 0.12f;
    dsp_viz.swell = cp.swell;
    if (atmos_g > 0.02f || atmos_tgt > 0.0f) {
        events_step(dt * (0.4f + 1.2f * sc.inten));   /* the events thicken with the arc */
        score_step(dt);
    }
}

/* ==================================================================== drones === */
static void drones_control(float dt, float bright, float glide)
{
    const world_t *w = cp.w;
    float shape = (float)w->drone_shape * (1.0f / 127.0f), motion = sp[P_MOTION], drift = sp[P_DRIFT];
    float lfo = sin_t(lfo_ph[0]);
    int32_t i;
    for (i = 0; i < NDR; i++) {
        drone_t *d = &dr[i];
        float f, fc, det;
        d->note += (d->tgt - d->note) * glide;
        if ((d->lvl_t -= dt) <= 0.0f) {          /* a new breath */
            d->lvl_tgt = 0.45f + 0.55f * frand();
            d->lvl_t = 3.0f + 9.0f * frand();
        }
        d->lvl += (d->lvl_tgt - d->lvl) * dt * 0.25f;
        if ((d->wan_t -= dt) <= 0.0f) {
            d->wan_tgt = brand();
            d->wan_t = 4.0f + 8.0f * frand();
        }
        d->wan += (d->wan_tgt - d->wan) * dt * 0.15f;
        if ((d->drift_t -= dt) <= 0.0f) {
            d->drift_tgt = brand() * (3.0f + 30.0f * drift);
            d->drift_t = 2.0f + 6.0f * frand();
        }
        d->drift += (d->drift_tgt - d->drift) * dt * 0.3f;
        f = mtof(d->note + d->drift * 0.01f + tape_st);
        det = (0.003f + 0.006f * shape) * (1.0f + drift);
        d->dt[0] = f * (1.0f + det) * ISR;
        d->dt[1] = f * (1.0f - det) * ISR;
        d->dt[2] = f * ISR;
        d->idt[0] = 1.0f / d->dt[0];
        d->idt[1] = 1.0f / d->dt[1];
        fc = f * (1.5f + 10.0f * shape * shape) * bright * fm_exp2f(motion * 1.6f * (d->wan * 0.7f + lfo * 0.3f) +
                                                                     cp.swell * 1.8f + 1.4f * (sc.inten - 0.5f));
        d->pan_ph += dt * (0.011f + 0.004f * (float)i);              /* a minute or so across */
        if (d->pan_ph >= 1.0f)
            d->pan_ph -= 1.0f;
        d->pan = fm_clampf(d->pan_base + 0.3f * sin_t(d->pan_ph) * (0.4f + sp[P_WIDTH]), -0.95f, 0.95f);
        svf_set(&d->fc, fc + 60.0f, 0.9f + 0.6f * shape);
        dsp_viz.drone_note[i] = d->note + tape_st;
        dsp_viz.drone_lvl[i] = d->lvl;
    }
}

/* ============================================================== render: voices === */
static float bus_k[2][CB], bus_e[2][CB], bus_d[2][CB], bus_t[2][CB], bus_s[CB];

static inline int env_step(voice_t *v)        /* 0: the voice is done */
{
    switch (v->stage) {
    case 0:
        v->env += (1.25f - v->env) * v->ac;
        if (v->env >= 1.0f) {
            v->env = 1.0f;
            v->stage = 1;
        }
        break;
    case 1:
        v->env += (v->sl - v->env) * v->dc;
        if (v->sl < 0.001f && v->env < 0.0005f)
            return 0;
        break;
    case 3:
        v->env -= v->env * v->rc;
        if (v->env < 0.0002f)
            return 0;
        break;
    default:
        break;
    }
    return 1;
}

static void voice_render(voice_t *v, float *ol, float *orr, float bright)
{
    uint32_t i;
    float out[CB];
    float tr = v->pool ? fm_exp2f((tape_st - v->tp) * (1.0f / 12.0f)) : 1.0f;   /* (the tape moved since it began) */
    float f = v->f * tr, tone = v->tone, chr = v->chr, vel = v->vel, ps;
    int alive = 1;
    v->press_s += (v->press - v->press_s) * 0.05f;
    ps = v->press_s;
    v->age += CBF * ISR;
    if (v->hold >= 0) {
        v->hold -= (int32_t)CB;
        if (v->hold < 0 && v->stage < 3)
            v->stage = 3;
        if (v->hold < 0)
            v->hold = 0x7FFFFFFF;      /* (released once) */
    }
    switch (v->eng) {
    case ENG_PAD: {
        float det = 0.002f + 0.012f * chr, dt0 = f * (1.0f + det) * ISR, dt1 = f * (1.0f - det) * ISR,
              dt2 = f * 0.5f * ISR, i0 = 1.0f / dt0, i1 = 1.0f / dt1, sub = 0.25f + 0.5f * chr, fc, b;
        fc = f * (1.0f + 24.0f * tone * tone * (0.5f + 0.5f * vel)) * bright * (0.6f + 0.7f * v->env) *
             fm_exp2f(2.0f * ps);
        svf_set(&v->f1, fc, 0.8f);
        for (i = 0; i < CB; i++) {
            float s = (saw(&v->ph[0], dt0, i0) + saw(&v->ph[1], dt1, i1)) * 0.5f;
            v->ph[2] += dt2;
            if (v->ph[2] >= 1.0f)
                v->ph[2] -= 1.0f;
            s += sin_t(v->ph[2]) * sub;
            s = svf_run(&v->f1, &v->ic1, &v->ic2, s, &b);
            if (!env_step(v))
                alive = 0;
            out[i] = s * v->env * 0.55f;
        }
        break;
    }
    case ENG_GLASS: {
        static const float RATIO[8] = {1.0f, 2.0f, 3.0f, 3.5f, 4.0f, 5.0f, 6.98f, 9.0f};
        float rt = RATIO[(int32_t)(chr * 7.99f)], dt0 = f * ISR, dt1 = f * rt * ISR, dt2 = f * 1.0035f * ISR;
        /* the FM index in radians; Carson's rule keeps the sidebands (f + (index+1) * modulator) under 16 kHz, so
         * nothing folds back past Nyquist however high the note or the ratio */
        float idx = (0.3f + 3.0f * tone) * (0.5f + 0.5f * vel) + ps * 1.5f;
        idx = fm_clampf(idx, 0.0f, fm_maxf((16000.0f - f) / (f * rt) - 1.0f, 0.0f)) * (1.0f / FM_TWO_PI);   /* (in turns) */
        for (i = 0; i < CB; i++) {
            float m;
            v->ph[0] += dt0;
            v->ph[1] += dt1;
            v->ph[2] += dt2;
            if (v->ph[0] >= 1.0f)
                v->ph[0] -= 1.0f;
            if (v->ph[1] >= 1.0f)
                v->ph[1] -= 1.0f;
            if (v->ph[2] >= 1.0f)
                v->ph[2] -= 1.0f;
            v->menv -= v->menv * v->mdec;
            m = sin_t(v->ph[1]) * idx * (0.15f + 0.85f * v->menv);
            if (!env_step(v))
                alive = 0;
            out[i] = (sin_t(v->ph[0] + m) + 0.6f * sin_t(v->ph[2] + m * 0.5f)) * v->env * 0.42f;
        }
        break;
    }
    case ENG_CHOIR: {
        /* vowels oo, oh, ah, eh, ee: two formants, TONE morphs */
        static const float F1[5] = {300.0f, 450.0f, 730.0f, 530.0f, 290.0f}, F2[5] = {870.0f, 830.0f, 1090.0f, 1840.0f, 2250.0f};
        float x = tone * 3.999f, fr, a, b2, vib, dt0, dt1, i0, i1, breath = 0.05f + 0.45f * chr;
        int32_t k = (int32_t)x;
        fr = x - (float)k;
        v->vib += CBF * ISR * 5.1f;
        if (v->vib >= 1.0f)
            v->vib -= 1.0f;
        vib = fm_exp2f(sin_t(v->vib) * (0.004f + 0.01f * ps) * fm_minf(v->age * 0.5f, 1.0f));
        dt0 = f * vib * 1.004f * ISR;
        dt1 = f * vib * 0.996f * ISR;
        i0 = 1.0f / dt0;
        i1 = 1.0f / dt1;
        svf_set(&v->f1, (F1[k] + (F1[k + 1] - F1[k]) * fr) * (0.8f + 0.4f * bright * 0.5f), 7.0f);
        svf_set(&v->f2, (F2[k] + (F2[k + 1] - F2[k]) * fr), 9.0f);
        for (i = 0; i < CB; i++) {
            float s = saw(&v->ph[0], dt0, i0) + saw(&v->ph[1], dt1, i1) + brand() * breath;
            svf_run(&v->f1, &v->ic1, &v->ic2, s, &a);
            svf_run(&v->f2, &v->jc1, &v->jc2, s, &b2);
            if (!env_step(v))
                alive = 0;
            out[i] = (a * v->f1.k + 0.55f * b2 * v->f2.k) * v->env * 1.6f;   /* (band-pass peaks at Q: k undoes it) */
        }
        break;
    }
    case ENG_BOWED: {
        float vib, dt0, dt1, i0, i1, fc, b, noise = 0.02f + 0.3f * chr;
        v->vib += CBF * ISR * 5.4f;
        if (v->vib >= 1.0f)
            v->vib -= 1.0f;
        vib = fm_exp2f(sin_t(v->vib) * (0.003f + 0.012f * ps) * fm_minf(v->age, 1.0f));
        dt0 = f * vib * ISR;
        dt1 = f * vib * 1.0021f * ISR;
        i0 = 1.0f / dt0;
        i1 = 1.0f / dt1;
        fc = f * (1.5f + 9.0f * tone) * bright * (0.5f + 0.6f * v->env + 0.8f * ps);
        svf_set(&v->f1, fc, 1.1f);
        svf_set(&v->f2, 1100.0f + 900.0f * tone, 2.5f);   /* the body */
        for (i = 0; i < CB; i++) {
            float s = saw(&v->ph[0], dt0, i0) * 0.6f + saw(&v->ph[1], dt1, i1) * 0.4f, lp, bd;
            s += brand() * noise * v->env;
            lp = svf_run(&v->f1, &v->ic1, &v->ic2, s, &b);
            svf_run(&v->f2, &v->jc1, &v->jc2, lp, &bd);
            if (!env_step(v))
                alive = 0;
            out[i] = (lp + bd * 0.6f) * v->env * 0.55f;
        }
        break;
    }
    case ENG_SITAR:
    case ENG_PLUCK: {
        float *buf = ks_buf[v - vo], len = fm_minf(v->klen / tr, (float)KS_N - 4.0f), c = v->kdc, fb = v->kfb,
              bz = v->kbz, thr = 0.35f * (1.0f - bz);
        int32_t w = v->kw;
        for (i = 0; i < CB; i++) {
            float rp = (float)w - len, fr, y, z;
            int32_t r0;
            if (rp < 0.0f)
                rp += (float)KS_N;
            r0 = (int32_t)rp;
            fr = rp - (float)r0;
            y = buf[r0 & (KS_N - 1)] + (buf[(r0 + 1) & (KS_N - 1)] - buf[r0 & (KS_N - 1)]) * fr;
            v->klp += (y - v->klp) * c;
            z = v->klp;
            if (bz > 0.0f) {           /* the jawari: a bridge the string leans on from one side, so it buzzes while loud */
                if (z > thr)
                    z = thr + (z - thr) * 0.3f;
                v->kdcs += (z - v->kdcs) * 0.002f;
                z -= v->kdcs;          /* (the one-sided bridge leaves DC: out of the loop) */
            }
            buf[w] = fm_flush(z * fb);
            w = (w + 1) & (KS_N - 1);
            if (!env_step(v))
                alive = 0;
            out[i] = y * v->env * 2.0f;   /* (the burst's highs die in the first periods: the ring is quieter than the pluck) */
        }
        v->kw = w;
        v->klp = fm_flush(v->klp);
        v->kdcs = fm_flush(v->kdcs);
        if (bz > 0.0f) {               /* the sitar sets its sympathetic strings going */
            for (i = 0; i < CB; i++)
                sym_in[i] += out[i] * v->lvl;
        }
        break;
    }
    case ENG_VIOLIN: {
        /* a bowed string: the Helmholtz sawtooth, the bow's rasp at each slip, the bridge hill, vibrato that arrives late */
        float vib, dt0, i0, fc, b, nz = 0.03f + 0.3f * chr + 0.25f * ps;
        v->vib += CBF * ISR * 5.8f;
        if (v->vib >= 1.0f)
            v->vib -= 1.0f;
        vib = fm_exp2f(sin_t(v->vib) * (0.002f + 0.008f * ps + 0.004f * fm_minf(v->age * 0.7f, 1.0f)) *
                       fm_minf(v->age * 1.5f, 1.0f));
        dt0 = f * vib * ISR;
        i0 = 1.0f / dt0;
        fc = f * (2.0f + 12.0f * tone) * bright * (0.5f + 0.6f * v->env + 0.7f * ps);
        svf_set(&v->f1, fc, 0.9f);
        svf_set(&v->f2, 2800.0f, 1.8f);                 /* the bridge hill */
        for (i = 0; i < CB; i++) {
            float x = saw(&v->ph[0], dt0, i0), lp, hill, slip = v->ph[0] < 0.12f ? 1.0f : 0.25f;
            x += brand() * nz * slip;
            lp = svf_run(&v->f1, &v->ic1, &v->ic2, x, &b);
            svf_run(&v->f2, &v->jc1, &v->jc2, lp, &hill);
            if (!env_step(v))
                alive = 0;
            out[i] = (lp + hill * v->f2.k * 0.9f) * v->env * 0.5f;
        }
        break;
    }
    case ENG_SAX: {
        /* a reed and a cone: a saw whose brightness follows the breath, a brassy formant, breath at the start, growl */
        float vib, dt0, i0, fc, b, e2 = v->env * v->env, br = (0.03f + 0.2f * chr) * (1.0f - 0.6f * v->env);
        v->vib += CBF * ISR * 4.9f;
        if (v->vib >= 1.0f)
            v->vib -= 1.0f;
        vib = fm_exp2f(sin_t(v->vib) * (0.003f + 0.006f * ps) * fm_minf(v->age * 0.8f, 1.0f));
        dt0 = f * vib * ISR;
        i0 = 1.0f / dt0;
        fc = f * (1.3f + 9.0f * tone * e2 + 6.0f * ps) * bright;
        svf_set(&v->f1, fc, 1.2f);
        svf_set(&v->f2, 1150.0f + 500.0f * tone, 2.0f);
        v->ph[3] += CBF * ISR * 27.0f;                  /* the growl's flutter */
        if (v->ph[3] >= 1.0f)
            v->ph[3] -= 1.0f;
        for (i = 0; i < CB; i++) {
            float x = saw(&v->ph[0], dt0, i0) * (1.0f + ps * 0.45f * sin_t(v->ph[3])) + brand() * br, lp, fm;
            lp = svf_run(&v->f1, &v->ic1, &v->ic2, x, &b);
            svf_run(&v->f2, &v->jc1, &v->jc2, lp, &fm);
            if (!env_step(v))
                alive = 0;
            out[i] = (lp * 0.8f + fm * v->f2.k * 0.7f) * v->env * 0.55f;
        }
        break;
    }
    case ENG_DIDGE: {
        /* the lips' buzz (a narrow pulse) through a mouth whose two formants keep moving, breath pulses, growl */
        float dt0 = f * ISR, i0 = 1.0f / dt0, mouth;
        v->vib += CBF * ISR * (0.25f + 0.9f * chr);     /* the mouth's movement */
        if (v->vib >= 1.0f)
            v->vib -= 1.0f;
        v->ph[2] += CBF * ISR * 0.4f;                   /* the breath's cycle */
        if (v->ph[2] >= 1.0f)
            v->ph[2] -= 1.0f;
        mouth = 0.5f + 0.5f * sin_t(v->vib) * (0.6f + 0.4f * sin_t(v->vib * 2.3f + 0.1f));
        svf_set(&v->f1, (280.0f + 520.0f * mouth) * (0.8f + 0.4f * tone), 7.0f);
        svf_set(&v->f2, (1100.0f + 1300.0f * (1.0f - mouth)) * (0.8f + 0.4f * tone), 6.0f + 6.0f * ps);
        {
            float breath = 1.0f - 0.3f * fm_maxf(sin_t(v->ph[2]), 0.0f);
            for (i = 0; i < CB; i++) {
                float x = saw(&v->ph[0], dt0, i0) - saw(&v->ph[1], dt0, i0), a, c2;
                x += brand() * (0.04f + 0.3f * ps);
                svf_run(&v->f1, &v->ic1, &v->ic2, x, &a);
                svf_run(&v->f2, &v->jc1, &v->jc2, x, &c2);
                if (!env_step(v))
                    alive = 0;
                out[i] = (x * 0.18f + a * v->f1.k * 0.9f + c2 * v->f2.k * 0.5f) * v->env * breath * 0.85f;
            }
        }
        break;
    }
    case ENG_GROWL: {
        /* a dubstep bass. Two saws a few cents apart and an FM growl go through a resonant lowpass that wobbles on
         * the world's tempo (CHAR: 1/2, 1/4, 1/8, 1/8T, 1/16 of the bar's beats, locked to the grid), then into a
         * hard drive; a vowel's formant (oo .. ah) talks with the wobble; a clean sine holds the low end under it.
         * TONE: how far the wobble opens, and how dirty. Pressing harder opens it further. */
        static const float WMUL[5] = {0.5f, 1.0f, 2.0f, 3.0f, 4.0f};
        float d0 = f * 1.006f * ISR, d1 = f * 0.994f * ISR, i0 = 1.0f / d0, i1 = 1.0f / d1, dsub = f * ISR;
        float lph, wob, open, fc, drive, idx, mk;
        int32_t wd = (int32_t)(chr * 4.99f);
        lph = md.bar_ph * 4.0f * WMUL[wd > 4 ? 4 : wd];
        lph -= (float)(int32_t)lph;
        wob = 0.5f - 0.5f * sin_t(lph + 0.25f);         /* 0 on the grid's beat, open between */
        wob = wob * wob * (3.0f - 2.0f * wob);
        open = fm_minf(0.15f + 0.85f * tone + 0.35f * ps, 1.0f);
        fc = f * 1.3f + (90.0f + 4800.0f * open * open) * wob * bright;
        svf_set(&v->f1, fm_minf(fc, 11000.0f), 1.6f + 2.4f * wob);
        svf_set(&v->f2, 330.0f + 1150.0f * wob, 5.5f);  /* the vowel */
        drive = 1.8f + 7.0f * open * open + 2.0f * vel;
        idx = (0.5f + 3.0f * wob * open) * (1.0f / 6.2832f);   /* (the FM's index, in turns) */
        mk = 0.3f + 0.7f * wob;
        for (i = 0; i < CB; i++) {
            float x, lp, bp, g, vb, c, m;
            v->vib += dsub;                              /* (the fundamental's phase: the sine, the FM) */
            if (v->vib >= 1.0f)
                v->vib -= 1.0f;
            m = v->vib * 2.0f;
            m -= (float)(int32_t)m;
            c = v->vib + idx * sin_t(m);
            c -= (float)(int32_t)c;
            if (c < 0.0f)
                c += 1.0f;
            x = (saw(&v->ph[0], d0, i0) + saw(&v->ph[1], d1, i1)) * 0.45f + sin_t(c) * 0.55f;
            lp = svf_run(&v->f1, &v->ic1, &v->ic2, x, &bp);
            g = fm_clampf(lp * drive, -1.5f, 1.5f);      /* the grit */
            g = g - g * g * g * (1.0f / 6.75f);
            svf_run(&v->f2, &v->jc1, &v->jc2, g, &vb);
            if (!env_step(v))
                alive = 0;
            out[i] = ((g * 0.5f + vb * v->f2.k * 0.45f * mk) + sin_t(v->vib) * 0.5f) * v->env * 0.3f;
        }
        v->ic1 = fm_flush(v->ic1);
        v->ic2 = fm_flush(v->ic2);
        v->jc1 = fm_flush(v->jc1);
        v->jc2 = fm_flush(v->jc2);
        break;
    }
    case ENG_SHAKU: {
        /* bamboo: a near-sine with a little 2nd and 3rd, breath through a band at the note, a chiff, a bend up into it */
        float vib, dt0, b, air = 0.25f + 0.6f * chr + 0.5f * ps;
        v->menv -= v->menv * (1.0f - fm_expf(-CBF / (0.09f * SR)));
        v->vib += CBF * ISR * 5.0f;
        if (v->vib >= 1.0f)
            v->vib -= 1.0f;
        vib = fm_exp2f(sin_t(v->vib) * (0.004f + 0.01f * ps) * fm_minf(fm_maxf(v->age - 0.4f, 0.0f), 1.0f) -
                       0.06f * v->menv);                /* (the meri: from below into the note) */
        dt0 = f * vib * ISR;
        svf_set(&v->f1, f * vib, 6.0f);
        for (i = 0; i < CB; i++) {
            float x, n = brand(), bb;
            v->ph[0] += dt0;
            if (v->ph[0] >= 1.0f)
                v->ph[0] -= 1.0f;
            x = sin_t(v->ph[0]) + (0.22f * tone) * sin_t(v->ph[0] * 2.0f) + 0.07f * sin_t(v->ph[0] * 3.0f);
            svf_run(&v->f1, &v->ic1, &v->ic2, n, &bb);
            if (!env_step(v))
                alive = 0;
            out[i] = (x * 0.55f + bb * v->f1.k * air * 1.2f + n * v->menv * v->menv * 0.25f) * v->env * 0.6f;
        }
        (void)b;
        break;
    }
    case ENG_BOWL:
    case ENG_HANDPAN:
    case ENG_KALIMBA: {
        /* partials, each its own decay; a soft strike noise at the start */
        float nk = v->eng == ENG_KALIMBA ? 0.25f : v->eng == ENG_HANDPAN ? 0.35f : 0.12f, b;
        int32_t k, nm = v->nmodes;
        svf_set(&v->f1, v->eng == ENG_KALIMBA ? 3000.0f : 700.0f, 0.8f);
        for (i = 0; i < CB; i++) {
            float x = 0.0f, n;
            for (k = 0; k < nm; k++) {
                float p = v->mph[k] + v->minc[k] * tr;
                if (p >= 1.0f)
                    p -= 1.0f;
                v->mph[k] = p;
                x += sin_t(p) * v->ma[k];
                v->ma[k] *= v->md[k];
            }
            v->menv -= v->menv * v->mdec;
            n = svf_run(&v->f1, &v->ic1, &v->ic2, brand(), &b) * v->menv * nk * v->vel;
            if (!env_step(v))
                alive = 0;
            out[i] = (x * 0.42f + n) * v->env;
        }
        for (k = 0; k < nm; k++)
            v->ma[k] = fm_flush(v->ma[k] < 1e-5f ? 0.0f : v->ma[k]);
        if (nm && v->ma[0] < 1e-4f && v->stage < 3)
            v->stage = 3;              /* (rung out: the voice is free) */
        break;
    }
    case ENG_TINES: {
        float dt0 = f * ISR, dt3 = f * 14.0f * ISR, idx = (0.4f + 2.2f * tone) * (0.3f + 0.7f * vel) + ps;
        /* (the same rule: index * 0.25 turns = index * pi/2 radians, the modulator at the carrier) */
        idx = fm_minf(idx, fm_maxf((16000.0f - f) / f - 1.0f, 0.0f) * (4.0f / FM_TWO_PI));
        float tine = chr * 0.3f * vel * fm_clampf(1.0f - (f * 14.0f - 7000.0f) * (1.0f / 6000.0f), 0.0f, 1.0f);
        idx *= fm_clampf(1.0f - (f - 1500.0f) * (1.0f / 4000.0f), 0.1f, 1.0f);
        for (i = 0; i < CB; i++) {
            float m, me;
            v->ph[0] += dt0;
            if (v->ph[0] >= 1.0f)
                v->ph[0] -= 1.0f;
            v->ph[3] += dt3;
            if (v->ph[3] >= 1.0f)
                v->ph[3] -= 1.0f;
            v->menv -= v->menv * v->mdec;
            me = v->menv;
            m = sin_t(v->ph[0]) * idx * me;
            if (!env_step(v))
                alive = 0;
            out[i] = (sin_t(v->ph[0] + m * 0.25f) + sin_t(v->ph[3]) * tine * me * me) * v->env * 0.5f;
        }
        break;
    }
    case ENG_BRAAM: {
        /* a brass-like low hit: three saws, a low-pass that blares open and closes, driven a little */
        float dt0 = f * 0.997f * ISR, dt1 = f * 1.003f * ISR, dt2 = f * 2.0f * ISR, i0 = 1.0f / dt0, i1 = 1.0f / dt1,
              i2 = 1.0f / dt2, b;
        v->menv -= v->menv * (1.0f - fm_expf(-CBF / (0.7f * SR)));
        svf_set(&v->f1, f * (1.5f + 22.0f * v->menv * v->menv) * (0.4f + 0.6f * vel), 1.3f);
        for (i = 0; i < CB; i++) {
            float x = saw(&v->ph[0], dt0, i0) + saw(&v->ph[1], dt1, i1) + 0.5f * saw(&v->ph[2], dt2, i2), y;
            y = svf_run(&v->f1, &v->ic1, &v->ic2, x * 0.5f, &b);
            y = fm_clampf(y * 1.6f, -1.5f, 1.5f);
            y = y - y * y * y * (1.0f / 6.75f);
            if (!env_step(v))
                alive = 0;
            out[i] = y * v->env * 0.7f;
        }
        break;
    }
    case ENG_BOOM: {
        float b;
        svf_set(&v->f1, 300.0f, 0.7f);
        for (i = 0; i < CB; i++) {
            float fn, s;
            v->menv -= v->menv * v->mdec;
            fn = f * (1.0f + 2.5f * v->menv * v->menv);
            v->ph[0] += fn * ISR;
            if (v->ph[0] >= 1.0f)
                v->ph[0] -= 1.0f;
            s = svf_run(&v->f1, &v->ic1, &v->ic2, brand(), &b) * v->menv * 1.6f;
            if (!env_step(v))
                alive = 0;
            out[i] = (sin_t(v->ph[0]) + s) * v->env * 0.9f;
        }
        break;
    }
    default:
        alive = 0;
        for (i = 0; i < CB; i++)
            out[i] = 0.0f;
        break;
    }
    {
        float gl = v->gl * v->lvl, gr = v->gr * v->lvl;
        for (i = 0; i < CB; i++) {
            ol[i] += out[i] * gl;
            orr[i] += out[i] * gr;
        }
    }
    v->menv = fm_flush(v->menv < 1e-5f ? 0.0f : v->menv);   /* (no denormals in a long sustain) */
    if (!alive)
        v->on = 0;
}

static void drones_render(float *ol, float *orr)
{
    uint32_t i, k;
    const float shape = (float)cp.w->drone_shape * (1.0f / 127.0f);
    const float ws = 0.35f + 0.65f * shape, wsin = 1.0f - 0.6f * shape;
    for (k = 0; k < NDR; k++) {
        drone_t *d = &dr[k];
        float b, g = d->lvl * 0.3f, gl = g * fm_sqrtf(0.5f * (1.0f - d->pan)), gr = g * fm_sqrtf(0.5f * (1.0f + d->pan));
        for (i = 0; i < CB; i++) {
            float s = (saw(&d->ph[0], d->dt[0], d->idt[0]) + saw(&d->ph[1], d->dt[1], d->idt[1])) * 0.5f * ws, y;
            d->ph[2] += d->dt[2];
            if (d->ph[2] >= 1.0f)
                d->ph[2] -= 1.0f;
            s += sin_t(d->ph[2]) * wsin;
            y = svf_run(&d->fc, &d->ic1, &d->ic2, s, &b);
            ol[i] += y * gl;
            orr[i] += y * gr;
        }
    }
}

/* ================================================================== texture === */
static inline void tx_set(svfc_t *c, float f, float q)   /* the textures' filters, at the tape's speed */
{
    svf_set(c, fm_minf(f * tape_r, 16000.0f), q);
}

static void texture_control(float dt, float bright)
{
    int type = cur_texture;
    int32_t c;
    if ((tx.gust_t -= dt) <= 0.0f) {
        tx.gust_tgt = 0.25f + 0.75f * frand() * frand() * 1.3f;
        tx.gust_t = 1.5f + 6.0f * frand();
    }
    tx.gust += (tx.gust_tgt - tx.gust) * dt * 0.5f;
    for (c = 0; c < 2; c++) {
        tx.wan[c] += (brand() * 0.5f - tx.wan[c] * 0.2f) * dt;
        tx.wan[c] = fm_clampf(tx.wan[c], -1.0f, 1.0f);
    }
    for (c = 0; c < 4; c++) {                       /* (sparse inputs: the filters ring down to zero, not denormals) */
        tx.ic[c][0] = fm_flush(tx.ic[c][0]);
        tx.ic[c][1] = fm_flush(tx.ic[c][1]);
    }
    tx.wave_ph += dt * 0.085f;                      /* sea: a wave every ~12 s */
    if (tx.wave_ph >= 1.0f)
        tx.wave_ph -= 1.0f;
    switch (type) {
    case TX_WIND:
        for (c = 0; c < 2; c++)
            tx_set(&tx.c[c], (500.0f + 900.0f * tx.gust) * fm_exp2f(1.2f * tx.wan[c]) * bright, 2.2f + 2.0f * tx.gust);
        tx_set(&tx.c[2], 180.0f * bright, 0.7f);
        break;
    case TX_RAIN:
        tx_set(&tx.c[0], 3200.0f * bright, 1.2f);
        tx_set(&tx.c[1], 5200.0f * bright, 1.2f);
        tx_set(&tx.c[2], 900.0f * bright, 0.6f);
        break;
    case TX_EMBER:
        tx_set(&tx.c[0], 2600.0f * bright, 0.9f);
        tx_set(&tx.c[1], 1800.0f * bright, 0.9f);
        tx_set(&tx.c[2], 260.0f, 0.7f);
        break;
    case TX_AIR:                                    /* air that sings the chord: resonances two octaves up */
        tx_set(&tx.c[0], mtof((float)cp.chord[1] + 24.0f) * (0.97f + 0.06f * tx.wan[0]), 22.0f);
        tx_set(&tx.c[1], mtof((float)cp.chord[2] + 24.0f) * (0.97f + 0.06f * tx.wan[1]), 22.0f);
        tx_set(&tx.c[2], mtof((float)cp.chord[3] + 36.0f), 18.0f);
        tx_set(&tx.c[3], 6000.0f * bright, 0.7f);
        break;
    case TX_SEA: {
        float wv = sin_t(tx.wave_ph) * 0.5f + 0.5f;
        wv = wv * wv;
        tx.gust = 0.15f + 0.85f * wv;
        tx_set(&tx.c[0], (250.0f + 2200.0f * wv) * bright, 0.7f);
        tx_set(&tx.c[1], (300.0f + 2600.0f * wv) * bright, 0.7f);
        break;
    }
    case TX_DEEP:
    default:
        tx_set(&tx.c[0], 90.0f + 60.0f * tx.gust, 1.4f);
        tx_set(&tx.c[1], 110.0f + 50.0f * tx.gust, 1.4f);
        tx_set(&tx.c[2], 420.0f * bright, 3.0f);
        break;
    }
}

static inline float pink(float *p, float w)     /* Paul Kellet's economy pink: three poles */
{
    p[0] = 0.99765f * p[0] + w * 0.0990460f;
    p[1] = 0.96300f * p[1] + w * 0.2965164f;
    p[2] = 0.57000f * p[2] + w * 1.0526913f;
    return (p[0] + p[1] + p[2] + w * 0.1848f) * 0.25f;
}

static void texture_render(float *ol, float *orr)
{
    uint32_t i;
    float b, g = tx.gust;
    switch (cur_texture) {
    case TX_WIND:
        for (i = 0; i < CB; i++) {
            float nl = pink(tx.pink[0], brand()), nr = pink(tx.pink[1], brand()), bl, br, low;
            svf_run(&tx.c[0], &tx.ic[0][0], &tx.ic[0][1], nl, &bl);
            svf_run(&tx.c[1], &tx.ic[1][0], &tx.ic[1][1], nr, &br);
            low = svf_run(&tx.c[2], &tx.ic[2][0], &tx.ic[2][1], nl + nr, &b);
            ol[i] += (bl * 1.6f + low * 0.5f) * g;
            orr[i] += (br * 1.6f + low * 0.5f) * g;
        }
        break;
    case TX_RAIN:
        for (i = 0; i < CB; i++) {
            float hl, hr, hiss, n = brand(), lp;
            uint32_t r = rnd();
            if ((r & 0xFFFu) < 26u)                 /* a drop: ~280 a second, each side its own */
                tx.dust_env[(r >> 12) & 1u] = 0.3f + 0.7f * (float)((r >> 13) & 0xFFu) * (1.0f / 255.0f);
            tx.dust_env[0] = tx.dust_env[0] > 1e-5f ? tx.dust_env[0] * 0.93f : 0.0f;
            tx.dust_env[1] = tx.dust_env[1] > 1e-5f ? tx.dust_env[1] * 0.91f : 0.0f;
            svf_run(&tx.c[0], &tx.ic[0][0], &tx.ic[0][1], n * tx.dust_env[0], &hl);
            svf_run(&tx.c[1], &tx.ic[1][0], &tx.ic[1][1], brand() * tx.dust_env[1], &hr);
            lp = svf_run(&tx.c[2], &tx.ic[2][0], &tx.ic[2][1], n, &b);
            hiss = (n - lp) * 0.05f;
            ol[i] += hl * 1.4f + hiss + lp * 0.12f;
            orr[i] += hr * 1.4f + hiss + lp * 0.12f;
        }
        break;
    case TX_EMBER:
        for (i = 0; i < CB; i++) {
            float cl, crr, n = brand(), warm;
            uint32_t r = rnd();
            if ((r & 0x3FFFu) < 9u)                 /* crackles, sparse, sharp, random size */
                tx.dust_env[(r >> 14) & 1u] = (float)((r >> 16) & 0xFFu) * (1.0f / 255.0f);
            tx.dust_env[0] = tx.dust_env[0] > 1e-5f ? tx.dust_env[0] * 0.6f : 0.0f;
            tx.dust_env[1] = tx.dust_env[1] > 1e-5f ? tx.dust_env[1] * 0.6f : 0.0f;
            svf_run(&tx.c[0], &tx.ic[0][0], &tx.ic[0][1], tx.dust_env[0] * (n > 0.0f ? 1.0f : -1.0f), &cl);
            svf_run(&tx.c[1], &tx.ic[1][0], &tx.ic[1][1], tx.dust_env[1] * (n > 0.0f ? -1.0f : 1.0f), &crr);
            warm = svf_run(&tx.c[2], &tx.ic[2][0], &tx.ic[2][1], pink(tx.pink[0], n), &b) * (0.6f + 0.4f * g);
            ol[i] += cl * 2.5f + warm * 0.7f;
            orr[i] += crr * 2.5f + warm * 0.7f;
        }
        break;
    case TX_AIR:
        for (i = 0; i < CB; i++) {
            float n = brand(), a0, a1, a2, hl, hb;
            svf_run(&tx.c[0], &tx.ic[0][0], &tx.ic[0][1], n, &a0);
            svf_run(&tx.c[1], &tx.ic[1][0], &tx.ic[1][1], n, &a1);
            svf_run(&tx.c[2], &tx.ic[2][0], &tx.ic[2][1], n, &a2);
            hl = svf_run(&tx.c[3], &tx.ic[3][0], &tx.ic[3][1], n, &hb);
            hl = (n - hl) * 0.012f;                 /* a breath of high air */
            ol[i] += (a0 * 0.9f + a2 * 0.5f) * (0.5f + 0.5f * g) + hl;
            orr[i] += (a1 * 0.9f + a2 * 0.5f) * (0.5f + 0.5f * g) + hl;
        }
        break;
    case TX_SEA:
        for (i = 0; i < CB; i++) {
            float l, r;
            l = svf_run(&tx.c[0], &tx.ic[0][0], &tx.ic[0][1], pink(tx.pink[0], brand()), &b);
            r = svf_run(&tx.c[1], &tx.ic[1][0], &tx.ic[1][1], pink(tx.pink[1], brand()), &b);
            ol[i] += l * g * 1.1f;
            orr[i] += r * g * 1.1f;
        }
        break;
    case TX_DEEP:
    default:
        for (i = 0; i < CB; i++) {
            float n = pink(tx.pink[0], brand()), l, r, bb;
            svf_run(&tx.c[0], &tx.ic[0][0], &tx.ic[0][1], n, &l);
            svf_run(&tx.c[1], &tx.ic[1][0], &tx.ic[1][1], pink(tx.pink[1], brand()), &r);
            svf_run(&tx.c[2], &tx.ic[2][0], &tx.ic[2][1], n, &bb);
            ol[i] += l * 2.2f + bb * 0.25f * g;
            orr[i] += r * 2.2f + bb * 0.25f * g;
        }
        break;
    }
}

/* =================================================================== effects === */
static void fdn_set(float t60, int freeze)
{
    int32_t i;
    for (i = 0; i < 8; i++)                         /* each line's gain: -60 dB in t60, whatever its length */
        fdn_g[i] = freeze ? 0.99995f : fm_exp2f(-9.9658f * (float)FDN_LEN[i] / (t60 * SR));
}
static float fdn_dc, fdn_st[8];

static inline float ap_run(int32_t k, float x, float g)
{
    float *b = ap_line[k], d = b[ap_w[k]], y = d - g * x;
    b[ap_w[k]] = x + g * y;
    if (++ap_w[k] >= AP_LEN[k])
        ap_w[k] = 0;
    return y;
}

/* ===================================================================== init === */
void dsp_init(uint32_t seed)
{
    int32_t i;
    float *m = fdn_mem;
    rng = seed ? seed : 0x1234567u;
    for (i = 0; i < 1025; i++)
        sin_tab[i] = fm_sinf((float)i * (FM_TWO_PI / 1024.0f));
    for (i = 0; i < 8; i++) {
        fdn_line[i] = m;
        fdn_size[i] = FDN_LEN[i] + FDN_PAD;
        m += fdn_size[i];
        fdn_w[i] = 0;
        fdn_st[i] = 0.0f;
    }
    m = ap_mem;
    for (i = 0; i < 4; i++) {
        ap_line[i] = m;
        m += AP_LEN[i];
    }
    for (i = 0; i < NPARAM; i++)
        sp[i] = (float)dsp_param[i] * (1.0f / 127.0f);
    sp_c = t2c_cb(0.06f);
    for (i = 0; i < NDR; i++) {
        dr[i].pan = dr[i].pan_base = -0.75f + 0.5f * (float)i;
        dr[i].pan_ph = 0.25f * (float)i;
        dr[i].lvl = 0.6f;
        dr[i].tgt = 50.0f;
    }
    dl_time = 0.3f * SR;
    if (!dsp_ctl.voices)
        dsp_ctl.voices = NKV;
    world_enter(dsp_ctl.world, 0);
    reroll_seen = dsp_ctl.reroll;
    atmos_g = 0.0f;
    out_gain = 0.0f;
}

void dsp_panic(void)
{
    int32_t i;
    for (i = 0; i < NV; i++)
        vo[i].on = 0;
    nheld = 0;
    nq_r = nq_w;
}

/* ==================================================================== render === */
static void queue_run(void)
{
    while (nq_r != nq_w) {
        nev_t e = nq[nq_r % NQ];
        int32_t i;
        nq_r++;
        if (e.type == 1) {
            if (dsp_ctl.bloom) {
                if (nheld < NHELD) {
                    held_id[nheld] = e.id;
                    held_note[nheld] = e.note;
                    held_vel[nheld] = e.v;
                    nheld++;
                }
                if (nheld == 1)
                    arp_t = 0.0f;     /* the first key blooms at once */
            } else
                key_on(e.id, e.note, e.v);
        } else if (e.type == 2) {
            for (i = 0; i < nheld; i++)
                if (held_id[i] == e.id) {
                    held_id[i] = held_id[nheld - 1];
                    held_note[i] = held_note[nheld - 1];
                    held_vel[i] = held_vel[nheld - 1];
                    nheld--;
                    break;
                }
            key_off(e.id);
        } else if (e.type == 3) {
            for (i = 0; i < NKV; i++)
                if (vo[i].on && vo[i].id == e.id)
                    vo[i].press = (float)e.v * (1.0f / 127.0f);
        } else if (e.type == 4) {
            for (i = 0; i < NKV; i++)
                if (vo[i].on && vo[i].stage < 3)
                    vo[i].stage = 3;
            nheld = 0;
        }
    }
    if (!dsp_ctl.bloom && nheld)
        nheld = 0;
}

static void arp_step(float dt)
{
    float interval, gate;
    if (!dsp_ctl.bloom || nheld == 0)
        return;
    arp_t -= dt;
    if (arp_t > 0.0f)
        return;
    interval = 1.2f * fm_exp2f(-3.9f * sp[P_ARATE]);
    arp_t = interval * (0.8f + 0.4f * frand());          /* humanised: never quite a grid */
    if (frand() > 0.1f + 0.9f * sp[P_ACHANCE])
        return;
    {
        int32_t k = irand(nheld), oct = irand((int32_t)(sp[P_ASPREAD] * 3.99f) + 1), n = held_note[k] + 12 * oct;
        gate = interval * (0.2f + 5.8f * sp[P_AGATE] * sp[P_AGATE]);
        while (n > 96)                   /* (higher, the bright engines only alias) */
            n -= 12;
        arp_note(n, held_vel[k], gate);
    }
}

void dsp_render(int32_t *lr, uint32_t n, uint32_t master_q12)
{
    uint32_t done = 0;
    float gain_tgt = (float)master_q12 * (1.0f / 4096.0f) * 8300000.0f;
    queue_run();
    while (done < n) {
        uint32_t i, k, m = n - done < CB ? n - done : CB;
        float bright, glide, dt = CBF * ISR, space, lv_k, lv_e, lv_d, lv_t, lv_s, sh_amt, dly_send, dly_fb, dtime,
                             chorus, wow, rev_in_g, wet, dry, dry_k, width, g_amt, g_len, g_gap, g_range, g_norm,
                             g_pitch;
        int capt = dsp_ctl.capture;
        int frz = dsp_ctl.freeze;
        /* ---------------------------------------------------------- control --- */
        for (k = 0; k < NPARAM; k++) {
            float t = (float)dsp_param[k] * (1.0f / 127.0f), d = t - sp[k];
            sp[k] = fm_fabsf(d) < 1e-5f ? t : sp[k] + d * sp_c;    /* (lands exactly: no denormal crawl) */
        }
        {
            int change = dsp_ctl.world % NWORLDS != world_cur;
            uint8_t tex_want = want_variant != cur_variant ? (want_variant ? VARIANT[cp.wi].texture : cp.w->texture)
                                                           : cur_texture;
            if (change) {                /* a new world: a morph (a dip to half, the drones glide over) */
                atmos_tgt = dsp_ctl.play ? 0.45f : 0.0f;
                if ((atmos_g < 0.5f || !dsp_ctl.play) && tx_g < 0.03f)
                    world_enter(dsp_ctl.world % NWORLDS, atmos_g > 0.05f);
            } else
                atmos_tgt = dsp_ctl.play ? 1.0f : 0.0f;
            /* the texture crossfades: out, the new one in */
            if (change || tex_want != cur_texture) {
                tx_g += (0.0f - tx_g) * 0.006f;
                if (!change && tx_g < 0.03f) {
                    cur_texture = tex_want;
                    dsp_viz.texture = cur_texture;
                }
            } else
                tx_g += (1.0f - tx_g) * 0.0025f;
            if (tx_g < 1e-4f)
                tx_g = 0.0f;
        }
        atmos_g += (atmos_tgt - atmos_g) * (atmos_tgt > atmos_g ? 0.0016f : 0.004f);
        if (fm_fabsf(atmos_tgt - atmos_g) < 1e-5f)
            atmos_g = atmos_tgt;
        dsp_viz.atmos = atmos_g;
        bright = fm_exp2f((sp[P_BRIGHT] - 0.5f) * 3.0f);
        glide = t2c_cb(0.4f + 2.5f * fm_exp2f(-2.3f * sp[P_EVOLVE]) * 2.0f);
        lfo_ph[0] += dt * 0.02f * fm_exp2f(sp[P_RATE] * 6.6f);
        if (lfo_ph[0] >= 1.0f)
            lfo_ph[0] -= 1.0f;
        {                              /* the tape: glides to its speed (~0.4 s) */
            float want = (float)fm_clampf((float)dsp_ctl.tape, -2400.0f, 1200.0f) * 0.01f;
            tape_st += (want - tape_st) * t2c_cb(0.13f);
            if (fm_fabsf(want - tape_st) < 0.001f)
                tape_st = want;
            tape_r = fm_exp2f(tape_st * (1.0f / 12.0f));
            dsp_viz.tape = tape_st;
        }
        composer_step(dt * tape_r);    /* (the world's time runs at the tape's speed) */
        arp_step(dt);
        mod_step(dt);
        drones_control(dt * tape_r, bright, fm_minf(glide * tape_r, 1.0f));
        texture_control(dt * tape_r, bright);
        /* the levels: squared knobs */
        /* the duck: down in ~60 ms when the keys play, back over ~1.5 s */
        {
            float tgt = 1.0f - DUCK_DEPTH * fm_minf(key_act, 1.0f);
            duck += (tgt - duck) * (tgt < duck ? 0.35f : 0.015f);
        }
        lv_k = sp[P_KEYLVL] * sp[P_KEYLVL] * KEY_GAIN;
        {
            float ag = atmos_g * WORLD_TRIM[cp.wi] * duck;
            lv_e = sp[P_EVENTS] * sp[P_EVENTS] * 1.3f * ag;
            lv_d = sp[P_DRONE] * sp[P_DRONE] * ag * (1.0f + 0.35f * cp.swell) * (0.75f + 0.45f * sc.inten);
            lv_t = sp[P_TEXTURE] * sp[P_TEXTURE] * 0.5f * ag * tx_g;
            lv_s = sp[P_SUB] * sp[P_SUB] * 0.25f * ag * (0.6f + 0.6f * sc.inten);
        }
        space = sp[P_SPACE];
        sh_amt = sp[P_SHIMMER] * 0.55f * (0.6f + 0.8f * sc.inten);   /* the shimmer blooms at the peak */
        dly_send = sp[P_DELAY];
        g_amt = sp[P_GAMT];
        g_len = (0.02f + 0.2f * sp[P_GSIZE] * sp[P_GSIZE]) * SR;              /* 20 .. 220 ms: the tape holds 500 */
        {
            float overlap = 1.0f + 5.0f * sp[P_GSPRAY];
            g_gap = g_len / overlap;
            g_norm = 3.6f * fm_rsqrtf(overlap);
            g_range = 1500.0f + sp[P_GSPRAY] * ((float)DL_N - 2.6f * g_len - 2000.0f);
            if (g_range < 400.0f)
                g_range = 400.0f;
        }
        g_pitch = sp[P_GPITCH];
        dly_fb = sp[P_FEEDBK] * 0.9f;
        dtime = (0.06f + 0.42f * sp[P_TIME]) * SR;
        chorus = sp[P_CHORUS];
        wow = sp[P_TAPE];
        width = sp[P_WIDTH];
        {
            float t60 = 1.5f * fm_exp2f(sp[P_SIZE] * 4.9f);
            /* a longer tail holds more energy: the input scaled by 1/sqrt(t60) keeps the wet's level */
            rev_in_g = frz ? 0.0f : REV_IN * fm_rsqrtf(t60);
            fdn_set(t60, frz);
        }
        wet = REV_WET * space;                       /* (HAPAX's gain staging: the wet can lead) */
        dry = 1.0f - 0.6f * space * space;
        dry_k = 1.0f - 0.25f * space * space;        /* the keys keep more of their dry: they sit in front */
        {
            float dhz = 12000.0f * fm_exp2f(-3.3f * sp[P_DAMP]);
            fdn_dc = frz ? 0.98f : 1.0f - fm_expf(-FM_TWO_PI * dhz * ISR);
        }
        {                                /* the dive */
            float tgt = dsp_ctl.filter ? 1.0f : 0.0f, gl = 0.05f * fm_exp2f(sp[P_FGLIDE] * 7.3f);   /* 50 ms .. 8 s */
            float fc, q, t = sp[P_FTYPE];
            mf_d += (tgt - mf_d) * fm_minf(CBF * ISR / (gl * 0.4f), 1.0f);
            if (fm_fabsf(tgt - mf_d) < 1e-4f)
                mf_d = tgt;
            dsp_viz.dive = mf_d;
            /* the cutoff glides in octaves: from open (16 kHz) toward CUTOFF (60 Hz .. 12 kHz) as the dive deepens;
             * there the MOTION LFO sweeps it, MOTION deep (up to +-2.5 octaves), at its RATE */
            fc = 13.97f * (1.0f - mf_d) + (5.9f + 7.65f * sp[P_FCUT]) * mf_d +
                 mf_d * sin_t(lfo_ph[0]) * 2.5f * sp[P_MOTION];
            fc = fm_exp2f(fm_clampf(fc, 5.0f, 14.0f));
            dsp_viz.dive_hz = fc;
            q = 0.6f + 5.4f * sp[P_FRES] * sp[P_FRES];
            svf_set(&mf_c, fc, q);
            /* TYPE: 0 low-pass .. 0.5 band-pass .. 1 high-pass (the band-pass at unity, by k) */
            mf_lpw = t < 0.5f ? 1.0f - 2.0f * t : 0.0f;
            mf_hpw = t > 0.5f ? 2.0f * t - 1.0f : 0.0f;
            mf_bpw = (1.0f - mf_lpw - mf_hpw) * mf_c.k;
            mf_gain = 1.0f / (1.0f + 0.12f * (q - 0.6f));               /* resonance doesn't jump the level */
            if (mf_d <= 0.0f) {
                mf_ic[0][0] = mf_ic[0][1] = mf_ic[1][0] = mf_ic[1][1] = 0.0f;
            }
        }
        /* ---------------------------------------------------------- sources --- */
        for (i = 0; i < CB; i++) {
            bus_k[0][i] = bus_k[1][i] = bus_e[0][i] = bus_e[1][i] = 0.0f;
            bus_d[0][i] = bus_d[1][i] = bus_t[0][i] = bus_t[1][i] = bus_s[i] = 0.0f;
        }
        for (i = 0; i < CB; i++)
            sym_in[i] = 0.0f;
        if (mod_tgt == TG_LAYER && mod_g > 0.0005f)
            layer_render();
        {
            uint32_t act = 0;
            for (k = 0; k < NV; k++)
                if (vo[k].on) {
                    if (k < NKV) {
                        voice_render(&vo[k], bus_k[0], bus_k[1], bright);
                        if (vo[k].on) {
                            act |= 1u << k;
                            dsp_viz.key_note[k] = (int8_t)vo[k].note;
                            dsp_viz.key_env[k] = vo[k].env;
                        }
                    } else
                        voice_render(&vo[k], bus_e[0], bus_e[1], bright);
                }
            dsp_viz.key_active = act;
            {                                  /* the sympathetic strings, while anything sets them going */
                float in_e = 0.0f;
                for (i = 0; i < CB; i++)
                    in_e = fm_maxf(in_e, fm_fabsf(sym_in[i]));
                if (in_e > 1e-5f || sym_e > 1e-5f) {
                    float pk = 0.0f;
                    uint32_t q;
                    for (i = 0; i < CB; i++) {
                        float o = 0.0f;
                        for (q = 0; q < NSYM; q++) {
                            float rp = (float)sym_w - sym_len[q], fr, y;
                            int32_t r0;
                            if (rp < 0.0f)
                                rp += (float)KS_N;
                            r0 = (int32_t)rp;
                            fr = rp - (float)r0;
                            y = sym_buf[q][r0 & (KS_N - 1)] + (sym_buf[q][(r0 + 1) & (KS_N - 1)] - sym_buf[q][r0 & (KS_N - 1)]) * fr;
                            sym_lp[q] += (y - sym_lp[q]) * 0.6f;
                            sym_buf[q][sym_w] = fm_flush(sym_lp[q] * 0.9985f + sym_in[i] * 0.04f);
                            o += y;
                        }
                        sym_w = (sym_w + 1) & (KS_N - 1);
                        pk = fm_maxf(pk, fm_fabsf(o));
                        bus_e[0][i] += o * 0.5f;
                        bus_e[1][i] += o * 0.5f;
                    }
                    sym_e = pk;
                    for (q = 0; q < NSYM; q++)
                        sym_lp[q] = fm_flush(sym_lp[q]);
                }
            }
            {
                float ka = 0.0f;
                for (k = 0; k < NKV; k++)
                    if (vo[k].on)
                        ka += vo[k].env * (vo[k].stage == 3 ? 0.5f : 1.0f);
                key_act = ka;
            }
        }
        if (atmos_g > 0.0005f) {
            drones_render(bus_d[0], bus_d[1]);
            texture_render(bus_t[0], bus_t[1]);
            {                                          /* the halo: three sines high above, each breathing */
                float hl = (float)SCORE[cp.wi].halo * (1.0f / 127.0f) * sc.inten * sc.inten * 0.16f;
                if (hl > 0.0005f)
                    for (k = 0; k < 3u; k++) {
                        float hdt = mtof(sc.halo_note[k] + tape_st) * ISR, tr = 0.5f + 0.5f * sin_t(sc.halo_tr[k]), g = hl * tr * tr;
                        float gl = g * (k == 0u ? 0.9f : k == 1u ? 0.7f : 0.4f), gr = g * (k == 0u ? 0.4f : k == 1u ? 0.7f : 0.9f);
                        float ph = sc.halo_ph[k];
                        for (i = 0; i < CB; i++) {
                            float x;
                            ph += hdt;
                            if (ph >= 1.0f)
                                ph -= 1.0f;
                            x = sin_t(ph);
                            bus_d[0][i] += x * gl;
                            bus_d[1][i] += x * gr;
                        }
                        sc.halo_ph[k] = ph;
                    }
            }
            if (sc.rz_env > 0.0005f) {                 /* the riser: noise through a band-pass that climbs */
                float g = sc.rz_env * 0.6f * sc.rz_f.k, b;
                for (i = 0; i < CB; i++) {
                    svf_run(&sc.rz_f, &sc.rz_ic1, &sc.rz_ic2, brand(), &b);
                    bus_e[0][i] += b * g;
                    bus_e[1][i] += b * g * 0.8f;
                }
            } else {
                sc.rz_ic1 = fm_flush(sc.rz_ic1 * 0.5f);
                sc.rz_ic2 = fm_flush(sc.rz_ic2 * 0.5f);
            }
            {                                          /* the sub: a sine under the chord */
                float sdt = mtof(sub_note + tape_st) * ISR;
                for (i = 0; i < CB; i++) {
                    float s;
                    sub_ph += sdt;
                    if (sub_ph >= 1.0f)
                        sub_ph -= 1.0f;
                    s = sin_t(sub_ph) * lv_s;
                    bus_s[i] = s;
                }
            }
        }
        /* ------------------------------------------------------- mix and fx --- */
        for (i = 0; i < m; i++) {
            float kl = bus_k[0][i] * lv_k, kr = bus_k[1][i] * lv_k, el = bus_e[0][i] * lv_e, er = bus_e[1][i] * lv_e;
            float dl = bus_d[0][i] * lv_d, drr = bus_d[1][i] * lv_d, tl = bus_t[0][i] * lv_t, tr = bus_t[1][i] * lv_t;
            float L, R, mid, side, dlo[2], rl, rr, x[8], h[8], cl, cr, gl_out, gr_out;
            /* chorus on the keys: two modulated taps a side */
            ch_buf[0][ch_w] = kl;
            ch_buf[1][ch_w] = kr;
            if (chorus > 0.005f && !dsp_ctl.eco) {
                float d0 = (0.012f + 0.004f * sin_t(ch_ph[0])) * SR, d1 = (0.014f + 0.005f * sin_t(ch_ph[1])) * SR;
                float p0 = (float)ch_w - d0, p1 = (float)ch_w - d1, f0, f1;
                int32_t i0, i1;
                if (p0 < 0.0f)
                    p0 += (float)CH_N;
                if (p1 < 0.0f)
                    p1 += (float)CH_N;
                i0 = (int32_t)p0;
                i1 = (int32_t)p1;
                f0 = p0 - (float)i0;
                f1 = p1 - (float)i1;
                cl = ch_buf[0][i0 & (CH_N - 1)] + (ch_buf[0][(i0 + 1) & (CH_N - 1)] - ch_buf[0][i0 & (CH_N - 1)]) * f0;
                cr = ch_buf[1][i1 & (CH_N - 1)] + (ch_buf[1][(i1 + 1) & (CH_N - 1)] - ch_buf[1][i1 & (CH_N - 1)]) * f1;
                kl = kl * (1.0f - 0.4f * chorus) + cl * 0.7f * chorus;
                kr = kr * (1.0f - 0.4f * chorus) + cr * 0.7f * chorus;
            }
            ch_w = (ch_w + 1u) & (CH_N - 1u);
            ch_ph[0] += 0.27f * ISR;
            ch_ph[1] += 0.33f * ISR;
            if (ch_ph[0] >= 1.0f)
                ch_ph[0] -= 1.0f;
            if (ch_ph[1] >= 1.0f)
                ch_ph[1] -= 1.0f;
            if (mod_g > 0.0005f && mod_tgt == TG_KEYS) {   /* the VCF on the keys: before their limiter */
                kl += (vcf_run(&vcf[0], kl * vcf_in) - kl) * mod_g;
                kr += (vcf_run(&vcf[1], kr * vcf_in) - kr) * mod_g;
            }
            {
                float kp = fm_maxf(fm_fabsf(kl), fm_fabsf(kr)), kg;
                klim_env += (kp - klim_env) * (kp > klim_env ? 0.5f : 0.0003f);
                kg = klim_env > KEY_THR ? KEY_THR / klim_env : 1.0f;
                klim_g += (kg - klim_g) * (kg < klim_g ? 0.5f : 0.0005f);
                kl *= klim_g;
                kr *= klim_g;
            }
            if (mod_g > 0.0005f && mod_tgt == TG_LAYER) {   /* the VCF on its own layer */
                float lg = sp[P_LAYER] * sp[P_LAYER] * mod_g * atmos_g;
                el += vcf_run(&vcf[0], bus_l[0][i]) * lg;
                er += vcf_run(&vcf[1], bus_l[1][i]) * lg;
            }
            L = kl * dry_k + (el + dl + tl + bus_s[i]) * dry;     /* (the dry mix: dry gains here, width below) */
            R = kr * dry_k + (er + drr + tr + bus_s[i]) * dry;
            if (((done + i) & 1u) == 0u) {   /* (the keys' waveform, for the VOICE page) */
                dsp_viz.scope[dsp_viz.scope_w % VIZ_SCOPE] = (kl + kr) * 0.5f;
                dsp_viz.scope_w++;
            }
            pk_d = fm_maxf(pk_d, fm_fabsf(dl));
            pk_t = fm_maxf(pk_t, fm_fabsf(tl));
            pk_e = fm_maxf(pk_e, fm_fabsf(el));
            pk_s = fm_maxf(pk_s, fm_fabsf(bus_s[i]));
            /* tape delay: ping-pong, wow and flutter, darkened and saturated each repeat */
            {
                float tgt = dtime, rp, fr, yl, yr, inl, inr, wl, wr;
                int32_t r0;
                dl_time += (tgt - dl_time) * 0.00008f;           /* a time change bends the pitch, as tape */
                dl_wow += 0.55f * ISR;
                if (dl_wow >= 1.0f)
                    dl_wow -= 1.0f;
                if ((dl_w & 255u) == 0u)
                    dl_flut_tgt = brand();
                dl_flut += (dl_flut_tgt - dl_flut) * 0.003f;
                rp = (float)dl_w - (dl_time + wow * (0.0025f * sin_t(dl_wow) + 0.0006f * dl_flut) * SR);
                while (rp < 0.0f)
                    rp += (float)DL_N;
                r0 = (int32_t)rp;
                fr = rp - (float)r0;
                if (r0 >= DL_N)                /* (a float rounding can land exactly on the end) */
                    r0 -= DL_N;
                {
                    int32_t r1 = r0 + 1 >= DL_N ? 0 : r0 + 1;
                    yl = ((float)dl_buf[0][r0] + ((float)dl_buf[0][r1] - (float)dl_buf[0][r0]) * fr) * (1.0f / 16384.0f);
                    yr = ((float)dl_buf[1][r0] + ((float)dl_buf[1][r1] - (float)dl_buf[1][r0]) * fr) * (1.0f / 16384.0f);
                }
                dlo[0] = yl;
                dlo[1] = yr;
                inl = (kl + el * 0.8f) * dly_send;
                inr = (kr + er * 0.8f) * dly_send;
                if (g_amt > 0.01f) {   /* the grains want the world on the tape */
                    inl += (el + dl + tl) * 0.45f;
                    inr += (er + drr + tr) * 0.45f;
                }
                dl_lp[0] += (yr - dl_lp[0]) * (0.18f + 0.3f * (1.0f - wow));
                dl_lp[1] += (yl - dl_lp[1]) * (0.18f + 0.3f * (1.0f - wow));
                dl_hp[0] += (dl_lp[0] - dl_hp[0]) * 0.01f;
                dl_hp[1] += (dl_lp[1] - dl_hp[1]) * 0.01f;
                wl = (inl + inr) * 0.5f + (dl_lp[0] - dl_hp[0]) * dly_fb;   /* L takes the input and R's repeat */
                wr = inr * 0.25f + (dl_lp[1] - dl_hp[1]) * dly_fb;          /* R mostly L's repeat: ping-pong */
                wl = fm_clampf(wl, -1.9f, 1.9f);
                wr = fm_clampf(wr, -1.9f, 1.9f);
                if (fm_fabsf(wl) > 1e-5f)
                    wl = wl - wl * wl * wl * 0.0925f;  /* tape's soft knee */
                if (fm_fabsf(wr) > 1e-5f)
                    wr = wr - wr * wr * wr * 0.0925f;
                if (!capt) {           /* CAPTURE: the tape keeps what it holds, its echoes stop */
                    dl_buf[0][dl_w] = (int16_t)(wl * 16384.0f);
                    dl_buf[1][dl_w] = (int16_t)(wr * 16384.0f);
                    if (++dl_w >= DL_N)
                        dl_w = 0;
                }
                cap_g += ((capt ? 0.0f : 1.0f) - cap_g) * 0.0025f;
                if (cap_g < 1e-4f)
                    cap_g = 0.0f;
                /* the echoes come back as DELAY sends them (the tape may hold the world for the grains alone) */
                {
                    float ret = fm_minf(dly_send * 4.0f, 1.0f) * cap_g;
                    dlo[0] *= ret;
                    dlo[1] *= ret;
                }
            }
            /* the grains */
            gl_out = gr_out = 0.0f;
            if (g_amt > 0.01f) {
                gr_t -= 1.0f;
                if (gr_t <= 0.0f) {
                    gr_t = g_gap * (0.5f + frand());
                    for (k = 0; k < NGR; k++)
                        if (!grn[k].on)
                            break;
                    if (k < NGR) {
                        grain_t *g = &grn[k];
                        float r = frand(), inc = 1.0f, d, pan;
                        /* PITCH: unison .. octave down .. octave up .. reversed */
                        if (g_pitch > 0.25f && r < fm_minf((g_pitch - 0.25f) * 2.4f, 0.6f) * 0.5f)
                            inc = 0.5f;
                        else if (g_pitch > 0.5f && r > 1.0f - fm_minf((g_pitch - 0.5f) * 2.4f, 0.6f) * 0.5f)
                            inc = 2.0f;
                        if (g_pitch > 0.75f && frand() < (g_pitch - 0.75f) * 2.0f)
                            inc = -inc;
                        inc *= 1.0f + brand() * 0.004f * sp[P_GSPRAY];           /* a few cents apart */
                        g->len = fm_minf(g_len * (0.7f + 0.6f * frand()), (float)DL_N * 0.2f);   /* (<= 100 ms past
                                                                                                 2x: fits the tape) */
                        g->ilen = 1.0f / g->len;
                        d = 64.0f + (inc > 1.0f ? g->len * (inc - 1.0f) : 0.0f) + (inc < 0.0f ? g->len * 0.1f : 0.0f) +
                            frand() * g_range;
                        if (capt)              /* (held tape: anywhere but across its seam) */
                            d = 64.0f + g->len * 2.1f + frand() * fm_maxf((float)DL_N - g->len * 4.4f - 128.0f, 0.0f);
                        d = fm_clampf(d, 64.0f, (float)DL_N - 64.0f);
                        g->pos = (float)dl_w - d;
                        if (g->pos < 0.0f)
                            g->pos += (float)DL_N;
                        g->pos = fm_clampf(g->pos, 0.0f, (float)DL_N - 1.0f);
                        g->inc = inc;
                        g->age = 0.0f;
                        g->ch = (uint8_t)(rnd() & 1u);
                        pan = brand() * (0.3f + 0.6f * width);
                        g->gl = fm_sqrtf(0.5f * (1.0f - pan));
                        g->gr = fm_sqrtf(0.5f * (1.0f + pan));
                        g->on = 1;
                    }
                }
                for (k = 0; k < NGR; k++) {
                    grain_t *g = &grn[k];
                    int32_t q0, q1;
                    float fr, gx, w;
                    if (!g->on)
                        continue;
                    q0 = (int32_t)g->pos;
                    if (q0 < 0 || q0 >= DL_N) {  /* (never: the position always wraps; but a bad read is a crash) */
                        g->on = 0;
                        continue;
                    }
                    fr = g->pos - (float)q0;
                    q1 = q0 + 1 >= DL_N ? 0 : q0 + 1;
                    gx = ((float)dl_buf[g->ch][q0] + ((float)dl_buf[g->ch][q1] - (float)dl_buf[g->ch][q0]) * fr) *
                         (1.0f / 16384.0f);
                    w = sin_t(g->age * g->ilen * 0.5f);
                    gx *= w * w;
                    gl_out += gx * g->gl;
                    gr_out += gx * g->gr;
                    g->pos += g->inc;
                    if (g->pos >= (float)DL_N)
                        g->pos -= (float)DL_N;
                    else if (g->pos < 0.0f)
                        g->pos += (float)DL_N;
                    g->age += 1.0f;
                    if (g->age >= g->len)
                        g->on = 0;
                }
                gl_out *= g_amt * g_norm;
                gr_out *= g_amt * g_norm;
            }
            /* reverb: diffused input, 8 lines, shimmer in the loop */
            {
                float il = (kl * 0.7f + el + dl * 0.8f + tl * 0.7f + dlo[0] * 0.6f + bus_s[i] * 0.3f + gl_out * 0.8f) * rev_in_g,
                      ir = (kr * 0.7f + er + drr * 0.8f + tr * 0.7f + dlo[1] * 0.6f + bus_s[i] * 0.3f + gr_out * 0.8f) * rev_in_g,
                      sh, s1, s2;
                float mp0, mp1;
                il = ap_run(1, ap_run(0, il + 1e-12f, 0.6f), 0.6f);   /* (a trace of DC: no denormals in the tail) */
                ir = ap_run(3, ap_run(2, ir - 1e-12f, 0.6f), 0.6f);
                /* shimmer: the reverb's own output an octave up, back in */
                sh_buf[sh_w] = sh_in;
                {
                    float d1 = sh_ph * SH_W, d2, p, f1, a1, a2;
                    int32_t q;
                    d2 = sh_ph + 0.5f;
                    if (d2 >= 1.0f)
                        d2 -= 1.0f;
                    p = (float)sh_w - d1 - 2.0f;
                    if (p < 0.0f)
                        p += (float)SH_N;
                    q = (int32_t)p;
                    f1 = p - (float)q;
                    a1 = sh_buf[q & (SH_N - 1)] + (sh_buf[(q + 1) & (SH_N - 1)] - sh_buf[q & (SH_N - 1)]) * f1;
                    p = (float)sh_w - d2 * SH_W - 2.0f;
                    if (p < 0.0f)
                        p += (float)SH_N;
                    q = (int32_t)p;
                    f1 = p - (float)q;
                    a2 = sh_buf[q & (SH_N - 1)] + (sh_buf[(q + 1) & (SH_N - 1)] - sh_buf[q & (SH_N - 1)]) * f1;
                    s1 = sin_t(sh_ph * 0.5f);
                    s2 = sin_t(d2 * 0.5f);
                    sh = a1 * s1 + a2 * s2;
                    sh_ph -= 1.0f / SH_W;              /* the delay shrinks a sample a sample: an octave up */
                    if (sh_ph < 0.0f)
                        sh_ph += 1.0f;
                    sh_w = (sh_w + 1u) & (SH_N - 1u);
                }
                sh_lp += (sh - sh_lp) * 0.3f;          /* two poles at ~2.6 kHz: each octave up comes back darker, */
                sh_lp2 += (sh_lp - sh_lp2) * 0.3f;     /* so the shimmer blooms instead of climbing into fizz */
                /* the shimmer's own level guard: an octave fed back can only build so far */
                sh_env += (fm_fabsf(sh_lp2) - sh_env) * 0.0002f;
                sh = sh_lp2 * sh_amt * (frz ? 0.0f : 1.0f) * (sh_env > 0.12f ? 0.12f / sh_env : 1.0f);
                /* the lines */
                fdn_mod_ph[0] += 0.31f * ISR;
                fdn_mod_ph[1] += 0.43f * ISR;
                if (fdn_mod_ph[0] >= 1.0f)
                    fdn_mod_ph[0] -= 1.0f;
                if (fdn_mod_ph[1] >= 1.0f)
                    fdn_mod_ph[1] -= 1.0f;
                mp0 = 9.0f + 8.0f * sin_t(fdn_mod_ph[0]);
                mp1 = 9.0f + 8.0f * sin_t(fdn_mod_ph[1]);
                for (k = 0; k < 8u; k++) {
                    float *b = fdn_line[k], y;
                    uint32_t sz = fdn_size[k];
                    if (k == 1u || k == 6u) {
                        float p = (float)fdn_w[k] - (float)FDN_LEN[k] + (k == 1u ? mp0 : mp1), f;
                        int32_t q;
                        if (p < 0.0f)
                            p += (float)sz;
                        q = (int32_t)p;
                        f = p - (float)q;
                        {
                            uint32_t q0 = (uint32_t)q % sz, q1 = q0 + 1u >= sz ? 0u : q0 + 1u;
                            y = b[q0] + (b[q1] - b[q0]) * f;
                        }
                    } else {
                        int32_t p = (int32_t)fdn_w[k] - (int32_t)FDN_LEN[k];
                        if (p < 0)
                            p += (int32_t)sz;
                        y = b[p];
                    }
                    fdn_st[k] += (y - fdn_st[k]) * fdn_dc;
                    x[k] = fdn_st[k] * fdn_g[k];
                }
                rl = x[0] + x[2] + x[4] + x[6] - (x[1] + x[5]) * 0.5f;
                rr = x[1] + x[3] + x[5] + x[7] - (x[2] + x[6]) * 0.5f;
                /* Hadamard 8: three butterflies, then 1/sqrt(8) */
                h[0] = x[0] + x[1]; h[1] = x[0] - x[1]; h[2] = x[2] + x[3]; h[3] = x[2] - x[3];
                h[4] = x[4] + x[5]; h[5] = x[4] - x[5]; h[6] = x[6] + x[7]; h[7] = x[6] - x[7];
                x[0] = h[0] + h[2]; x[2] = h[0] - h[2]; x[1] = h[1] + h[3]; x[3] = h[1] - h[3];
                x[4] = h[4] + h[6]; x[6] = h[4] - h[6]; x[5] = h[5] + h[7]; x[7] = h[5] - h[7];
                h[0] = x[0] + x[4]; h[4] = x[0] - x[4]; h[1] = x[1] + x[5]; h[5] = x[1] - x[5];
                h[2] = x[2] + x[6]; h[6] = x[2] - x[6]; h[3] = x[3] + x[7]; h[7] = x[3] - x[7];
                {
                    static const float SGN[8] = {1.0f, -1.0f, 1.0f, -1.0f, 1.0f, 1.0f, -1.0f, -1.0f};
                    for (k = 0; k < 8u; k++) {
                        float in = ((k & 1u) ? ir : il) * SGN[k] + sh, w = h[k] * 0.35355339f + in;
                        w = fm_clampf(w, -4.0f, 4.0f);
                        fdn_line[k][fdn_w[k]] = w;
                        if (++fdn_w[k] >= fdn_size[k])
                            fdn_w[k] = 0;
                    }
                }
                rl *= 0.42f;
                rr *= 0.42f;
                /* the shimmer's input: the reverb's mid, high-passed */
                {
                    float mono = (rl + rr) * 0.5f;
                    sh_hpz += (mono - sh_hpz) * 0.04f;    /* ~280 Hz: no octave-up mud */
                    sh_in = fm_flush(mono - sh_hpz);
                }
            }
            /* stereo width on the dry, then the mix */
            mid = (L + R) * 0.5f;
            side = (L - R) * 0.5f * (0.3f + 0.9f * width);
            pk_dl[0] = fm_maxf(pk_dl[0], fm_fabsf(dlo[0]));
            pk_dl[1] = fm_maxf(pk_dl[1], fm_fabsf(dlo[1]));
            pk_rev = fm_maxf(pk_rev, fm_fabsf(rl * wet));
            pk_gr = fm_maxf(pk_gr, fm_fabsf(gl_out));
            L = (mid + side + rl * wet + dlo[0] * 0.8f + gl_out) * OUT_MAKEUP;
            R = (mid - side + rr * wet + dlo[1] * 0.8f + gr_out) * OUT_MAKEUP;
            if (mod_tgt == TG_MIX && mod_g > 0.0005f) {
                L += (vcf_run(&vcf[0], L * vcf_in) * mix_comp - L) * mod_g;
                R += (vcf_run(&vcf[1], R * vcf_in) * mix_comp - R) * mod_g;
            }
            /* the dive */
            if (mf_d > 0.0f) {
                float b0, b1, l0 = svf_run(&mf_c, &mf_ic[0][0], &mf_ic[0][1], L, &b0),
                              l1 = svf_run(&mf_c, &mf_ic[1][0], &mf_ic[1][1], R, &b1);
                float h0 = L - mf_c.k * b0 - l0, h1 = R - mf_c.k * b1 - l1;
                float f0 = (l0 * mf_lpw + b0 * mf_bpw + h0 * mf_hpw) * mf_gain, f1 = (l1 * mf_lpw + b1 * mf_bpw + h1 * mf_hpw) * mf_gain;
                L += (f0 - L) * mf_d;
                R += (f1 - R) * mf_d;
            }
            /* DC block */
            dc_y[0] = L - dc_x[0] + 0.9995f * dc_y[0];
            dc_x[0] = L;
            dc_y[1] = R - dc_x[1] + 0.9995f * dc_y[1];
            dc_x[1] = R;
            L = dc_y[0];
            R = dc_y[1];
            /* the limiter: peak follower, fast down, slow up, then a soft knee */
            {
                float pk = fm_maxf(fm_fabsf(L), fm_fabsf(R)), g;
                if (pk > lim_env)
                    lim_env += (pk - lim_env) * 0.3f;
                else
                    lim_env += (pk - lim_env) * 0.00012f;
                g = lim_env > LIM_THR ? LIM_THR / lim_env : 1.0f;
                lim_g += (g - lim_g) * (g < lim_g ? 0.2f : 0.0004f);
                if (pk > dsp_viz.peak)
                    dsp_viz.peak = pk;
                L *= lim_g;
                R *= lim_g;
                L = fm_clampf(L, -1.5f, 1.5f);
                R = fm_clampf(R, -1.5f, 1.5f);
                if (fm_fabsf(L) > 1e-5f)               /* (a tiny value cubed would underflow) */
                    L = L - L * L * L * (1.0f / 6.75f);
                if (fm_fabsf(R) > 1e-5f)
                    R = R - R * R * R * (1.0f / 6.75f);
            }
#ifdef DSP_DEBUG
            {
                extern float dbg_pk[8];
                float v_[8] = {fm_fabsf(kl), fm_fabsf(el), fm_fabsf(dl), fm_fabsf(tl), fm_fabsf(bus_s[i]), fm_fabsf(rl * wet),
                               fm_fabsf(dlo[0]), fm_fabsf(mid * dry)};
                extern double dbg_ss[8];
                for (k = 0; k < 8u; k++) {
                    if (v_[k] > dbg_pk[k])
                        dbg_pk[k] = v_[k];
                    dbg_ss[k] += (double)v_[k] * (double)v_[k];
                }
            }
#endif
            out_gain += (gain_tgt - out_gain) * 0.004f;
            lr[2u * (done + i)] = (int32_t)(L * out_gain);
            lr[2u * (done + i) + 1u] = (int32_t)(R * out_gain);
        }
        dsp_viz.gr = lim_g;
        /* states that decay toward zero in silence: flushed before they turn denormal */
        dl_lp[0] = fm_flush(dl_lp[0]);
        dl_lp[1] = fm_flush(dl_lp[1]);
        dl_hp[0] = fm_flush(dl_hp[0]);
        dl_hp[1] = fm_flush(dl_hp[1]);
        sh_hpz = fm_flush(sh_hpz);
        sh_lp = fm_flush(sh_lp);
        sh_lp2 = fm_flush(sh_lp2);
        sh_env = fm_flush(sh_env);
        lim_env = fm_flush(lim_env);
        klim_env = fm_flush(klim_env);
        for (k = 0; k < 2u; k++) {
            vcf[k].ic1 = fm_flush(vcf[k].ic1);
            vcf[k].ic2 = fm_flush(vcf[k].ic2);
        }
        for (k = 0; k < 2u; k++) {
            mf_ic[k][0] = fm_flush(mf_ic[k][0]);
            mf_ic[k][1] = fm_flush(mf_ic[k][1]);
        }
        for (k = 0; k < 2u; k++) {
            dc_x[k] = fm_flush(dc_x[k]);
            dc_y[k] = fm_flush(dc_y[k]);
        }
        done += m;
    }
    dsp_viz.samples += n;
    {                                  /* the pictures' numbers */
        int32_t k2;
        float pk[4];
        pk[0] = pk_d;
        pk[1] = pk_t;
        pk[2] = pk_e;
        pk[3] = pk_s;
        for (k2 = 0; k2 < 4; k2++)
            dsp_viz.lv[k2] = fm_maxf(dsp_viz.lv[k2] * 0.9f, pk[k2]);
        dsp_viz.dly[0] = fm_maxf(dsp_viz.dly[0] * 0.9f, pk_dl[0]);
        dsp_viz.dly[1] = fm_maxf(dsp_viz.dly[1] * 0.9f, pk_dl[1]);
        dsp_viz.rev = fm_maxf(dsp_viz.rev * 0.95f, pk_rev);
        dsp_viz.grain_lv = fm_maxf(dsp_viz.grain_lv * 0.9f, pk_gr);
        pk_d = pk_t = pk_e = pk_s = pk_dl[0] = pk_dl[1] = pk_rev = pk_gr = 0.0f;
        for (k2 = 0; k2 < 4; k2++)
            dsp_viz.lv[k2] = fm_flush(dsp_viz.lv[k2] < 1e-6f ? 0.0f : dsp_viz.lv[k2]);
        dsp_viz.dly[0] = dsp_viz.dly[0] < 1e-6f ? 0.0f : dsp_viz.dly[0];
        dsp_viz.dly[1] = dsp_viz.dly[1] < 1e-6f ? 0.0f : dsp_viz.dly[1];
        dsp_viz.rev = dsp_viz.rev < 1e-6f ? 0.0f : dsp_viz.rev;
        dsp_viz.grain_lv = dsp_viz.grain_lv < 1e-6f ? 0.0f : dsp_viz.grain_lv;
        for (k2 = 0; k2 < NGR; k2++) {
            dsp_viz.gpos[k2] = grn[k2].pos * (1.0f / (float)DL_N);
            dsp_viz.gage[k2] = grn[k2].on ? grn[k2].age * grn[k2].ilen : -1.0f;
            dsp_viz.gdir[k2] = (int8_t)(grn[k2].inc < 0.0f ? -1 : grn[k2].inc > 1.5f ? 2 : grn[k2].inc < 0.75f ? 0 : 1);
        }
        dsp_viz.lfo = sin_t(lfo_ph[0]);
        for (k2 = 0; k2 < 16; k2++)
            dsp_viz.held[k2] = (int8_t)(k2 < nheld ? held_note[k2] : -1);
    }
    dsp_viz.peak = dsp_viz.peak > 1e-6f ? dsp_viz.peak * 0.97f : 0.0f;
}
