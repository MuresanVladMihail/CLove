#pragma once
#include "gfx.h"

/* The spike scene: one CLove-like frame. Every library spike renders exactly
 * this through its gfx.h implementation. */
int scene_init(char *err, size_t errlen); /* textures, canvas, the 4 user shaders */
void scene_frame(int frame);              /* begin_frame .. end_frame */
void scene_shutdown(void);
