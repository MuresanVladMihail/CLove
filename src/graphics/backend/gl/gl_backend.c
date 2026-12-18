/*
#   clove
#
#   Copyright (C) 2026 Muresan Vlad
#
#   This project is free software; you can redistribute it and/or modify it
#   under the terms of the MIT license. See LICENSE.md for details.
*/

/* CLove's OpenGL backend: the whole of it, one file for desktop GL 3.3 core
 * (through GLEW) and OpenGL ES 3.0 (CLOVE_ES: iOS through SDL's UIKit
 * framebuffer, no GLEW). docs/GRAPHICS_BACKEND.md binds it; backend.h is the
 * interface it fills, as the member clove_gfx_gl (section 10).
 *
 * THE GATE IS BIT-EXACT PARITY. Once shared code calls this file, the golden
 * images (tests/golden, Mesa llvmpipe) must stay identical to the bit. So
 * every function issues the GL calls master issues today, in master's order,
 * with master's state choices -- not merely equivalent ones -- and each
 * deliberate quirk is commented where it is kept. "master" below is
 * origin/master 0f1ac85c plus PR #67's mipmap order (claude/image-fixes);
 * "ios-port" is origin/claude/ios-port cd9a8d35, the CLOVE_ES source.
 *
 * Map of the sections (each opens with a SECTION line and closes with an END
 * SECTION line, so a section can be cut out and pasted back by script; the
 * work plan, gl-plan.md, gives each a worker and a line budget):
 *
 *   1  Declarations: the GL headers, constants, types, the global state and
 *      a prototype of every function, with its contract       (lead)
 *   2  Logging, GL errors, extensions, object lifetimes        (worker A)
 *   3  Device: init, the window and context, GL loading, the
 *      default state, shutdown, caps, vsync, resize            (worker A)
 *   4  The screen: the hidden window's probe and offscreen
 *      framebuffer (master's offscreen.c), iOS's UIKit FBO     (worker A)
 *   5  Frame: begin/end, read_pixels, device_projection, finish (worker A)
 *   6  Buffers and stream memory                               (worker B)
 *   7  Textures, samplers, mipmaps, the white texture, targets (worker B)
 *   8  State and clears                                        (worker C)
 *   9  Shaders, reflection, uniforms, draw                     (worker C)
 *  10  The clove_gfx_gl table                                  (lead)
 *
 * Every internal function is static and prototyped in section 1, so the
 * sections can come in any order and only section 1 is shared: it is
 * complete before the workers start, and only the lead changes it.
 *
 * Rules every section follows:
 *   - No GL state is cached or filtered (spec 12): render.c still saves and
 *     restores raw GL around its 3D pass, so every call issues its GL calls
 *     even when they look redundant. What a function needs bound, it binds.
 *   - Invariants every function keeps on return: the backend's vertex array
 *     gl.vao is bound, the active texture unit is GL_TEXTURE0, the unpack and
 *     pack alignments are 1, the framebuffer of gl.bound is bound for drawing.
 *   - A handle belongs to the context of the init() that made it
 *     (gl_owned(), section 2). After shutdown(), or for a handle of an
 *     earlier init, a free only releases the CPU struct: the GL names died
 *     with their context. Shutdown destroys only the backend's own objects
 *     (the white texture, stream chunks, the offscreen screen, the vertex
 *     array); the game's objects are the game's (as metal_backend.m does).
 *   - Every failure is logged with gl_log() and fails safely: NULL, false,
 *     nothing drawn. The backend never asserts.
 *   - Main thread only, as backend.h says.
 *   - Every struct field names the section that writes it; any other section
 *     only reads it.
 *   - Style (CI's station-07): clang-format, functions of at most 40 lines,
 *     no bare numbers but 0, 1 and 2 (GL enums are names, sizes are enums).
 */

#include <limits.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../../../include/utils.h"

/* ==== SECTION 1: declarations, shared by every section ======================================== */

/* Owned by the lead. A worker who needs a change here asks for it. */

/* The skeleton phase only: internal functions that no stub calls yet. The
 * lead removes this once every section is filled in (metal_backend.m did the
 * same in its stub phase). */
#if defined(__GNUC__) || defined(__clang__)
#pragma GCC diagnostic ignored "-Wunused-function"
#endif

/* ---- the GL headers ---------------------------------------------------------- */

/* Desktop: GLEW, vendored, loading GL 3.3 core (master's gl.h). iOS: EAGL's
 * ES 3.0 headers (ios-port's gl.h); Apple marks OpenGL ES deprecated, not
 * removed. Any other CLOVE_ES (Android, a WebGL 2 build): Khronos' ES 3.0
 * headers, which are also how tests/gfx_gl compiles this branch on Linux. */
#if defined(CLOVE_IOS)
#ifndef GLES_SILENCE_DEPRECATION
#define GLES_SILENCE_DEPRECATION 1
#endif
#include <OpenGLES/ES3/gl.h>
#include <OpenGLES/ES3/glext.h>
#elif defined(CLOVE_ES)
#include <GLES3/gl3.h>
#include <GLES2/gl2ext.h>
#else
#include "../../../3rdparty/glew/include/GL/glew.h"
#endif

#include <SDL3/SDL.h>

#include "../backend.h"

/* The member of the registry (docs 3), defined in section 10. backend.c
 * names it under CLOVE_GFX_GL; tests/gfx_gl calls it directly. */
extern const clove_gfx_backend clove_gfx_gl;

/* ---- what differs between GL 3.3 core and ES 3.0 ------------------------------- */

/* ES 3.0 has no glClearDepth (double) and GL 3.3 no glClearDepthf. */
#ifdef CLOVE_ES
#define GLB_CLEAR_DEPTH(d) glClearDepthf(d)
#else
#define GLB_CLEAR_DEPTH(d) glClearDepth((GLclampd)(d))
#endif

/* Anisotropy is EXT_texture_filter_anisotropic on both (master passes the
 * core 4.6 name, which has the same value). */
#ifndef GL_TEXTURE_MAX_ANISOTROPY
#define GL_TEXTURE_MAX_ANISOTROPY GL_TEXTURE_MAX_ANISOTROPY_EXT
#endif

/* SDL3 may lack the flag's name on some SDKs (master's graphics.c:30). */
#ifndef SDL_GL_CONTEXT_FORWARD_COMPATIBLE_FLAG
#define SDL_GL_CONTEXT_FORWARD_COMPATIBLE_FLAG 0x0002
#endif

/* ---- constants ------------------------------------------------------------------ */

/* The context asked for: GL 3.3 core, forward compatible; or ES 3.0. */
enum { GLB_WANT_MAJOR = 3, GLB_WANT_MINOR_CORE = 3, GLB_WANT_MINOR_ES = 0 };

/* The window's pixel format, as master's graphics_setGLAttributes() asks it
 * (graphics.c:320-337): 8 bits a channel, 32 a pixel, stencil 8, depth 16. */
enum { GLB_COLOR_BITS = 8, GLB_PIXEL_BITS = 32, GLB_STENCIL_BITS = 8, GLB_DEPTH_BITS = 16 };

/* Bytes in an RGBA8 pixel; floats in a column-major mat2. */
enum { GLB_RGBA_BYTES = 4, GLB_MAT2_FLOATS = 4 };

/* Stream memory (section 6): the size of a chunk, unless one allocation
 * needs more; chunks kept per kind. */
enum { GLB_STREAM_CHUNK = 1 << 20, GLB_STREAM_MAX_CHUNKS = 8 };

/* The per-draw built-ins of a LOVE_2D shader, as master's
 * graphics_Shader_activate() sets them, in that order (shader.c:306-323).
 * Section 9 looks each up by name with glGetUniformLocation. */
typedef enum {
    GLB_BUILTIN_TEX,          /* "tex" (DEFAULT_SAMPLER), glUniform1i 0 */
    GLB_BUILTIN_PROJECTION,   /* glUniformMatrix4fv */
    GLB_BUILTIN_VIEW,         /* glUniformMatrix4fv */
    GLB_BUILTIN_MODEL,        /* glUniformMatrix4fv */
    GLB_BUILTIN_TEXTURE_RECT, /* glUniformMatrix2fv from the vec4 */
    GLB_BUILTIN_COLOR,        /* glUniform4fv */
    GLB_BUILTIN_SIZE,         /* glUniform2fv */
    GLB_BUILTIN_COUNT
} gl_builtin;

/* ---- types ----------------------------------------------------------------------- */

struct clove_gfx_buffer {
    GLuint id;      /* section 6 */
    GLenum target;  /* GL_ARRAY_BUFFER or GL_ELEMENT_ARRAY_BUFFER (section 6) */
    GLenum usage;   /* GL_STATIC_DRAW, GL_DYNAMIC_DRAW or GL_STREAM_DRAW (section 6) */
    size_t size;    /* bytes of storage (section 6) */
    uint32_t epoch; /* gl.epoch when made (section 6) */
    /* A stream chunk (section 6): its CPU copy, bytes handed out since its
     * last upload, and whether a draw has to upload them first. */
    unsigned char *staging;
    size_t used;
    bool pending;
};

struct clove_gfx_texture {
    GLuint id; /* section 7 */
    int width; /* level 0 (section 7) */
    int height;
    clove_gfx_format format;   /* section 7 */
    bool render_target;        /* section 7 */
    clove_gfx_sampler sampler; /* the last texture_sampler(), or the defaults (section 7) */
    uint32_t epoch;            /* section 7 */
};

struct clove_gfx_target {
    GLuint fbo;               /* section 7 */
    GLuint depth;             /* a DEPTH_COMPONENT24 renderbuffer, or 0 (section 7) */
    clove_gfx_texture *color; /* not owned (section 7) */
    int width;                /* the colour texture's size (section 7) */
    int height;
    uint32_t epoch; /* section 7 */
};

struct clove_gfx_shader {
    GLuint program;             /* section 9 */
    clove_gfx_shader_kind kind; /* section 9 */
    /* The reflection handed out (sorted by strcmp) and, parallel to it, the
     * location of element 0 of each; names are owned here (section 9). */
    clove_gfx_uniform *uniforms;
    GLint *locations;
    int count;
    GLint builtins[GLB_BUILTIN_COUNT]; /* -1 where absent; LOVE_2D only (section 9) */
    /* Extra sampler slots 1..slot_count: what shader_texture() set, NULL for
     * the white texture (section 9). */
    clove_gfx_texture *slots[CLOVE_GFX_MAX_TEXTURE_SLOTS];
    int slot_count;
    uint32_t epoch; /* section 9 */
};

/* The hidden window's offscreen screen (master's offscreen.c), section 4. */
typedef struct {
    GLuint fbo; /* what is drawn into; 0 when the screen is not offscreen */
    GLuint color;
    GLuint depth_stencil;
    GLuint resolve_fbo; /* the single-sampled copy, only when samples > 0 */
    GLuint resolve_color;
    int width;
    int height;
    int samples;
} gl_offscreen;

/* Stream memory of one kind (section 6). */
typedef struct {
    clove_gfx_buffer *chunks[GLB_STREAM_MAX_CHUNKS];
    int count;
    int current;
} gl_stream;

/* ---- the global state ------------------------------------------------------------ */

typedef struct {
    bool up;               /* from a successful init() to shutdown() (section 3) */
    uint32_t epoch;        /* bumped by every init(), never 0 when up (section 3) */
    SDL_Window *window;    /* section 3 */
    SDL_GLContext context; /* section 3 */
    uint32_t flags;        /* clove_gfx_init_desc.flags (section 3) */
    int swap_interval;     /* what set_vsync() asked for (section 3) */
    GLuint vao;            /* the one vertex array, always bound (section 3) */
    int screen_width;      /* the screen in pixels: init's, then resize()'s (sections 3, 4) */
    int screen_height;
    /* The window's framebuffer: 0, or SDL's UIKit FBO on iOS, and its MSAA
     * resolve FBO there (0 without MSAA, always 0 on desktop). Section 3. */
    GLuint window_fbo;
    GLuint window_resolve_fbo;
    gl_offscreen offscreen;   /* section 4 */
    clove_gfx_target *bound;  /* set_target's, NULL = the screen (section 7) */
    clove_gfx_caps caps;      /* section 3 */
    bool anisotropy;          /* the extension is there (section 3) */
    clove_gfx_texture *white; /* 1x1 opaque white (section 7) */
    gl_stream stream[2];      /* by clove_gfx_buffer_kind (section 6) */
    clove_gfx_shader *shader; /* shader_use's (section 9) */
    /* Between begin_frame() and end_frame(): section 5 sets and clears it,
     * stream_alloc() (section 6) answers NULL outside a frame. */
    bool in_frame;
} gl_globals;

static gl_globals gl;

/* ---- section 2: logging, errors, extensions, lifetimes ---------------------------- */

/* One line to stderr, prefixed "gl: ", newline added. */
static void gl_log(const char *fmt, ...)
#if defined(__GNUC__) || defined(__clang__)
    __attribute__((format(printf, 1, 2)))
#endif
    ;
/* CLOVE_GL_DEBUG=1 (ios-port's switch): gl_check() reports GL errors. */
static bool gl_debug(void);
/* Under CLOVE_GL_DEBUG=1, logs every pending GL error with `where`. Off, it
 * calls nothing (a glGetError per call can stall a GL pipeline). */
static void gl_check(const char *where);
/* Drops every pending GL error (master does after init, graphics.c:293). */
static void gl_clear_errors(void);
/* Whether the context lists the extension, through glGetStringi on both GL
 * and ES (core profiles have no single GL_EXTENSIONS string). Master asks
 * GLEW (gltools.c:117); for an extension the context lists, the answer is
 * the same. */
static bool gl_has_extension(const char *name);
/* Whether a handle made at `epoch` may still call GL: the backend is up and
 * the handle is of this init(). */
static bool gl_owned(uint32_t epoch);
/* The skeleton's stub: logs "gl: not implemented: <what>". Gone once every
 * section is filled in. */
static void gl_not_implemented(const char *what);

/* ---- the 34 table functions -------------------------------------------------------- */
/* Each is the backend.h entry of the same name, with that contract; the table
 * clove_gfx_gl in section 10 points at them. The section is named. */

/* Section 3 */
static bool gl_api_init(const clove_gfx_init_desc *desc, struct SDL_Window **window);
static void gl_api_shutdown(void);
static void gl_api_caps(clove_gfx_caps *out);
static void gl_api_resize(int width, int height, int pixel_width, int pixel_height);
static void gl_api_set_vsync(int interval);

/* Section 5 */
static void gl_api_begin_frame(void);
static void gl_api_end_frame(clove_gfx_frame_end how);
static bool gl_api_read_pixels(clove_gfx_target *target, const clove_gfx_rect *rect,
                               unsigned char *rgba);
static void gl_api_device_projection(const float projection[CLOVE_GFX_MAT4_FLOATS],
                                     const clove_gfx_target *target,
                                     float out[CLOVE_GFX_MAT4_FLOATS]);
static void gl_api_finish(void);

/* Section 6 */
static clove_gfx_buffer *gl_api_buffer_new(clove_gfx_buffer_kind kind, clove_gfx_usage usage,
                                           size_t size, const void *data);
static void gl_api_buffer_write(clove_gfx_buffer *buffer, size_t offset, const void *data,
                                size_t size, uint32_t flags);
static void gl_api_buffer_free(clove_gfx_buffer *buffer);
static void *gl_api_stream_alloc(clove_gfx_buffer_kind kind, size_t size, clove_gfx_buffer **buffer,
                                 size_t *offset);

/* Section 7 */
static clove_gfx_texture *gl_api_texture_new(const clove_gfx_texture_desc *desc);
static void gl_api_texture_write(clove_gfx_texture *texture, const clove_gfx_rect *rect,
                                 const void *pixels);
static void gl_api_texture_mipmaps(clove_gfx_texture *texture);
static void gl_api_texture_sampler(clove_gfx_texture *texture, const clove_gfx_sampler *sampler);
static void gl_api_texture_free(clove_gfx_texture *texture);
static clove_gfx_target *gl_api_target_new(clove_gfx_texture *color, bool depth);
static void gl_api_target_free(clove_gfx_target *target);
static void gl_api_set_target(clove_gfx_target *target);

/* Section 8 */
static void gl_api_clear(uint32_t flags, const float rgba[CLOVE_GFX_VEC4_FLOATS], float depth);
static void gl_api_viewport(const clove_gfx_rect *rect);
static void gl_api_scissor(const clove_gfx_rect *rect);
static void gl_api_blend(clove_gfx_blend mode);
static void gl_api_color_mask(bool r, bool g, bool b, bool a);
static void gl_api_depth(bool test, bool write, clove_gfx_compare compare);

/* Section 9 */
static clove_gfx_shader *gl_api_shader_new(const clove_gfx_shader_desc *desc,
                                           clove_gfx_reflection *reflection,
                                           clove_gfx_shader_result *result);
static void gl_api_shader_free(clove_gfx_shader *shader);
static void gl_api_shader_use(clove_gfx_shader *shader);
static void gl_api_shader_uniform(clove_gfx_shader *shader, int index, int first, int count,
                                  const void *data);
static void gl_api_shader_texture(clove_gfx_shader *shader, int slot, clove_gfx_texture *texture);
static void gl_api_draw(const clove_gfx_draw *draw);

/* ---- section 3: device internals ---------------------------------------------------- */

/* SDL's GL attributes, all before SDL_CreateWindow (master's comment,
 * graphics.c:313-319): ES 3.0 or 3.3 core forward-compatible, MSAA buffers
 * only when samples > 0, and the pixel format of the constants above. */
static void gl_set_attributes(int samples);
/* Makes the window and its context with these samples, SDL_WINDOW_OPENGL
 * plus the desc's flags (HIDDEN -> SDL_WINDOW_HIDDEN, RESIZABLE,
 * FULLSCREEN, BORDERLESS, HIGH_DENSITY -> SDL_WINDOW_HIGH_PIXEL_DENSITY).
 * On failure destroys what it made and returns false. init() tries
 * desc->msaa_samples, then 0, as master does (graphics.c:374-405). */
static bool gl_create_window(const clove_gfx_init_desc *desc, int samples);
/* Desktop: master's graphics_loadGL() (glewExperimental, glewContextInit,
 * GLEW_VERSION_3_3 or fail; graphics.c:231-258). ES: nothing to load. */
static bool gl_load(void);
/* The state shared code expects (backend.h init, spec 5.14), as master's
 * graphics_setDefaultState() issues it (graphics.c:261-274), INCLUDING the
 * initial-blend quirk: ALPHA through glBlendFuncSeparate and glBlendEquation,
 * then glBlendFunc(SRC_ALPHA, ONE_MINUS_SRC_ALPHA) over it. Then the
 * scissor test off, the screen bound and the viewport the whole screen. */
static void gl_default_state(void);
/* Fills gl.caps (and gl.anisotropy) from the context; see gl_api_caps. */
static void gl_query_caps(void);

/* ---- section 4: the screen ----------------------------------------------------------- */

/* Master's graphics_initHiddenScreen() (graphics.c:212-229) for a hidden
 * run: GL_SAMPLES of the window; the window's own framebuffer when it keeps
 * what is drawn (the two-colour probe, graphics.c:132-183; never on Windows,
 * never with CLOVE_GFX_WINDOW_OFFSCREEN), else an offscreen framebuffer of
 * those samples, else of none. Prints master's line "Hidden window
 * (CLOVE_HIDDEN): frames drawn ..." (tests/run_3d.sh greps it). The probe
 * leaves the clear colour (0, 0, 0, 0) and the framebuffer cleared to it, as
 * master's does with its background colour, which is zero at that point.
 * False only when neither screen could be made. */
static bool gl_screen_init_hidden(void);
/* The framebuffer that is the screen for drawing: the offscreen one, or
 * gl.window_fbo (0 on desktop, SDL's on iOS). */
static GLuint gl_screen_draw_fbo(void);
/* The framebuffer to read the screen from, resolved first where it has to
 * be: the offscreen one's single-sampled copy after a blit with the scissor
 * off and a full mask, put back after (offscreen.c:145-190); on iOS with
 * MSAA, SDL's resolve FBO after a blit (ios-port graphics.c:1128-1142);
 * otherwise the draw FBO (glReadPixels resolves a window's itself). */
static GLuint gl_screen_read_fbo(void);
/* The offscreen screen follows resize(): new storage, contents undefined
 * (offscreen.c:129-139). Nothing without an offscreen screen. */
static void gl_offscreen_resize(int width, int height);
/* Deletes the offscreen screen's objects, if any (offscreen.c:85-95). */
static void gl_offscreen_free(void);

/* ---- section 6: buffers ----------------------------------------------------------------- */

/* Uploads a stream chunk's pending bytes before a draw reads it: one
 * glBufferData(target, used, staging, GL_STREAM_DRAW), orphaning the old
 * storage, as geometry.c:112-114 uploads every shape. Nothing for a buffer
 * that is not a stream chunk or has nothing pending. Section 9 calls it for
 * the draw's vertex and index buffers before binding them. */
static void gl_stream_flush(clove_gfx_buffer *buffer);
/* end_frame(): every chunk starts empty again. */
static void gl_stream_rewind(void);
/* shutdown(): the chunks are the backend's own objects. */
static void gl_stream_free_all(void);

/* ---- section 7: textures and targets ----------------------------------------------------- */

/* Binds `texture` (the white texture for NULL) to GL_TEXTURE_2D of the
 * active unit. Section 9 binds slot n through it after glActiveTexture. */
static void gl_texture_bind(clove_gfx_texture *texture);
/* Makes and frees gl.white, 1x1 RGBA (255, 255, 255, 255). */
static bool gl_white_init(void);
static void gl_white_free(void);
/* The framebuffer of a target, gl_screen_draw_fbo() for the screen. */
static GLuint gl_target_fbo(const clove_gfx_target *target);
/* A target's size in pixels; for the screen gl.screen_width x height. The
 * scissor, viewport and readback flips (sections 5 and 8) use the height. */
static void gl_target_size(const clove_gfx_target *target, int *width, int *height);

/* ---- section 8: state ---------------------------------------------------------------------- */

/* A top-left rectangle of the bound target as GL takes it: for the screen
 * y = H - y_top - h (H = gl_target_size's height), for a canvas unchanged
 * (FBO row 0 is canvas row 0). Spec 5.1's table. */
static void gl_flip_rect(const clove_gfx_target *target, const clove_gfx_rect *in,
                         clove_gfx_rect *out);

/* ---- section 9: shaders and draws ------------------------------------------------------------ */

/* Points attributes 0, 1 and 2 at the bound GL_ARRAY_BUFFER from `offset`
 * for the layout (spec 5.4): 2D float2 pos @0, float2 uv @8, float4 colour
 * @16, stride 32; 3D float3 @0, float2 @12, float4 @20, stride 36. Floats,
 * never normalised, each array enabled (graphics.c:506-511). */
static void gl_draw_attributes(clove_gfx_layout layout, size_t offset);
/* A LOVE_2D draw's built-ins, in master's order (shader.c:306-323):
 * tex = 0, projection, view, model, textureRect as a column-major mat2
 * {x, y, w, h} (exactly the vec4's floats), color, size. */
static void gl_set_builtins(const clove_gfx_shader *shader, const clove_gfx_builtins *b);
/* Binds every extra sampler slot (1..slot_count) of the shader in use, the
 * white texture where nothing is set (spec 5.14), then slot 0 = the draw's
 * texture, and leaves GL_TEXTURE0 active. */
static void gl_bind_slots(const clove_gfx_shader *shader, clove_gfx_texture *texture);
/* texture_free() (section 7) calls it before it frees `texture`: every
 * shader slot that holds it is cleared and samples the white texture from
 * then on, as the Metal backend does (docs 5.14), so no slot ever points at
 * a freed texture. Section 9. */
static void gl_shader_forget_texture(const clove_gfx_texture *texture);

/* ==== END SECTION 1 =========================================================================== */

/* ==== SECTION 2: logging, errors, extensions, lifetimes (worker A) ==============================
 */

static void gl_log(const char *fmt, ...) {
    va_list args;
    va_start(args, fmt);
    fputs("gl: ", stderr);
    vfprintf(stderr, fmt, args);
    fputc('\n', stderr);
    va_end(args);
}

static bool gl_debug(void) {
    const char *debug = SDL_getenv("CLOVE_GL_DEBUG");
    return debug && debug[0] && strcmp(debug, "0") != 0;
}

static void gl_check(const char *where) {
    if (!gl_debug()) {
        return;
    }
    for (GLenum err = glGetError(); err != GL_NO_ERROR; err = glGetError()) {
        gl_log("GL error 0x%X in %s", (unsigned)err, where);
    }
}

static void gl_clear_errors(void) {
    while (glGetError() != GL_NO_ERROR) {
    }
}

static bool gl_has_extension(const char *name) {
    GLint count = 0;
    glGetIntegerv(GL_NUM_EXTENSIONS, &count);
    for (GLint i = 0; i < count; i++) {
        const char *ext = (const char *)glGetStringi(GL_EXTENSIONS, (GLuint)i);
        if (ext && strcmp(ext, name) == 0) {
            return true;
        }
    }
    return false;
}

static bool gl_owned(uint32_t epoch) { return gl.up && epoch == gl.epoch; }

static void gl_not_implemented(const char *what) { gl_log("not implemented: %s", what); }

/* ==== END SECTION 2 =========================================================================== */

/* ==== SECTION 3: device (worker A) ============================================================ */

/* Skeleton: every function fails safely. Reproduces graphics.c:244-437
 * (and ios-port's graphics.c:172-264 under CLOVE_ES); see gl-plan.md. */

static void gl_set_attributes(int samples) { (void)samples; }

static bool gl_create_window(const clove_gfx_init_desc *desc, int samples) {
    (void)desc;
    (void)samples;
    return false;
}

static bool gl_load(void) { return false; }

static void gl_default_state(void) {}

static void gl_query_caps(void) { memset(&gl.caps, 0, sizeof gl.caps); }

/* Must not leave a window behind on failure (backend.h). */
static bool gl_api_init(const clove_gfx_init_desc *desc, struct SDL_Window **window) {
    (void)desc;
    if (window) {
        *window = NULL;
    }
    gl_not_implemented("init");
    return false;
}

static void gl_api_shutdown(void) { memset(&gl, 0, sizeof gl); }

/* name "gl"; GL_VERSION, GL_SHADING_LANGUAGE_VERSION, GL_VENDOR,
 * GL_RENDERER; GL_MAX_TEXTURE_SIZE; max_texture_slots =
 * min(GL_MAX_COMBINED_TEXTURE_IMAGE_UNITS, 16); max_anisotropy; screen
 * samples; flags (gl-plan.md: caps). Zeros while the backend is down. */
static void gl_api_caps(clove_gfx_caps *out) {
    memset(out, 0, sizeof *out);
    out->name = "gl";
}

static void gl_api_resize(int width, int height, int pixel_width, int pixel_height) {
    (void)width;
    (void)height;
    (void)pixel_width;
    (void)pixel_height;
    gl_not_implemented("resize");
}

static void gl_api_set_vsync(int interval) {
    (void)interval;
    gl_not_implemented("set_vsync");
}

/* ==== END SECTION 3 =========================================================================== */

/* ==== SECTION 4: the screen (worker A) ======================================================== */

/* Skeleton. Reproduces graphics.c:98-229 and offscreen.c whole. */

static bool gl_screen_init_hidden(void) { return false; }

static GLuint gl_screen_draw_fbo(void) {
    return gl.offscreen.fbo ? gl.offscreen.fbo : gl.window_fbo;
}

static GLuint gl_screen_read_fbo(void) { return gl_screen_draw_fbo(); }

static void gl_offscreen_resize(int width, int height) {
    (void)width;
    (void)height;
}

static void gl_offscreen_free(void) {}

/* ==== END SECTION 4 =========================================================================== */

/* ==== SECTION 5: frame and readback (worker A) ================================================ */

/* Skeleton. Reproduces graphics.c:458-488 (the swap) and 1031-1057 (the
 * readback, flipped rows), and backend.h's device_projection. */

static void gl_api_begin_frame(void) {}

static void gl_api_end_frame(clove_gfx_frame_end how) {
    (void)how;
    gl_not_implemented("end_frame");
}

static bool gl_api_read_pixels(clove_gfx_target *target, const clove_gfx_rect *rect,
                               unsigned char *rgba) {
    (void)target;
    (void)rect;
    (void)rgba;
    gl_not_implemented("read_pixels");
    return false;
}

/* GL: a canvas gets row 1 negated (elements 1, 5, 9 and 13), exactly
 * master's ortho(0, w, 0, h) (canvas.c:81); the screen, the hidden
 * offscreen one included, is copied unchanged. Complete: it needs no GL. */
static void gl_api_device_projection(const float projection[CLOVE_GFX_MAT4_FLOATS],
                                     const clove_gfx_target *target,
                                     float out[CLOVE_GFX_MAT4_FLOATS]) {
    enum { ROW_STRIDE = 4 };
    memcpy(out, projection, sizeof(float[CLOVE_GFX_MAT4_FLOATS]));
    if (target == CLOVE_GFX_SCREEN) {
        return;
    }
    for (int i = 1; i < CLOVE_GFX_MAT4_FLOATS; i += ROW_STRIDE) {
        out[i] = -projection[i];
    }
}

static void gl_api_finish(void) { gl_not_implemented("finish"); }

/* ==== END SECTION 5 =========================================================================== */

/* ==== SECTION 6: buffers and stream memory (worker B) ========================================= */

/* Skeleton. Reproduces batch.c, mesh.c and geometry.c's buffer calls. */

static clove_gfx_buffer *gl_api_buffer_new(clove_gfx_buffer_kind kind, clove_gfx_usage usage,
                                           size_t size, const void *data) {
    (void)kind;
    (void)usage;
    (void)size;
    (void)data;
    gl_not_implemented("buffer_new");
    return NULL;
}

static void gl_api_buffer_write(clove_gfx_buffer *buffer, size_t offset, const void *data,
                                size_t size, uint32_t flags) {
    (void)buffer;
    (void)offset;
    (void)data;
    (void)size;
    (void)flags;
    gl_not_implemented("buffer_write");
}

static void gl_api_buffer_free(clove_gfx_buffer *buffer) {
    if (buffer) {
        free(buffer->staging);
        free(buffer);
    }
}

static void *gl_api_stream_alloc(clove_gfx_buffer_kind kind, size_t size, clove_gfx_buffer **buffer,
                                 size_t *offset) {
    (void)kind;
    (void)size;
    *buffer = NULL;
    *offset = 0;
    gl_not_implemented("stream_alloc");
    return NULL;
}

static void gl_stream_flush(clove_gfx_buffer *buffer) { (void)buffer; }

static void gl_stream_rewind(void) {}

static void gl_stream_free_all(void) {}

/* ==== END SECTION 6 =========================================================================== */

/* ==== SECTION 7: textures, samplers, targets (worker B) ======================================= */

/* Skeleton. Reproduces image.c's uploads, gltools.c (PR #67's order),
 * font.c's pages and canvas.c. */

static clove_gfx_texture *gl_api_texture_new(const clove_gfx_texture_desc *desc) {
    (void)desc;
    gl_not_implemented("texture_new");
    return NULL;
}

static void gl_api_texture_write(clove_gfx_texture *texture, const clove_gfx_rect *rect,
                                 const void *pixels) {
    (void)texture;
    (void)rect;
    (void)pixels;
    gl_not_implemented("texture_write");
}

static void gl_api_texture_mipmaps(clove_gfx_texture *texture) {
    (void)texture;
    gl_not_implemented("texture_mipmaps");
}

static void gl_api_texture_sampler(clove_gfx_texture *texture, const clove_gfx_sampler *sampler) {
    (void)texture;
    (void)sampler;
    gl_not_implemented("texture_sampler");
}

static void gl_api_texture_free(clove_gfx_texture *texture) { free(texture); }

static clove_gfx_target *gl_api_target_new(clove_gfx_texture *color, bool depth) {
    (void)color;
    (void)depth;
    gl_not_implemented("target_new");
    return NULL;
}

static void gl_api_target_free(clove_gfx_target *target) { free(target); }

static void gl_api_set_target(clove_gfx_target *target) {
    (void)target;
    gl_not_implemented("set_target");
}

static void gl_texture_bind(clove_gfx_texture *texture) { (void)texture; }

static bool gl_white_init(void) { return false; }

static void gl_white_free(void) {}

static GLuint gl_target_fbo(const clove_gfx_target *target) {
    return target ? target->fbo : gl_screen_draw_fbo();
}

static void gl_target_size(const clove_gfx_target *target, int *width, int *height) {
    *width = target ? target->width : gl.screen_width;
    *height = target ? target->height : gl.screen_height;
}

/* ==== END SECTION 7 =========================================================================== */

/* ==== SECTION 8: state and clears (worker C) ================================================== */

/* Skeleton. Reproduces graphics.c:454-456 (glClear), 887-970 (mask, blend,
 * scissor) and render.c:397-400 (depth). */

static void gl_api_clear(uint32_t flags, const float rgba[CLOVE_GFX_VEC4_FLOATS], float depth) {
    (void)flags;
    (void)rgba;
    (void)depth;
    gl_not_implemented("clear");
}

static void gl_api_viewport(const clove_gfx_rect *rect) {
    (void)rect;
    gl_not_implemented("viewport");
}

static void gl_api_scissor(const clove_gfx_rect *rect) {
    (void)rect;
    gl_not_implemented("scissor");
}

static void gl_api_blend(clove_gfx_blend mode) {
    (void)mode;
    gl_not_implemented("blend");
}

static void gl_api_color_mask(bool r, bool g, bool b, bool a) {
    (void)r;
    (void)g;
    (void)b;
    (void)a;
    gl_not_implemented("color_mask");
}

static void gl_api_depth(bool test, bool write, clove_gfx_compare compare) {
    (void)test;
    (void)write;
    (void)compare;
    gl_not_implemented("depth");
}

static void gl_flip_rect(const clove_gfx_target *target, const clove_gfx_rect *in,
                         clove_gfx_rect *out) {
    int width = 0;
    int height = 0;
    gl_target_size(target, &width, &height);
    *out = *in;
    if (target == CLOVE_GFX_SCREEN) {
        out->y = height - in->y - in->h;
    }
}

/* ==== END SECTION 8 =========================================================================== */

/* ==== SECTION 9: shaders, uniforms, draw (worker C) =========================================== */

/* Skeleton. Reproduces shader.c whole, list_shaders.h's wrapping (and
 * ios-port's ES preamble and gl_PointSize), graphics.c:491-565 (the draw)
 * and geometry.c:118-121 (the line width). */

static clove_gfx_shader *gl_api_shader_new(const clove_gfx_shader_desc *desc,
                                           clove_gfx_reflection *reflection,
                                           clove_gfx_shader_result *result) {
    (void)desc;
    if (reflection) {
        memset(reflection, 0, sizeof *reflection);
    }
    if (result) {
        memset(result, 0, sizeof *result);
        result->status = CLOVE_GFX_SHADER_LINK_ERROR;
    }
    gl_not_implemented("shader_new");
    return NULL;
}

static void gl_api_shader_free(clove_gfx_shader *shader) { free(shader); }

static void gl_api_shader_use(clove_gfx_shader *shader) { gl.shader = shader; }

static void gl_api_shader_uniform(clove_gfx_shader *shader, int index, int first, int count,
                                  const void *data) {
    (void)shader;
    (void)index;
    (void)first;
    (void)count;
    (void)data;
    gl_not_implemented("shader_uniform");
}

static void gl_api_shader_texture(clove_gfx_shader *shader, int slot, clove_gfx_texture *texture) {
    (void)shader;
    (void)slot;
    (void)texture;
    gl_not_implemented("shader_texture");
}

static void gl_api_draw(const clove_gfx_draw *draw) {
    (void)draw;
    gl_not_implemented("draw");
}

static void gl_draw_attributes(clove_gfx_layout layout, size_t offset) {
    (void)layout;
    (void)offset;
}

static void gl_set_builtins(const clove_gfx_shader *shader, const clove_gfx_builtins *b) {
    (void)shader;
    (void)b;
}

static void gl_bind_slots(const clove_gfx_shader *shader, clove_gfx_texture *texture) {
    (void)shader;
    (void)texture;
}

/* ==== END SECTION 9 =========================================================================== */

/* ==== SECTION 10: the clove_gfx_gl table ====================================================== */

const clove_gfx_backend clove_gfx_gl = {
    .name = "gl",
    .init = gl_api_init,
    .shutdown = gl_api_shutdown,
    .caps = gl_api_caps,
    .resize = gl_api_resize,
    .set_vsync = gl_api_set_vsync,
    .begin_frame = gl_api_begin_frame,
    .end_frame = gl_api_end_frame,
    .read_pixels = gl_api_read_pixels,
    .device_projection = gl_api_device_projection,
    .finish = gl_api_finish,
    .buffer_new = gl_api_buffer_new,
    .buffer_write = gl_api_buffer_write,
    .buffer_free = gl_api_buffer_free,
    .stream_alloc = gl_api_stream_alloc,
    .texture_new = gl_api_texture_new,
    .texture_write = gl_api_texture_write,
    .texture_mipmaps = gl_api_texture_mipmaps,
    .texture_sampler = gl_api_texture_sampler,
    .texture_free = gl_api_texture_free,
    .target_new = gl_api_target_new,
    .target_free = gl_api_target_free,
    .set_target = gl_api_set_target,
    .clear = gl_api_clear,
    .viewport = gl_api_viewport,
    .scissor = gl_api_scissor,
    .blend = gl_api_blend,
    .color_mask = gl_api_color_mask,
    .depth = gl_api_depth,
    .shader_new = gl_api_shader_new,
    .shader_free = gl_api_shader_free,
    .shader_use = gl_api_shader_use,
    .shader_uniform = gl_api_shader_uniform,
    .shader_texture = gl_api_shader_texture,
    .draw = gl_api_draw,
};

/* ==== END SECTION 10 ========================================================================== */
