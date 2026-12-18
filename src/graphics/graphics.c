/*
#   clove
#
#   Copyright (C) 2016-2026 Muresan Vlad
#
#   This project is free software; you can redistribute it and/or modify it
#   under the terms of the MIT license. See LICENSE.md for details.
*/
#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "../include/graphics.h"
#include "../include/gl.h"
#include "../include/utils.h"
#include "../include/vector.h"
#include "../include/matrixstack.h"
#include "../include/font.h"
#include "../include/batch.h"
#include "../include/quad.h"
#include "../include/shader.h"
#include "../include/geometry.h"
#include "../include/svg.h"
#include "../include/offscreen.h"

/* The implementation lives in image/imagedata.c; this is just the declarations. */
#include "../include/stb_image_write.h"

#ifdef CLOVE_IOS
#include <CoreFoundation/CoreFoundation.h>
#endif

#ifndef SDL_GL_CONTEXT_FORWARD_COMPATIBLE_FLAG
#define SDL_GL_CONTEXT_FORWARD_COMPATIBLE_FLAG 0x0002
#endif

/* Samples per pixel of the window's framebuffer. Desktop asks for 4x (and
 * falls back to none). iOS asks for none: at 3 pixels per point an aliased
 * edge is a third of a point wide, a game that draws into a canvas gets
 * nothing from the window's samples anyway, and in the simulator 4x cost
 * three quarters of the frame rate (docs/IOS_PORT.md, "ios-render").
 * CLOVE_IOS_MSAA=<samples> turns it on to try it on a device. */
#ifdef CLOVE_IOS
#define CLOVE_WINDOW_MSAA 0
#else
#define CLOVE_WINDOW_MSAA 4
#endif

static struct {
    SDL_Window *window;
    SDL_GLContext context;
    SDL_WindowFlags w_flags;
    GLuint defaultVao;
    /* The framebuffer that draws to the window. 0 on desktop; on iOS SDL
     * renders into an FBO of its own (EAGL has no window-system framebuffer),
     * so "back to the screen" has to bind this, never 0. */
    GLint defaultFramebuffer;
    /* With MSAA on iOS, the single-sample FBO SDL resolves into before it
     * presents (0 without MSAA, and always 0 on desktop). */
    GLint resolveFramebuffer;
    int msaaSamples;

#ifdef CLOVE_IOS
    /* SDL cannot do vsync on iOS: graphics_swap() paces the loop itself
     * (ios_pace()), by swapInterval below. */
    Uint64 nextSwapNS;
#endif
    /* CLOVE_GL_DEBUG=1: check glGetError at the end of every frame and after
     * uploads, and print the GL limits at start. Off, it costs nothing. */
    bool glDebug;

    SDL_Surface *surface;
    graphics_Color backgroundColor;
    graphics_Color foregroundColor;

    bool colorMask[4];
    graphics_BlendMode blendMode;
    int scissorBox[4];
    bool scissorSet;

    mat4x4 projectionMatrix;
    const char *title;
    char *ownedTitle;   // the copy setTitle() made, if any
    int x;
    int y;
    bool isCreated;
    bool hasWindow;
    image_ImageData *icon;
    bool mouse_focus;
    bool focus;

    bool hidden;         // CLOVE_HIDDEN: see graphics_setHidden()
    bool forceOffscreen; // CLOVE_HIDDEN=offscreen: never the window's own framebuffer
    bool showPending;    // a desktop window waiting for its first frame: see graphics_swap()
    bool framePrepared;  // graphics_beginFrame() has readied the window for that frame
    bool onScreen;       // where a window on screen would be shown: graphics_isVisible(), hidden
    bool staged;         // the hidden window is at its full-screen size: graphics_stageFullscreen()
    struct {             // and how it was, put back before it is shown
        SDL_Rect rect;
        SDL_Point maxSize;
        bool bordered;
    } windowed;
    int swapInterval;    // what vsync asked for, 0 when off
    Uint64 refreshNs;    // one refresh of the display, for a hidden window's pace
    Uint64 lastPresentNs;
} moduleData;

/* A refresh rate to pace a hidden window by when the display reports none. */
static const float FALLBACK_REFRESH_HZ = 60.0f;

/* Bytes in a pixel the way screenshots are read and written. */
enum { RGBA_BYTES = 4 };

/* SDL_HINT_MAC_BACKGROUND_APP makes a macOS process a background app: it gets
 * no Dock icon and no menu bar and is never activated, so it cannot take the
 * focus. It cannot undo a .app bundle's Info.plist, which makes the process a
 * regular app before SDL starts: a hidden run needs the bare binary, and says
 * so when it is not (graphics_warnIfBundled()). SDL reads the hints once, when
 * the video subsystem starts; SDL_WINDOW_HIDDEN in graphics_init() does the
 * rest, on every platform. SDL also keeps the display awake while a game runs
 * unless told otherwise; nobody watches a hidden one, so it lets it sleep.
 *
 * A hidden window never gains or loses the focus, so love_focus is never
 * called, and hasFocus() answers what a window on screen would: true, as for
 * the window in front. A game that reads input only while it has the focus
 * still takes what a test injects. */
void graphics_setHidden(bool hidden, bool offscreen) {
#ifdef CLOVE_MOBILE
    /* A phone's window is the screen, and there is no desktop to keep it off:
     * a Simulator run shows nothing on the Mac unless Simulator.app is open. */
    if (hidden) {
        printf("Hidden window (CLOVE_HIDDEN): ignored on a phone, the game runs as usual\n");
    }
    hidden = false;
    offscreen = false;
#endif
    moduleData.hidden = hidden;
    moduleData.forceOffscreen = hidden && offscreen;
    if (hidden) {
        SDL_SetHint(SDL_HINT_MAC_BACKGROUND_APP, "1");
        SDL_SetHint(SDL_HINT_VIDEO_ALLOW_SCREENSAVER, "1");
        moduleData.focus = true;
    }
}

bool graphics_isHidden(void) { return moduleData.hidden; }

#ifdef CLOVE_ES
/* A multisampled framebuffer cannot be read on ES. With CLOVE_IOS_MSAA the
 * window's is resolved into the single-sample one SDL presents from (which the
 * swap is about to overwrite with the same resolve), and that is read. A blit
 * is clipped by the scissor test and maybe by the colour mask, so both are off
 * for it; they and both bindings are put back. */
static GLuint graphics_resolveWindow(void) {
    int w = 0;
    int h = 0;
    SDL_GetWindowSizeInPixels(moduleData.window, &w, &h);
    GLint draw = 0;
    GLint read = 0;
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &draw);
    glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &read);
    GLboolean scissor = glIsEnabled(GL_SCISSOR_TEST);
    GLboolean mask[RGBA_BYTES];
    glGetBooleanv(GL_COLOR_WRITEMASK, mask);
    glDisable(GL_SCISSOR_TEST);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);

    glBindFramebuffer(GL_READ_FRAMEBUFFER, (GLuint)moduleData.defaultFramebuffer);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, (GLuint)moduleData.resolveFramebuffer);
    glBlitFramebuffer(0, 0, w, h, 0, 0, w, h, GL_COLOR_BUFFER_BIT, GL_NEAREST);

    if (scissor) {
        glEnable(GL_SCISSOR_TEST);
    }
    glColorMask(mask[0], mask[1], mask[2], mask[RGBA_BYTES - 1]);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, (GLuint)read);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, (GLuint)draw);
    return (GLuint)moduleData.resolveFramebuffer;
}
#endif

/* The framebuffer that is the screen: the window's own, or the offscreen one
 * a hidden window draws into when its own does not keep what is drawn
 * (graphics_initHiddenScreen()). This is the one place that knows. The
 * window's own is 0 on desktop; on iOS it is the framebuffer SDL's UIKit
 * backend renders into (EAGL has no window-system framebuffer), never 0. To be
 * read, a multisampled screen is resolved first: an offscreen one by
 * offscreen_readFramebuffer(), an iOS window's by graphics_resolveWindow();
 * glReadPixels resolves a desktop window's by itself. */
static GLuint graphics_screenFramebuffer(bool reading) {
    GLuint offscreen = offscreen_drawFramebuffer();
    if (offscreen != 0) {
        return reading ? offscreen_readFramebuffer() : offscreen;
    }
#ifdef CLOVE_ES
    if (reading && moduleData.resolveFramebuffer != 0) {
        return graphics_resolveWindow();
    }
#endif
    return (GLuint)moduleData.defaultFramebuffer;
}

void graphics_bindScreen(void) {
    glBindFramebuffer(GL_FRAMEBUFFER, graphics_screenFramebuffer(false));
}

SDL_Window *graphics_getWindow(void) {
    if (moduleData.hasWindow)
        return moduleData.window;

    return NULL;
}


void graphics_bindDefaultVao(void) {
    // In core profile (macOS), a VAO must be bound for glVertexAttribPointer / glDraw*.
    // Create a default VAO lazily in case init path changes.
    if (moduleData.defaultVao == 0) {
        glGenVertexArrays(1, &moduleData.defaultVao);
    }
    glBindVertexArray(moduleData.defaultVao);
}

bool graphics_isGLDebug(void) { return moduleData.glDebug; }

static const char *glErrorName(GLenum err) {
    switch (err) {
    case GL_INVALID_ENUM:
        return "GL_INVALID_ENUM";
    case GL_INVALID_VALUE:
        return "GL_INVALID_VALUE";
    case GL_INVALID_OPERATION:
        return "GL_INVALID_OPERATION";
    case GL_INVALID_FRAMEBUFFER_OPERATION:
        return "GL_INVALID_FRAMEBUFFER_OPERATION";
    case GL_OUT_OF_MEMORY:
        return "GL_OUT_OF_MEMORY";
    default:
        return "unknown";
    }
}

int graphics_checkGLError(const char *where) {
    if (!moduleData.glDebug || !moduleData.isCreated) {
        return 0;
    }
    /* glGetError hands back one flag per call; a few at most are set. */
    enum { MOST_FLAGS = 8 };
    int count = 0;
    GLenum err;
    while ((err = glGetError()) != GL_NO_ERROR && count < MOST_FLAGS) {
        printf("CLove GL error: %s (0x%04X) at %s\n", glErrorName(err), (unsigned)err, where);
        count++;
    }
    return count;
}

#ifdef CLOVE_IOS
static float ios_refreshRate(void);
#endif

/* Runs with the screen bound, which a hidden run may have moved offscreen
 * (graphics_initHiddenScreen()): the samples are the screen's, and the
 * window's own framebuffer is printed apart from it. */
static void printGLLimits(void) {
    GLfloat lineRange[2] = {0.0f, 0.0f};
    GLint maxTexture = 0, maxSamples = 0, samples = 0;
    glGetFloatv(GL_ALIASED_LINE_WIDTH_RANGE, lineRange);
    glGetIntegerv(GL_MAX_TEXTURE_SIZE, &maxTexture);
    glGetIntegerv(GL_MAX_SAMPLES, &maxSamples);
    glGetIntegerv(GL_SAMPLES, &samples);
    printf("CLove GL: line width %g..%g, max texture %d, max samples %d, screen samples %d, "
           "window framebuffer %d, screen framebuffer %u\n",
           lineRange[0], lineRange[1], maxTexture, maxSamples, samples,
           (int)moduleData.defaultFramebuffer, graphics_screenFramebuffer(false));
#ifdef CLOVE_IOS
    {
        SDL_DisplayID display = SDL_GetDisplayForWindow(moduleData.window);
        const SDL_DisplayMode *mode = display ? SDL_GetCurrentDisplayMode(display) : NULL;
        printf("CLove GL: display refresh %g Hz, frames paced at %g Hz with vsync\n",
               mode ? mode->refresh_rate : 0.0f, ios_refreshRate());
    }
#endif
    graphics_checkGLError("GL limits");
}

/* Two colours a hidden window's own framebuffer is cleared to and read back
 * in, at start-up. One that keeps nothing cannot give back both. */
static const GLubyte PROBE_COLORS[][RGBA_BYTES] = {{255, 0, 255, 255}, {0, 255, 0, 255}};

static void graphics_clearTo(const GLubyte *color) {
    GLfloat c[RGBA_BYTES];
    for (int k = 0; k < RGBA_BYTES; k++) {
        c[k] = (GLfloat)color[k] / UCHAR_MAX;
    }
    glClearColor(c[0], c[1], c[2], c[RGBA_BYTES - 1]);
    glClear(GL_COLOR_BUFFER_BIT);
}

/* Whether the bound framebuffer reads back `color` at two corners and the middle. */
static bool graphics_readsBack(const GLubyte *color, int width, int height) {
    const int points[][2] = {{0, 0}, {width - 1, height - 1}, {width / 2, height / 2}};
    for (size_t i = 0; i < SDL_arraysize(points); i++) {
        GLubyte got[RGBA_BYTES] = {0};
        glReadPixels(points[i][0], points[i][1], 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, got);
        if (memcmp(got, color, RGBA_BYTES) != 0) {
            return false;
        }
    }
    return true;
}

/* Whether a hidden window's own framebuffer keeps what is drawn into it.
 *
 * OpenGL leaves the pixels of a window that is not on screen undefined. macOS
 * and Mesa keep them all the same, and then a frame drawn there is the frame
 * the window would show, to the last bit: the same drawable, pixel format and
 * sample pattern. So it is cleared to two colours in turn and each is read
 * back. An incomplete framebuffer, a GL error or another colour, and the
 * offscreen framebuffer (offscreen.c) stands in for it. */
static bool graphics_ownScreenKeeps(int width, int height) {
    while (glGetError() != GL_NO_ERROR) {
    }
    glBindFramebuffer(GL_FRAMEBUFFER, (GLuint)moduleData.defaultFramebuffer);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
        return false;
    }
    glDisable(GL_SCISSOR_TEST);
    bool kept = true;
    for (size_t i = 0; i < SDL_arraysize(PROBE_COLORS) && kept; i++) {
        graphics_clearTo(PROBE_COLORS[i]);
        kept = graphics_readsBack(PROBE_COLORS[i], width, height);
    }
    graphics_Color bg = moduleData.backgroundColor;
    glClearColor(bg.red, bg.green, bg.blue, bg.alpha);
    glClear(GL_COLOR_BUFFER_BIT);
    return kept && glGetError() == GL_NO_ERROR;
}

/* A .app bundle's Info.plist makes the process a regular app, Dock icon and
 * all, before SDL starts, and SDL_HINT_MAC_BACKGROUND_APP cannot undo that. */
static void graphics_warnIfBundled(void) {
#ifdef SDL_PLATFORM_MACOS
    const char *base = SDL_GetBasePath();
    if (base && strstr(base, ".app/Contents/")) {
        printf("Hidden window (CLOVE_HIDDEN): started from inside a .app bundle, so macOS "
               "shows a Dock icon all the same; run the bare clove binary\n");
    }
#endif
}

/* WGL reports the samples of a hidden window's framebuffer but does not resolve
 * them: on Windows (Mesa llvmpipe in CI) a frame read back there has unsmoothed
 * edges. So on Windows the offscreen framebuffer, with its explicit resolve,
 * is always the screen of a hidden window. */
#ifdef SDL_PLATFORM_WINDOWS
static const bool OWN_SCREEN_ALLOWED = false;
#else
static const bool OWN_SCREEN_ALLOWED = true;
#endif

/* The screen a hidden window draws into: its own framebuffer when that keeps
 * what is drawn, else an offscreen one as deep in samples as the window's,
 * asked of framebuffer 0 while it is still the one bound. CLOVE_HIDDEN=offscreen
 * skips the window's. The line it prints tells whoever reads the log that the
 * run was hidden, and on which screen. */
static void graphics_initHiddenScreen(int width, int height) {
    GLint samples = 0;
    glGetIntegerv(GL_SAMPLES, &samples);
    bool own =
        OWN_SCREEN_ALLOWED && !moduleData.forceOffscreen && graphics_ownScreenKeeps(width, height);
    if (!own && !offscreen_create(width, height, samples) && !offscreen_create(width, height, 0)) {
        clove_error("Error: could not create the screen of a hidden window\n");
    }
    graphics_bindScreen();
    printf("Hidden window (CLOVE_HIDDEN): frames drawn %s, %d samples\n",
           own ? "in the window's own framebuffer" : "offscreen", (int)samples);
    graphics_warnIfBundled();

    const SDL_DisplayMode *mode =
        SDL_GetCurrentDisplayMode(SDL_GetDisplayForWindow(moduleData.window));
    float hz = mode && mode->refresh_rate > 0 ? mode->refresh_rate : FALLBACK_REFRESH_HZ;
    moduleData.refreshNs = (Uint64)((double)SDL_NS_PER_SECOND / hz);
}

/*
 * glewInit() is glewContextInit(), which loads the GL functions CLove calls,
 * followed by the window-system extensions (GLX on Linux, WGL on Windows),
 * which CLove never calls: creating the context and the swap interval are
 * SDL's. Under Wayland, or X11 with EGL, SDL's context is an EGL one, there is
 * no GLX display, and glewInit() returns GLEW_ERROR_NO_GLX_DISPLAY with every
 * GL function already loaded. Treating that as fatal left the renderer half
 * set up and the game crashed on its first draw, so only the context part
 * runs.
 *
 * GLEW_VERSION_3_3 is set only when the context reports 3.3 and its entry
 * points loaded: without it every draw would call a null pointer.
 */
#ifdef CLOVE_ES
/* OpenGL ES 3.0 is the OpenGLES framework on iOS, linked like any library:
 * no GLEW, nothing to load. */
static bool graphics_loadGL(void) { return true; }
#else
static bool graphics_loadGL(void) {
    glewExperimental = true;
    GLenum res = glewContextInit();

    if (res != GLEW_OK) {
        clove_error("Error: Could not load OpenGL: %s\n", (const char *)glewGetErrorString(res));
        return false;
    }
    if (!GLEW_VERSION_3_3) {
        clove_error("Error: OpenGL 3.3 is needed, the driver offers %s\n",
                    (const char *)glGetString(GL_VERSION));
        return false;
    }
    return true;
}
#endif

/* The GL state every 2D draw expects. */
static void graphics_setDefaultState(void) {
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);

    graphics_setColorMask(true, true, true, true);
    graphics_setBlendMode(graphics_BlendMode_alpha);
    glEnable(GL_BLEND);
    glDisable(GL_CULL_FACE);
    glDisable(GL_DEPTH_TEST);
    glEnable(GL_SCISSOR_TEST);
    glDepthMask(GL_FALSE);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    graphics_clearScissor();
}

/* The window's framebuffer: 0 on desktop. On iOS it is SDL's own FBO -- the
 * MSAA one when there is MSAA -- and SDL publishes it as a window property;
 * whatever is bound right after the context is made current is the fallback. */
static void graphics_findWindowFramebuffer(void) {
    moduleData.defaultFramebuffer = 0;
    moduleData.resolveFramebuffer = 0;
    glGetIntegerv(GL_FRAMEBUFFER_BINDING, &moduleData.defaultFramebuffer);
#ifdef CLOVE_IOS
    SDL_PropertiesID props = SDL_GetWindowProperties(moduleData.window);
    moduleData.defaultFramebuffer = (GLint)SDL_GetNumberProperty(
        props, SDL_PROP_WINDOW_UIKIT_OPENGL_FRAMEBUFFER_NUMBER, moduleData.defaultFramebuffer);
    moduleData.resolveFramebuffer = (GLint)SDL_GetNumberProperty(
        props, SDL_PROP_WINDOW_UIKIT_OPENGL_RESOLVE_FRAMEBUFFER_NUMBER, 0);
    glBindFramebuffer(GL_FRAMEBUFFER, (GLuint)moduleData.defaultFramebuffer);
#endif
}

/* Leaves graphics_isCreated() false when OpenGL could not be loaded. */
static void graphics_init_window(int width, int height) {
    if (!graphics_loadGL()) {
        return;
    }
    graphics_findWindowFramebuffer();

    glViewport(0, 0, width, height);

    // Default VAO required for core profile rendering.
    glGenVertexArrays(1, &moduleData.defaultVao);
    glBindVertexArray(moduleData.defaultVao);

    if (moduleData.hidden) {
        graphics_initHiddenScreen(width, height);
    }

    // Clear any GL errors that might have been generated during context/glew init.
    while (glGetError() != GL_NO_ERROR) {
    }

    matrixstack_init();

    m4x4_newIdentity(&moduleData.projectionMatrix);
    m4x4_newOrtho(&moduleData.projectionMatrix, 0, width, height, 0, GRAPHICS_2D_Z_NEAR,
                  GRAPHICS_2D_Z_FAR);

    moduleData.isCreated = true;

    graphics_setColor(1.0f, 1.0f, 1.0f, 1.0f);

    graphics_geometry_init();
    graphics_font_init();
    graphics_batch_init();
    graphics_image_init();
    graphics_shader_init();
    graphics_setDefaultState();

    if (moduleData.glDebug) {
        printGLLimits();
    }
}

/*
 * SDL reads the pixel format attributes (colour sizes, depth, stencil,
 * multisampling) when the *window* is created and the context attributes
 * (version, profile, flags) when the context is created, so every attribute
 * has to be set before SDL_CreateWindow - setting them afterwards, as this
 * code used to, silently threw the multisampling and buffer sizes away.
 */
static void graphics_setGLAttributes(int msaa_samples) {
#ifdef CLOVE_ES
    /* OpenGL ES 3.0 -- the highest EAGL offers, and what the shaders in
     * list_shaders.h are written against when CLOVE_ES is set. */
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 0);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_ES);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_FLAGS, 0);
#else
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_FLAGS, SDL_GL_CONTEXT_FORWARD_COMPATIBLE_FLAG);
#endif

    SDL_GL_SetAttribute(SDL_GL_MULTISAMPLEBUFFERS, msaa_samples > 0 ? 1 : 0);
    SDL_GL_SetAttribute(SDL_GL_MULTISAMPLESAMPLES, msaa_samples);

    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    SDL_GL_SetAttribute(SDL_GL_RED_SIZE, 8);
    SDL_GL_SetAttribute(SDL_GL_GREEN_SIZE, 8);
    SDL_GL_SetAttribute(SDL_GL_BLUE_SIZE, 8);
    SDL_GL_SetAttribute(SDL_GL_ALPHA_SIZE, 8);
    SDL_GL_SetAttribute(SDL_GL_BUFFER_SIZE, 32);
    SDL_GL_SetAttribute(SDL_GL_STENCIL_SIZE, 8);
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 16);
}

/* A desktop window is created hidden and shown with the first frame
 * (graphics_showWindow()): a window shown at creation stood on screen empty
 * while config.fh and love_load ran -- on Windows black, at the size it had
 * before they set the game's. A phone's window is the screen, which UIKit
 * shows itself, and the web draws into a canvas: both keep theirs as it was.
 * Android counts as Linux too, so CLOVE_MOBILE is ruled out by name. */
#if defined(CLOVE_DESKTOP) && !defined(CLOVE_MOBILE) && !defined(CLOVE_WEB)
static const bool SHOW_WITH_FIRST_FRAME = true;
#else
static const bool SHOW_WITH_FIRST_FRAME = false;
#endif

/* Whether SDL makes a window full screen at once as it shows it: on Windows,
 * inside SDL_ShowWindow(). There the first frame of a window with a
 * full-screen request is drawn hidden at the full-screen size
 * (graphics_stageFullscreen()), and the window is shown with it as any other
 * is. macOS makes a window full screen in an animated change of Space, and an
 * X11 or Wayland window manager does it after the window is mapped: there
 * such a window is shown before its first frame is drawn, and SDL_SyncWindow()
 * waits for the change to end. */
#ifdef SDL_PLATFORM_WINDOWS
static const bool FULLSCREEN_ON_SHOW = true;
#else
static const bool FULLSCREEN_ON_SHOW = false;
#endif

/* SDL3 shows a window by default; SDL_WINDOW_SHOWN is gone. A hidden run's
 * window is never shown: CLove calls SDL_ShowWindow() only for a window that
 * waits for its first frame, never SDL_RaiseWindow(), and SDL keeps a
 * fullscreen request for a hidden window pending instead of showing it. Set
 * before graphics_init() can return without a window, so that
 * graphics_setMode() creates the first one with these flags all the same. */
static void graphics_setWindowFlags(bool resizable) {
    moduleData.w_flags = (SDL_WindowFlags)(SDL_WINDOW_OPENGL);
    moduleData.showPending = SHOW_WITH_FIRST_FRAME && !moduleData.hidden;
    moduleData.onScreen = false;
    moduleData.framePrepared = false;
    moduleData.staged = false;
    if (moduleData.hidden || moduleData.showPending) {
        moduleData.w_flags = (SDL_WindowFlags)(moduleData.w_flags | SDL_WINDOW_HIDDEN);
    }
    if (resizable) {
        moduleData.w_flags = (SDL_WindowFlags)(moduleData.w_flags | SDL_WINDOW_RESIZABLE);
    }
}

void graphics_init(int width, int height, bool resizable, bool stats, bool show) {
    moduleData.isCreated = false;
    moduleData.hasWindow = show;
    graphics_setWindowFlags(resizable);

    if (!show) {
        return;
    }

    /* SDL3 returns true on success where SDL2 returned 0, so `< 0` would
     * never be taken and a failed init would go unnoticed. */
    if (!SDL_Init(SDL_INIT_VIDEO)) {
        clove_error("Error: Could not init SDL video \n");
        return;
    }

    moduleData.x = SDL_WINDOWPOS_CENTERED;
    moduleData.y = SDL_WINDOWPOS_CENTERED;
    moduleData.title = "CLove: Untitled window";
    {
        const char *debug = SDL_getenv("CLOVE_GL_DEBUG");
        moduleData.glDebug = debug && *debug && strcmp(debug, "0") != 0;
    }

#ifdef CLOVE_IOS
    /* A phone has one window and it is the screen: full screen, no border,
     * at the display's native pixel density (otherwise EAGL renders at one
     * pixel per point and UIKit scales that up -- a third of the resolution
     * on a 3x iPhone). The size asked for is ignored by UIKit.
     *
     * CLOVE_IOS_LOW_DPI=1 renders at one pixel per point instead. The iOS
     * Simulator's OpenGL ES is a software rasterizer, and at 3x it is
     * fill-bound (a full game ran at ~12 fps at 3x, ~90 fps at 1x); a device
     * GPU is not. Pass it as SIMCTL_CHILD_CLOVE_IOS_LOW_DPI=1. */
    moduleData.w_flags =
        (SDL_WindowFlags)(moduleData.w_flags | SDL_WINDOW_FULLSCREEN | SDL_WINDOW_BORDERLESS);
    if (!SDL_getenv("CLOVE_IOS_LOW_DPI")) {
        moduleData.w_flags = (SDL_WindowFlags)(moduleData.w_flags | SDL_WINDOW_HIGH_PIXEL_DENSITY);
    }
    /* CLOVE_IOS_MSAA=<samples> (e.g. 4) turns multisampling on, to judge
     * the look and the cost on a device. */
    moduleData.msaaSamples = CLOVE_WINDOW_MSAA;
    {
        const char *msaa = SDL_getenv("CLOVE_IOS_MSAA");
        if (msaa && *msaa) {
            moduleData.msaaSamples = SDL_clamp(SDL_atoi(msaa), 0, 16);
        }
    }
#else
    moduleData.msaaSamples = CLOVE_WINDOW_MSAA;
#endif
    graphics_setGLAttributes(moduleData.msaaSamples);
    /* SDL3's SDL_CreateWindow() takes no position; it is set afterwards. */
    moduleData.window = SDL_CreateWindow(moduleData.title, width, height, moduleData.w_flags);
    if (moduleData.window) {
#ifndef CLOVE_IOS
        SDL_SetWindowPosition(moduleData.window, moduleData.x, moduleData.y);
#endif
        moduleData.context = SDL_GL_CreateContext(moduleData.window);
    }

    if (!moduleData.window || !moduleData.context) {
        /*
         * 4x multisampling isn't available everywhere (software renderers,
         * remote desktops, old drivers): drop it and try once more rather
         * than refusing to start.
         */
        if (moduleData.window) {
            SDL_DestroyWindow(moduleData.window);
            moduleData.window = NULL;
        }

        moduleData.msaaSamples = 0;
        graphics_setGLAttributes(0);
        moduleData.window = SDL_CreateWindow(moduleData.title, width, height, moduleData.w_flags);
        if (!moduleData.window) {
            clove_error("Error: Could not create window :O %s\n", SDL_GetError());
            return;
        }

        moduleData.context = SDL_GL_CreateContext(moduleData.window);
        if (!moduleData.context) {
            clove_error("Error: Could not create window context! %s\n", SDL_GetError());
            return;
        }
    }

    //moduleData.surface = SDL_GetWindowSurface(moduleData.window);
    /* This makes our buffer swap synchronized with the monitor's vertical refresh */
    graphics_setVsync(true);

    if (stats > 0) {
        printf("Sdl version: %d.%d.%d\n", SDL_MAJOR_VERSION, SDL_MINOR_VERSION, SDL_MICRO_VERSION);
        printf("OpenGL version: %s\n", glGetString(GL_VERSION));
        printf("GLSL version: %s\n", glGetString(GL_SHADING_LANGUAGE_VERSION));
        printf("Vendor: %s\n", glGetString(GL_VENDOR));
        printf("Renderer: %s\n", glGetString(GL_RENDERER));
    }

#ifdef CLOVE_IOS
    /* The window is whatever the screen is, in pixels. */
    SDL_GetWindowSizeInPixels(moduleData.window, &width, &height);
#endif
    graphics_init_window(width, height);
}

void graphics_shutdown() {
    /* Drops the shared SVG rasterizer's scratch buffers. */
    svg_shutdown();

    if (moduleData.hasWindow) {
        if (moduleData.defaultVao) {
            glDeleteVertexArrays(1, &moduleData.defaultVao);
            moduleData.defaultVao = 0;
        }
        offscreen_free();
        SDL_GL_DestroyContext(moduleData.context);
        SDL_DestroyWindow(moduleData.window);
    }
    moduleData.hasWindow = false;
    SDL_Quit();
}

void graphics_setBackgroundColor(float red, float green, float blue, float alpha) {
    moduleData.backgroundColor.red = red;
    moduleData.backgroundColor.green = green;
    moduleData.backgroundColor.blue = blue;
    moduleData.backgroundColor.alpha = alpha;
    glClearColor(red, green, blue, alpha);
}

void graphics_setColor(float red, float green, float blue, float alpha) {
    moduleData.foregroundColor.red = red;
    moduleData.foregroundColor.green = green;
    moduleData.foregroundColor.blue = blue;
    moduleData.foregroundColor.alpha = alpha;
}

void graphics_clear(void) {
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
}

#ifdef CLOVE_IOS
/* An iPhone shows at most 60 frames a second unless the app's Info.plist sets
 * CADisableMinimumFrameDurationOnPhone (ProMotion phones report 120 all the
 * same); an iPad shows what its display can. Asked once. */
static bool ios_highRefreshAllowed(void) {
    static int cached = -1;
    if (cached < 0) {
        cached = SDL_IsTablet() ? 1 : 0;
        CFBundleRef bundle = CFBundleGetMainBundle();
        if (!cached && bundle) {
            CFTypeRef value = CFBundleGetValueForInfoDictionaryKey(
                bundle, CFSTR("CADisableMinimumFrameDurationOnPhone"));
            if (value && CFGetTypeID(value) == CFBooleanGetTypeID() &&
                CFBooleanGetValue((CFBooleanRef)value)) {
                cached = 1;
            }
        }
    }
    return cached == 1;
}

/* Frames per second the screen the window is on shows: SDL's refresh rate
 * for it, 60 if it does not know, capped at 60 where iOS caps it. */
static float ios_refreshRate(void) {
    SDL_DisplayID display = SDL_GetDisplayForWindow(moduleData.window);
    const SDL_DisplayMode *mode = display ? SDL_GetCurrentDisplayMode(display) : NULL;
    float hz = (mode && mode->refresh_rate > 0.0f) ? mode->refresh_rate : 60.0f;
    if (hz > 60.0f && !ios_highRefreshAllowed()) {
        hz = 60.0f;
    }
    return hz;
}

/* SDL_GL_SwapWindow does not wait for the display on iOS (the EAGL present
 * returns at once; SDL cannot set a swap interval there), so a blocking loop
 * spins as fast as it can draw: ~240 fps in the simulator, a hot phone and a
 * flat battery on a device. With vsync on, each swap waits for a deadline one
 * display period after the previous one. A frame that ran late by less than
 * half a period keeps the schedule; a later one (a long frame, a return from
 * the background) starts it again from now instead of rushing to catch up.
 * Vsync off: unpaced, as asked. */
static void ios_pace(void) {
    if (moduleData.swapInterval == 0) {
        moduleData.nextSwapNS = 0;
        return;
    }
    const Uint64 period = (Uint64)(1000000000.0 / ios_refreshRate());
    const Uint64 now = SDL_GetTicksNS();
    Uint64 next = moduleData.nextSwapNS;
    if (next != 0 && now < next) {
        SDL_DelayPrecise(next - now);
        next += period;
    } else if (next != 0 && now - next < period / 2) {
        next += period;
    } else {
        next = now + period;
    }
    moduleData.nextSwapNS = next;
}
#endif

/* How a hidden window presents a frame. It swaps as a shown one does: the
 * swap is where macOS and Mesa make the window's own framebuffer follow a new
 * size, and without it a hidden window that grew kept drawing into its old
 * corner. But SDL's swap interval stays 0 (graphics_setVsync()): with vsync
 * on, macOS waits for a display link that need not fire for a window that is
 * not on screen. The wait vsync stands for is kept here instead, one refresh
 * of the display per frame, so a hidden game runs at the speed it runs on
 * screen; with vsync off it runs as fast as it can, as it does on screen. A
 * screenshot reads the frame before the swap, as on screen. */
static void graphics_presentHidden(void) {
    SDL_GL_SwapWindow(moduleData.window);
    if (moduleData.swapInterval != 0) {
        Uint64 frameNs = moduleData.refreshNs * (Uint64)SDL_abs(moduleData.swapInterval);
        Uint64 elapsed = SDL_GetTicksNS() - moduleData.lastPresentNs;
        if (elapsed < frameNs) {
            SDL_DelayPrecise(frameNs - elapsed);
        }
    }
    moduleData.lastPresentNs = SDL_GetTicksNS();
}

/* Shows a window that waits for its first frame, once. SDL_CreateWindow()
 * shows a window created visible the same way, so it takes the focus as it
 * always did; CLove never raised its window and still does not. SDL applies
 * a fullscreen request made meanwhile as it shows the window. */
static void graphics_showWindow(void) {
    if (!moduleData.showPending) {
        return;
    }
    moduleData.showPending = false;
    SDL_ShowWindow(moduleData.window);
}

/* Whether the window is hidden with a full-screen request: SDL keeps one
 * pending until it shows the window, and SDL_GetWindowFlags() reports it. */
static bool graphics_fullscreenPending(void) {
    SDL_WindowFlags flags = SDL_GetWindowFlags(moduleData.window);
    return (flags & SDL_WINDOW_HIDDEN) != 0 && (flags & SDL_WINDOW_FULLSCREEN) != 0;
}

/* Where a hidden window with a full-screen request will be once SDL shows it
 * and applies the request: on the display SDL picks for it, the size of the
 * requested mode ("fullscreen"), or the whole display ("desktop"). False when
 * no request is pending. */
static bool graphics_fullscreenTarget(SDL_Rect *target) {
    if (!graphics_fullscreenPending()) {
        return false;
    }
    const SDL_DisplayMode *mode = SDL_GetWindowFullscreenMode(moduleData.window);
    SDL_DisplayID display =
        (mode && mode->displayID) ? mode->displayID : SDL_GetDisplayForWindow(moduleData.window);
    if (!SDL_GetDisplayBounds(display, target)) {
        return false;
    }
    if (mode) {
        target->w = mode->w;
        target->h = mode->h;
    }
    return true;
}

/* Puts back the windowed size, place and border graphics_stageFullscreen()
 * took from the hidden window, before it is shown: SDL keeps the place a
 * window had as it entered full screen for when it leaves, and the game's
 * window goes back to its own size then. Whatever changes the window's mode
 * during the staged frame calls this first, so the change is made to the
 * window as the game left it. */
static void graphics_unstageFullscreen(void) {
    if (!moduleData.staged) {
        return;
    }
    moduleData.staged = false;
    SDL_Window *window = moduleData.window;
    const SDL_Rect *rect = &moduleData.windowed.rect;
    SDL_SetWindowSize(window, rect->w, rect->h);
    SDL_SetWindowPosition(window, rect->x, rect->y);
    SDL_SetWindowBordered(window, moduleData.windowed.bordered);
    SDL_SetWindowMaximumSize(window, moduleData.windowed.maxSize.x, moduleData.windowed.maxSize.y);
    SDL_SyncWindow(window);
}

/* Where SDL makes a window full screen as it shows it (FULLSCREEN_ON_SHOW),
 * the hidden window is given the full-screen place and size first, so that
 * the first frame is drawn at that size before the window is shown: then the
 * frame is the first thing on screen, as for any other window. Without a
 * border meanwhile, because Windows keeps a bordered window, frame and all,
 * within the screen (SDL shows a window that is to be full screen without
 * one too), and without a maximum size, which full screen ignores and
 * love.window.setMode() sets to the size it is given.
 * graphics_showWithFirstFrame() puts the window back before it shows it.
 * False, with the window as it was, where the window does not take that size
 * all the same (a minimum size bigger than the screen). */
static bool graphics_stageFullscreen(const SDL_Rect *target) {
    SDL_Window *window = moduleData.window;
    SDL_Rect *rect = &moduleData.windowed.rect;
    SDL_GetWindowPosition(window, &rect->x, &rect->y);
    SDL_GetWindowSize(window, &rect->w, &rect->h);
    SDL_GetWindowMaximumSize(window, &moduleData.windowed.maxSize.x,
                             &moduleData.windowed.maxSize.y);
    moduleData.windowed.bordered = (SDL_GetWindowFlags(window) & SDL_WINDOW_BORDERLESS) == 0;
    moduleData.staged = true;
    SDL_SetWindowMaximumSize(window, 0, 0);
    SDL_SetWindowBordered(window, false);
    SDL_SetWindowPosition(window, target->x, target->y);
    SDL_SetWindowSize(window, target->w, target->h);
    SDL_SyncWindow(window);
    int width = 0;
    int height = 0;
    SDL_GetWindowSize(window, &width, &height);
    if (width == target->w && height == target->h) {
        return true;
    }
    graphics_unstageFullscreen();
    return false;
}

/* The first frame is drawn into the hidden window and the window shown
 * between the drawing and the present, so that frame is the first thing on
 * screen. Not after the present: on Windows SDL paints a window black the
 * first time it is shown (its WM_ERASEBKGND), which would cover a frame
 * presented before. The GPU finishes the frame first: a driver may draw only
 * when it is flushed (Mesa's llvmpipe does, and compiles its shaders then),
 * and a window shown before that stood empty while it drew -- for as long as
 * a frame with a new shader and much to fill took under Xvfb
 * (tests/first_frame). */
static void graphics_showWithFirstFrame(void) {
    if (!moduleData.showPending) {
        return;
    }
    glFinish();
    graphics_unstageFullscreen();
    graphics_showWindow();
}

/* A hidden run answers graphics_isVisible() as a window on screen would. A
 * window with a full-screen request is shown before its first frame is drawn
 * where SDL does not make it full screen at once as it shows it, so there a
 * hidden run answers true from the first frame's start. */
static void graphics_answerAsShown(void) {
    if (SHOW_WITH_FIRST_FRAME && !FULLSCREEN_ON_SHOW && graphics_fullscreenPending()) {
        moduleData.onScreen = true;
    }
}

/* Before the first frame of a window that waits for it to be shown. The
 * size config.fh and love_load set has to reach the window's framebuffer
 * first: SDL_SyncWindow() waits for it where it arrives later (X11 resizes
 * when the server answers), and one swap with nothing drawn makes the
 * framebuffer follow, as the swap is where Mesa and macOS do (see
 * graphics_presentHidden()). Without it the first frame filled only the old
 * size's corner of a window that had grown (under Xvfb and Wine). The swap
 * waits for no display (interval 0): a hidden window may have none to wait
 * for. A window with a full-screen request is either staged at the
 * full-screen size, hidden, or, where SDL makes it full screen only after
 * showing it, shown here, before the frame is drawn, showing a cleared frame
 * until the game's first one. A hidden window's swap shows nothing, so
 * nothing is cleared for it: a canvas love_load left bound keeps what it
 * holds. */
void graphics_beginFrame(void) {
    if (!moduleData.hasWindow || moduleData.framePrepared) {
        return;
    }
    moduleData.framePrepared = true;
    if (moduleData.hidden) {
        graphics_answerAsShown();
    }
    if (!moduleData.showPending) {
        return;
    }
    SDL_Rect target;
    bool early = graphics_fullscreenTarget(&target) &&
                 !(FULLSCREEN_ON_SHOW && graphics_stageFullscreen(&target));
    if (early) {
        graphics_showWindow();
    }
    SDL_SyncWindow(moduleData.window);
    graphics_updateViewport(graphics_getWidth(), graphics_getHeight());
    if (early) {
        graphics_clear(); /* what the window shows until the game's first frame */
    }
    SDL_GL_SetSwapInterval(0);
    SDL_GL_SwapWindow(moduleData.window);
    SDL_GL_SetSwapInterval(moduleData.swapInterval);
}

#ifdef CLOVE_IOS
/* SDL's UIKit swap (SDL_uikitopenglview.m, swapBuffers) presents the bound
 * renderbuffer and, with MSAA (CLOVE_IOS_MSAA), first blits from the bound
 * READ framebuffer into the view's, under the scissor, then binds its MSAA
 * framebuffer for drawing. A frame may end with a canvas bound or a
 * scissor on: for the swap the window's framebuffer and renderbuffer are
 * bound and the scissor is off, and the frame's binding and scissor come
 * back after (tests/ios_present). */
static void ios_swap(void) {
    GLint bound = 0;
    glGetIntegerv(GL_FRAMEBUFFER_BINDING, &bound);
    GLboolean scissor = glIsEnabled(GL_SCISSOR_TEST);
    SDL_PropertiesID props = SDL_GetWindowProperties(moduleData.window);
    GLuint renderbuffer =
        (GLuint)SDL_GetNumberProperty(props, SDL_PROP_WINDOW_UIKIT_OPENGL_RENDERBUFFER_NUMBER, 0);
    glBindFramebuffer(GL_FRAMEBUFFER, (GLuint)moduleData.defaultFramebuffer);
    glBindRenderbuffer(GL_RENDERBUFFER, renderbuffer);
    if (scissor) {
        glDisable(GL_SCISSOR_TEST);
    }
    SDL_GL_SwapWindow(moduleData.window);
    if (scissor) {
        glEnable(GL_SCISSOR_TEST);
    }
    glBindFramebuffer(GL_FRAMEBUFFER, (GLuint)bound);
}
#endif

void graphics_swap(void) {
    if (!moduleData.hasWindow) {
        return;
    }
    graphics_checkGLError("end of frame");
    if (moduleData.hidden) {
        graphics_presentHidden();
    } else {
#ifdef CLOVE_IOS
        ios_pace();
#endif
        graphics_showWithFirstFrame();
#ifdef CLOVE_IOS
        ios_swap();
#else
        SDL_GL_SwapWindow(moduleData.window);
#endif
    }
    moduleData.onScreen = true;
}

bool graphics_isVisible(void) {
    if (!moduleData.hasWindow || !moduleData.window) {
        return false;
    }
    if (moduleData.hidden) {
        return moduleData.onScreen;
    }
    SDL_WindowFlags flags = SDL_GetWindowFlags(moduleData.window);
    return (flags & (SDL_WINDOW_HIDDEN | SDL_WINDOW_MINIMIZED)) == 0;
}

/* Desktop core profile has no vertex array object 0, so a draw that finds
 * none bound falls back to the default one. Every caller binds its own VAO
 * (image, canvas, geometry, mesh, batch), and OpenGL ES 3.0 does have VAO 0,
 * so the ES path skips the query: a glGet per draw can stall a GL pipeline.
 * CLOVE_GL_DEBUG=1 still checks there. */
static void ensureVertexArray(void) {
#ifdef CLOVE_ES
    if (!moduleData.glDebug) {
        return;
    }
#endif
    GLint vao = 0;
    glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &vao);
    if (vao == 0) {
        if (moduleData.glDebug) {
            printf("CLove GL: a draw found no vertex array bound\n");
        }
        graphics_bindDefaultVao();
    }
}

void graphics_drawArray(graphics_Quad const *quad, mat4x4 const *tr2d, GLuint ibo, GLuint count,
                        GLenum type, GLenum indexType, float const *useColor, float ws, float hs) {
    ensureVertexArray();

    // tr = proj * view * model * vpos;

    // layout: pos(2), uv(2), color(4) => 8 floats per vertex
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 8 * sizeof(float), (const void *) 0);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, 8 * sizeof(float), (const void *) (2 * sizeof(float)));
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, 8 * sizeof(float), (const void *) (4 * sizeof(float)));

    graphics_Shader_activate(
        &moduleData.projectionMatrix,
        matrixstack_head(),
        tr2d,
        quad,
        useColor,
        ws,
        hs
    );

    if (ibo != 0) {
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ibo);
    }
    glDrawElements(type, count, indexType, (GLvoid const *) 0);
}

void graphics_drawBatch(
    graphics_Quad const *quad,
    mat4x4 const *tr2d,
    GLuint count,
    GLenum type,
    GLenum indexType,
    float const *useColor,
    float ws,
    float hs
) {
    ensureVertexArray();

    // IMPORTANT: do NOT bind any VAO here.
    // Caller must have a VAO bound (defaultVao for non-batch, batch->vao for batch).
    graphics_Shader_activate(
        &moduleData.projectionMatrix,
        matrixstack_head(),
        tr2d,
        quad,
        useColor,
        ws,
        hs
    );

    glDrawElements(type, count, indexType, (GLvoid const *) 0);
}

int *graphics_getDesktopDimension() {
    static int ret[2] = {0};
    /* SDL3 addresses displays by id, not by index, and hands back a pointer
     * into its own state instead of filling in a copy. */
    const SDL_DisplayMode *dm = SDL_GetDesktopDisplayMode(SDL_GetPrimaryDisplay());
    if (!dm) {
        clove_error("Error, love.window.getDesktopDimension(): %s", SDL_GetError());
        return ret;
    }
#ifdef CLOVE_IOS
    /* In pixels, like every other size a script sees on iOS. SDL keeps the
     * mode in points and turns it with the interface orientation, so in
     * landscape this is the same as the full-screen window. */
    float density = dm->pixel_density > 0.0f ? dm->pixel_density : 1.0f;
    if (!(moduleData.w_flags & SDL_WINDOW_HIGH_PIXEL_DENSITY)) {
        density = 1.0f; /* CLOVE_IOS_LOW_DPI: one pixel per point */
    }
    ret[0] = (int)SDL_lroundf(dm->w * density);
    ret[1] = (int)SDL_lroundf(dm->h * density);
#else
    ret[0] = dm->w;
    ret[1] = dm->h;
#endif
    return ret;
}

const char *graphics_getDisplayName(int indx) {
    return SDL_GetDisplayName(indx);;
}

void graphics_setTitle(const char *title) {
#ifndef CLOVE_WEB
    if (moduleData.hasWindow && title != NULL) {
        // SDL keeps its own copy, and so must this: the caller's string is a
        // script value that can be collected the moment the call returns, and
        // graphics_getTitle() used to hand that pointer straight back.
        char *copy = malloc(strlen(title) + 1);
        if (copy == NULL) {
            return;
        }
        strcpy(copy, title);

        free(moduleData.ownedTitle);
        moduleData.ownedTitle = copy;
        moduleData.title = copy;

        SDL_SetWindowTitle(moduleData.window, copy);
    }
#endif
}

bool graphics_hasMouseFocus() {
    return moduleData.mouse_focus;
}

void graphics_setMouseFocus(int value) {
    moduleData.mouse_focus = value;
}

bool graphics_hasFocus() {
    return moduleData.focus;
}

void graphics_setFocus(int value) {
    moduleData.focus = value;
}

void graphics_setPosition(int x, int y) {
#ifndef CLOVE_WEB
    if (moduleData.hasWindow) {
        graphics_unstageFullscreen();
        if (x <= -1) // center x
            x = SDL_WINDOWPOS_CENTERED;
        if (y <= -1) // center y
            y = SDL_WINDOWPOS_CENTERED;
        SDL_SetWindowPosition(moduleData.window, x, y);
    }
#endif
}

int graphics_getWindowX() {
    if (!moduleData.hasWindow) {
        return 0;
    }
    int x, y;
    SDL_GetWindowPosition(moduleData.window, &x, &y);
    return x;
}

int graphics_getWindowY() {
    if (!moduleData.hasWindow) {
        return 0;
    }
    int x, y;
    SDL_GetWindowPosition(moduleData.window, &x, &y);
    return y;
}

/* A hidden window keeps SDL's swap interval at 0 and waits by itself; see
 * graphics_presentHidden(). */
void graphics_setVsync(bool value) {
    if (moduleData.hasWindow) {
        moduleData.swapInterval = value ? 1 : 0;
        SDL_GL_SetSwapInterval(moduleData.hidden ? 0 : moduleData.swapInterval);
    }
}

void graphics_setBordless(bool value) {
    if (moduleData.hasWindow) {
        graphics_unstageFullscreen();
        SDL_SetWindowBordered(moduleData.window, !value);
    }
}

void graphics_setWindowResizable(bool value) {
    if (!moduleData.hasWindow) {
        return;
    }
    SDL_SetWindowResizable(moduleData.window, value);
}

void graphics_setMinSize(int w, int h) {
    if (moduleData.hasWindow) SDL_SetWindowMinimumSize(moduleData.window, w, h);
}

void graphics_setMaxSize(int w, int h) {
    if (moduleData.hasWindow) SDL_SetWindowMaximumSize(moduleData.window, w, h);
}

int graphics_getDisplayCount() {
    if (!moduleData.hasWindow) {
        return 0;
    }
    int count = 0;
    SDL_DisplayID *displays = SDL_GetDisplays(&count);
    SDL_free(displays);
    return count;
}

void graphics_setIcon(image_ImageData *imgd) {
    if (!moduleData.hasWindow) {
        return;
    }
    moduleData.icon = imgd;

    int w = image_ImageData_getWidth(imgd);
    int h = image_ImageData_getHeight(imgd);
    int pitch = w * image_ImageData_getChannels(imgd);;

    SDL_Surface *sdlicon = 0;

    /* SDL3 names the layout instead of taking four channel masks; the image
     * data is 8 bits per channel in R,G,B,A order. */
    sdlicon = SDL_CreateSurfaceFrom(w, h, SDL_PIXELFORMAT_RGBA32,
                                    image_ImageData_getSurface(imgd), pitch);
    SDL_SetWindowIcon(moduleData.window, sdlicon);
    SDL_DestroySurface(sdlicon);
}

void graphics_loadAndSetIcon(const char *iconPath) {
#ifdef CLOVE_MOBILE
    /* A phone app's icon is in its bundle (the asset catalog), not on a
     * window; there is nothing to set and no reason to warn about a game
     * without an icon.png. */
    (void)iconPath;
    return;
#endif
    FILE *icon = fopen(iconPath, "r");
    if (!icon) {
        clove_error("%s %s\n", "Warning: Could not load window icon: ", iconPath);
        return;
    }
    fclose(icon);
    image_ImageData *img = malloc(sizeof(image_ImageData));
    image_ImageData_new_with_filename(img, iconPath);
    graphics_setIcon(img);
    free(img);
}

image_ImageData *graphics_getIcon() {
    return moduleData.icon;
}

/* Point the 2D projection and the GL viewport at a window of this size.
 *
 * Without it, everything keeps being drawn into the rectangle the context was
 * created with - a corner of a window that has since grown. Two callers need
 * it and neither may do the other's work: a script setting the size has to
 * tell SDL, while the user dragging the window edge has already told it and must
 * not be told again. */
void graphics_updateViewport(int width, int height) {
    m4x4_newOrtho(&moduleData.projectionMatrix, 0, width, height, 0, GRAPHICS_2D_Z_NEAR,
                  GRAPHICS_2D_Z_FAR);
    glViewport(0, 0, width, height);
    /* An offscreen screen follows the window as the window's own framebuffer
     * would, at the size the viewport gets: the window's size, which is its
     * size in pixels as long as CLove does not ask for
     * SDL_WINDOW_HIGH_PIXEL_DENSITY. A window that did would need
     * SDL_GetWindowSizeInPixels() here and for the viewport alike. */
    offscreen_resize(width, height);
}

void graphics_setWindowSize(int width, int height) {
#ifdef CLOVE_IOS
    /* The screen is the window: nothing to resize, only re-sync the
     * viewport with it. */
    (void)width;
    (void)height;
    graphics_updateViewport(graphics_getWidth(), graphics_getHeight());
#else
    graphics_unstageFullscreen();
    SDL_SetWindowSize(moduleData.window, width, height);
    graphics_updateViewport(width, height);
#endif
}

/*
 * If the main window was disabled in conf.lua
 * then graphics_setMode() creates one with this function: with the flags
 * graphics_init() chose before it returned without a window, so hidden in a
 * hidden run.
 *
 * Note: This works only on desktop
 */
static void graphics_createWindow(int width, int height, bool vsync) {
    moduleData.window = SDL_CreateWindow(moduleData.title, width, height, moduleData.w_flags);
    if (moduleData.window)
        SDL_SetWindowPosition(moduleData.window, moduleData.x, moduleData.y);
    else
        clove_error("Error: Could not create window :O");

    moduleData.context = SDL_GL_CreateContext(moduleData.window);

    if (!moduleData.context)
        clove_error("Error: Could not create window context!");

    moduleData.hasWindow = true;
    graphics_setVsync(vsync);
    graphics_init_window(width, height);
}

int graphics_setMode(int width, int height,
                     bool fullscreen, bool vsync, int min_size_x, int min_size_y,
                     int max_size_x, int max_size_y, bool border, int x, int y) {
#ifdef CLOVE_IOS
    /* One full-screen window that the OS sizes: a mode change only re-syncs
     * the viewport (the size can still change, e.g. on rotation). */
    (void)width;
    (void)height;
    (void)fullscreen;
    (void)vsync;
    (void)min_size_x;
    (void)min_size_y;
    (void)max_size_x;
    (void)max_size_y;
    (void)border;
    (void)x;
    (void)y;
    graphics_updateViewport(graphics_getWidth(), graphics_getHeight());
    return 1;
#endif
#ifndef CLOVE_WEB
    if (!moduleData.hasWindow) {
        graphics_createWindow(width, height, vsync);
    }

    graphics_setWindowSize(width, height);

    if (fullscreen)
        SDL_SetWindowFullscreen(moduleData.window, true);

    SDL_SetWindowMinimumSize(moduleData.window, min_size_x, min_size_y);
    SDL_SetWindowMaximumSize(moduleData.window, max_size_x, max_size_y);
    SDL_SetWindowBordered(moduleData.window, border);
    if (x != -1 || y != -1)
        SDL_SetWindowPosition(moduleData.window, x, y);
    else if (x == -1 && y == -1)
        graphics_setPosition(-1, -1);
#else
    //moduleData.surface = SDL_SetVideoMode(width, height, 0, SDL_OPENGL);
    SDL_SetWindowSize(moduleData.window, width, height);
#endif
    return 1;
}

/* On iOS the window is high-density and everything a script sees -- these
 * sizes, the viewport, touch and mouse positions -- is in pixels, so one
 * coordinate space covers drawing and input. Desktop keeps reporting the
 * window size as before. */
#ifdef CLOVE_IOS
#define CLOVE_WINDOW_SIZE SDL_GetWindowSizeInPixels
#else
#define CLOVE_WINDOW_SIZE SDL_GetWindowSize
#endif

/* The size a script sees. While a window that waits for its first frame has
 * a full-screen request, which SDL applies only as it shows the window, it is
 * the size the window will have then: a game sizes itself in love_load as it
 * did when the window was shown, and made full screen, at once. */
static void graphics_getSize(int *width, int *height) {
    SDL_Rect target;
    if (moduleData.showPending && graphics_fullscreenTarget(&target)) {
        *width = target.w;
        *height = target.h;
        return;
    }
    CLOVE_WINDOW_SIZE(moduleData.window, width, height);
}

int graphics_getWidth(void) {
    if (moduleData.hasWindow) {
        int w;
        int h;
        graphics_getSize(&w, &h);
        return w;
    }
    return 0;
}

int graphics_getHeight(void) {
    if (moduleData.hasWindow) {
        int w;
        int h;
        graphics_getSize(&w, &h);
        return h;
    }
    return 0;
}

const char *graphics_getTitle() {
    return moduleData.title;
}

int graphics_setFullscreen(bool fullscreen, const char *mode) {
#ifdef CLOVE_IOS
    /* Always full screen. */
    (void)fullscreen;
    (void)mode;
    return 0;
#endif
#ifndef CLOVE_WEB
    if (moduleData.hasWindow) {
        graphics_unstageFullscreen();
        if (!fullscreen) {
            SDL_SetWindowFullscreen(moduleData.window, false);
            return 0;
        }

        /* SDL3 split the old flags in two: fullscreen is a bool, and *which*
         * fullscreen is the window's fullscreen mode -- NULL for the
         * borderless desktop kind, an exclusive mode otherwise. */
        if (strcmp(mode, "desktop") == 0) {
            SDL_SetWindowFullscreenMode(moduleData.window, NULL);
            if (!SDL_SetWindowFullscreen(moduleData.window, true)) {
                clove_error("Error on 'fullscreen' %s", SDL_GetError());
            }
        } else if (strcmp(mode, "fullscreen") == 0) {
            const SDL_DisplayMode *dm =
                SDL_GetDesktopDisplayMode(SDL_GetDisplayForWindow(moduleData.window));
            SDL_SetWindowFullscreenMode(moduleData.window, dm);
            if (!SDL_SetWindowFullscreen(moduleData.window, true)) {
                clove_error("Error on 'fullscreen' %s", SDL_GetError());
            }
        } else {
            clove_error("Unknown fullscreen type: %s, use: 'desktop' or 'fullscreen'\n", mode);
            return -1;
        }
    }
#endif
    return 0;
}

bool graphics_isCreated() {
    return moduleData.isCreated;
}

void graphics_set_camera_2d(float left, float right, float bottom, float top, float zNear, float zFar) {
    if (moduleData.hasWindow) {
        m4x4_newIdentity(&moduleData.projectionMatrix);
        m4x4_newOrtho(&moduleData.projectionMatrix, left, right, bottom, top, zNear, zFar);
    }
}

void graphics_set_camera_3d(float fov, float ratio, float zNear, float zFar) {
    m4x4_newIdentity(&moduleData.projectionMatrix);
    m4x4_newPerspective(&moduleData.projectionMatrix, fov, ratio, zNear, zFar);
}

void graphics_set_look_at(float px, float py, float pz, float tx, float ty, float tz, float ux, float uy, float uz) {
    m4x4_newLookAt(matrixstack_head(), vec3_new(px, py, pz), vec3_new(tx, ty, tz), vec3_new(ux, uy, uz));
}

float *graphics_getColor(void) {
    return (float *) (&moduleData.foregroundColor);
}

float *graphics_getBackgroundColor(void) {
    return (float *) (&moduleData.backgroundColor);
}

void graphics_setColorMask(bool r, bool g, bool b, bool a) {
    moduleData.colorMask[0] = r;
    moduleData.colorMask[1] = g;
    moduleData.colorMask[2] = b;
    moduleData.colorMask[3] = a;

    glColorMask(r, g, b, a);
}

void graphics_getColorMask(bool *r, bool *g, bool *b, bool *a) {
    *r = moduleData.colorMask[0];
    *g = moduleData.colorMask[1];
    *b = moduleData.colorMask[2];
    *a = moduleData.colorMask[3];
}

graphics_BlendMode graphics_getBlendMode(void) {
    return moduleData.blendMode;
}

void graphics_setBlendMode(graphics_BlendMode mode) {
    moduleData.blendMode = mode;

    GLenum sfRGB = GL_ONE;
    GLenum dfRGB = GL_ZERO;
    GLenum sfA = GL_ONE;
    GLenum dfA = GL_ZERO;
    GLenum bFunc = GL_FUNC_ADD;

    switch (mode) {
        case graphics_BlendMode_alpha:
            sfRGB = GL_SRC_ALPHA;
            sfA = GL_ONE;
            dfRGB = dfA = GL_ONE_MINUS_SRC_ALPHA;
            break;

        case graphics_BlendMode_subtractive:
            bFunc = GL_FUNC_REVERSE_SUBTRACT;
        // fallthrough
        case graphics_BlendMode_additive:
            sfA = sfRGB = GL_SRC_ALPHA;
            dfA = dfRGB = GL_ONE;
            break;


        case graphics_BlendMode_multiplicative:
            sfA = sfRGB = GL_DST_COLOR;
            dfA = dfRGB = GL_ZERO;
            break;

        case graphics_BlendMode_premultiplied:
            sfA = sfRGB = GL_ONE;
            dfA = dfRGB = GL_ONE_MINUS_SRC_ALPHA;
            break;

        case graphics_BlendMode_screen:
            sfA = sfRGB = GL_ONE;
            dfA = dfRGB = GL_ONE_MINUS_SRC_COLOR;
            break;

        case graphics_BlendMode_replace:
        default:
            // uses default init values
            break;
    }

    glBlendFuncSeparate(sfRGB, dfRGB, sfA, dfA);
    glBlendEquation(bFunc);
}

void graphics_clearScissor(void) {
    moduleData.scissorSet = false;
    glDisable(GL_SCISSOR_TEST);
}

void graphics_setScissor(int x, int y, int w, int h) {
    moduleData.scissorBox[0] = x;
    moduleData.scissorBox[1] = y;
    moduleData.scissorBox[2] = w;
    moduleData.scissorBox[3] = h;
    moduleData.scissorSet = true;
    glScissor(x, y, w, h);
    glEnable(GL_SCISSOR_TEST);
}

bool graphics_getScissor(int *x, int *y, int *w, int *h) {
    if (!moduleData.scissorSet) {
        return false;
    }

    *x = moduleData.scissorBox[0];
    *y = moduleData.scissorBox[1];
    *w = moduleData.scissorBox[2];
    *h = moduleData.scissorBox[3];

    return true;
}

void graphics_reset(void) {
    matrixstack_origin();
    graphics_setColor(1.0f, 1.0f, 1.0f, 1.0f);
    graphics_setBackgroundColor(0.0f, 0.0f, 0.0f, 1.0f);
    graphics_setBlendMode(graphics_BlendMode_alpha);
    graphics_setDefaultShader();
    graphics_setColorMask(true, true, true, true);
    graphics_clearScissor();
}

double graphics_getDPIScale() {
    if (!moduleData.hasWindow) {
        return 0;
    }

#ifdef CLOVE_IOS
    /* graphics_getHeight() is already in pixels here, so the ratio below
     * would always be 1. Pixels per point is what a game needs to size
     * touch targets (44 points is Apple's minimum). */
    return (double)SDL_GetWindowPixelDensity(moduleData.window);
#else
    /* The window's own size, not graphics_getHeight(): that is the size a
     * pending full-screen request will give it. */
    int pixelWidth, pixelHeight, width, height;
    SDL_GetWindowSizeInPixels(moduleData.window, &pixelWidth, &pixelHeight);
    SDL_GetWindowSize(moduleData.window, &width, &height);
    return (double)pixelHeight / (double)height;
#endif
}

bool graphics_getSafeArea(int *x, int *y, int *w, int *h) {
    *x = 0;
    *y = 0;
    *w = graphics_getWidth();
    *h = graphics_getHeight();
    if (!moduleData.hasWindow) {
        return false;
    }
#ifdef CLOVE_IOS
    /* SDL answers in points; the window is reported in pixels here. */
    SDL_Rect r;
    if (!SDL_GetWindowSafeArea(moduleData.window, &r)) {
        return false;
    }
    float d = SDL_GetWindowPixelDensity(moduleData.window);
    if (d <= 0.0f) {
        d = 1.0f;
    }
    *x = (int) SDL_ceilf(r.x * d);
    *y = (int) SDL_ceilf(r.y * d);
    *w = (int) SDL_floorf((r.x + r.w) * d) - *x;
    *h = (int) SDL_floorf((r.y + r.h) * d) - *y;
#endif
    return true;
}

/* The screen's pixels, top row first as a PNG wants them; GL hands rows back
 * bottom-up. Always the screen (graphics_screenFramebuffer()), even while a
 * canvas is bound for drawing, the way the window shows the screen and not the
 * canvas. Returns NULL when out of memory. */
static unsigned char *graphics_readScreen(int w, int h) {
    size_t row = (size_t)w * RGBA_BYTES;
    unsigned char *pixels = malloc(row * (size_t)h);
    unsigned char *flipped = malloc(row * (size_t)h);
    if (!pixels || !flipped) {
        free(pixels);
        free(flipped);
        return NULL;
    }

    GLint previous = 0;
    glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &previous);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, graphics_screenFramebuffer(true));
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, (GLuint)previous);
    graphics_checkGLError("captureScreenshot");

    for (int y = 0; y < h; y++) {
        memcpy(flipped + (size_t)y * row, pixels + (size_t)(h - 1 - y) * row, row);
    }
    free(pixels);
    return flipped;
}

int graphics_captureScreenshot(const char *path) {
    /* Reads the frame that was just drawn, so call it after the frame is
     * drawn. An offscreen screen is as big as its framebuffer, which follows
     * the size the game asked for. */
    bool offscreen = offscreen_drawFramebuffer() != 0;
    int w = offscreen ? offscreen_getWidth() : graphics_getWidth();
    int h = offscreen ? offscreen_getHeight() : graphics_getHeight();
    if (w <= 0 || h <= 0)
        return 0;

    /* iOS: a relative path goes to the app's Documents folder -- the bundle
     * the game runs from is read-only on a device -- where `xcrun simctl
     * get_app_container <udid> <bundle id> data` finds it. */
    char where[IMAGE_PATH_SIZE];
    path = image_writePath(path, where, sizeof(where));

    unsigned char *pixels = graphics_readScreen(w, h);
    if (!pixels)
        return 0;
    int ok = stbi_write_png(path, w, h, RGBA_BYTES, pixels, w * RGBA_BYTES);
    free(pixels);
    return ok != 0;
}

void graphics_shear(float kx, float ky) {
    matrixstack_shear_2d(kx, ky);
}
