/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Axo */
/* EMPYREAN — generative ambient worlds for the M-VAVE FM-1 (fm1-base app)
 * The sound engine: one compilation unit at -O2 (fm1.toml o2), float, 44.1 kHz stereo.
 *
 * Threads: the UI (main loop) writes dsp_param[] / dsp_ctl and queues notes with dsp_note_*;
 * the audio interrupt (app_render -> dsp_render) owns every voice and reads those once a control
 * block. dsp_viz is written by the render and read by the screen (display only). */
#pragma once
#include <stdint.h>

/* ---- parameters: one set per world, 0..127 each (P_ENGINE 0..NENGINES-1) ---- */
enum {
    P_EVOLVE, P_DENSITY, P_BRIGHT, P_SPACE,      /* HOME   : the atmosphere's behaviour            */
    P_ENGINE, P_TONE, P_CHAR, P_KEYLVL,          /* VOICE  : the engine on the keys                */
    P_ATTACK, P_DECAY, P_SUSTAIN, P_RELEASE,     /* ENV    : the keys' envelope                    */
    P_DRIFT, P_MOTION, P_RATE, P_WIDTH,          /* MOTION : pitch drift, filter motion, stereo    */
    P_SHIMMER, P_DELAY, P_TIME, P_FEEDBK,        /* FX A   : shimmer, tape delay                   */
    P_SIZE, P_DAMP, P_CHORUS, P_TAPE,            /* FX B   : reverb size / damping, chorus, wow    */
    P_DRONE, P_TEXTURE, P_EVENTS, P_SUB,         /* ATMOS  : the background's layers               */
    P_ARATE, P_ASPREAD, P_AGATE, P_ACHANCE,      /* BLOOM  : the generative arpeggio on held keys  */
    P_GAMT, P_GSIZE, P_GSPRAY, P_GPITCH,         /* GRAIN  : a cloud of grains from the tape's memory */
    P_FCUT, P_FRES, P_FGLIDE, P_FTYPE,           /* FILTER : the dive on SAVE, over the whole world */
    P_VCUT, P_VRES, P_VDRIVE, P_VTARGET,         /* VCF    : the driven filter, and what it acts on   */
    P_FRISE, P_FFALL, P_FCURVE, P_FDEPTH,        /* FUNCTION: the looping AD that sweeps it          */
    P_A1, P_A2, P_A3, P_ARAT,                    /* SEQ A  : three steps (cutoff), ratchets          */
    P_B1, P_B2, P_B3, P_BRAT,                    /* SEQ B  : three steps (note, accent), ratchets    */
    P_TEMPO, P_DIV, P_CROSS, P_LAYER,            /* CLOCK  : tempo, division, A<->B, the layer      */
    NPARAM
};

enum { ENG_PAD, ENG_GLASS, ENG_CHOIR, ENG_BOWED, ENG_PLUCK, ENG_TINES,
       ENG_VIOLIN, ENG_SITAR, ENG_SAX, ENG_DIDGE, ENG_BOWL, ENG_HANDPAN, ENG_SHAKU, ENG_KALIMBA, ENG_GROWL,
       NENGINES, ENG_BOOM = NENGINES, ENG_BRAAM };
enum { TX_WIND, TX_RAIN, TX_EMBER, TX_AIR, TX_SEA, TX_DEEP, NTEXTURES };
enum { TG_OFF, TG_LAYER, TG_KEYS, TG_MIX, NTARGETS };   /* what the VCF acts on (P_VTARGET / 32) */
extern const char *const TARGET_NAME[NTARGETS];
extern const char *const DIV_NAME[5];

#define NWORLDS 14

typedef struct {
    const char *name;
    const char *mode;            /* the scale's name, for the screen */
    uint8_t nsc;                 /* scale length 5..7 */
    uint8_t scale[7];            /* semitones above the key */
    uint8_t key;                 /* the key's MIDI note (its lowest drone octave) */
    uint8_t shape[4];            /* the chord: scale degrees above the chord's root */
    uint8_t degw[7];             /* how likely each degree is as the next chord root */
    uint8_t drone_lo, drone_hi;  /* drone register (MIDI) */
    uint8_t drone_shape;         /* 0 pure sines .. 127 bright detuned saws */
    uint8_t texture;             /* TX_* */
    uint8_t ev_engine, ev_lo, ev_hi, ev_tone, ev_char;
    uint8_t boom;                /* cinematic hits, 0..127 */
    uint8_t modulate;            /* key changes, 0..127 */
    int8_t mod_step[2];          /* the key moves by one of these (semitones) */
    uint8_t hue;                 /* screen palette: 0 green 1 amber 2 cyan 3 red 4 mono */
    uint8_t def[NPARAM];         /* factory settings */
} world_t;

extern const world_t WORLDS[NWORLDS];
extern const char *const ENGINE_NAME[NENGINES + 2];
extern const char *const ARC_NAME[4];
extern const char *const TEXTURE_NAME[NTEXTURES];

/* written by the UI, read by the render */
extern volatile uint8_t dsp_param[NPARAM];
typedef struct {
    volatile uint8_t world;      /* the world asked for (the render fades over to it) */
    volatile uint8_t play;       /* the atmosphere runs (fades in / out) */
    volatile uint8_t freeze;     /* the reverb holds what it has */
    volatile uint8_t bloom;      /* held keys feed the generative arpeggio instead of sounding */
    volatile uint8_t reroll;     /* bumped by the UI: a new chord now (and maybe a new key) */
    volatile uint8_t voices;     /* the keys' polyphony (the CPU guard lowers it) */
    volatile uint8_t eco;        /* the CPU guard's last step: fewer event voices, no chorus */
    volatile uint8_t capture;    /* the grains' memory stops taking new sound: they re-sing what it holds */
    volatile uint8_t filter;     /* the dive: the master filter glides in (1) or back open (0) */
    volatile int16_t tape;       /* TAPE: the world's speed, in cents (-2400 .. +1200): pitch and time together */
} dsp_ctl_t;
extern dsp_ctl_t dsp_ctl;

/* written by the render, read by the screen */
#define VIZ_EV 8
typedef struct {
    uint8_t world;               /* the world sounding now */
    uint8_t texture;             /* its texture now (a world has two) */
    uint8_t variant;             /* 0 its own mode and texture, 1 its other ones */
    const char *mode;            /* the mode's name now */
    uint8_t key;                 /* key pitch class 0..11 */
    uint8_t degree;              /* the chord's root degree */
    uint8_t chord_q;             /* 0 major 1 minor 2 dim 3 aug 4 sus (3rd above the root) */
    int8_t chord[4];             /* chord tones (MIDI) */
    int8_t scale_root;           /* key + register: lowest scale note the keys use */
    float drone_note[4], drone_lvl[4];
    float atmos;                 /* 0..1 the atmosphere's fade */
    float peak;                  /* output peak, 0..1+ (before the limiter) */
    float gr;                    /* the limiter's gain, 1 = none */
    float swell;                 /* 0..1 the cinematic swell */
    float rev_energy;
    float dive;                  /* 0..1 how far the filter has dived */
    uint8_t arc_stage;           /* the world's arc: 0 CALM 1 RISING 2 PEAK 3 FADING */
    float intensity;             /* 0..1 along the arc */
    uint32_t ev_count;           /* events started */
    uint32_t hits;               /* the score's booms and braams, counted (the screen's lightning) */
    int8_t ev_note[VIZ_EV];
    float ev_pan[VIZ_EV];
    uint32_t ev_seq[VIZ_EV];
    uint32_t key_active;         /* bit per key voice sounding */
    int8_t key_note[8];
    float key_env[8];
    uint32_t samples;
    float tape;                  /* the tape's offset now, semitones (it glides) */
    float dive_hz;               /* the dive's cutoff now (the LFO moves it) */
    /* for the pages' pictures */
    float fn;                    /* the FUNCTION's level, 0..1 */
    uint8_t fn_stage;            /* 0 rest 1 rise 2 fall */
    uint8_t a_i, b_i, a_rat, b_rat, a_k, b_k;   /* the sequencers: step, ratchets this step, fired so far */
    uint32_t trigs;              /* the FUNCTION's triggers, counted */
    float vcf_hz;                /* the VCF's cutoff now */
    uint8_t target;              /* what it acts on now */
    float layer_note;
    float beat;                  /* 0..1 within the beat */
#define VIZ_SCOPE 120
    float scope[VIZ_SCOPE];      /* the keys, every 2nd sample */
    uint32_t scope_w;
    float lv[4];                 /* drone, texture, events, sub: peaks */
    float dly[2], rev, grain_lv; /* the delay's two sides, the reverb, the grains: peaks */
    float gpos[8], gage[8];      /* grains: where in the tape (0..1), how far through (0..1, < 0 off) */
    int8_t gdir[8];
    float lfo;                   /* the MOTION LFO, -1..1 */
    uint32_t arp_count;
    int8_t held[16];             /* BLOOM's held notes, -1 none */
} dsp_viz_t;
extern dsp_viz_t dsp_viz;

void dsp_init(uint32_t seed);
/* n stereo frames into lr (24-bit, interleaved), gain the platform's MASTER (Q12) */
void dsp_render(int32_t *lr, uint32_t n, uint32_t master_q12);
void dsp_panic(void);

/* notes from the UI and MIDI: id names the press (a key or a MIDI note), note the MIDI pitch it plays */
void dsp_note_on(int32_t id, int32_t note, uint32_t vel);
void dsp_note_off(int32_t id);
void dsp_pressure(int32_t id, uint32_t p);
void dsp_all_off(void);

/* a scale note by index (0 = the key's root at the keys' register), and the chord's tone i */
int32_t dsp_scale_note(int32_t idx);
