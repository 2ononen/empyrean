/* SPDX-License-Identifier: MPL-2.0
 * Copyright (C) 2026 Axo */
/* EMPYREAN — generative ambient worlds for the M-VAVE FM-1 (an fm1-base app)
 * The app's half of the contract with the platform (device/unity.c, host/plat_host.c). */
#pragma once
#include <stdint.h>
#include "plat.h"

#define APP_NAME "EMPYREAN"
#define APP_SPLASH_RGB RGB(150, 205, 255)
#define APP_BLOCK 256u                   /* frames per audio block: 5.8 ms at 44.1 kHz (a multiple of the DSP's 32) */
#define APP_TOUCH                        /* velocity and pressure from the keys (lib/touch.h) */
#define APP_CANVAS_PX (240u * 80u)       /* the drawing strip: the DSP's delay lines want the pool more */

/* the store: the settings (every world's knobs) and the platform's panel calibration */
enum { OBJ_SETTINGS, OBJ_PANEL, OBJ_NOBJ };
#define APP_STORE_MAP {0xFC000u, 0xDC000u}

/* the contract: the platform calls these */
void app_init(void);
void app_render(int32_t *lr, uint32_t n, uint32_t master_q12);
void app_panic(void);
void app_ui_init(void);
void app_frame(void);
void app_input_only(void);
void app_say(const char *a, const char *b);

/* the host simulator's checks (host/plat_host.c "expect"): world, page, play, freeze, bloom, lock, engine, octave,
 * dirty, voices */
#define APP_HOST_EXPECT
int app_expect(const char *what, int *got);
