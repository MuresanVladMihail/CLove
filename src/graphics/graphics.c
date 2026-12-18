/*
#   clove
#
#   Copyright (C) 2016-2026 Muresan Vlad
#
#   This project is free software; you can redistribute it and/or modify it
#   under the terms of the MIT license. See LICENSE.md for details.
*/
#include <stdint.h>
#include <stdio.h>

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

    /* What the game asked for: SDL cannot do vsync everywhere (iOS), and
     * graphics_swap() paces the loop itself there. */
    bool vsync;
#ifdef CLOVE_IOS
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
} moduleData;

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

GLuint graphics_getDefaultFramebuffer(void) {
    return (GLuint) moduleData.defaultFramebuffer;
}

bool graphics_isGLDebug(void) {
    return moduleData.glDebug;
}

static const char *glErrorName(GLenum err) {
    switch (err) {
        case GL_INVALID_ENUM: return "GL_INVALID_ENUM";
        case GL_INVALID_VALUE: return "GL_INVALID_VALUE";
        case GL_INVALID_OPERATION: return "GL_INVALID_OPERATION";
        case GL_INVALID_FRAMEBUFFER_OPERATION: return "GL_INVALID_FRAMEBUFFER_OPERATION";
        case GL_OUT_OF_MEMORY: return "GL_OUT_OF_MEMORY";
        default: return "unknown";
    }
}

int graphics_checkGLError(const char *where) {
    if (!moduleData.glDebug || !moduleData.isCreated) {
        return 0;
    }
    int count = 0;
    GLenum err;
    /* glGetError hands back one flag per call; a few at most are set. */
    while ((err = glGetError()) != GL_NO_ERROR && count < 8) {
        printf("CLove GL error: %s (0x%04X) at %s\n", glErrorName(err), (unsigned) err, where);
        count++;
    }
    return count;
}

#ifdef CLOVE_IOS
static float ios_refreshRate(void);
#endif

static void printGLLimits(void) {
    GLfloat lineRange[2] = {0.0f, 0.0f};
    GLint maxTexture = 0, maxSamples = 0, samples = 0, drawFbo = 0;
    glGetFloatv(GL_ALIASED_LINE_WIDTH_RANGE, lineRange);
    glGetIntegerv(GL_MAX_TEXTURE_SIZE, &maxTexture);
    glGetIntegerv(GL_MAX_SAMPLES, &maxSamples);
    glGetIntegerv(GL_SAMPLES, &samples);
    glGetIntegerv(GL_FRAMEBUFFER_BINDING, &drawFbo);
    printf("CLove GL: line width %g..%g, max texture %d, max samples %d, window samples %d, "
           "window framebuffer %d\n", lineRange[0], lineRange[1], maxTexture, maxSamples, samples,
           (int) drawFbo);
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

static void graphics_init_window(int width, int height) {
#ifndef CLOVE_ES
    glewExperimental = true;
    GLenum res = glewInit();

    if (res != GLEW_OK) {
        clove_error("Error: Could not init glew!\n");
        return;
    }
#endif

    /* The window's framebuffer: 0 on desktop. On iOS it is SDL's own FBO --
     * the MSAA one when there is MSAA -- and SDL publishes it as a window
     * property; whatever is bound right after the context is made current
     * is the fallback. */
    moduleData.defaultFramebuffer = 0;
    moduleData.resolveFramebuffer = 0;
    glGetIntegerv(GL_FRAMEBUFFER_BINDING, &moduleData.defaultFramebuffer);
#ifdef CLOVE_IOS
    {
        SDL_PropertiesID props = SDL_GetWindowProperties(moduleData.window);
        moduleData.defaultFramebuffer = (GLint) SDL_GetNumberProperty(
            props, SDL_PROP_WINDOW_UIKIT_OPENGL_FRAMEBUFFER_NUMBER, moduleData.defaultFramebuffer);
        moduleData.resolveFramebuffer = (GLint) SDL_GetNumberProperty(
            props, SDL_PROP_WINDOW_UIKIT_OPENGL_RESOLVE_FRAMEBUFFER_NUMBER, 0);
        glBindFramebuffer(GL_FRAMEBUFFER, (GLuint) moduleData.defaultFramebuffer);
    }
#endif

    glViewport(0, 0, width, height);

    // Default VAO required for core profile rendering.
    glGenVertexArrays(1, &moduleData.defaultVao);
    glBindVertexArray(moduleData.defaultVao);

    // Clear any GL errors that might have been generated during context/glew init.
    while (glGetError() != GL_NO_ERROR) {
    }

    matrixstack_init();

    m4x4_newIdentity(&moduleData.projectionMatrix);
    m4x4_newOrtho(&moduleData.projectionMatrix, 0, width, height, 0, 0.1f, 100.0f);

    moduleData.isCreated = true;

    graphics_setColor(1.0f, 1.0f, 1.0f, 1.0f);

    graphics_geometry_init();
    graphics_font_init();
    graphics_batch_init();
    graphics_image_init();
    graphics_shader_init();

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

void graphics_init(int width, int height, bool resizable, bool stats, bool show) {
    moduleData.isCreated = false;
    moduleData.hasWindow = show;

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

    /* SDL3 shows a window by default; SDL_WINDOW_SHOWN is gone. */
    moduleData.w_flags = (SDL_WindowFlags) (SDL_WINDOW_OPENGL);
    if (resizable) {
        moduleData.w_flags = (SDL_WindowFlags) (moduleData.w_flags | SDL_WINDOW_RESIZABLE);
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
    moduleData.w_flags = (SDL_WindowFlags) (moduleData.w_flags | SDL_WINDOW_FULLSCREEN |
                                            SDL_WINDOW_BORDERLESS);
    if (!SDL_getenv("CLOVE_IOS_LOW_DPI")) {
        moduleData.w_flags = (SDL_WindowFlags) (moduleData.w_flags | SDL_WINDOW_HIGH_PIXEL_DENSITY);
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
    SDL_GL_SetSwapInterval(1);
    moduleData.vsync = true;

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
                CFBooleanGetValue((CFBooleanRef) value)) {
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
    if (!moduleData.vsync) {
        moduleData.nextSwapNS = 0;
        return;
    }
    const Uint64 period = (Uint64) (1000000000.0 / ios_refreshRate());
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

void graphics_swap(void) {
    if (moduleData.hasWindow) {
        graphics_checkGLError("end of frame");
#ifdef CLOVE_IOS
        ios_pace();
#endif
        SDL_GL_SwapWindow(moduleData.window);
    }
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

void graphics_drawArray(graphics_Quad const *quad, mat4x4 const *tr2d, GLuint ibo, GLuint count, GLenum type,
                        GLenum indexType, float const *useColor, float ws, float hs) {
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
        density = 1.0f;   /* CLOVE_IOS_LOW_DPI: one pixel per point */
    }
    ret[0] = (int) SDL_lroundf(dm->w * density);
    ret[1] = (int) SDL_lroundf(dm->h * density);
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

void graphics_setVsync(bool value) {
    moduleData.vsync = value;
    if (moduleData.hasWindow) SDL_GL_SetSwapInterval(value);
}

void graphics_setBordless(bool value) {
    if (moduleData.hasWindow)
        SDL_SetWindowBordered(moduleData.window, !value);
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
    (void) iconPath;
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
    m4x4_newOrtho(&moduleData.projectionMatrix, 0, width, height, 0, 0.1f, 100.0f);
    glViewport(0, 0, width, height);
}

void graphics_setWindowSize(int width, int height) {
#ifdef CLOVE_IOS
    /* The screen is the window: nothing to resize, only re-sync the
     * viewport with it. */
    (void) width;
    (void) height;
    graphics_updateViewport(graphics_getWidth(), graphics_getHeight());
#else
    SDL_SetWindowSize(moduleData.window, width, height);
    graphics_updateViewport(width, height);
#endif
}

int graphics_setMode(int width, int height,
                     bool fullscreen, bool vsync, int min_size_x, int min_size_y,
                     int max_size_x, int max_size_y, bool border, int x, int y) {
    /*
     * If the main window was disabled in conf.lua
     * then we shall create one using this function.
     *
     * Note: This works only on desktop
     */
#ifdef CLOVE_IOS
    /* One full-screen window that the OS sizes: a mode change only re-syncs
     * the viewport (the size can still change, e.g. on rotation). */
    (void) width; (void) height; (void) fullscreen; (void) vsync;
    (void) min_size_x; (void) min_size_y; (void) max_size_x; (void) max_size_y;
    (void) border; (void) x; (void) y;
    graphics_updateViewport(graphics_getWidth(), graphics_getHeight());
    return 1;
#endif
#ifndef CLOVE_WEB
    if (!moduleData.hasWindow) {
        moduleData.window = SDL_CreateWindow(moduleData.title, width, height, moduleData.w_flags);
        if (moduleData.window)
            SDL_SetWindowPosition(moduleData.window, moduleData.x, moduleData.y);
        else
            clove_error("Error: Could not create window :O");

        moduleData.context = SDL_GL_CreateContext(moduleData.window);

        if (!moduleData.context)
            clove_error("Error: Could not create window context!");

        if (vsync)
            SDL_GL_SetSwapInterval(1);

        graphics_init_window(width, height);

        moduleData.hasWindow = true;
    }

    SDL_SetWindowSize(moduleData.window, width, height);

    m4x4_newOrtho(&moduleData.projectionMatrix, 0, width, height, 0, 0.1f, 100.0f);
    glViewport(0, 0, width, height);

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

int graphics_getWidth(void) {
    if (moduleData.hasWindow) {
        int w;
        int h;
        CLOVE_WINDOW_SIZE(moduleData.window, &w, &h);
        return w;
    }
    return 0;
}

int graphics_getHeight(void) {
    if (moduleData.hasWindow) {
        int w;
        int h;
        CLOVE_WINDOW_SIZE(moduleData.window, &w, &h);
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
    (void) fullscreen;
    (void) mode;
    return 0;
#endif
#ifndef CLOVE_WEB
    if (moduleData.hasWindow) {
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
    return (double) SDL_GetWindowPixelDensity(moduleData.window);
#else
    int pixelWidth, pixelHeight;
    SDL_GetWindowSizeInPixels(moduleData.window, &pixelWidth, &pixelHeight);
    return (double) pixelHeight / (double) graphics_getHeight();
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

int graphics_captureScreenshot(const char *path) {
    /* Reads the framebuffer that was just drawn, so call it after the frame is
     * on screen. GL hands rows back bottom-up, so they are flipped on the way
     * into the file. */
    int w = graphics_getWidth();
    int h = graphics_getHeight();
    unsigned char *pixels;
    unsigned char *flipped;
    int y;
    int ok;

    if (w <= 0 || h <= 0)
        return 0;

    /* iOS: a relative path goes to the app's Documents folder -- the bundle
     * the game runs from is read-only on a device -- where `xcrun simctl
     * get_app_container <udid> <bundle id> data` finds it. */
    char where[4096];
    path = image_writePath(path, where, sizeof(where));

    pixels = malloc((size_t) w * (size_t) h * 4);
    if (!pixels)
        return 0;
    flipped = malloc((size_t) w * (size_t) h * 4);
    if (!flipped) {
        free(pixels);
        return 0;
    }

    glPixelStorei(GL_PACK_ALIGNMENT, 1);
#ifdef CLOVE_ES
    /* A multisampled framebuffer cannot be read on ES: resolve the window's
     * one into the single-sample FBO SDL presents from (which the swap is
     * about to overwrite with the same resolve), and read that. */
    GLint readFbo = 0;
    glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &readFbo);
    bool resolve = moduleData.resolveFramebuffer != 0 && readFbo == moduleData.defaultFramebuffer;
    if (resolve) {
        int fw = w, fh = h;
        SDL_GetWindowSizeInPixels(moduleData.window, &fw, &fh);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, (GLuint) moduleData.resolveFramebuffer);
        glBlitFramebuffer(0, 0, fw, fh, 0, 0, fw, fh, GL_COLOR_BUFFER_BIT, GL_NEAREST);
        glBindFramebuffer(GL_READ_FRAMEBUFFER, (GLuint) moduleData.resolveFramebuffer);
    }
#endif
    glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
#ifdef CLOVE_ES
    if (resolve) {
        glBindFramebuffer(GL_FRAMEBUFFER, (GLuint) moduleData.defaultFramebuffer);
    }
#endif
    graphics_checkGLError("captureScreenshot");

    for (y = 0; y < h; y++)
        memcpy(flipped + (size_t) y * w * 4,
               pixels + (size_t) (h - 1 - y) * w * 4,
               (size_t) w * 4);

    ok = stbi_write_png(path, w, h, 4, flipped, w * 4);

    free(pixels);
    free(flipped);
    return ok != 0;
}

void graphics_shear(float kx, float ky) {
    matrixstack_shear_2d(kx, ky);
}
