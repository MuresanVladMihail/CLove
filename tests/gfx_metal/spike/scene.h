#pragma once
#include "gfx.h"

/* The spike scene: one CLove-like frame. Every library spike renders exactly
 * this through its gfx.h implementation. */
int scene_init(char *err, size_t errlen);   /* textures, canvas, the 4 user shaders */
void scene_frame(int frame);                 /* begin_frame .. end_frame */
void scene_stress_frame(int frame, int sprites); /* perf: N sprite draws + text */
void scene_shutdown(void);
int scene_draws_last_frame(void);
int scene_png_write(const char *path, const uint8_t *rgba, int w, int h);
