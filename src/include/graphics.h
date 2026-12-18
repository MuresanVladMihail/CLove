/*
#   clove
#
#   Copyright (C) 2016-2026 Muresan Vlad
#
#   This project is free software; you can redistribute it and/or modify it
#   under the terms of the MIT license. See LICENSE.md for details.
*/
#pragma once

#include <stdbool.h>

#include "image.h"
#include "quad.h"

#include "../3rdparty/SDL3/include/SDL3/SDL.h"
#include "../include/gl.h"
#include "../graphics/backend/backend.h"

/*
 * The width of the window in pixels
 * The height of the window in pixels
 * Weather or not the window can be resizable
 * Weather or not debug messages should be logged
 * Weather or not the window should appear on the screen
 */
void graphics_init(int width, int height, bool resizable, bool stats, bool show);

/* CLOVE_HIDDEN=1: run with nothing on the screen -- no window, no Dock icon,
 * no menu bar, no focus taken -- while the game, its sound, its input and its
 * screenshots work as usual. The window exists but is never shown. Its frames
 * go to its own framebuffer where that keeps them, else to an offscreen one;
 * `offscreen` (CLOVE_HIDDEN=offscreen) always takes the offscreen one. Set it
 * before anything starts SDL: SDL reads the hints it sets when it starts. See
 * graphics.c. */
void graphics_setHidden(bool hidden, bool offscreen);

bool graphics_isHidden(void);

/* Binds the framebuffer that is the screen: the window's own -- 0 on desktop,
 * on iOS the one SDL's UIKit backend renders into, which is never 0 -- or the
 * offscreen one a hidden window may draw into instead. Every "back to the
 * screen" goes through here; nothing else binds framebuffer 0. */
void graphics_bindScreen(void);

struct clove_gfx_target;
/* Where the next draws and clears go: a canvas's target or NULL, the
 * screen. The scissor follows, sent again for the new target. */
void graphics_setTarget(struct clove_gfx_target *target);
/* Before a canvas's target is freed: the screen is bound if it was that. */
void graphics_releaseTarget(struct clove_gfx_target *target);
/* The viewport, as master gave it to glViewport (bottom-up on the screen),
 * on the bound target. */
void graphics_setViewport(int x, int y, int width, int height);
/* The 2D projection of a target of this size (NULL: the screen): top left
 * at (0, 0), as on the screen, turned by the backend's device_projection()
 * into what the target needs (GL: a canvas's rows run bottom-up, so its
 * projection is flipped, master's ortho(0, w, 0, h) bit for bit). */
void graphics_setProjection2d(struct clove_gfx_target *target, int width, int height);

typedef struct {
    float red;
    float green;
    float blue;
    float alpha;
} graphics_Color;

typedef enum {
    graphics_BlendMode_additive,
    graphics_BlendMode_alpha,
    graphics_BlendMode_subtractive,
    graphics_BlendMode_multiplicative,
    graphics_BlendMode_premultiplied,
    graphics_BlendMode_replace,
    graphics_BlendMode_screen
} graphics_BlendMode;


void graphics_setBackgroundColor(float red, float green, float blue, float alpha);

void graphics_setColor(float red, float green, float blue, float alpha);

float *graphics_getColor(void);

float *graphics_getBackgroundColor(void);

void graphics_clear(void);

/* The engine is about to draw a frame for the screen: the game loops before
 * love_draw, the error screen before each of its frames. Before the first
 * frame of a desktop window it makes the window's framebuffer follow the
 * size config.fh and love_load set, and readies a window that is to be full
 * screen: on Windows by giving the hidden window the full-screen size, on
 * macOS and Linux by showing it. Nothing after. See graphics.c. */
void graphics_beginFrame(void);

/* Sends what was drawn to the GPU and waits for it: before the window is
 * shown with its first frame, and before iOS takes the GPU away from an app
 * going to the background. */
void graphics_finish(void);

/* Presents the frame. On iOS, with vsync on, it first waits for the next
 * display refresh (SDL cannot vsync there). A desktop window is created
 * hidden and shown here, with the first frame: nothing is on screen while
 * config.fh and love_load run. */
void graphics_swap(void);

/* One draw through the graphics backend (docs/GRAPHICS_BACKEND.md 5.4) with
 * the bound target, the state and the active shader: vertices of the 2D
 * layout, indexed or not, and the built-ins master's
 * graphics_Shader_activate() sent -- the projection as shared code set it,
 * the transform stack's top (or `view`), `model`, the texture rect `quad`,
 * the size `ws` x `hs` the shader scales vPos by, and `color`. */
typedef struct {
    clove_gfx_primitive primitive;
    clove_gfx_buffer *vertices;
    size_t vertexOffset;
    clove_gfx_buffer *indices; /* NULL with CLOVE_GFX_INDEX_NONE */
    size_t indexOffset;
    clove_gfx_index_type indexType;
    uint32_t count;
    clove_gfx_texture *texture; /* NULL: the backend's 1x1 white */
    graphics_Quad const *quad;
    mat4x4 const *model;
    mat4x4 const *view; /* NULL: the transform stack's top */
    float const *color;
    float ws;
    float hs;
    float lineWidth;
} graphics_Draw;

void graphics_draw(graphics_Draw const *draw);


//Window
SDL_Window *graphics_getWindow(void);

int graphics_getDisplayCount();

void graphics_setIcon(image_ImageData *imgd);

image_ImageData *graphics_getIcon();

/**
 * @brief graphics_loadAndSetIcon, loads and sets an icon for the window. In case it cannot load the image
 * a warning message will appear in console.
 * @param iconPath the path to the image icon you want your window to have
 */
void graphics_loadAndSetIcon(const char *iconPath);

bool graphics_hasMouseFocus();

void graphics_setMouseFocus(int value);

bool graphics_hasFocus();

void graphics_setFocus(int value);

/* Whether the window is on screen: shown and not minimized. A desktop window
 * is not until the first frame, or on macOS and Linux, for a window that
 * asked for full screen, until that frame starts (graphics_beginFrame()). In
 * a hidden run (CLOVE_HIDDEN) it answers what a window on screen would: false
 * until then, true after. */
bool graphics_isVisible(void);

/* The window's size, or the size a pending full-screen request will give a
 * window that waits for its first frame. */
int graphics_getWidth(void);

int graphics_getHeight(void);

void graphics_setTitle(const char *title);

int graphics_setMode(int width, int height,
                     bool fullscreen, bool vsync, int min_size_x, int min_size_y, int max_size_x, int max_size_y,
                     bool border,
                     int x, int y);

void graphics_setWindowSize(int width, int height);

const char *graphics_getDisplayName(int indx);

/* The primary display's size: in pixels on iOS (current orientation), in
 * the display mode's own units elsewhere. */
int *graphics_getDesktopDimension();

void graphics_setVersion(const char *version);

const char *graphics_getVersion();

void graphics_setMinSize(int w, int h);

void graphics_setMaxSize(int w, int h);

void graphics_setBordless(bool value);

void graphics_setWindowResizable(bool value);

void graphics_shutdown();

void graphics_setVsync(bool value);

int graphics_setFullscreen(bool fullscreen, const char *mode);

bool graphics_isCreated();

const char *graphics_getTitle();

void graphics_setPosition(int x, int y);

int graphics_getWindowX();

int graphics_getWindowY();

void graphics_set_look_at(float px, float py, float pz, float tx, float ty, float tz, float ux, float uy, float uz);

void graphics_set_camera_3d(float fov, float ratio, float zNear, float zFar);

/* The depth range of every 2D projection: the window's and a canvas's. */
#define GRAPHICS_2D_Z_NEAR 0.1f
#define GRAPHICS_2D_Z_FAR 100.0f
void graphics_set_camera_2d(float left, float right, float bottom, float top, float zNear, float zFar);

void graphics_setColorMask(bool r, bool g, bool b, bool a);

void graphics_getColorMask(bool *r, bool *g, bool *b, bool *a);

graphics_BlendMode graphics_getBlendMode();

void graphics_setBlendMode(graphics_BlendMode mode);

void graphics_clearScissor(void);

void graphics_setScissor(int x, int y, int w, int h);

bool graphics_getScissor(int *x, int *y, int *w, int *h);

void graphics_reset(void);

double graphics_getDPIScale(void);

/* The part of the window no system UI covers -- on a phone, clear of the
 * notch / Dynamic Island, the rounded corners and the home indicator -- in
 * the units of graphics_getWidth() (pixels on iOS). On desktop it is the
 * whole window. Returns false, and the whole window, if there is none. */
bool graphics_getSafeArea(int *x, int *y, int *w, int *h);

void graphics_shear(float kx, float ky);

/* Writes the screen as it currently stands to a .png -- the frame on screen,
 * or the offscreen one of a hidden window, whatever canvas is bound. Returns 0
 * if the file could not be written. On iOS a relative path is written to the
 * app's Documents folder (see image_writePath()). */
int graphics_captureScreenshot(const char *path);

/* CLOVE_GL_DEBUG=1 in the environment: glGetError is checked at the end of
 * every frame and after uploads, and the GL limits are printed at start.
 * graphics_checkGLError() prints what it finds, tagged with `where`, and
 * returns how many errors; without CLOVE_GL_DEBUG it does nothing at all. */
bool graphics_isGLDebug(void);
int graphics_checkGLError(const char *where);

/* Points the 2D projection and the GL viewport at a window of this size,
 * without touching the window itself. What a user-driven resize needs: SDL has
 * already changed the window, only the drawing state is behind. */
void graphics_updateViewport(int width, int height);
