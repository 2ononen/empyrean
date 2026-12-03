/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Axo */
/* EMPYREAN — generative ambient worlds for the M-VAVE FM-1 (an fm1-base app)
 *
 * The panel:
 *   PRESET          the world (fourteen; each keeps its own knobs)    ALGO     the engine on the keys
 *   SELECT          TAPE: the world's speed, pitch and time together  K1..K4   the page's four parameters
 *   HOME  PERFORM   evolve, density, bright, space                    EDIT     VOICE   engine, tone, character, level
 *   ENV   ENVELOPE  attack, decay, sustain, release                   LFO      MOTION  drift, motion, rate, width
 *   FX    ECHOES / HALL / GRAIN (press again)                         GLO      ATMOS   drone, texture, events, sub
 *   ARP   BLOOM on / off: held keys seed a generative arpeggio (its page: rate, spread, gate, chance)
 *   PLAY  the atmosphere on / off (fades)    REC  FREEZE the reverb; held: CAPTURE the grains    SEL  scale LOCK
 *         (SEL held while SELECT turns: the TAPE in 5-cent steps)
 *   SEQ   the modulation pages in turn: VCF, FUNCTION, SEQ A, SEQ B, CLOCK; held 1 s: a new chord; 3 s: MUTATE
 *   SAVE  the FILTER dive (its page: cutoff, reso, glide, type); held 1.5 s: save; held on to 4 s: the factory settings
 *   OCT- / OCT+  the keys' octave
 * The keys: with LOCK on, the white keys walk the world's scale from its key, the black keys play the chord the
 * atmosphere is holding; LOCK off, chromatic. Velocity and pressure (lib/touch) shape every engine.
 *
 * Part of the unity build (device/unity.c, host/plat_host.c), after the platform: gfx.c and announce.c are in scope.
 * The sound engine is dsp/empyrean_dsp.c, its own unit at -O2. */
#include "fastmath.h"
#include "dsp/empyrean_dsp.h"

#define SET_MAGIC 0x454D5031u            /* "EMP1" */
#define SET_VERSION 6u               /* (2: GRAIN; 3: FILTER; 4: 13 worlds, 14 engines; 5: the modulation; 6: RAGNAROK, GROWL) */
typedef struct {
    uint32_t magic;
    uint8_t version, world, lock, bloom;
    int8_t octave;
    int8_t tape_st, tape_fine;           /* TAPE: semitones (-24 .. +12) and 5-cent steps (-19 .. +19) */
    uint8_t rsv;
    uint8_t p[NWORLDS][NPARAM];
} settings_t;
static settings_t set;
static uint8_t set_dirty;
static int32_t tape_cents(void) { return (int32_t)set.tape_st * 100 + (int32_t)set.tape_fine * 5; }

/* ------------------------------------------------------------------ pages --- */
enum { PG_PERFORM, PG_VOICE, PG_ENV, PG_MOTION, PG_ECHOES, PG_HALL, PG_ATMOS, PG_BLOOM, PG_GRAIN, PG_FILTER,
       PG_VCF, PG_FUNC, PG_SEQA, PG_SEQB, PG_CLOCK, NPAGES };
static const char *const PAGE_NAME[NPAGES] = {"PERFORM", "VOICE", "ENVELOPE", "MOTION", "ECHOES", "HALL", "ATMOS", "BLOOM",
                                              "GRAIN", "FILTER", "VCF", "FUNCTION", "SEQ A", "SEQ B", "CLOCK"};
static const char *const PARAM_NAME[NPARAM] = {
    "EVOLVE", "DENSITY", "BRIGHT", "SPACE", "ENGINE", "TONE", "CHAR", "LEVEL",
    "ATTACK", "DECAY", "SUSTAIN", "RELEASE", "DRIFT", "MOTION", "RATE", "WIDTH",
    "SHIMMR", "DELAY", "TIME", "FEEDBK", "SIZE", "DAMP", "CHORUS", "TAPE",
    "DRONE", "TEXTURE", "EVENTS", "SUB", "RATE", "SPREAD", "GATE", "CHANCE", "AMOUNT", "SIZE", "SPRAY", "PITCH",
    "CUTOFF", "RESO", "GLIDE", "TYPE", "CUTOFF", "RESO", "DRIVE", "TARGET", "RISE", "FALL", "CURVE", "DEPTH",
    "STEP 1", "STEP 2", "STEP 3", "RATCH", "STEP 1", "STEP 2", "STEP 3", "RATCH", "TEMPO", "DIV", "CROSS", "LAYER"};
/* the button that opens each page (B_FX opens ECHOES, then HALL, then GRAIN) */
static const uint8_t PAGE_BTN[NPAGES] = {B_HOME, B_EDIT, B_ENV, B_LFO, B_FX, B_FX, B_GLO, B_ARP, B_FX, B_SAVE,
                                         B_SEQ, B_SEQ, B_SEQ, B_SEQ, B_SEQ};
/* the world's sky colour, and its palette (gfx.c: 0 green 1 amber 2 cyan 3 red 4 mono) */
static const uint8_t SKY_RGB[NWORLDS][3] = {
    {90, 230, 200}, {120, 220, 150}, {255, 190, 110}, {200, 215, 235}, {90, 190, 255},
    {255, 140, 60}, {190, 140, 255}, {80, 120, 255}, {255, 70, 60}, {255, 175, 70}, {235, 110, 55}, {150, 230, 195},
    {120, 150, 255}, {255, 95, 40}};

static struct {
    uint8_t page;
    char msg[2][24];
    uint32_t msg_until;
    uint32_t keys, btn;
    int8_t key_note[NKEYS];              /* what each held key plays (its note off and its MIDI) */
    uint8_t prs[NKEYS];
    uint32_t seq_t, save_t, rec_t;       /* SEQ / SAVE / REC went down (0: not held, or the hold acted) */
    uint8_t seq_stage;
    uint32_t sel_t;                      /* SEL went down (released untouched: LOCK) */
    uint8_t sel_turned;                   /* SEQ held: 1 a new chord at 1 s (3 s: mutate) */
    uint8_t save_stage;                  /* SAVE held: 1 saved at 1.5 s (4 s: the factory settings) */
    uint32_t turned_at[4];
    uint32_t last_turn[NE];
    uint8_t pending;                     /* a world asked for: its knobs go to the engine once it sounds */
    uint8_t redraw_head, redraw_page;
    uint32_t ev_seen[VIZ_EV], ev_at[VIZ_EV];
    uint32_t cpu_t;
    uint32_t frame;
} ui;

static void text_cat(char *d, const char *s)
{
    while (*d)
        d++;
    while (*s)
        *d++ = *s++;
    *d = 0;
}

static void int_text(int32_t v, char *b)
{
    char t[12];
    int n = 0;
    uint32_t u = (uint32_t)(v < 0 ? -v : v);
    do
        t[n++] = (char)('0' + u % 10u);
    while ((u /= 10u) && n < 11);
    if (v < 0)
        *b++ = '-';
    while (n)
        *b++ = t[--n];
    *b = 0;
}

static void secs_text(float s, char *b)  /* 12MS, 1.4S, 24S */
{
    b[0] = 0;
    if (s < 1.0f) {
        int_text((int32_t)(s * 1000.0f + 0.5f), b);
        text_cat(b, "MS");
    } else if (s < 10.0f) {
        int32_t d = (int32_t)(s * 10.0f + 0.5f);
        int_text(d / 10, b);
        text_cat(b, ".");
        {
            char t[4];
            int_text(d % 10, t);
            text_cat(b, t);
        }
        text_cat(b, "S");
    } else {
        int_text((int32_t)(s + 0.5f), b);
        text_cat(b, "S");
    }
}

/* a parameter's value as the screen shows it: units where they mean something */
static void hz_text(int32_t hz, char *b)
{
    b[0] = 0;
    if (hz >= 1000) {
        char t[4];
        int_text(hz / 1000, b);
        text_cat(b, ".");
        int_text(hz / 100 % 10, t);
        text_cat(b, t);
        text_cat(b, "K");
    } else
        int_text(hz, b);
}

static void value_text(uint32_t p, uint32_t v, char *b)
{
    static const char *const TONE[4] = {"ROOT", "3RD", "5TH", "7TH"};
    float x = (float)v * (1.0f / 127.0f);
    b[0] = 0;
    switch (p) {
    case P_VCUT:
        hz_text((int32_t)fm_exp2f(5.6f + 7.5f * x), b);
        break;
    case P_VTARGET:
        text_cat(b, TARGET_NAME[v / 32u < NTARGETS ? v / 32u : NTARGETS - 1u]);
        break;
    case P_FRISE:
        secs_text(0.002f * fm_exp2f(x * 11.0f), b);
        break;
    case P_FFALL:
        secs_text(0.005f * fm_exp2f(x * 10.0f), b);
        break;
    case P_FCURVE:
        text_cat(b, x < 0.4f ? "LOG" : x <= 0.6f ? "LIN" : "EXP");
        break;
    case P_FDEPTH: {
        int32_t d = (int32_t)(x * 50.0f + 0.5f);
        char t[4];
        int_text(d / 10, b);
        text_cat(b, ".");
        int_text(d % 10, t);
        text_cat(b, t);
        text_cat(b, "OCT");
        break;
    }
    case P_A1:
    case P_A2:
    case P_A3: {                         /* the step's cutoff offset, in semitones */
        int32_t st = (int32_t)((x - 0.5f) * 36.0f + (x >= 0.5f ? 0.5f : -0.5f));
        if (st > 0)
            text_cat(b, "+");
        int_text(st, b + (st > 0));
        text_cat(b, " ST");
        break;
    }
    case P_B1:
    case P_B2:
    case P_B3:
        text_cat(b, TONE[(uint32_t)(x * 3.99f)]);
        break;
    case P_ARAT:
    case P_BRAT:
        text_cat(b, "X");
        int_text(1 + (int32_t)(x * 3.99f), b + 1);
        break;
    case P_TEMPO:
        int_text(40 + (int32_t)v, b);
        text_cat(b, " BPM");
        break;
    case P_DIV:
        text_cat(b, DIV_NAME[(uint32_t)(x * 4.99f)]);
        break;
    case P_ENGINE:
        text_cat(b, ENGINE_NAME[v % NENGINES]);
        break;
    case P_CHAR:                         /* the GROWL's CHAR: its wobble, a division of the beat */
        if (set.p[set.world][P_ENGINE] == ENG_GROWL) {
            text_cat(b, DIV_NAME[(uint32_t)(x * 4.99f)]);
        } else
            int_text((int32_t)(x * 100.0f + 0.5f), b);
        break;
    case P_EVOLVE:
        secs_text(48.0f * fm_exp2f(-3.6f * x), b);
        break;
    case P_ATTACK:
        secs_text(0.002f * fm_exp2f(x * 12.0f), b);
        break;
    case P_DECAY:
        secs_text(0.02f * fm_exp2f(x * 9.2f), b);
        break;
    case P_RELEASE:
        secs_text(0.02f * fm_exp2f(x * 9.6f), b);
        break;
    case P_TIME:
        secs_text(0.06f + 0.42f * x, b);
        break;
    case P_SIZE:
        secs_text(1.5f * fm_exp2f(x * 4.9f), b);
        break;
    case P_ARATE:
        secs_text(1.2f * fm_exp2f(-3.9f * x), b);
        break;
    case P_ASPREAD:
        int_text((int32_t)(x * 3.99f), b);
        text_cat(b, " OCT");
        break;
    case P_GSIZE:
        secs_text(0.02f + 0.2f * x * x, b);
        break;
    case P_FCUT:                         /* where the dive goes: Hz */
        hz_text((int32_t)fm_exp2f(5.9f + 7.65f * x), b);
        break;
    case P_FGLIDE:
        secs_text(0.05f * fm_exp2f(x * 7.3f), b);
        break;
    case P_FTYPE:
        text_cat(b, x < 0.1f ? "LP" : x < 0.42f ? "LP>BP" : x < 0.58f ? "BP" : x < 0.9f ? "BP>HP" : "HP");
        break;
    case P_GPITCH:                       /* what the grains may do, in turn as it rises */
        text_cat(b, x <= 0.25f ? "UNISON" : x <= 0.5f ? "+DOWN" : x <= 0.75f ? "+UP" : "+REVERSE");
        break;
    default:
        int_text((int32_t)(x * 100.0f + 0.5f), b);
        break;
    }
}

/* ------------------------------------------------------------- the engine --- */
static void params_to_dsp(uint32_t w)
{
    uint32_t i;
    for (i = 0; i < NPARAM; i++)
        dsp_param[i] = set.p[w][i];
}

static void settings_defaults(void)
{
    uint32_t w, i;
    set.magic = SET_MAGIC;
    set.version = SET_VERSION;
    set.world = 0;
    set.lock = 1;
    set.bloom = 0;
    set.octave = 0;
    set.tape_st = 0;
    set.tape_fine = 0;
    for (w = 0; w < NWORLDS; w++)
        for (i = 0; i < NPARAM; i++)
            set.p[w][i] = WORLDS[w].def[i];
}

static void settings_load(void)
{
    uint32_t w, i;
    if (plat_store_load(OBJ_SETTINGS, &set, sizeof set) != (int)sizeof set || set.magic != SET_MAGIC ||
        set.version != SET_VERSION || set.world >= NWORLDS || set.octave < -2 || set.octave > 2 || set.lock > 1u ||
        set.bloom > 1u) {
        settings_defaults();
        return;
    }
    if (set.tape_st < -24 || set.tape_st > 12 || set.tape_fine < -19 || set.tape_fine > 19)
        set.tape_st = set.tape_fine = 0;
    for (w = 0; w < NWORLDS; w++)            /* (a damaged value: back in range) */
        for (i = 0; i < NPARAM; i++)
            if (set.p[w][i] > (i == P_ENGINE ? NENGINES - 1u : 127u))
                set.p[w][i] = WORLDS[w].def[i];
}

void app_init(void)
{
    uint32_t seed;
    settings_load();
    params_to_dsp(set.world);
    dsp_ctl.world = set.world;
    dsp_ctl.play = 1;                        /* the atmosphere starts at once */
    dsp_ctl.freeze = 0;
    dsp_ctl.bloom = set.bloom;
    dsp_ctl.voices = 8;
    dsp_ctl.tape = (int16_t)clamp(tape_cents(), -2400, 1200);
    seed = plat_ticks24() ^ ((uint32_t)plat_dev_id() * 2654435761u) ^ 0x5EEDu;
    dsp_init(seed ? seed : 1u);
}

/* MIDI in (USB, TRS): notes play the keys' engine as they come (chromatic); CC 1 the tone, CC 74 bright, 123 all off */
static void midi_in(void)
{
    uint32_t pkt;
    int port;
    while (plat_midi_in(&pkt, &port)) {
        uint32_t st = (pkt >> 8) & 0xFFu, d1 = (pkt >> 16) & 0x7Fu, d2 = (pkt >> 24) & 0x7Fu;
        switch (st & 0xF0u) {
        case 0x90u:
            if (d2)
                dsp_note_on(200 + (int32_t)d1, (int32_t)d1, d2);
            else                             /* (a note on at 0 is a note off) */
                dsp_note_off(200 + (int32_t)d1);
            break;
        case 0x80u:
            dsp_note_off(200 + (int32_t)d1);
            break;
        case 0xA0u:
            dsp_pressure(200 + (int32_t)d1, d2);
            break;
        case 0xB0u:
            if (d1 == 1u)
                dsp_param[P_TONE] = (uint8_t)d2;
            else if (d1 == 74u)
                dsp_param[P_BRIGHT] = (uint8_t)d2;
            else if (d1 == 123u || d1 == 120u)
                dsp_all_off();
            break;
        default:
            break;
        }
    }
}

void app_render(int32_t *lr, uint32_t n, uint32_t master_q12)
{
    midi_in();
    dsp_render(lr, n, master_q12);
}

void app_panic(void) { dsp_panic(); }

/* --------------------------------------------------------------- the keys --- */
static const uint8_t WHITE_KEYS[16] = PLAT_WHITE_KEYS, BLACK_KEYS[11] = PLAT_BLACK_KEYS;
static int key_white_index(uint32_t k)
{
    uint32_t i;
    for (i = 0; i < 16u; i++)
        if (WHITE_KEYS[i] == k)
            return (int)i;
    return -1;
}
static int key_black_index(uint32_t k)
{
    uint32_t i;
    for (i = 0; i < 11u; i++)
        if (BLACK_KEYS[i] == k)
            return (int)i;
    return -1;
}

/* ------------------------------------------------------------------- TAPE --- */

static void tape_turn(int32_t d, uint32_t fine)   /* SELECT: a semitone a click; with SEL held, 5 cents */
{
    char t[24], n[12];
    int32_t c, a;
    if (fine) {
        ui.sel_turned = 1;
        set.tape_fine = (int8_t)clamp((int32_t)set.tape_fine + d, -19, 19);
    } else
        set.tape_st = (int8_t)clamp((int32_t)set.tape_st + d, -24, 12);
    c = clamp(tape_cents(), -2400, 1200);
    dsp_ctl.tape = (int16_t)c;
    set_dirty = 1;
    a = c < 0 ? -c : c;                      /* "-7 ST  0.67X"; with cents "-6.95 ST" */
    t[0] = 0;
    text_cat(t, c > 0 ? "+" : c < 0 ? "-" : "");
    int_text(a / 100, n);
    text_cat(t, n);
    if (a % 100) {
        text_cat(t, a % 100 < 10 ? ".0" : ".");
        int_text(a % 100, n);
        text_cat(t, n);
    }
    text_cat(t, " ST  ");
    {
        int32_t sp100 = (int32_t)(fm_exp2f((float)c * (1.0f / 1200.0f)) * 100.0f + 0.5f);
        int_text(sp100 / 100, n);
        text_cat(t, n);
        text_cat(t, sp100 % 100 < 10 ? ".0" : ".");
        int_text(sp100 % 100, n);
        text_cat(t, n);
        text_cat(t, "X");
    }
    app_say("TAPE", t);
}

/* the note key k plays now */
static int32_t key_note(uint32_t k)
{
    int32_t n;
    if (!set.lock)
        return 53 + (int32_t)k + 12 * set.octave;
    {
        int wi = key_white_index(k), bi;
        if (wi >= 0)
            n = dsp_scale_note(wi);
        else {                               /* a black key: the chord's tones, upward, from the keys' register */
            int32_t root = dsp_viz.scale_root;
            bi = key_black_index(k);
            n = dsp_viz.chord[bi % 4];
            while (n < root)
                n += 12;
            while (n >= root + 12)
                n -= 12;
            n += 12 * (bi / 4);
            if (bi % 4 && n < dsp_viz.chord[0])
                n += 12;
        }
    }
    n += 12 * set.octave + set.tape_st;     /* (LOCK: the keys go where the tape took the world) */
    return clamp(n, 12, 115);
}

static uint32_t chord_keys(void)        /* LOCK: the keys that play a tone of the chord now (shown dimly) */
{
    uint32_t k, m = 0;
    if (!set.lock)
        return 0;
    for (k = 0; k < NKEYS; k++) {
        int32_t n = key_note(k), j;
        for (j = 0; j < 4; j++)
            if ((n - dsp_viz.chord[j] + 1200) % 12 == 0)
                m |= 1u << k;
    }
    return m;
}

/* ----------------------------------------------------------------- the UI --- */
void app_say(const char *a, const char *b)
{
    uint32_t i;
    char t[48];
    for (i = 0; i < 23u && a && a[i]; i++)
        ui.msg[0][i] = a[i];
    ui.msg[0][i] = 0;
    for (i = 0; i < 23u && b && b[i]; i++)
        ui.msg[1][i] = b[i];
    ui.msg[1][i] = 0;
    ui.msg_until = plat_ms() + 1400u;
    ui.redraw_head = 1;
    if (ann_on()) {
        t[0] = 0;
        text_cat(t, ui.msg[0]);
        if (ui.msg[1][0]) {
            text_cat(t, " ");
            text_cat(t, ui.msg[1]);
        }
        ann_say(t, 0, ANN_NOW);
    }
}

static void world_select(int32_t w)
{
    w = ((w % NWORLDS) + NWORLDS) % NWORLDS;
    if ((uint32_t)w == set.world)
        return;
    set.world = (uint8_t)w;
    set_dirty = 1;
    dsp_ctl.world = (uint8_t)w;
    ui.pending = 1;                          /* its knobs reach the engine once the old world has faded */
    palette_set(WORLDS[w].hue);
    app_say(WORLDS[w].name, WORLDS[w].mode);
    ui.redraw_page = 1;
}

static void param_set(uint32_t p, int32_t v)
{
    int32_t hi = p == P_ENGINE ? NENGINES - 1 : 127;
    v = clamp(v, 0, hi);
    if (set.p[set.world][p] == (uint8_t)v)
        return;
    set.p[set.world][p] = (uint8_t)v;
    if (!ui.pending)
        dsp_param[p] = (uint8_t)v;
    set_dirty = 1;
    ui.redraw_page = 1;
}

static void page_go(uint32_t pg)
{
    ui.page = (uint8_t)(pg % NPAGES);
    ui.redraw_page = 1;
    if (ann_on())
        ann_say(PAGE_NAME[ui.page], 0, ANN_NOW);
}

static void say_param(uint32_t p)
{
    char t[16];
    value_text(p, set.p[set.world][p], t);
    if (ann_on()) {
        char s[40] = "";
        text_cat(s, PARAM_NAME[p]);
        text_cat(s, " ");
        text_cat(s, t);
        ann_say(s, 0, ANN_NOW);
    }
}

static void mutate(void)                /* the world's atmosphere, nudged at random */
{
    static const uint8_t WHICH[] = {P_EVOLVE, P_DENSITY, P_BRIGHT, P_DRIFT, P_MOTION, P_RATE, P_SHIMMER, P_DELAY,
                                    P_TIME, P_SIZE, P_DAMP, P_DRONE, P_TEXTURE, P_EVENTS, P_SUB, P_TAPE, P_GSPRAY,
                                    P_GPITCH};
    static uint32_t r = 0x2468ACE1u;
    uint32_t i;
    r ^= plat_ticks24();
    for (i = 0; i < sizeof WHICH; i++) {
        int32_t d;
        r ^= r << 13;
        r ^= r >> 17;
        r ^= r << 5;
        d = (int32_t)(r % 41u) - 20;
        param_set(WHICH[i], (int32_t)set.p[set.world][WHICH[i]] + d);
    }
    dsp_ctl.reroll++;
    app_say("MUTATED", WORLDS[set.world].name);
}

static void save(void)
{
    if (plat_store_save(OBJ_SETTINGS, &set, sizeof set) == 0) {
        set_dirty = 0;
        app_say("SAVED", "");
    } else
        app_say("SAVE", "FAILED");
}

static void factory(void)
{
    uint32_t i;
    for (i = 0; i < NPARAM; i++)
        param_set(i, WORLDS[set.world].def[i]);
    app_say("FACTORY", WORLDS[set.world].name);
}

static void input(void)
{
    uint32_t keys, btn = plat_buttons(), k, now = plat_ms();
    int32_t e;
    touch_poll();
    keys = touch_keys();
    for (k = 0; k < NKEYS; k++) {
        uint32_t bit = 1u << k;
        if ((keys & bit) && !(ui.keys & bit)) {
            uint32_t v = touch_vel(k);
            int32_t n = key_note(k);
            ui.key_note[k] = (int8_t)n;
            ui.prs[k] = 0;
            dsp_note_on((int32_t)k, n, v ? v : 100u);
            plat_midi_send(0x09u | 0x90u << 8 | (uint32_t)n << 16 | (v ? v : 100u) << 24, TO_USB);
        } else if (!(keys & bit) && (ui.keys & bit)) {
            dsp_note_off((int32_t)k);
            plat_midi_send(0x08u | 0x80u << 8 | (uint32_t)ui.key_note[k] << 16, TO_USB);
        } else if ((keys & bit) && touch_pressure(k) != ui.prs[k]) {
            ui.prs[k] = touch_pressure(k);
            dsp_pressure((int32_t)k, ui.prs[k]);
            plat_midi_send(0x0Au | 0xA0u << 8 | (uint32_t)ui.key_note[k] << 16 | (uint32_t)ui.prs[k] << 24, TO_USB);
        }
    }
    for (k = 0; k < NB; k++) {
        uint32_t bit = 1u << k;
        if (!(btn & bit) || (ui.btn & bit))
            continue;
        switch (k) {
        case B_HOME:
            page_go(PG_PERFORM);
            break;
        case B_EDIT:
            page_go(PG_VOICE);
            break;
        case B_ENV:
            page_go(PG_ENV);
            break;
        case B_LFO:
            page_go(PG_MOTION);
            break;
        case B_GLO:
            page_go(PG_ATMOS);
            break;
        case B_FX:
            page_go(ui.page == PG_ECHOES ? PG_HALL : ui.page == PG_HALL ? PG_GRAIN : PG_ECHOES);
            break;
        case B_ARP:
            set.bloom = (uint8_t)!set.bloom;
            dsp_ctl.bloom = set.bloom;
            set_dirty = 1;
            page_go(PG_BLOOM);
            app_say("BLOOM", set.bloom ? "ON" : "OFF");
            break;
        case B_PLAY:
            dsp_ctl.play = (uint8_t)!dsp_ctl.play;
            app_say("ATMOSPHERE", dsp_ctl.play ? "RISING" : "FADING");
            break;
        case B_REC:
            if (dsp_ctl.capture) {           /* CAPTURE on: a tap lets the tape go */
                dsp_ctl.capture = 0;
                app_say("CAPTURE", "OFF");
            } else
                ui.rec_t = now;              /* on release: FREEZE; held a second: CAPTURE */
            break;
        case B_SEL:
            ui.sel_t = now;                  /* on release: LOCK, unless SELECT turned meanwhile (the TAPE, finely) */
            ui.sel_turned = 0;
            break;
        case B_SEQ:
            ui.seq_t = now;                  /* on release: the next modulation page; held: a new chord, mutate */
            ui.seq_stage = 0;
            break;
        case B_SAVE:
            ui.save_t = now;                 /* on release: the dive; held: save (1.5 s), factory (4 s) */
            ui.save_stage = 0;
            break;
        case B_OCTDN:
        case B_OCTUP: {
            int32_t o = clamp(set.octave + (k == B_OCTUP ? 1 : -1), -2, 2);
            char t[4];
            if (o != set.octave) {
                set.octave = (int8_t)o;
                set_dirty = 1;
                t[0] = o < 0 ? '-' : '+';
                t[1] = (char)('0' + (o < 0 ? -o : o));
                t[2] = 0;
                app_say("OCTAVE", t);
            }
            break;
        }
        default:
            break;
        }
    }
    if (ui.sel_t && !(btn >> B_SEL & 1u)) {  /* SEL let go */
        if (!ui.sel_turned) {
            set.lock = (uint8_t)!set.lock;
            set_dirty = 1;
            app_say("SCALE LOCK", set.lock ? "ON" : "OFF");
        }
        ui.sel_t = 0;
    }
    if (ui.seq_t) {                          /* SEQ: tap the modulation pages, hold a new chord, hold on a mutation */
        if (btn >> B_SEQ & 1u) {
            if (ui.seq_stage == 0 && now - ui.seq_t >= 1000u) {
                ui.seq_stage = 1;
                dsp_ctl.reroll++;
                app_say("NEW CHORD", "");
            } else if (ui.seq_stage == 1 && now - ui.seq_t >= 3000u) {
                ui.seq_stage = 2;
                ui.seq_t = 0;
                mutate();
            }
        } else {
            if (ui.seq_stage == 0)
                page_go(ui.page >= PG_VCF && ui.page < PG_CLOCK ? ui.page + 1u : PG_VCF);
            ui.seq_t = 0;
        }
    }
    if (ui.rec_t) {                          /* REC: tap FREEZE the reverb, hold CAPTURE the grains' tape */
        if (btn >> B_REC & 1u) {
            if (now - ui.rec_t >= 800u) {
                ui.rec_t = 0;
                dsp_ctl.capture = 1;
                if (set.p[set.world][P_GAMT] < 20u)
                    param_set(P_GAMT, 64);   /* (captured, and something to hear it with) */
                page_go(PG_GRAIN);
                app_say("CAPTURE", "THE GRAINS HOLD IT");
            }
        } else {
            ui.rec_t = 0;
            dsp_ctl.freeze = (uint8_t)!dsp_ctl.freeze;
            app_say("FREEZE", dsp_ctl.freeze ? "ON" : "OFF");
        }
    }
    if (ui.save_t) {                         /* SAVE: tap the dive, hold save, hold on the factory settings */
        if (btn >> B_SAVE & 1u) {
            if (ui.save_stage == 0 && now - ui.save_t >= 1500u) {
                ui.save_stage = 1;
                save();
            } else if (ui.save_stage == 1 && now - ui.save_t >= 4000u) {
                ui.save_stage = 2;
                ui.save_t = 0;
                factory();
            }
        } else {
            if (ui.save_stage == 0) {
                dsp_ctl.filter = (uint8_t)!dsp_ctl.filter;
                page_go(PG_FILTER);
                app_say("FILTER", dsp_ctl.filter ? "DIVE" : "OPEN");
            }
            ui.save_t = 0;
        }
    }
    for (k = 0; k < NE; k++) {
        int32_t step;
        if ((e = plat_enc((int)k)) == 0)
            continue;
        step = now - ui.last_turn[k] < 45u ? 3 : 1;      /* turned fast: bigger steps */
        ui.last_turn[k] = now;
        if (k == EN_PRESET)
            world_select((int32_t)set.world + (e > 0 ? 1 : -1));
        else if (k == EN_ALGO) {
            param_set(P_ENGINE, (int32_t)set.p[set.world][P_ENGINE] + (e > 0 ? 1 : -1));
            app_say("ENGINE", ENGINE_NAME[set.p[set.world][P_ENGINE]]);
        } else if (k == EN_SELECT)
            tape_turn(e, btn >> B_SEL & 1u);   /* (every click counts: a fast spin travels) */
        else {
            uint32_t slot = k - EN_K1, p = ui.page * 4u + slot;
            if (p == P_ENGINE)
                param_set(p, (int32_t)set.p[set.world][p] + (e > 0 ? 1 : -1));
            else
                param_set(p, (int32_t)set.p[set.world][p] + e * step);
            ui.turned_at[slot] = now;
            say_param(p);
        }
    }
    ui.keys = keys;
    ui.btn = btn;
    {                                        /* the lights */
        uint32_t lit = 1u << PAGE_BTN[ui.page];
        if (dsp_ctl.play)
            lit |= LED_PLAY_GREEN;
        if (dsp_ctl.freeze || (dsp_ctl.capture && (now >> 8 & 1u)))   /* (capture: blinking) */
            lit |= 1u << B_REC;
        if (set.bloom)
            lit |= 1u << B_ARP;
        if (set.lock)
            lit |= 1u << B_SEL;
        if (dsp_ctl.filter)
            lit |= 1u << B_SAVE;
        lit |= btn;
        plat_lights(lit, keys, 0xFFFFFFFFu & ((1u << NB) - 1u), chord_keys(), 1);
    }
}

void app_input_only(void) { input(); }

/* ------------------------------------------------------------- the screen --- */
static uint16_t sky_col(uint32_t w, float b)      /* the world's colour at brightness b */
{
    int32_t r, g, bl;
    b = fm_clampf(b, 0.0f, 1.0f);
    r = (int32_t)((float)SKY_RGB[w][0] * b);
    g = (int32_t)((float)SKY_RGB[w][1] * b);
    bl = (int32_t)((float)SKY_RGB[w][2] * b);
    return RGB(r, g, bl);
}
static uint16_t grey(float b)
{
    int32_t v = (int32_t)(fm_clampf(b, 0.0f, 1.0f) * 255.0f);
    return RGB(v, v, v);
}

static const char *const NOTE_NAME[12] = {"C", "Db", "D", "Eb", "E", "F", "Gb", "G", "Ab", "A", "Bb", "B"};
static void numeral_text(char *b)                 /* the chord as a Roman numeral */
{
    static const char *const UP[7] = {"I", "II", "III", "IV", "V", "VI", "VII"};
    static const char *const LO[7] = {"i", "ii", "iii", "iv", "v", "vi", "vii"};
    uint32_t d = dsp_viz.degree % 7u, q = dsp_viz.chord_q;
    b[0] = 0;
    text_cat(b, q == 1u || q == 2u ? LO[d] : UP[d]);
    if (q == 2u)
        text_cat(b, "o");
    else if (q == 3u)
        text_cat(b, "+");
    else if (q == 4u)
        text_cat(b, "sus");
}

static void draw_head(void)
{
    char t[40];
    uint32_t now = plat_ms(), w = dsp_viz.world % NWORLDS;
    int32_t x;
    cv_begin(240, 40, C_BLACK);
    x = cv_text(8, 3, &FONT_M, WORLDS[set.world].name, set.world == w ? C_HI : C_AMB);
    (void)x;
    numeral_text(t);
    cv_text(232 - text_w(&FONT_B, t), 7, &FONT_B, t, C_WHITE);
    if (now < ui.msg_until) {
        x = cv_text(8, 26, &FONT_XS, ui.msg[0], C_WHITE);
        cv_text(x + 6, 26, &FONT_XS, ui.msg[1], C_HI);
    } else {
        t[0] = 0;
        text_cat(t, NOTE_NAME[(uint32_t)((int32_t)dsp_viz.key + 1200 + set.tape_st) % 12u]);
        text_cat(t, " ");
        text_cat(t, dsp_viz.mode ? dsp_viz.mode : WORLDS[w].mode);
        text_cat(t, "  ");
        text_cat(t, TEXTURE_NAME[dsp_viz.texture % NTEXTURES]);
        x = cv_text(8, 26, &FONT_XS, t, C_GRAY);
        if (dsp_ctl.play)                    /* where the world's arc is */
            cv_text(x + 8, 26, &FONT_XS, ARC_NAME[dsp_viz.arc_stage & 3u], dsp_viz.arc_stage == 2u ? C_WHITE : C_AMB);
        x = 232;
        if (dsp_ctl.freeze)
            x = cv_text(x - text_w(&FONT_XS, "FRZ"), 26, &FONT_XS, "FRZ", C_WHITE) - text_w(&FONT_XS, "FRZ") - 6;
        if (dsp_ctl.capture)
            x = cv_text(x - text_w(&FONT_XS, "CAPT"), 26, &FONT_XS, "CAPT", C_WHITE) - text_w(&FONT_XS, "CAPT") - 6;
        if (dsp_ctl.filter)
            x = cv_text(x - text_w(&FONT_XS, "DIVE"), 26, &FONT_XS, "DIVE", C_WHITE) - text_w(&FONT_XS, "DIVE") - 6;
        if (set.bloom)
            x = cv_text(x - text_w(&FONT_XS, "BLOOM"), 26, &FONT_XS, "BLOOM", C_HI) - text_w(&FONT_XS, "BLOOM") - 6;
        if (set.lock)
            x = cv_text(x - text_w(&FONT_XS, "LOCK"), 26, &FONT_XS, "LOCK", C_AMB) - text_w(&FONT_XS, "LOCK") - 6;
        if (dsp_ctl.tape) {                  /* TAPE away from speed: its semitones, rounded */
            char tb[8], nb[6];
            int32_t st = (dsp_ctl.tape + (dsp_ctl.tape > 0 ? 50 : -50)) / 100;
            tb[0] = 0;
            text_cat(tb, st > 0 ? "T+" : st < 0 ? "T" : "T~0");
            if (st) {
                int_text(st, nb);
                text_cat(tb, nb);
            }
            cv_text(x - text_w(&FONT_XS, tb), 26, &FONT_XS, tb, C_HI);
        }
    }
    cv_rect(0, 39, 240, 1, C_LINE);
    cv_blit(0, 0);
}

/* the screen below the header: the world's SKY (60 px) over the page's PICTURE (60 px), both alive.
 * The sky: stars twinkle; each drone is a slow ribbon at its pitch, as bright as it breathes; events rise as sparks
 * where they were panned; the keys' voices are columns of light. */
#define NSTARS 24
#define SKY_H 60
#define PIC_H 60
static uint8_t star_x[NSTARS], star_y[NSTARS], star_ph[NSTARS];
static float sin_tab_ui(float ph) { return fm_sin_turns(ph); }
static float cos_turns(float ph) { return fm_sin_turns(ph + 0.25f); }
static int32_t pitch_y(float n) { return clamp((int32_t)(58.0f - (n - 24.0f) * (56.0f / 76.0f)), 2, 57); }

static void draw_sky(void)
{
    uint32_t now = plat_ms(), i, w = dsp_viz.world % NWORLDS;
    float t = (float)now * 0.001f, atm = dsp_viz.atmos;
    for (i = 0; i < VIZ_EV; i++)             /* events seen first now: their time */
        if (dsp_viz.ev_seq[i] != ui.ev_seen[i]) {
            ui.ev_seen[i] = dsp_viz.ev_seq[i];
            ui.ev_at[i] = now;
        }
    cv_begin(240, SKY_H, C_BLACK);
    for (i = 0; i < NSTARS; i++) {           /* stars */
        float b = (0.1f + 0.15f * dsp_viz.intensity) +
                  0.25f * (0.5f + 0.5f * sin_tab_ui(t * 0.13f * (1.0f + (float)(star_ph[i] & 7u)) + (float)star_ph[i] * 0.01f));
        cv_pset(star_x[i], star_y[i], grey(b * (0.4f + 0.6f * atm)));
    }
    for (i = 0; i < 4u; i++) {               /* drones: ribbons */
        float lvl = dsp_viz.drone_lvl[i] * atm * (float)set.p[set.world][P_DRONE] * (1.0f / 100.0f),
              yb = (float)pitch_y(dsp_viz.drone_note[i]);
        int32_t x;
        if (lvl < 0.02f)
            continue;
        for (x = 0; x < 240; x += 2) {
            float wv = sin_tab_ui((float)x * 0.006f + t * (0.05f + 0.02f * (float)i) + (float)i * 0.25f);
            int32_t y = (int32_t)(yb + wv * (2.0f + 2.5f * dsp_viz.swell));
            float edge = sin_tab_ui((float)x * (0.5f / 240.0f));       /* fades at the screen's ends */
            float b = (0.3f + 0.7f * lvl) * edge * (0.7f + 0.3f * dsp_viz.swell);
            uint16_t c = sky_col(w, b);
            cv_pset(x, y, c);
            cv_pset(x + 1, y, c);
            cv_pset(x, y - 1, sky_col(w, b * 0.35f));
            cv_pset(x, y + 1, sky_col(w, b * 0.35f));
        }
    }
    for (i = 0; i < VIZ_EV; i++) {           /* events: sparks that rise and fade over 4 s */
        uint32_t age = now - ui.ev_at[i];
        float a, b;
        int32_t x, y;
        if (!ui.ev_at[i] || age > 4000u)
            continue;
        a = (float)age * (1.0f / 4000.0f);
        b = (1.0f - a) * (1.0f - a);
        x = 120 + (int32_t)(dsp_viz.ev_pan[i] * 105.0f);
        y = pitch_y((float)dsp_viz.ev_note[i] + dsp_viz.tape) - (int32_t)(a * 10.0f);
        cv_pset(x, y, grey(b));
        cv_pset(x - 1, y, sky_col(w, b * 0.8f));
        cv_pset(x + 1, y, sky_col(w, b * 0.8f));
        cv_pset(x, y - 1, sky_col(w, b * 0.8f));
        cv_pset(x, y + 1, sky_col(w, b * 0.8f));
        if (age < 300u)
            cv_rect(x - 2, y - 2, 5, 5, sky_col(w, 0.5f * (1.0f - (float)age * (1.0f / 300.0f))));
    }
    for (i = 0; i < 8u; i++) {               /* the keys' voices: columns of light */
        float env;
        int32_t x, top;
        if (!(dsp_viz.key_active >> i & 1u))
            continue;
        env = fm_clampf(dsp_viz.key_env[i], 0.0f, 1.0f);
        x = clamp(((int32_t)dsp_viz.key_note[i] - 28) * 3, 1, 236);
        top = pitch_y((float)dsp_viz.key_note[i]);
        cv_rect(x, top, 3, SKY_H - top, sky_col(w, 0.25f * env));
        cv_rect(x, top, 3, 3, grey(0.4f + 0.6f * env));
    }
    {                                        /* the output level, a hairline along the foot */
        int32_t lw = clamp((int32_t)(dsp_viz.peak * 240.0f), 0, 240);
        cv_rect(0, SKY_H - 1, lw, 1, dsp_viz.gr < 0.8f ? C_WHITE : sky_col(w, 0.6f));
    }
    cv_blit(0, 40u);
}

/* ------------------------------------------------------ the pages' pictures --- */
#define HIST 120
static struct {
    float fn[HIST], intens[HIST];
    uint8_t trig[HIST];
    uint32_t w, iw, last_trigs, last_arp, arp_at, intens_t, fn_t;
    uint32_t a_at, b_at;
    uint8_t a_last, b_last, ak_last, bk_last;
} pic;

static uint16_t mix_col(uint16_t a, uint16_t b, float t)          /* two RGB565 colours, blended */
{
    int32_t ra = a >> 11, ga = a >> 5 & 63, ba = a & 31, rb = b >> 11, gb = b >> 5 & 63, bb = b & 31;
    t = fm_clampf(t, 0.0f, 1.0f);
    return (uint16_t)((uint32_t)(ra + (int32_t)((float)(rb - ra) * t)) << 11 |
                      (uint32_t)(ga + (int32_t)((float)(gb - ga) * t)) << 5 | (uint32_t)(ba + (int32_t)((float)(bb - ba) * t)));
}

static void glow_line(int32_t x0, int32_t y0, int32_t x1, int32_t y1, uint16_t c, uint16_t g)
{
    cv_line(x0, y0 - 1, x1, y1 - 1, g);
    cv_line(x0, y0 + 1, x1, y1 + 1, g);
    cv_line(x0, y0, x1, y1, c);
}

static void draw_ring(int32_t cx, int32_t cy, float r, uint16_t c)     /* a circle, of 48 points */
{
    int32_t k, px = 0, py = 0;
    for (k = 0; k <= 48; k++) {
        float a = (float)k * (1.0f / 48.0f);
        int32_t x = cx + (int32_t)(cos_turns(a) * r), y = cy + (int32_t)(fm_sin_turns(a) * r * 0.85f);
        if (k)
            cv_line(px, py, x, y, c);
        px = x;
        py = y;
    }
}

static float pv_ui(uint32_t p) { return (float)set.p[set.world][p] * (1.0f / 127.0f); }

/* a filter's response, drawn: lp / bp / hp at the cutoff, with its resonance; x is log frequency 20 Hz .. 20 kHz */
static void draw_response(float fc, float q, float type, float glow, uint16_t c, uint16_t g)
{
    int32_t x, py = 0;
    for (x = 0; x < 240; x += 2) {
        float f = 20.0f * fm_exp2f((float)x * (9.97f / 240.0f)), r = f / fc, r2 = r * r, den, lp, bp, hp, m, y;
        den = (1.0f - r2) * (1.0f - r2) + r2 / (q * q);
        lp = 1.0f / fm_sqrtf(den);
        bp = (r / q) / fm_sqrtf(den);
        hp = r2 / fm_sqrtf(den);
        m = type < 0.5f ? lp + (bp - lp) * type * 2.0f : bp + (hp - bp) * (type - 0.5f) * 2.0f;
        y = 6.0f * fm_log2f(fm_maxf(m, 1e-4f));                   /* 6 px a doubling */
        y = fm_clampf(36.0f - y, 4.0f, 58.0f);
        if (x)
            glow_line(x - 2, py, x, (int32_t)y, c, g);
        py = (int32_t)y;
        if (glow > 0.0f)
            cv_rect(x, (int32_t)y + 1, 2, PIC_H - (int32_t)y - 1, mix_col(C_BLACK, g, 0.35f * glow));
    }
}

/* three steps: their heights, the one playing, its ratchets as sub-blocks that light as they fire */
static void draw_steps(uint32_t p0, uint32_t cur, uint32_t rat, uint32_t k, uint32_t at, int bipolar, uint16_t c)
{
    static const char *const TONE[4] = {"R", "3", "5", "7"};
    uint32_t s, now = plat_ms();
    for (s = 0; s < 3u; s++) {
        float v = pv_ui(p0 + s);
        int32_t x = 18 + (int32_t)s * 72, w = 60, h, top, j;
        int on = s == cur;
        float flash = on ? 1.0f - fm_minf((float)(now - at) * (1.0f / 250.0f), 1.0f) : 0.0f;
        cv_rect(x, 8, w, 46, mix_col(C_BLACK, C_LINE, on ? 0.9f : 0.5f));
        if (bipolar) {
            h = (int32_t)((v - 0.5f) * 44.0f);
            top = h > 0 ? 31 - h : 31;
            cv_rect(x, 31, w, 1, C_DIM);
            cv_rect(x + 4, top, w - 8, h > 0 ? h : -h + 1, on ? mix_col(C_HI, C_WHITE, flash) : C_DIM);
        } else {
            h = 4 + (int32_t)(v * 40.0f);
            cv_rect(x + 4, 52 - h, w - 8, h, on ? mix_col(C_HI, C_WHITE, flash) : C_DIM);
            cv_text(x + w / 2 - 3, 12, &FONT_XS, TONE[(uint32_t)(v * 3.99f)], on ? C_WHITE : C_GRAY);
        }
        if (on)                              /* the ratchets */
            for (j = 0; j < (int32_t)rat; j++) {
                int32_t rw = (w - 4) / (int32_t)rat;
                cv_rect(x + 2 + j * rw, 55, rw - 2, 3, j < (int32_t)k ? c : C_LINE);
            }
    }
}

static void pic_tick(uint32_t now)       /* the histories the pictures draw: kept whichever page shows */
{
    /* the FUNCTION, 30 a second; the world's intensity, 2 a second */
    if (now - pic.fn_t >= 33u) {
        pic.fn_t = now;
        pic.fn[pic.w % HIST] = dsp_viz.fn;
        pic.trig[pic.w % HIST] = (uint8_t)(dsp_viz.trigs != pic.last_trigs);
        pic.last_trigs = dsp_viz.trigs;
        pic.w++;
    }
    if (now - pic.intens_t >= 500u) {
        pic.intens_t = now;
        pic.intens[pic.iw % HIST] = dsp_viz.intensity * dsp_viz.atmos;
        pic.iw++;
    }
    if (dsp_viz.a_i != pic.a_last || dsp_viz.a_k != pic.ak_last) {
        pic.a_last = dsp_viz.a_i;
        pic.ak_last = dsp_viz.a_k;
        pic.a_at = now;
    }
    if (dsp_viz.b_i != pic.b_last || dsp_viz.b_k != pic.bk_last) {
        pic.b_last = dsp_viz.b_i;
        pic.bk_last = dsp_viz.b_k;
        pic.b_at = now;
    }
    if (dsp_viz.arp_count != pic.last_arp) {
        pic.last_arp = dsp_viz.arp_count;
        pic.arp_at = now;
    }
}

static void draw_picture(void)
{
    uint32_t now = plat_ms(), w = dsp_viz.world % NWORLDS, i;
    float t = (float)now * 0.001f;
    uint16_t sc = sky_col(w, 1.0f), sd = sky_col(w, 0.35f);
    cv_begin(240, PIC_H, C_BLACK);
    switch (ui.page) {
    case PG_PERFORM: {                       /* the world's arc: a mountain range of its intensity, the last minute */
        int32_t x, py = 0;
        for (x = 0; x < HIST; x++) {
            uint32_t k = pic.iw + (uint32_t)x;            /* oldest first */
            float v = pic.intens[k % HIST];
            int32_t y = 56 - (int32_t)(v * 46.0f);
            cv_rect(x * 2, y, 2, PIC_H - y, mix_col(C_BLACK, sc, 0.12f + 0.25f * (float)x / (float)HIST));
            if (x)
                cv_line(x * 2 - 2, py, x * 2, y, sd);
            py = y;
        }
        cv_rect(236, py - 1, 3, 3, C_WHITE);
        cv_text(6, 4, &FONT_T, ARC_NAME[dsp_viz.arc_stage & 3u], C_GRAY);
        break;
    }
    case PG_VOICE: {                         /* the keys, an oscilloscope */
        int32_t x, py = 30;
        uint32_t base = dsp_viz.scope_w;
        float g = 0.0f;
        for (i = 0; i < VIZ_SCOPE; i++)
            g = fm_maxf(g, fm_fabsf(dsp_viz.scope[i]));
        g = g > 0.02f ? 24.0f / g : 0.0f;    /* (fitted to the screen, so a quiet voice still shows its shape) */
        cv_rect(0, 30, 240, 1, C_LINE);
        for (x = 0; x < VIZ_SCOPE; x++) {
            int32_t y = 30 - (int32_t)(dsp_viz.scope[(base + (uint32_t)x) % VIZ_SCOPE] * g);
            if (x)
                glow_line(x * 2 - 2, py, x * 2, y, C_HI, mix_col(C_BLACK, C_HI, 0.3f));
            py = y;
        }
        cv_text(6, 4, &FONT_T, ENGINE_NAME[set.p[set.world][P_ENGINE] % NENGINES], C_GRAY);
        break;
    }
    case PG_ENV: {                           /* the envelope's shape; each voice a dot riding it */
        float a = pv_ui(P_ATTACK), d = pv_ui(P_DECAY), su = pv_ui(P_SUSTAIN), r = pv_ui(P_RELEASE);
        int32_t xa = 10 + (int32_t)(a * 50.0f), xd = xa + 10 + (int32_t)(d * 50.0f), xs = xd + 40,
                xr = xs + 10 + (int32_t)(r * 60.0f), ys = 54 - (int32_t)(su * 44.0f);
        glow_line(10, 54, xa, 10, C_HI, mix_col(C_BLACK, C_HI, 0.3f));
        glow_line(xa, 10, xd, ys, C_HI, mix_col(C_BLACK, C_HI, 0.3f));
        glow_line(xd, ys, xs, ys, C_HI, mix_col(C_BLACK, C_HI, 0.3f));
        glow_line(xs, ys, xr, 54, C_HI, mix_col(C_BLACK, C_HI, 0.3f));
        for (i = 0; i < 8u; i++)
            if (dsp_viz.key_active >> i & 1u) {
                int32_t y = 54 - (int32_t)(fm_clampf(dsp_viz.key_env[i], 0.0f, 1.0f) * 44.0f);
                cv_rect(xd + 4 + (int32_t)i * 4, y - 1, 3, 3, C_WHITE);
            }
        break;
    }
    case PG_MOTION: {                        /* the LFO: its wave going by, and where it is */
        int32_t x, py = 0;
        float rate = 0.15f + pv_ui(P_RATE) * 1.5f, depth = 6.0f + 18.0f * pv_ui(P_MOTION);
        for (x = 0; x < 240; x += 2) {
            float drift = pv_ui(P_DRIFT) * 4.0f * sin_tab_ui((float)x * 0.021f + t * 0.31f);
            int32_t y = 30 - (int32_t)(sin_tab_ui((float)x * (1.0f / 240.0f) * 2.0f - t * rate) * depth + drift);
            if (x)
                glow_line(x - 2, py, x, y, sd, mix_col(C_BLACK, sd, 0.4f));
            py = y;
        }
        {
            int32_t y = 30 - (int32_t)(dsp_viz.lfo * depth);
            cv_rect(118, y - 2, 5, 5, C_WHITE);
            cv_rect(0, y, 240, 1, mix_col(C_BLACK, C_HI, 0.25f));
        }
        break;
    }
    case PG_ECHOES: {                        /* the echoes: repeats walking away, left and right, as they fade */
        float time = 0.06f + 0.42f * pv_ui(P_TIME), fbk = 0.15f + 0.8f * pv_ui(P_FEEDBK), amp = 1.0f, ph;
        int32_t k;
        ph = (t / time);
        ph -= (float)(int32_t)ph;            /* the newest repeat moves out from the centre */
        for (k = 0; k < 8; k++) {
            int32_t dx = (int32_t)(((float)k + ph) * 15.0f), h = (int32_t)(amp * 24.0f * (0.4f + dsp_viz.dly[k & 1] * 2.0f));
            uint16_t c = mix_col(C_BLACK, k & 1 ? C_HI : sc, amp);
            h = clamp(h, 1, 26);
            cv_rect(120 - dx - 2, 30 - h, 3, h * 2, c);
            cv_rect(120 + dx, 30 - h, 3, h * 2, c);
            amp *= fbk;
        }
        cv_rect(119, 4, 2, 52, C_WHITE);
        break;
    }
    case PG_HALL: {                          /* the hall: rings going out, as big as the room, as bright as it rings */
        float size = 0.4f + pv_ui(P_SIZE), e = fm_minf(dsp_viz.rev * 3.0f + 0.15f, 1.0f);
        int32_t k;
        for (k = 0; k < 5; k++) {
            float ph = dsp_ctl.freeze ? 0.2f * (float)k + 0.1f : t * (0.25f / size) + (float)k * 0.2f, r;
            ph -= (float)(int32_t)ph;
            r = 4.0f + ph * 110.0f * size;
            draw_ring(120, 30, r, mix_col(C_BLACK, k & 1 ? sc : C_HI, e * (1.0f - ph)));
        }
        if (dsp_ctl.freeze)
            cv_text(6, 4, &FONT_T, "FROZEN", C_WHITE);
        break;
    }
    case PG_ATMOS: {                         /* the atmosphere's four layers, breathing */
        static const char *const LN[4] = {"DRONE", "TEXTURE", "EVENTS", "SUB"};
        static float sm[4];
        for (i = 0; i < 4u; i++) {
            int32_t x = 8 + (int32_t)i * 58, h, k;
            sm[i] += (fm_clampf((20.0f * fm_log2f(dsp_viz.lv[i] + 1e-6f) * 0.30103f + 48.0f) * (1.0f / 42.0f), 0.0f, 1.0f) -
                      sm[i]) * 0.3f;         /* (in dB: -48 .. -6) */
            h = (int32_t)(sm[i] * 40.0f);
            for (k = 0; k < h; k += 3)       /* in segments */
                cv_rect(x, 50 - k - 2, 50, 2, mix_col(sd, k > 30 ? C_WHITE : sc, (float)k / 40.0f));
            cv_text(x, 52, &FONT_T, LN[i], C_GRAY);
        }
        break;
    }
    case PG_BLOOM: {                         /* BLOOM: the held notes, a ring of petals; each new note a flash */
        float fl = 1.0f - fm_minf((float)(now - pic.arp_at) * (1.0f / 300.0f), 1.0f);
        int32_t n = 0;
        for (i = 0; i < 16u; i++)
            if (dsp_viz.held[i] >= 0)
                n++;
        draw_ring(120, 30, 8.0f + 10.0f * fl, mix_col(sd, C_WHITE, fl));
        for (i = 0; i < 16u && dsp_viz.held[i] >= 0; i++) {
            float a = (float)i / (float)(n ? n : 1) + t * 0.03f;
            int32_t x = 120 + (int32_t)(cos_turns(a) * 60.0f), y = 30 + (int32_t)(fm_sin_turns(a) * 22.0f);
            cv_line(120, 30, x, y, mix_col(C_BLACK, sc, 0.3f + 0.5f * fl));
            cv_rect(x - 2, y - 2, 5, 5, set.bloom ? C_HI : C_DIM);
            cv_text(x + 4, y - 3, &FONT_T, NOTE_NAME[(uint32_t)dsp_viz.held[i] % 12u], C_GRAY);
        }
        if (!n)
            cv_text(76, 46, &FONT_T, set.bloom ? "HOLD SOME KEYS" : "BLOOM IS OFF", C_DIM);
        break;
    }
    case PG_GRAIN: {                         /* the tape, and the grains on it */
        cv_rect(0, 28, 240, 4, dsp_ctl.capture ? mix_col(C_BLACK, C_WHITE, 0.35f) : C_LINE);
        for (i = 0; i < 8u; i++) {
            float age = dsp_viz.gage[i];
            int32_t x, y, h;
            if (age < 0.0f)
                continue;
            x = (int32_t)(dsp_viz.gpos[i] * 239.0f);
            h = (int32_t)(fm_sin_turns(fm_clampf(age, 0.0f, 1.0f) * 0.5f) * 22.0f);
            y = 30 - h;
            cv_rect(x - 1, y, 3, h * 2 + 1, dsp_viz.gdir[i] < 0 ? sc : dsp_viz.gdir[i] == 2 ? C_WHITE : C_HI);
        }
        if (dsp_ctl.capture)
            cv_text(6, 4, &FONT_T, "CAPTURED", C_WHITE);
        break;
    }
    case PG_FILTER: {                        /* the dive's response, sliding to where it is */
        float d = dsp_viz.dive, fc = d > 0.0f ? dsp_viz.dive_hz : 20000.0f;   /* (the LFO moves it) */
        draw_response(fc, 0.6f + 9.0f * pv_ui(P_FRES) * pv_ui(P_FRES) * d + 0.1f, pv_ui(P_FTYPE) * d, d, C_HI, sc);
        break;
    }
    case PG_VCF: {                           /* the VCF: its response moving with the FUNCTION, hotter as it drives */
        float q = 0.7f + 17.0f * pv_ui(P_VRES) * pv_ui(P_VRES);
        uint16_t c = mix_col(C_HI, C_WHITE, pv_ui(P_VDRIVE) * 0.7f);
        draw_response(dsp_viz.vcf_hz, q, 0.0f, 0.4f + 0.6f * pv_ui(P_VDRIVE), c, sc);
        cv_text(6, 4, &FONT_T, TARGET_NAME[dsp_viz.target % NTARGETS], dsp_viz.target ? C_WHITE : C_DIM);
        break;
    }
    case PG_FUNC: {                          /* the FUNCTION's trace, the last 4 s, its triggers ticked */
        int32_t x, py = 0;
        for (x = 0; x < HIST; x++) {
            uint32_t k = pic.w + (uint32_t)x;
            int32_t y = 54 - (int32_t)(pic.fn[k % HIST] * 46.0f);
            cv_rect(x * 2, y, 2, 55 - y, mix_col(C_BLACK, sc, 0.18f));
            if (x)
                glow_line(x * 2 - 2, py, x * 2, y, C_HI, mix_col(C_BLACK, C_HI, 0.3f));
            if (pic.trig[k % HIST])
                cv_rect(x * 2, 56, 2, 4, C_WHITE);
            py = y;
        }
        cv_text(6, 4, &FONT_T, dsp_viz.fn_stage == 1u ? "RISE" : dsp_viz.fn_stage == 2u ? "FALL" : "", C_GRAY);
        break;
    }
    case PG_SEQA:
        draw_steps(P_A1, dsp_viz.a_i, dsp_viz.a_rat, dsp_viz.a_k, pic.a_at, 1, C_WHITE);
        break;
    case PG_SEQB:
        draw_steps(P_B1, dsp_viz.b_i, dsp_viz.b_rat, dsp_viz.b_k, pic.b_at, 0, C_WHITE);
        break;
    case PG_CLOCK: {                         /* the clock: the beat's pulse, A and B going round, CROSS between them */
        float bt = dsp_viz.beat, pulse = (1.0f - bt) * (1.0f - bt), cross = pv_ui(P_CROSS);
        float aa = ((float)dsp_viz.a_i + (float)dsp_viz.a_k / (float)(dsp_viz.a_rat ? dsp_viz.a_rat : 1)) / 3.0f;
        float ba = ((float)dsp_viz.b_i + (float)dsp_viz.b_k / (float)(dsp_viz.b_rat ? dsp_viz.b_rat : 1)) / 3.0f;
        int32_t ax = 70 + (int32_t)(cos_turns(aa - 0.25f) * 26.0f), ay = 30 + (int32_t)(fm_sin_turns(aa - 0.25f) * 22.0f);
        int32_t bx = 170 + (int32_t)(cos_turns(ba - 0.25f) * 26.0f), by = 30 + (int32_t)(fm_sin_turns(ba - 0.25f) * 22.0f);
        draw_ring(70, 30, 26.0f, C_LINE);
        draw_ring(170, 30, 26.0f, C_LINE);
        draw_ring(120, 30, 6.0f + 8.0f * pulse, mix_col(sd, C_WHITE, pulse));
        if (cross > 0.02f)
            cv_line(ax, ay, bx, by, mix_col(C_BLACK, sc, cross));
        cv_rect(ax - 2, ay - 2, 5, 5, C_HI);
        cv_rect(bx - 2, by - 2, 5, 5, sc);
        cv_text(62, 4, &FONT_T, "A", C_GRAY);
        cv_text(162, 4, &FONT_T, "B", C_GRAY);
        break;
    }
    default:
        break;
    }
    cv_blit(0, 40u + SKY_H);
}


/* ============================================================== the scene === */
/* PERFORM's screen: one 240 x 120 scene for the world, drawn in two strips in turn. Each world has its particles
 * (snow, rain, embers, petals, fireflies ...) moving as that world moves; the sound drives them: the world's events
 * burst out where they sound, the keys send sparks up from their columns, the arc's intensity thickens them,
 * FREEZE stops them in the air, TAPE runs them slower or faster, the dive dims them. The drones are ribbons
 * across it, the keys columns of light, and the arc of the last minute the land along its foot. */
#define SCENE_H 120
#define NPT 112
enum { MV_FLOW, MV_VORTEX, MV_WELL, MV_ORBIT };
enum { SP_TOP, SP_BOTTOM, SP_ALL, SP_LEFT, SP_EDGE, SP_RING, SP_SHAFT };
enum { SH_DOT, SH_STREAK, SH_SPARK, SH_BLOB, SH_PETAL, SH_TWINKLE };
typedef struct {
    uint8_t move, spawn, shape;
    int8_t vx, vy;                     /* drift, px a second */
    uint8_t turb;                      /* the flow's pull, px a second */
    int8_t grav;                       /* px a second, each second */
    uint8_t life;                      /* tenths of a second */
    uint8_t rate;                      /* particles a second, at full intensity */
    uint8_t white;                     /* how much white, of 255 */
} pstyle_t;
static const pstyle_t PSTYLE[NWORLDS] = {
    /*            move       spawn     shape        vx   vy  turb grav life rate white */
    /* AURORA */ {MV_FLOW, SP_TOP, SH_STREAK, 0, 9, 14, 0, 80, 16, 60},        /* curtains of light, swaying */
    /* HALCYON */ {MV_FLOW, SP_ALL, SH_BLOB, 2, -4, 6, 0, 90, 7, 70},        /* motes, rising, calm */
    /* CATHEDRAL */ {MV_FLOW, SP_SHAFT, SH_TWINKLE, 1, 2, 4, 0, 80, 14, 170}, /* dust in shafts of light */
    /* TUNDRA */ {MV_FLOW, SP_TOP, SH_DOT, -3, 12, 9, 0, 110, 15, 230},      /* snow */
    /* MONSOON */ {MV_FLOW, SP_TOP, SH_STREAK, -18, 125, 3, 0, 12, 26, 90},  /* rain, and its splashes */
    /* EMBER */ {MV_FLOW, SP_BOTTOM, SH_SPARK, 0, -14, 15, -6, 50, 14, 130},  /* embers going up */
    /* NEBULA */ {MV_VORTEX, SP_ALL, SH_BLOB, 0, 0, 7, 0, 80, 8, 50},        /* gas turning about a heart */
    /* ABYSS */ {MV_FLOW, SP_BOTTOM, SH_BLOB, 0, -6, 5, 0, 130, 6, 40},      /* plankton glowing, rising slow */
    /* VOID */ {MV_WELL, SP_EDGE, SH_DOT, 0, 0, 3, 0, 70, 10, 170},           /* dust falling into the dark */
    /* RAGA */ {MV_ORBIT, SP_RING, SH_SPARK, 0, 0, 2, 0, 60, 7, 90},         /* a mandala turning */
    /* OCHRE */ {MV_FLOW, SP_LEFT, SH_DOT, 26, 1, 7, 0, 100, 16, 90},        /* sand on the wind */
    /* LOTUS */ {MV_FLOW, SP_TOP, SH_PETAL, 5, 6, 8, 0, 160, 2, 120},        /* petals drifting down */
    /* NOCTURNE */ {MV_FLOW, SP_ALL, SH_TWINKLE, 0, 0, 12, 0, 70, 7, 170},   /* fireflies */
    /* RAGNAROK */ {MV_FLOW, SP_TOP, SH_DOT, -9, 10, 12, 0, 110, 18, 25},     /* ash falling; lightning on the hits */
};
static struct {
    float x, y, vx, vy, age, life, ph;
    uint8_t shape, white, on, kind;  /* kind: 0 the world's own, 1 an event's burst, 2 a key's spark */
} mote[NPT];
static struct {
    uint32_t rng, ev_seen[VIZ_EV], last_t;
    float carry, key_carry[8];
    uint32_t world;
    uint32_t hits_seen, bolt_at;       /* RAGNAROK's lightning: on each of the score's booms and braams */
    int16_t bolt_x[14], bolt_y[14];
    uint8_t bolt_n;
} scn;
#define W_STORM 13u                    /* (the world with lightning) */

static float srand01(void)
{
    scn.rng ^= scn.rng << 13;
    scn.rng ^= scn.rng >> 17;
    scn.rng ^= scn.rng << 5;
    return (float)(scn.rng >> 8) * (1.0f / 16777216.0f);
}

static int32_t scene_pitch_y(float n) { return clamp((int32_t)(112.0f - (n - 24.0f) * (104.0f / 76.0f)), 4, 114); }

static void mote_add(float x, float y, float vx, float vy, float life, uint8_t shape, uint8_t white, uint8_t kind)
{
    uint32_t i;
    for (i = 0; i < NPT; i++)
        if (!mote[i].on) {
            mote[i].x = x;
            mote[i].y = y;
            mote[i].vx = vx;
            mote[i].vy = vy;
            mote[i].age = 0.0f;
            mote[i].life = life;
            mote[i].ph = srand01();
            mote[i].shape = shape;
            mote[i].white = white;
            mote[i].on = 1;
            mote[i].kind = kind;
            return;
        }
}

static void mote_spawn(const pstyle_t *st)   /* one of the world's own */
{
    float x = srand01() * 240.0f, y = srand01() * (float)SCENE_H, life = (float)st->life * 0.1f * (0.7f + 0.6f * srand01());
    float vx = (float)st->vx * (0.7f + 0.6f * srand01()), vy = (float)st->vy * (0.7f + 0.6f * srand01());
    switch (st->spawn) {
    case SP_TOP:
        y = -2.0f;
        x = x * 1.2f - 24.0f;
        break;
    case SP_BOTTOM:
        y = (float)SCENE_H + 2.0f;
        break;
    case SP_LEFT:
        x = -2.0f;
        break;
    case SP_EDGE: {                    /* anywhere on a wide ring, to fall in */
        float a = srand01();
        x = 120.0f + fm_sin_turns(a + 0.25f) * 135.0f;
        y = 60.0f + fm_sin_turns(a) * 70.0f;
        break;
    }
    case SP_RING: {                    /* on one of three rings */
        float a = srand01(), r = 18.0f + 20.0f * (float)(scn.rng % 3u);
        x = 120.0f + fm_sin_turns(a + 0.25f) * r;
        y = 60.0f + fm_sin_turns(a) * r * 0.8f;
        vx = a;                        /* (orbit: its angle) */
        vy = r;                        /* (and radius) */
        break;
    }
    case SP_SHAFT:                     /* in one of three shafts of light, slanting */
        x = 40.0f + 80.0f * (float)(scn.rng % 3u) + (srand01() - 0.5f) * 22.0f + (y - 60.0f) * 0.35f;
        break;
    default:
        break;
    }
    mote_add(x, y, vx, vy, life, st->shape, (uint8_t)(srand01() * (float)st->white), 0u);
}

static void scene_step(float dt)
{
    const pstyle_t *st = &PSTYLE[dsp_viz.world % NWORLDS];
    float t = (float)plat_ms() * 0.001f, speed, dens;
    uint32_t i, now = plat_ms();
    if (!scn.rng)
        scn.rng = (0x9E3779B9u ^ plat_ticks24()) | 1u;
    if (scn.world != dsp_viz.world) {        /* a new world: its old particles fade out quickly */
        scn.world = dsp_viz.world;
        for (i = 0; i < NPT; i++)
            if (mote[i].on && mote[i].life - mote[i].age > 0.6f)
                mote[i].age = mote[i].life - 0.6f;
    }
    speed = dsp_ctl.freeze ? 0.0f : fm_exp2f(dsp_viz.tape * (1.0f / 12.0f)) * (1.0f - 0.6f * dsp_viz.dive);
    dt *= speed;
    /* the world's own: as many as its arc's intensity asks */
    dens = (0.35f + 1.3f * dsp_viz.intensity) * fm_maxf(dsp_viz.atmos, 0.15f);
    scn.carry += (float)st->rate * dens * dt;
    while (scn.carry >= 1.0f) {
        scn.carry -= 1.0f;
        mote_spawn(st);
    }
    if (dsp_viz.hits != scn.hits_seen) {     /* a hit: in the storm world, lightning */
        scn.hits_seen = dsp_viz.hits;
        if (dsp_viz.world == W_STORM && !dsp_ctl.freeze) {
            float x = 30.0f + 180.0f * srand01(), y = -2.0f;
            uint32_t k, n = 8u + (scn.rng % 6u);
            for (k = 0; k < n; k++) {
                scn.bolt_x[k] = (int16_t)x;
                scn.bolt_y[k] = (int16_t)y;
                x += (srand01() - 0.5f) * 26.0f;
                y += 6.0f + 9.0f * srand01();
            }
            scn.bolt_n = (uint8_t)n;
            scn.bolt_at = now;
        }
    }
    /* the world's events: a burst where each sounds */
    for (i = 0; i < VIZ_EV; i++)
        if (dsp_viz.ev_seq[i] != scn.ev_seen[i]) {
            uint32_t k;
            float x = 120.0f + dsp_viz.ev_pan[i] * 105.0f, y = (float)scene_pitch_y((float)dsp_viz.ev_note[i] + dsp_viz.tape);
            scn.ev_seen[i] = dsp_viz.ev_seq[i];
            if (dsp_ctl.freeze)
                continue;
            for (k = 0; k < 7u; k++) {
                float a = srand01(), v = 10.0f + 16.0f * srand01();
                mote_add(x, y, fm_sin_turns(a + 0.25f) * v, fm_sin_turns(a) * v * 0.7f, 1.2f + srand01() * 1.4f,
                       SH_SPARK, (uint8_t)(140u + (scn.rng & 100u)), 1u);
            }
        }
    /* the keys: sparks going up from their columns while they sound */
    for (i = 0; i < 8u; i++) {
        float env;
        if (!(dsp_viz.key_active >> i & 1u))
            continue;
        env = fm_clampf(dsp_viz.key_env[i], 0.0f, 1.0f);
        scn.key_carry[i] += env * 9.0f * dt;
        while (scn.key_carry[i] >= 1.0f) {
            float x = (float)clamp(((int32_t)dsp_viz.key_note[i] - 28) * 3, 1, 236) + 1.0f + (srand01() - 0.5f) * 3.0f;
            scn.key_carry[i] -= 1.0f;
            mote_add(x, (float)scene_pitch_y((float)dsp_viz.key_note[i]), (srand01() - 0.5f) * 6.0f,
                   -18.0f - 14.0f * srand01(), 1.5f + srand01(), SH_DOT, 220u, 2u);
        }
    }
    /* move them */
    for (i = 0; i < NPT; i++) {
        float fx, fy;
        if (!mote[i].on)
            continue;
        mote[i].age += dt;
        if (mote[i].age >= mote[i].life) {
            mote[i].on = 0;
            continue;
        }
        if (st->move == MV_ORBIT && mote[i].kind == 0u) {   /* (orbit: vx its angle, vy its radius) */
            float r = mote[i].vy * (1.0f + 0.05f * fm_sin_turns(t * 0.2f + mote[i].ph));
            mote[i].vx += dt * (0.04f + 0.6f / mote[i].vy) * (((uint32_t)mote[i].vy / 20u) & 1u ? -1.0f : 1.0f);
            mote[i].x = 120.0f + fm_sin_turns(mote[i].vx + 0.25f) * r;
            mote[i].y = 60.0f + fm_sin_turns(mote[i].vx) * r * 0.8f;
            continue;
        }
        /* a slow flow field, of sines: it sways and curls them */
        fx = fm_sin_turns(mote[i].y * 0.011f + t * 0.07f + mote[i].ph * 0.3f) * (float)st->turb;
        fy = fm_sin_turns(mote[i].x * 0.009f - t * 0.05f) * (float)st->turb * 0.6f;
        if (mote[i].kind != 0u || st->move == MV_FLOW) {
            mote[i].vy += (float)st->grav * dt;
        } else if (st->move == MV_VORTEX) {  /* about the heart, slower far out */
            float dx = mote[i].x - 120.0f, dy = (mote[i].y - 60.0f) * 1.6f, r2 = dx * dx + dy * dy + 200.0f, k = 900.0f / r2;
            fx += -dy * k * 0.6f - dx * 0.02f;
            fy += dx * k * 0.35f - dy * 0.01f;
        } else if (st->move == MV_WELL) {    /* falling into the dark: faster as they near it */
            float dx = 120.0f - mote[i].x, dy = 60.0f - mote[i].y, r = fm_sqrtf(dx * dx + dy * dy) + 4.0f;
            mote[i].vx += dx / r * (300.0f / r) * dt;
            mote[i].vy += dy / r * (300.0f / r) * dt;
            mote[i].vx *= 1.0f - 0.3f * dt;
            mote[i].vy *= 1.0f - 0.3f * dt;
            if (r < 7.0f)
                mote[i].age = fm_maxf(mote[i].age, mote[i].life - 0.15f);
        }
        if (mote[i].kind == 1u) {              /* (a burst slows) */
            mote[i].vx *= 1.0f - 1.2f * dt;
            mote[i].vy *= 1.0f - 1.2f * dt;
        }
        mote[i].x += (mote[i].vx + fx) * dt;
        mote[i].y += (mote[i].vy + fy) * dt;
        if (mote[i].y > (float)SCENE_H + 4.0f || mote[i].y < -14.0f || mote[i].x < -12.0f || mote[i].x > 252.0f) {
            if (mote[i].kind == 0u && st->shape == SH_STREAK && mote[i].vy > 60.0f && mote[i].y > 0.0f && srand01() < 0.6f) {    /* rain: a splash */
                mote_add(mote[i].x, (float)SCENE_H - 2.0f, -6.0f, -16.0f, 0.25f, SH_DOT, 200u, 1u);
                mote_add(mote[i].x, (float)SCENE_H - 2.0f, 6.0f, -14.0f, 0.25f, SH_DOT, 200u, 1u);
            }
            mote[i].on = 0;
        }
    }
    (void)now;
}

static void draw_scene(uint32_t strip)
{
    uint32_t now = plat_ms(), w = dsp_viz.world % NWORLDS, i;
    float t = (float)now * 0.001f, atm = dsp_viz.atmos, glow = 0.6f + 0.4f * dsp_viz.swell;
    const pstyle_t *st = &PSTYLE[w];
    if (strip == 0u) {                       /* the particles move once for both strips */
        float dt = scn.last_t ? (float)(now - scn.last_t) * 0.001f : 0.03f;
        scn.last_t = now;
        scene_step(fm_minf(dt, 0.1f));
    }
    cv_begin(240, SCENE_H / 2, C_BLACK);
    cv_oy = -(int32_t)strip * (SCENE_H / 2);
    if (w == W_STORM && scn.bolt_n && now - scn.bolt_at < 420u) {   /* the sky lit by it, fading */
        float fl = 1.0f - (float)(now - scn.bolt_at) * (1.0f / 420.0f);
        cv_rect(0, (int32_t)strip * (SCENE_H / 2), 240, SCENE_H / 2, sky_col(w, 0.16f * fl * fl));
    }
    {                                        /* a glow along the horizon, as the arc rises; CATHEDRAL's shafts */
        int32_t y, y0 = (int32_t)strip * (SCENE_H / 2);
        float g = (0.05f + 0.14f * dsp_viz.intensity) * atm, sb[3];
        for (i = 0; i < 3u; i++)
            sb[i] = (0.05f + 0.04f * fm_sin_turns(t * 0.05f + (float)i * 0.33f)) * atm;
        for (y = y0; y < y0 + SCENE_H / 2; y += 2) {
            float gy = y > 70 ? g * (float)(y - 70) * (1.0f / 50.0f) : 0.0f;
            if (gy > 0.004f)
                cv_rect(0, y, 240, 2, sky_col(w, gy));
            if (st->spawn == SP_SHAFT)
                for (i = 0; i < 3u; i++) {
                    float fade = fm_minf((float)y * (1.0f / 30.0f), 1.0f);   /* (from the high windows down) */
                    cv_rect(40 + (int32_t)i * 80 - 11 + (int32_t)((float)(y - 60) * 0.35f), y, 22, 2,
                            sky_col(w, gy + sb[i] * fade));
                }
        }
    }
    for (i = 0; i < NSTARS; i++) {           /* stars */
        float b = (0.1f + 0.12f * dsp_viz.intensity) +
                  0.2f * (0.5f + 0.5f * sin_tab_ui(t * 0.13f * (1.0f + (float)(star_ph[i] & 7u)) + (float)star_ph[i] * 0.01f));
        cv_pset(star_x[i], (int32_t)star_y[i] * 2 - 4, grey(b * (0.4f + 0.6f * atm)));
    }
    {                                        /* the land: the arc of the last minute, along the foot */
        int32_t x;
        for (x = 0; x < HIST; x++) {
            float v = pic.intens[(pic.iw + (uint32_t)x) % HIST];
            int32_t h = 3 + (int32_t)(v * 14.0f);
            cv_rect(x * 2, SCENE_H - h, 2, h,                  /* (a ridge, darker than the glow behind it) */
                    sky_col(w, (0.05f + 0.14f * dsp_viz.intensity) * atm * 0.45f + 0.02f));
        }
    }
    for (i = 0; i < 4u; i++) {               /* the drones: ribbons */
        float lvl = dsp_viz.drone_lvl[i] * atm * (float)set.p[set.world][P_DRONE] * (1.0f / 100.0f),
              yb = (float)scene_pitch_y(dsp_viz.drone_note[i]);
        int32_t x;
        if (lvl < 0.02f)
            continue;
        for (x = 0; x < 240; x += 2) {
            float wv = sin_tab_ui((float)x * 0.006f + t * (0.05f + 0.02f * (float)i) + (float)i * 0.25f);
            int32_t y = (int32_t)(yb + wv * (3.0f + 4.0f * dsp_viz.swell));
            float edge = sin_tab_ui((float)x * (0.5f / 240.0f)), b = (0.2f + 0.5f * lvl) * edge * glow;
            cv_pset(x, y, sky_col(w, b));
            cv_pset(x + 1, y, sky_col(w, b));
            cv_pset(x, y - 1, sky_col(w, b * 0.3f));
            cv_pset(x, y + 1, sky_col(w, b * 0.3f));
        }
    }
    for (i = 0; i < 8u; i++) {               /* the keys: columns of light */
        float env;
        int32_t x, top;
        if (!(dsp_viz.key_active >> i & 1u))
            continue;
        env = fm_clampf(dsp_viz.key_env[i], 0.0f, 1.0f);
        x = clamp(((int32_t)dsp_viz.key_note[i] - 28) * 3, 1, 236);
        top = scene_pitch_y((float)dsp_viz.key_note[i]);
        cv_rect(x, top, 3, SCENE_H - top, sky_col(w, 0.2f * env));
        cv_rect(x, top, 3, 3, grey(0.4f + 0.6f * env));
    }
    for (i = 0; i < NPT; i++) {              /* the particles */
        float b, a;
        int32_t x, y;
        uint16_t c, cd;
        if (!mote[i].on)
            continue;
        a = mote[i].age;
        b = fm_minf(fm_minf(a * 3.0f, 1.0f) * fm_minf((mote[i].life - a) * 1.5f, 1.0f) * glow * (0.55f + 0.75f * atm), 1.0f);
        if (mote[i].shape == SH_TWINKLE)       /* a slow blink */
            b *= 0.15f + 0.85f * fm_maxf(fm_sin_turns(t * (0.25f + 0.3f * mote[i].ph) + mote[i].ph), 0.0f);
        if (b < 0.03f)
            continue;
        x = (int32_t)mote[i].x;
        y = (int32_t)mote[i].y;
        c = mix_col(sky_col(w, b), grey(b), (float)mote[i].white * (1.0f / 255.0f));
        cd = sky_col(w, b * 0.35f);
        switch (mote[i].shape) {
        case SH_STREAK: {                    /* along its way */
            float sp = fm_sqrtf(mote[i].vx * mote[i].vx + mote[i].vy * mote[i].vy) + 0.01f,
                  len = sp < 30.0f ? 7.0f + 4.0f * mote[i].ph : fm_minf(2.0f + sp * 0.06f, 10.0f);   /* (slow: curtains) */
            cv_line(x, y, x - (int32_t)(mote[i].vx / sp * len), y - (int32_t)(mote[i].vy / sp * len), cd);
            cv_pset(x, y, c);
            break;
        }
        case SH_SPARK:
            cv_pset(x, y, c);
            if (b > 0.35f) {
                cv_pset(x - 1, y, cd);
                cv_pset(x + 1, y, cd);
                cv_pset(x, y - 1, cd);
                cv_pset(x, y + 1, cd);
            }
            break;
        case SH_BLOB:
            cv_pset(x, y, c);
            cv_pset(x + 1, y, c);
            cv_pset(x, y + 1, c);
            cv_pset(x + 1, y + 1, c);
            cv_pset(x - 1, y, cd);
            cv_pset(x + 2, y + 1, cd);
            cv_pset(x, y - 1, cd);
            cv_pset(x + 1, y + 2, cd);
            break;
        case SH_PETAL: {                     /* turning as it falls */
            float tw = fm_sin_turns(a * 0.3f + mote[i].ph);
            int32_t l = 1 + (int32_t)(fm_fabsf(tw) * 2.5f);
            cv_rect(x - l, y, 2 * l + 1, 1, c);
            cv_pset(x, y - 1, cd);
            cv_pset(x, y + 1, cd);
            break;
        }
        case SH_TWINKLE:                     /* a small glow at its brightest */
            cv_pset(x, y, c);
            if (b > 0.45f) {
                cv_pset(x - 1, y, cd);
                cv_pset(x + 1, y, cd);
                cv_pset(x, y - 1, cd);
                cv_pset(x, y + 1, cd);
            }
            break;
        default:
            cv_pset(x, y, c);
            if (b > 0.7f) {
                cv_pset(x + 1, y, cd);
                cv_pset(x, y + 1, cd);
            }
            break;
        }
    }
    if (w == W_STORM && scn.bolt_n && now - scn.bolt_at < 420u &&      /* the bolt: it flickers, then is gone */
        ((now - scn.bolt_at) < 90u || ((now - scn.bolt_at) / 60u & 1u) == 0u)) {
        uint32_t k;
        for (k = 1; k < scn.bolt_n; k++) {
            glow_line(scn.bolt_x[k - 1], scn.bolt_y[k - 1], scn.bolt_x[k], scn.bolt_y[k], C_WHITE, sky_col(w, 0.6f));
            if (k == scn.bolt_n / 2u)        /* a branch */
                cv_line(scn.bolt_x[k], scn.bolt_y[k], scn.bolt_x[k] + (scn.bolt_x[k] & 1 ? 14 : -14),
                        scn.bolt_y[k] + 16, sky_col(w, 0.8f));
        }
    }
    if (strip == 1u) {                       /* the output level, a hairline along the very foot */
        int32_t lw = clamp((int32_t)(dsp_viz.peak * 240.0f), 0, 240);
        cv_rect(0, SCENE_H - 1, lw, 1, dsp_viz.gr < 0.8f ? C_WHITE : sky_col(w, 0.6f));
    }
    cv_oy = 0;
    cv_blit(0, 40u + strip * (SCENE_H / 2));
}

static void draw_page(void)
{
    char t[24];
    uint32_t now = plat_ms(), s, w = set.world;
    int32_t x;
    cv_begin(240, 80, C_BLACK);
    cv_rect(0, 0, 240, 1, C_LINE);
    x = cv_text(8, 4, &FONT_XS, PAGE_NAME[ui.page], C_HI);
    for (s = 0; s < NPAGES; s++)             /* where the page is among them */
        cv_rect(x + 6 + (int32_t)s * 5 + (s >= PG_VCF ? 3 : 0), 9, 3, 3, s == ui.page ? C_HI : C_LINE);
    if (ui.page < PG_VCF) {
        char o[24] = "OCT ";
        char n[8];
        n[0] = set.octave < 0 ? '-' : '+';
        n[1] = (char)('0' + (set.octave < 0 ? -set.octave : set.octave));
        n[2] = 0;
        text_cat(o, n);
        text_cat(o, "  ");
        text_cat(o, ENGINE_NAME[set.p[w][P_ENGINE] % NENGINES]);
        cv_text(232 - text_w(&FONT_XS, o), 4, &FONT_XS, o, C_GRAY);
    }
    for (s = 0; s < 4u; s++) {
        uint32_t p = ui.page * 4u + s, v = set.p[w][p];
        int32_t cx = 4 + (int32_t)s * 59, bw;
        int lit = ui.turned_at[s] && now - ui.turned_at[s] < 600u;
        cv_text(cx + 2, 22, &FONT_XS, PARAM_NAME[p], lit ? C_WHITE : C_GRAY);
        value_text(p, v, t);
        cv_text(cx + 2, 37, &FONT_B, t, lit ? C_WHITE : C_HI);
        cv_rect(cx + 2, 58, 52, 3, C_LINE);
        bw = p == P_ENGINE ? (int32_t)((v + 1u) * 52u / NENGINES)
             : p == P_VTARGET ? (int32_t)((v / 32u + 1u) * 13u)
                              : (int32_t)(v * 52u / 127u);
        cv_rect(cx + 2, 58, bw, 3, lit ? C_WHITE : C_HI);
    }
    {
        char f[40] = "VOL ";
        int_text((int32_t)(plat_master() * 100u / 4096u), t);
        text_cat(f, t);
        text_cat(f, "%   CPU ");
        int_text((int32_t)plat_cpu_pct(), t);
        text_cat(f, t);
        text_cat(f, "%");
        if (dsp_ctl.eco)
            text_cat(f, "   ECO");
        if (dsp_ctl.voices < 8u) {
            text_cat(f, "   VOICES ");
            int_text(dsp_ctl.voices, t);
            text_cat(f, t);
        }
        cv_text(8, 66, &FONT_T, f, C_DIM);
        cv_text(232 - text_w(&FONT_T, dsp_ctl.play ? "ATMOSPHERE" : "ATMOSPHERE OFF"), 66, &FONT_T,
                dsp_ctl.play ? "ATMOSPHERE" : "ATMOSPHERE OFF", dsp_ctl.play ? C_AMB : C_DIM);
    }
    cv_blit(0, 160);
}

static void speak(void)                  /* a screen reader that has just started listening hears the screen */
{
    if (ann_on() && ann_where()) {
        char t[96] = APP_NAME ". ";
        text_cat(t, WORLDS[set.world].name);
        text_cat(t, ". PAGE ");
        text_cat(t, PAGE_NAME[ui.page]);
        ann_say(t, 0, ANN_NOW);
    }
    ann_tick(plat_ms());
}

void app_ui_init(void)
{
    uint32_t i, r = 0x13579BDFu;
    touch_on(1);
    for (i = 0; i < NSTARS; i++) {
        r ^= r << 13;
        r ^= r >> 17;
        r ^= r << 5;
        star_x[i] = (uint8_t)(r % 240u);
        star_y[i] = (uint8_t)((r >> 8) % (uint32_t)SKY_H);
        star_ph[i] = (uint8_t)(r >> 20);
    }
    palette_set(WORLDS[set.world].hue);
    lcd_fill(0, 0, 240, 240, C_BLACK);
    ui.redraw_head = ui.redraw_page = 1;
}

void app_frame(void)
{
    static uint32_t last_head_key, last_pct, last_t;
    uint32_t now = plat_ms(), k;
    input();
    speak();
    if (ui.pending && dsp_viz.world == set.world) {   /* the new world sounds: its knobs go in */
        ui.pending = 0;
        params_to_dsp(set.world);
        ui.redraw_head = 1;
    }
    /* the CPU guard: fewer key voices while the render runs near its budget, more again once it has room */
    if (now - ui.cpu_t >= 400u) {
        uint32_t pct = plat_cpu_pct();
        ui.cpu_t = now;
        if (pct > 88u && dsp_ctl.voices > 3u)
            dsp_ctl.voices--;
        else if (pct > 92u)
            dsp_ctl.eco = 1;
        else if (pct < 55u && dsp_ctl.eco)
            dsp_ctl.eco = 0;
        else if (pct < 62u && dsp_ctl.voices < 8u)
            dsp_ctl.voices++;
        if (pct / 5u != last_pct / 5u) {
            last_pct = pct;
            ui.redraw_page = 1;
        }
    }
    k = (uint32_t)dsp_viz.key | (uint32_t)dsp_viz.degree << 4 | (uint32_t)dsp_viz.chord_q << 8 |
        (uint32_t)dsp_viz.world << 12 | (uint32_t)dsp_ctl.freeze << 16 | (uint32_t)set.bloom << 17 |
        (uint32_t)set.lock << 18 | (now < ui.msg_until ? 1u << 19 : 0u) | (uint32_t)(dsp_viz.arc_stage & 3u) << 20 |
        (uint32_t)dsp_ctl.play << 22 | (uint32_t)dsp_ctl.capture << 23 | (uint32_t)dsp_viz.texture << 24 |
        (uint32_t)dsp_viz.variant << 28 | (uint32_t)dsp_ctl.filter << 29;
    k ^= (uint32_t)(uint16_t)dsp_ctl.tape * 2654435761u;   /* (the TAPE badge) */
    if (k != last_head_key || (ui.msg_until && now >= ui.msg_until)) {
        if (ui.msg_until && now >= ui.msg_until)
            ui.msg_until = 0;
        last_head_key = k;
        ui.redraw_head = 1;
    }
    for (k = 0; k < 4u; k++)                 /* a knob's highlight goes out */
        if (ui.turned_at[k] && now - ui.turned_at[k] >= 600u) {
            ui.turned_at[k] = 0;
            ui.redraw_page = 1;
        }
    if (now - last_t >= 1000u) {             /* (the volume and play state in the footer) */
        last_t = now;
        ui.redraw_page = 1;
    }
    if (ui.redraw_head) {
        ui.redraw_head = 0;
        draw_head();
    }
    if (ui.redraw_page) {
        ui.redraw_page = 0;
        draw_page();
    }
    pic_tick(now);
    if (ui.page == PG_PERFORM)               /* PERFORM: the world's scene, its two halves in turn */
        draw_scene(++ui.frame & 1u ? 0u : 1u);
    else if (++ui.frame & 1u)                /* the sky and the page's picture, in turn, each ~30 frames a second */
        draw_sky();
    else
        draw_picture();
}

#ifdef PLAT_HOST
int app_expect(const char *what, int *got)
{
    if (!strcmp(what, "world"))
        *got = set.world;
    else if (!strcmp(what, "sounding"))
        *got = dsp_viz.world;
    else if (!strcmp(what, "page"))
        *got = ui.page;
    else if (!strcmp(what, "play"))
        *got = dsp_ctl.play;
    else if (!strcmp(what, "freeze"))
        *got = dsp_ctl.freeze;
    else if (!strcmp(what, "capture"))
        *got = dsp_ctl.capture;
    else if (!strcmp(what, "filter"))
        *got = dsp_ctl.filter;
    else if (!strcmp(what, "bloom"))
        *got = set.bloom;
    else if (!strcmp(what, "lock"))
        *got = set.lock;
    else if (!strcmp(what, "engine"))
        *got = set.p[set.world][P_ENGINE];
    else if (!strcmp(what, "octave"))
        *got = set.octave;
    else if (!strcmp(what, "dirty"))
        *got = set_dirty;
    else if (!strcmp(what, "voices"))
        *got = dsp_ctl.voices;
    else if (!strcmp(what, "tape"))
        *got = dsp_ctl.tape;
    else if (!strncmp(what, "param", 5))     /* paramN: parameter N of the world */
        *got = set.p[set.world][atoi(what + 5) % NPARAM];
    else
        return 0;
    return 1;
}
#endif
