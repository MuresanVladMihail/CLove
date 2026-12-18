/*
#   clove
#
#   Copyright (C) 2026 Muresan Vlad
#
#   This project is free software; you can redistribute it and/or modify it
#   under the terms of the MIT license. See LICENSE.md for details.
*/
#include "../include/error_screen.h"

#include <stdlib.h>
#include <string.h>

#include "../3rdparty/SDL3/include/SDL3/SDL.h"

#include "../include/canvas.h"
#include "../include/font.h"
#include "../include/geometry.h"
#include "../include/graphics.h"
#include "../include/matrixstack.h"
#include "../include/system.h"

/* Out of opt/CLoveLogo.png, so the screen is recognisably CLove's and not a
 * generic crash dialog: the body colour, the lighter frame around it and the
 * white the wordmark is drawn in. */
#define IN(x) ((x) / 255.0f)
static const float BODY[3]  = { IN(227), IN(60),  IN(119) };   /* #E33C77 */
static const float FRAME[3] = { IN(251), IN(120), IN(172) };   /* #FB78AC */
/* The traceback's darker block, and the text in it. */
#define PANEL_ALPHA 0.12f
#define TRACEBACK_ALPHA 0.85f

static bool enabled = true;

void error_screen_setEnabled(bool value) { enabled = value; }

bool error_screen_isEnabled(void) { return enabled; }

/* The message as fh_get_error() renders it is "<where>: error: <what>" and
 * then a blank line and the traceback. The first line is what the player
 * needs at a glance, so it is pulled out and set larger. */
static void splitMessage(const char *message, char *headline, size_t headlineSize,
                         const char **rest) {
    const char *nl = strchr(message, '\n');
    size_t n = nl ? (size_t) (nl - message) : strlen(message);
    if (n >= headlineSize) {
        n = headlineSize - 1;
    }
    memcpy(headline, message, n);
    headline[n] = '\0';

    *rest = nl ? nl + 1 : message + strlen(message);
    while (**rest == '\n') {
        (*rest)++;
    }
}

/* Everything the screen measures is multiplied by this: 1 on desktop. On a
 * phone the window is in pixels at 3 per point, so the text and the frame
 * grow with it, or the message would be a third of the size a player can
 * read. */
static float uiScale(void) {
#ifdef CLOVE_MOBILE
    double dpi = graphics_getDPIScale();
    return dpi >= 1.0 ? (float)dpi : 1.0f;
#else
    return 1.0f;
#endif
}

#define S(v) ((int)((v) * scale + 0.5f))

/* Where the screen's parts go, in pixels. The text keeps inside the part of
 * the screen no notch, Dynamic Island or home indicator covers; the frame
 * still runs round the whole of it. On desktop the safe area is the window. */
typedef struct {
    float scale;
    int w, h;   /* the window */
    int frame;  /* the width of the border */
    int margin; /* from the safe area's edge to the text */
    int left;   /* where the text starts */
    int top;    /* where the headline starts */
    int bottom; /* the safe area's bottom edge */
    int limit;  /* how wide the text may be */
} Layout;

static Layout layoutFor(float scale) {
    Layout l;
    l.scale = scale;
    l.w = graphics_getWidth();
    l.h = graphics_getHeight();
    int sx = 0, sy = 0, sw = l.w, sh = l.h;
    graphics_getSafeArea(&sx, &sy, &sw, &sh);
    l.frame = S(10);
    l.margin = l.frame + S(30);
    l.left = sx + l.margin;
    l.top = sy + l.margin;
    l.bottom = sy + sh;
    l.limit = sw - l.margin * 2;
    return l;
}

/* the lighter border the logo has */
static void drawBorder(const Layout *l) {
    const float w = (float)l->w, h = (float)l->h, frame = (float)l->frame;
    graphics_setColor(FRAME[0], FRAME[1], FRAME[2], 1.0f);
    graphics_geometry_rectangle(true, 0, 0, w, frame, 0, 1, 1, 0, 0);
    graphics_geometry_rectangle(true, 0, h - frame, w, frame, 0, 1, 1, 0, 0);
    graphics_geometry_rectangle(true, 0, 0, frame, h, 0, 1, 1, 0, 0);
    graphics_geometry_rectangle(true, w - frame, 0, frame, h, 0, 1, 1, 0, 0);
}

/* "Something broke.", a rule, the first line of the message; returns where
 * the traceback starts. */
static int drawHeadline(const Layout *l, graphics_Font *big, const char *headline) {
    const float scale = l->scale;
    int y = l->top;

    graphics_setColor(1.0f, 1.0f, 1.0f, 1.0f);
    graphics_Font_render(big, "Something broke.", l->left, y, 0, 1, 1, 0, 0, 0, 0);
    y += graphics_Font_getHeight(big) + S(14);

    graphics_setColor(FRAME[0], FRAME[1], FRAME[2], 1.0f);
    graphics_geometry_rectangle(true, (float)l->left, (float)y, (float)l->limit, (float)S(2), 0, 1,
                                1, 0, 0);
    y += S(22);

    graphics_setColor(1.0f, 1.0f, 1.0f, 1.0f);
    graphics_Font_printf(big, headline, l->left, y, l->limit, graphics_TextAlign_left, 0, 1, 1, 0,
                         0, 0, 0);
    return y + graphics_Font_getHeight(big) * 2 + S(26);
}

/* The traceback sits in its own slightly darker block, so a wall of frames
 * reads as one thing rather than as more of the message. It is clipped, so a
 * long traceback scrolls inside the block instead of running off the bottom
 * of the window. glScissor measures from the bottom left, unlike everything
 * else here. */
static void drawTraceback(const Layout *l, graphics_Font *small, const char *rest, int panelTop,
                          int footer, int scroll) {
    const float scale = l->scale;
    const int panelHeight = l->bottom - footer - panelTop;
    if (!rest || rest[0] == '\0' || panelHeight <= S(24)) {
        return;
    }
    graphics_setColor(0.0f, 0.0f, 0.0f, PANEL_ALPHA);
    graphics_geometry_rectangle(true, (float)(l->left - S(14)), (float)panelTop,
                                (float)(l->limit + S(28)), (float)panelHeight, 0, 1, 1, 0, 0);

    graphics_setScissor(l->left - S(14), l->h - panelTop - panelHeight, l->limit + S(28),
                        panelHeight);
    graphics_setColor(1.0f, 1.0f, 1.0f, TRACEBACK_ALPHA);
    graphics_Font_printf(small, rest, l->left, panelTop + S(12) - scroll, l->limit,
                         graphics_TextAlign_left, 0, 1, 1, 0, 0, 0, 0);
    graphics_clearScissor();
}

static void drawHint(const Layout *l, graphics_Font *small, bool copied, int footer) {
    const float scale = l->scale;
    graphics_setColor(FRAME[0], FRAME[1], FRAME[2], 1.0f);
#ifdef CLOVE_MOBILE
    /* A phone has no keys to name and an app does not quit itself: the
     * system's app switcher closes it. */
    const char *hint = copied ? "copied \xe2\x80\x94 paste it wherever you report this"
                              : "tap to copy the whole thing        drag to scroll";
#else
    const char *hint = copied
        ? "copied \xe2\x80\x94 paste it wherever you report this        esc or Q to quit"
        : "C to copy the whole thing        up/down or the wheel to scroll        esc or Q to quit";
#endif
    graphics_Font_render(small, hint, l->left, l->bottom - footer + S(6), 0, 1, 1, 0, 0, 0, 0);
}

static void draw(graphics_Font *big, graphics_Font *small, const char *headline, const char *rest,
                 bool copied, int scroll, float scale) {
    /* An error in love_load comes before the game's first frame: this one
     * is it, and the window is shown with it (graphics_swap()). */
    graphics_beginFrame();
    const Layout l = layoutFor(scale);

    graphics_setBackgroundColor(BODY[0], BODY[1], BODY[2], 1.0f);
    graphics_clear();
    drawBorder(&l);

    const int panelTop = drawHeadline(&l, big, headline);
    const int footer = l.margin + graphics_Font_getHeight(small) + S(12);
    drawTraceback(&l, small, rest, panelTop, footer, scroll);
    drawHint(&l, small, copied, footer);

    { const char *shot = SDL_getenv("CLOVE_ERROR_SCREENSHOT");
      if (shot) { graphics_captureScreenshot(shot); } }
    graphics_swap();
}

/* The app's lifecycle as the error screen needs it. SDL3 does not queue the
 * background/foreground events -- they reach event watchers only, from the
 * call that pumps events (on the thread that draws) -- so a watcher records
 * them for the loop below. */
typedef struct {
    bool visible;
    bool terminating;
} Lifecycle;

/* How long the loop sleeps between looks at the events while the app is in
 * the background. */
enum { BACKGROUND_WAIT_MS = 100 };

static bool SDLCALL lifecycleWatch(void *userdata, SDL_Event *event) {
    Lifecycle *life = (Lifecycle *)userdata;
    switch (event->type) {
    case SDL_EVENT_WILL_ENTER_BACKGROUND:
    case SDL_EVENT_DID_ENTER_BACKGROUND:
        life->visible = false;
        break;
    case SDL_EVENT_DID_ENTER_FOREGROUND:
        life->visible = true;
        break;
    case SDL_EVENT_TERMINATING:
        life->terminating = true;
        break;
    default:
        break;
    }
    return true;
}

bool error_screen_show(const char *message) {
    /* The test runner sets this: an error screen waits for a keypress, and a
     * test suite has nobody to press one. */
    if (SDL_getenv("CLOVE_NO_ERROR_SCREEN") != NULL) {
        return false;
    }

    if (!enabled || !message || !graphics_isCreated()) {
        return false;
    }

    /* Nobody can see a hidden window (CLOVE_HIDDEN=1), or press the key that
     * closes this screen: it is drawn only to be photographed. */
    if (graphics_isHidden() && !SDL_getenv("CLOVE_ERROR_SCREENSHOT")) {
        return false;
    }

    /* Whatever the game was in the middle of -- a canvas, a shader, a scissor,
     * a transform, a colour -- is none of our business and all of it would
     * stop this from drawing. */
    graphics_setCanvas(NULL);
    graphics_reset();

    const float scale = uiScale();
    graphics_Font big;
    graphics_Font small;
    if (graphics_Font_new(&big, NULL, S(20)) != 0 || graphics_Font_new(&small, NULL, S(13)) != 0) {
        return false;
    }

    char headline[512];
    const char *rest = NULL;
    splitMessage(message, headline, sizeof(headline), &rest);

    bool copied = false;
    bool running = true;
    /* A device kills an app that draws while it is in the background, so
     * between WILL_ENTER_BACKGROUND and DID_ENTER_FOREGROUND this loop only
     * waits for events. */
    Lifecycle life = {true, false};
    SDL_AddEventWatch(lifecycleWatch, &life);
    int scroll = 0;
#ifdef CLOVE_MOBILE
    /* one finger: a drag scrolls, a tap (it hardly moved) copies */
    SDL_FingerID finger = 0;
    bool fingerDown = false;
    float travelled = 0.0f;
#endif

    while (running) {
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            switch (event.type) {
            case SDL_EVENT_QUIT:
                running = false;
                break;
            case SDL_EVENT_KEY_DOWN:
                switch (event.key.key) {
                case SDLK_ESCAPE:
                case SDLK_Q:
                    running = false;
                    break;
                case SDLK_C:
                    system_setClipboardText(message);
                    copied = true;
                    break;
                case SDLK_DOWN:
                    scroll += S(24);
                    break;
                case SDLK_UP:
                    scroll -= S(24);
                    if (scroll < 0) { scroll = 0; }
                    break;
                default:
                    break;
                }
                break;
            case SDL_EVENT_MOUSE_WHEEL:
                scroll -= event.wheel.y * S(32);
                if (scroll < 0) { scroll = 0; }
                break;
#ifdef CLOVE_MOBILE
            case SDL_EVENT_FINGER_DOWN:
                if (!fingerDown) {
                    fingerDown = true;
                    finger = event.tfinger.fingerID;
                    travelled = 0.0f;
                }
                break;
            case SDL_EVENT_FINGER_MOTION:
                if (fingerDown && event.tfinger.fingerID == finger) {
                    /* finger coordinates are fractions of the window */
                    float dy = event.tfinger.dy * (float)graphics_getHeight();
                    travelled +=
                        SDL_fabsf(dy) + SDL_fabsf(event.tfinger.dx * (float)graphics_getWidth());
                    scroll -= (int)dy;
                    if (scroll < 0) {
                        scroll = 0;
                    }
                }
                break;
            case SDL_EVENT_FINGER_UP:
                if (fingerDown && event.tfinger.fingerID == finger) {
                    fingerDown = false;
                    if (travelled < 12.0f * scale) {
                        system_setClipboardText(message);
                        copied = true;
                    }
                }
                break;
#endif
            case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
                running = false;
                break;
            default:
                break;
            }
        }

        if (life.terminating) {
            break;
        }
        if (!life.visible) {
            SDL_Delay(BACKGROUND_WAIT_MS); /* nothing to draw, and no GL allowed */
            continue;
        }
        draw(&big, &small, headline, rest, copied, scroll, scale);
        if (SDL_getenv("CLOVE_ERROR_SCREENSHOT")) { running = false; }
        SDL_Delay(16);   /* nothing here is animated; do not spin a core on it */
    }

    SDL_RemoveEventWatch(lifecycleWatch, &life);
    graphics_Font_free(&big);
    graphics_Font_free(&small);
    return true;
}
