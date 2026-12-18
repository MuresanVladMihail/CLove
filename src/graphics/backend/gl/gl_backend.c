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

/* At most this many GL error flags are read in one go: an implementation
 * keeps a few at most (ios-port's graphics_checkGLError() stops at 8), and a
 * lost context could otherwise keep the loop going for ever. */
enum { GLB_MAX_ERROR_FLAGS = 16 };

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
    for (int i = 0; i < GLB_MAX_ERROR_FLAGS; i++) {
        GLenum err = glGetError();
        if (err == GL_NO_ERROR) {
            return;
        }
        gl_log("GL error 0x%04X in %s", (unsigned)err, where);
    }
}

/* Master loops until GL_NO_ERROR (graphics.c:293-294); the bound only
 * matters for a context that never stops reporting one. */
static void gl_clear_errors(void) {
    for (int i = 0; i < GLB_MAX_ERROR_FLAGS && glGetError() != GL_NO_ERROR; i++) {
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

/* Master's window and context code (graphics.c:244-437; ios-port's
 * :172-264 under CLOVE_ES), in master's order. Shared code keeps SDL_Init
 * and SDL_Quit, the window's position, the "OpenGL version:" lines (from
 * caps), the .app warning and a hidden run's pacing. The helpers without a
 * prototype in section 1 are this section's own. */

/* The context version and profile (graphics.c:321-324; ios-port :255-258). */
#ifdef CLOVE_ES
#define GLB_WANT_MINOR GLB_WANT_MINOR_ES
#define GLB_PROFILE SDL_GL_CONTEXT_PROFILE_ES
#define GLB_CONTEXT_FLAGS 0
#else
#define GLB_WANT_MINOR GLB_WANT_MINOR_CORE
#define GLB_PROFILE SDL_GL_CONTEXT_PROFILE_CORE
#define GLB_CONTEXT_FLAGS SDL_GL_CONTEXT_FORWARD_COMPATIBLE_FLAG
#endif

/* The extension behind CLOVE_GFX_CAP_ANISOTROPY and the sampler's
 * GL_TEXTURE_MAX_ANISOTROPY (#67 gltools.c:56-65, ios-port :21-45). */
static const char GLB_ANISOTROPY_EXTENSION[] = "GL_EXT_texture_filter_anisotropic";

/* A window's title when the desc has none (master's default, graphics.c:372). */
static const char GLB_DEFAULT_TITLE[] = "CLove: Untitled window";

typedef struct {
    SDL_GLAttr attr;
    int value;
} gl_attribute;

/* Every attribute before SDL_CreateWindow, in master's order. SDL fails one
 * only without video, which init() has checked; master ignores the result,
 * this logs it. */
static void gl_set_attributes(int samples) {
    const gl_attribute list[] = {
        {SDL_GL_CONTEXT_MAJOR_VERSION, GLB_WANT_MAJOR},
        {SDL_GL_CONTEXT_MINOR_VERSION, GLB_WANT_MINOR},
        {SDL_GL_CONTEXT_PROFILE_MASK, GLB_PROFILE},
        {SDL_GL_CONTEXT_FLAGS, GLB_CONTEXT_FLAGS},
        {SDL_GL_MULTISAMPLEBUFFERS, samples > 0 ? 1 : 0},
        {SDL_GL_MULTISAMPLESAMPLES, samples},
        {SDL_GL_DOUBLEBUFFER, 1},
        {SDL_GL_RED_SIZE, GLB_COLOR_BITS},
        {SDL_GL_GREEN_SIZE, GLB_COLOR_BITS},
        {SDL_GL_BLUE_SIZE, GLB_COLOR_BITS},
        {SDL_GL_ALPHA_SIZE, GLB_COLOR_BITS},
        {SDL_GL_BUFFER_SIZE, GLB_PIXEL_BITS},
        {SDL_GL_STENCIL_SIZE, GLB_STENCIL_BITS},
        {SDL_GL_DEPTH_SIZE, GLB_DEPTH_BITS},
    };
    for (size_t i = 0; i < sizeof list / sizeof list[0]; i++) {
        if (!SDL_GL_SetAttribute(list[i].attr, list[i].value)) {
            gl_log("SDL_GL_SetAttribute(%d, %d): %s", (int)list[i].attr, list[i].value,
                   SDL_GetError());
        }
    }
}

/* SDL_WINDOW_OPENGL and the desc's flags (master's graphics_setWindowFlags(),
 * graphics.c:344-352; ios-port's fullscreen, borderless and high density,
 * :318-322, now chosen by shared code). */
static SDL_WindowFlags gl_window_flags(uint32_t flags) {
    static const struct {
        uint32_t ours;
        SDL_WindowFlags sdl;
    } MAP[] = {
        {CLOVE_GFX_WINDOW_HIDDEN, SDL_WINDOW_HIDDEN},
        {CLOVE_GFX_WINDOW_RESIZABLE, SDL_WINDOW_RESIZABLE},
        {CLOVE_GFX_WINDOW_FULLSCREEN, SDL_WINDOW_FULLSCREEN},
        {CLOVE_GFX_WINDOW_BORDERLESS, SDL_WINDOW_BORDERLESS},
        {CLOVE_GFX_WINDOW_HIGH_DENSITY, SDL_WINDOW_HIGH_PIXEL_DENSITY},
    };
    SDL_WindowFlags out = SDL_WINDOW_OPENGL;
    for (size_t i = 0; i < sizeof MAP / sizeof MAP[0]; i++) {
        if (flags & MAP[i].ours) {
            out |= MAP[i].sdl;
        }
    }
    return out;
}

/* SDL_CreateWindow then SDL_GL_CreateContext, which makes it current
 * (graphics.c:374-380, without the position: shared code's). */
static bool gl_create_window(const clove_gfx_init_desc *desc, int samples) {
    const char *title = desc->title ? desc->title : GLB_DEFAULT_TITLE;
    gl_set_attributes(samples);
    gl.window = SDL_CreateWindow(title, desc->width, desc->height, gl_window_flags(desc->flags));
    if (!gl.window) {
        gl_log("could not create the window (%d samples): %s", samples, SDL_GetError());
        return false;
    }
    gl.context = SDL_GL_CreateContext(gl.window);
    if (!gl.context) {
        gl_log("could not create the GL context (%d samples): %s", samples, SDL_GetError());
        SDL_DestroyWindow(gl.window);
        gl.window = NULL;
        return false;
    }
    return true;
}

/* Multisampling is not available everywhere (software renderers, remote
 * desktops, old drivers): master drops it and tries once more
 * (graphics.c:382-405). Without samples asked there is nothing to drop. */
static bool gl_open_window(const clove_gfx_init_desc *desc) {
    int samples = desc->msaa_samples > 0 ? desc->msaa_samples : 0;
    if (gl_create_window(desc, samples)) {
        return true;
    }
    return samples > 0 && gl_create_window(desc, 0);
}

static bool gl_load(void) {
#ifdef CLOVE_ES
    /* ES: the platform's library is linked directly; no GLEW (ios-port
     * graphics.c:172-180). */
    return true;
#else
    /* glewContextInit, not glewInit: the window-system part is SDL's, and
     * under Wayland or EGL glewInit fails with every GL function loaded
     * (master's comment, graphics.c:231-243). */
    glewExperimental = GL_TRUE;
    GLenum res = glewContextInit();
    if (res != GLEW_OK) {
        gl_log("could not load OpenGL: %s", (const char *)glewGetErrorString(res));
        return false;
    }
    if (!GLEW_VERSION_3_3) {
        const char *version = (const char *)glGetString(GL_VERSION);
        gl_log("OpenGL 3.3 is needed, the driver offers %s", version ? version : "none");
        return false;
    }
    return true;
#endif
}

/* The window's framebuffer: 0 on desktop (master never asks). On iOS SDL
 * renders into an FBO of its own, published as a window property, with what
 * is bound right after the context was made current as the fallback; with
 * MSAA SDL resolves into a second one before it presents (ios-port
 * graphics.c:186-198). */
static void gl_window_framebuffer(void) {
    gl.window_fbo = 0;
    gl.window_resolve_fbo = 0;
#ifdef CLOVE_IOS
    GLint bound = 0;
    glGetIntegerv(GL_FRAMEBUFFER_BINDING, &bound);
    SDL_PropertiesID props = SDL_GetWindowProperties(gl.window);
    gl.window_fbo = (GLuint)SDL_GetNumberProperty(
        props, SDL_PROP_WINDOW_UIKIT_OPENGL_FRAMEBUFFER_NUMBER, (Sint64)bound);
    gl.window_resolve_fbo = (GLuint)SDL_GetNumberProperty(
        props, SDL_PROP_WINDOW_UIKIT_OPENGL_RESOLVE_FRAMEBUFFER_NUMBER, 0);
    glBindFramebuffer(GL_FRAMEBUFFER, gl.window_fbo);
#endif
}

/* graphics_init_window() up to its error sweep (graphics.c:282-294). The
 * screen's size is the window's in pixels (ios-port :384-387): on desktop
 * without HIGH_DENSITY the size asked for, master's glViewport size. */
static void gl_screen_setup(const clove_gfx_init_desc *desc) {
    gl_window_framebuffer();
    if (!SDL_GetWindowSizeInPixels(gl.window, &gl.screen_width, &gl.screen_height) ||
        gl.screen_width <= 0 || gl.screen_height <= 0) {
        gl_log("the window's size in pixels: %s; using %dx%d", SDL_GetError(), desc->width,
               desc->height);
        gl.screen_width = desc->width;
        gl.screen_height = desc->height;
    }
    glViewport(0, 0, gl.screen_width, gl.screen_height);
    glGenVertexArrays(1, &gl.vao);
    glBindVertexArray(gl.vao);
    if ((gl.flags & CLOVE_GFX_WINDOW_HIDDEN) && !gl_screen_init_hidden()) {
        /* Master logs it and goes on (graphics.c:217-219). */
        gl_log("could not create the screen of a hidden window");
    }
    gl_clear_errors();
}

/* graphics_setDefaultState() (graphics.c:261-274), call for call, with
 * setColorMask's and setBlendMode(ALPHA)'s GL calls (:893, :953-954).
 * QUIRK kept for parity (spec 5.14, golden initial_state): the glBlendFunc
 * after ALPHA's glBlendFuncSeparate blends alpha with SRC_ALPHA /
 * ONE_MINUS_SRC_ALPHA too, until the first blend(). The scissor test goes
 * on and off again (clearScissor), as in master. */
static void gl_default_state(void) {
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    glBlendEquation(GL_FUNC_ADD);
    glEnable(GL_BLEND);
    glDisable(GL_CULL_FACE);
    glDisable(GL_DEPTH_TEST);
    glEnable(GL_SCISSOR_TEST);
    glDepthMask(GL_FALSE);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDisable(GL_SCISSOR_TEST);
    /* The screen bound, as a hidden run's graphics_bindScreen() leaves it
     * (graphics.c:220); elsewhere it is bound already. */
    glBindFramebuffer(GL_FRAMEBUFFER, gl_screen_draw_fbo());
    gl.bound = NULL;
}

static const char *gl_string(GLenum name) {
    const char *s = (const char *)glGetString(name);
    return s ? s : "";
}

/* 5.13's table: LOD bias on desktop (#67 gltools.c:100-104 skips it under
 * EMSCRIPTEN, ios-port :140 on ES); wide lines as triangles on ES; the
 * present paces on desktop except in a hidden run, whose swap interval is 0
 * (spec 5.7, 5.13); anisotropy with the extension and more than 1x. */
static uint32_t gl_cap_flags(void) {
    uint32_t flags = 0;
#ifdef CLOVE_ES
    flags |= CLOVE_GFX_CAP_WIDE_LINES_AS_TRIANGLES;
#else
    flags |= CLOVE_GFX_CAP_LOD_BIAS;
    if (!(gl.flags & CLOVE_GFX_WINDOW_HIDDEN)) {
        flags |= CLOVE_GFX_CAP_PRESENT_PACES;
    }
#endif
    if (gl.anisotropy && gl.caps.max_anisotropy > 1.0f) {
        flags |= CLOVE_GFX_CAP_ANISOTROPY;
    }
    return flags;
}

/* After the hidden screen is bound, so GL_SAMPLES is the screen's. */
static void gl_query_caps(void) {
    GLint value = 0;
    clove_gfx_caps *c = &gl.caps;
    memset(c, 0, sizeof *c);
    c->name = "gl";
    c->api_version = gl_string(GL_VERSION);
    c->shading_version = gl_string(GL_SHADING_LANGUAGE_VERSION);
    c->vendor = gl_string(GL_VENDOR);
    c->renderer = gl_string(GL_RENDERER);
    glGetIntegerv(GL_MAX_TEXTURE_SIZE, &value); /* image.c:43 */
    c->max_texture_size = value;
    value = 0;
    glGetIntegerv(GL_MAX_COMBINED_TEXTURE_IMAGE_UNITS, &value); /* shader.c:361 */
    c->max_texture_slots =
        value < CLOVE_GFX_MAX_TEXTURE_SLOTS ? value : CLOVE_GFX_MAX_TEXTURE_SLOTS;
    gl.anisotropy = gl_has_extension(GLB_ANISOTROPY_EXTENSION);
    c->max_anisotropy = 1.0f;
    if (gl.anisotropy) {
        GLfloat most = 1.0f;
        glGetFloatv(GL_MAX_TEXTURE_MAX_ANISOTROPY_EXT, &most);
        c->max_anisotropy = most > 1.0f ? most : 1.0f;
    }
    value = 0;
    glGetIntegerv(GL_SAMPLES, &value);
    c->screen_samples = value > 1 ? value : 1; /* a sample count: never 0 (5.13) */
    c->flags = gl_cap_flags();
}

/* Refuses a second init, a missing desc and a run without SDL's video:
 * shared code starts it, as graphics.c:365 does; the backend never inits or
 * quits SDL (backend.h init). */
static bool gl_init_allowed(const clove_gfx_init_desc *desc) {
    const char *why = gl.up   ? "the backend is up already"
                      : !desc ? "no description"
                      : !(SDL_WasInit(SDL_INIT_VIDEO) & SDL_INIT_VIDEO)
                          ? "SDL's video is not initialised"
                          : NULL;
    if (why) {
        gl_log("init: %s", why);
    }
    return why == NULL;
}

/* Must not leave a window behind on failure (backend.h). gl.up is set once
 * GL is loaded, so the white texture (section 7) is made as a handle of
 * this init. */
static bool gl_api_init(const clove_gfx_init_desc *desc, struct SDL_Window **window) {
    if (window) {
        *window = NULL;
    }
    if (!gl_init_allowed(desc)) {
        return false;
    }
    gl.flags = desc->flags;
    gl.in_frame = false;
    if (!gl_open_window(desc)) {
        gl_api_shutdown();
        return false;
    }
    gl_api_set_vsync(desc->swap_interval); /* graphics.c:409, before GL loads */
    if (!gl_load()) {
        gl_api_shutdown();
        return false;
    }
    gl.epoch++; /* a new epoch, never 0: handles of an earlier init() stop calling GL */
    gl.epoch += gl.epoch == 0;
    gl.up = true;
    gl_screen_setup(desc);
    gl_query_caps();
    if (!gl_white_init()) {
        gl_log("init: no white texture; a draw without a texture samples none");
    }
    gl_default_state();
    if (window) {
        *window = gl.window;
    }
    return true;
}

/* Master's order (graphics.c:426-433): the vertex array, the backend's own
 * objects, the context, the window. The game's objects stay (backend.h):
 * their GL names die with the context, and a later free only releases the
 * struct (gl_owned()). Safe after a failed init: nothing calls GL unless it
 * was made, and nothing is made before GL is loaded. Waiting for the GPU is
 * the context's destruction. */
static void gl_api_shutdown(void) {
    uint32_t epoch = gl.epoch;
    if (gl.context) {
        if (gl.vao) {
            glDeleteVertexArrays(1, &gl.vao);
        }
        gl_white_free();
        gl_stream_free_all();
        gl_offscreen_free();
        SDL_GL_DestroyContext(gl.context);
    }
    if (gl.window) {
        SDL_DestroyWindow(gl.window);
    }
    memset(&gl, 0, sizeof gl); /* up, in_frame and every handle: false, 0, NULL */
    gl.epoch = epoch;
}

/* Computed once in init (gl_query_caps); zeros but the name while down. */
static void gl_api_caps(clove_gfx_caps *out) {
    if (out && gl.up) {
        *out = gl.caps;
    } else if (out) {
        memset(out, 0, sizeof *out);
        out->name = "gl";
    }
}

/* graphics_updateViewport()'s offscreen part (graphics.c:735-744): the
 * screen follows the window's pixels; shared code re-sends the viewport and
 * the scissor. Master sized it in points, which are pixels without
 * SDL_WINDOW_HIGH_PIXEL_DENSITY. A size of 0 (a minimised window) keeps the
 * last one, as offscreen_resize() does. */
static void gl_api_resize(int width, int height, int pixel_width, int pixel_height) {
    (void)width;
    (void)height;
    if (!gl.up || pixel_width <= 0 || pixel_height <= 0) {
        return;
    }
    gl.screen_width = pixel_width;
    gl.screen_height = pixel_height;
    gl_offscreen_resize(pixel_width, pixel_height);
}

/* graphics_setVsync() (graphics.c:654-659): a hidden run keeps SDL's
 * interval at 0 and remembers the one asked for. Master ignores a refusal
 * (Xvfb's GLX has no swap control); this says it once. */
static void gl_api_set_vsync(int interval) {
    static bool warned;
    gl.swap_interval = interval;
    if (!gl.context) {
        return;
    }
    int sdl = (gl.flags & CLOVE_GFX_WINDOW_HIDDEN) ? 0 : interval;
    if (!SDL_GL_SetSwapInterval(sdl) && !warned) {
        warned = true;
        gl_log("swap interval %d: %s (said once)", sdl, SDL_GetError());
    }
}

/* ==== END SECTION 3 =========================================================================== */

/* ==== SECTION 4: the screen (worker A) ======================================================== */

/* What "the screen" is on GL: the window's framebuffer (0 on desktop, SDL's
 * UIKit FBO on iOS), or in a hidden run whose window's own framebuffer does
 * not keep what is drawn, an offscreen framebuffer built like it. Master's
 * graphics.c:98-229 and offscreen.c, moved here whole; the helpers below the
 * prototyped functions are this section's own.
 *
 * Why the hidden probe (master's comment, graphics.c:158-165): OpenGL leaves
 * the pixels of a window that is not on screen undefined. macOS and Mesa
 * keep them all the same, and then a frame drawn there is the frame the
 * window would show, to the last bit. So the window's framebuffer is cleared
 * to two colours in turn and each is read back; an incomplete framebuffer, a
 * GL error or another colour, and the offscreen framebuffer stands in.
 *
 * Why the offscreen one is not the window's (offscreen.c:24-31): a driver
 * may draw a window upside down underneath, so a pixel exactly on an edge
 * can fall to the other triangle and smoothed edges' samples lie mirrored.
 * Every pixel a shape covers whole comes out the same. */

/* WGL reports the samples of a hidden window's framebuffer but does not
 * resolve them (Mesa llvmpipe on Windows CI): there the offscreen
 * framebuffer, with its explicit resolve, is always a hidden window's screen
 * (graphics.c:197-205). */
#ifdef SDL_PLATFORM_WINDOWS
static const bool GLB_OWN_SCREEN_ALLOWED = false;
#else
static const bool GLB_OWN_SCREEN_ALLOWED = true;
#endif

/* The two colours of the probe (graphics.c:134). One that keeps nothing
 * cannot give back both. */
static const GLubyte GLB_PROBE_COLORS[][GLB_RGBA_BYTES] = {{UCHAR_MAX, 0, UCHAR_MAX, UCHAR_MAX},
                                                           {0, UCHAR_MAX, 0, UCHAR_MAX}};

/* graphics_clearTo() (graphics.c:136-143). */
static void gl_probe_clear_to(const GLubyte *color) {
    GLfloat c[GLB_RGBA_BYTES];
    for (int k = 0; k < GLB_RGBA_BYTES; k++) {
        c[k] = (GLfloat)color[k] / UCHAR_MAX;
    }
    glClearColor(c[0], c[1], c[2], c[GLB_RGBA_BYTES - 1]);
    glClear(GL_COLOR_BUFFER_BIT);
}

/* graphics_readsBack() (graphics.c:146-156): two corners and the middle. */
static bool gl_probe_reads_back(const GLubyte *color, int width, int height) {
    const int points[][2] = {{0, 0}, {width - 1, height - 1}, {width / 2, height / 2}};
    for (size_t i = 0; i < sizeof points / sizeof points[0]; i++) {
        GLubyte got[GLB_RGBA_BYTES] = {0};
        glReadPixels(points[i][0], points[i][1], 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, got);
        if (memcmp(got, color, GLB_RGBA_BYTES) != 0) {
            return false;
        }
    }
    return true;
}

/* graphics_ownScreenKeeps() (graphics.c:166-183), call for call. It ends
 * clearing to master's background colour, which is still (0, 0, 0, 0) at
 * that point of master's start-up; an incomplete framebuffer returns before
 * that clear, as master's does. */
static bool gl_own_screen_keeps(int width, int height) {
    gl_clear_errors();
    glBindFramebuffer(GL_FRAMEBUFFER, gl.window_fbo);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
        return false;
    }
    glDisable(GL_SCISSOR_TEST);
    bool kept = true;
    for (size_t i = 0; i < sizeof GLB_PROBE_COLORS / sizeof GLB_PROBE_COLORS[0] && kept; i++) {
        gl_probe_clear_to(GLB_PROBE_COLORS[i]);
        kept = gl_probe_reads_back(GLB_PROBE_COLORS[i], width, height);
    }
    glClearColor(0.0f, 0.0f, 0.0f, 0.0f);
    glClear(GL_COLOR_BUFFER_BIT);
    return kept && glGetError() == GL_NO_ERROR;
}

/* offscreen.c's allocate() (:52-55). */
static void gl_offscreen_allocate(GLuint renderbuffer, int samples, GLenum format) {
    glBindRenderbuffer(GL_RENDERBUFFER, renderbuffer);
    glRenderbufferStorageMultisample(GL_RENDERBUFFER, samples, format, gl.offscreen.width,
                                     gl.offscreen.height);
}

/* allocateAll() (:59-66): storage at the current size. A framebuffer keeps
 * its attachments through this; only their contents go. */
static void gl_offscreen_allocate_all(void) {
    gl_offscreen_allocate(gl.offscreen.color, gl.offscreen.samples, GL_RGBA8);
    gl_offscreen_allocate(gl.offscreen.depth_stencil, gl.offscreen.samples, GL_DEPTH24_STENCIL8);
    if (gl.offscreen.resolve_color) {
        gl_offscreen_allocate(gl.offscreen.resolve_color, 0, GL_RGBA8);
    }
    glBindRenderbuffer(GL_RENDERBUFFER, 0);
}

/* attach() (:69-81): attaches and checks through the draw binding, which
 * it puts back. */
static bool gl_offscreen_attach(GLuint fbo, GLuint color, GLuint depth_stencil) {
    GLint previous = 0;
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &previous);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, fbo);
    glFramebufferRenderbuffer(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, color);
    if (depth_stencil) {
        glFramebufferRenderbuffer(GL_DRAW_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_RENDERBUFFER,
                                  depth_stencil);
    }
    GLenum status = glCheckFramebufferStatus(GL_DRAW_FRAMEBUFFER);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, (GLuint)previous);
    return status == GL_FRAMEBUFFER_COMPLETE;
}

/* build() (:97-117): RGBA8 and DEPTH24_STENCIL8 at `samples` (at least
 * the 16 and 8 bits the window asks for), and a single-sampled resolve copy
 * when samples > 0. */
static bool gl_offscreen_build(int width, int height, int samples) {
    gl.offscreen.width = width;
    gl.offscreen.height = height;
    gl.offscreen.samples = samples;
    glGenFramebuffers(1, &gl.offscreen.fbo);
    glGenRenderbuffers(1, &gl.offscreen.color);
    glGenRenderbuffers(1, &gl.offscreen.depth_stencil);
    if (samples > 0) {
        glGenFramebuffers(1, &gl.offscreen.resolve_fbo);
        glGenRenderbuffers(1, &gl.offscreen.resolve_color);
    }
    gl_offscreen_allocate_all();
    bool ok = gl_offscreen_attach(gl.offscreen.fbo, gl.offscreen.color, gl.offscreen.depth_stencil);
    if (ok && samples > 0) {
        ok = gl_offscreen_attach(gl.offscreen.resolve_fbo, gl.offscreen.resolve_color, 0);
    }
    if (!ok) {
        gl_offscreen_free();
    }
    return ok;
}

/* offscreen_create() (:119-127): samples clamped to GL_MAX_SAMPLES. False,
 * with nothing left behind, when the driver cannot. */
static bool gl_offscreen_create(int width, int height, int samples) {
    GLint most = 0;
    glGetIntegerv(GL_MAX_SAMPLES, &most);
    if (samples > most) {
        samples = most;
    }
    gl_offscreen_free();
    return gl_offscreen_build(width, height, samples > 0 ? samples : 0);
}

/* graphics_initHiddenScreen() (graphics.c:212-229) without what stays in
 * shared code (the .app warning, the refresh rate for pacing). GL_SAMPLES
 * is asked of the window's framebuffer while it is still the one bound. */
static bool gl_screen_init_hidden(void) {
    const int w = gl.screen_width;
    const int h = gl.screen_height;
    GLint samples = 0;
    glGetIntegerv(GL_SAMPLES, &samples);
    bool own = GLB_OWN_SCREEN_ALLOWED && !(gl.flags & CLOVE_GFX_WINDOW_OFFSCREEN) &&
               gl_own_screen_keeps(w, h);
    bool made = own || gl_offscreen_create(w, h, samples) || gl_offscreen_create(w, h, 0);
    glBindFramebuffer(GL_FRAMEBUFFER, gl_screen_draw_fbo());
    /* Master's line, on stdout: whoever reads the log learns that the run
     * was hidden and on which screen (tests/run_3d.sh greps it). */
    printf("Hidden window (CLOVE_HIDDEN): frames drawn %s, %d samples\n",
           own ? "in the window's own framebuffer" : "offscreen", (int)samples);
    return made;
}

static GLuint gl_screen_draw_fbo(void) {
    return gl.offscreen.fbo ? gl.offscreen.fbo : gl.window_fbo;
}

/* What the resolve changes and puts back (offscreen.c:145-153). A blit is
 * clipped by the scissor test, and drivers differ on whether the colour mask
 * applies to it, so both are off for it. */
typedef struct {
    GLint draw;
    GLint read;
    GLboolean scissor;
    GLboolean mask[GLB_RGBA_BYTES];
} gl_resolve_state;

/* save(), the blit of resolve() and restore() (offscreen.c:155-182), from
 * `from` into the single-sampled `into`, both w x h. */
static void gl_resolve_into(GLuint from, GLuint into, int w, int h) {
    gl_resolve_state s;
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &s.draw);
    glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &s.read);
    s.scissor = glIsEnabled(GL_SCISSOR_TEST);
    glGetBooleanv(GL_COLOR_WRITEMASK, s.mask);
    glDisable(GL_SCISSOR_TEST);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, from);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, into);
    glBlitFramebuffer(0, 0, w, h, 0, 0, w, h, GL_COLOR_BUFFER_BIT, GL_NEAREST);
    if (s.scissor) {
        glEnable(GL_SCISSOR_TEST);
    }
    glColorMask(s.mask[0], s.mask[1], s.mask[2], s.mask[GLB_RGBA_BYTES - 1]);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, (GLuint)s.read);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, (GLuint)s.draw);
}

/* offscreen_readFramebuffer() (offscreen.c:184-190) for the offscreen
 * screen. On ES with SDL's MSAA FBO, the resolve ios-port's screenshot did
 * (graphics.c:1128-1142: ES cannot read a multisampled framebuffer) into
 * SDL's own resolve FBO, which the swap is about to overwrite with the same
 * resolve; through the same save and restore as the offscreen one, since a
 * blit is scissored there too. Elsewhere glReadPixels resolves the window's
 * samples by itself. */
static GLuint gl_screen_read_fbo(void) {
    if (gl.offscreen.fbo) {
        if (!gl.offscreen.resolve_fbo) {
            return gl.offscreen.fbo;
        }
        gl_resolve_into(gl.offscreen.fbo, gl.offscreen.resolve_fbo, gl.offscreen.width,
                        gl.offscreen.height);
        return gl.offscreen.resolve_fbo;
    }
#ifdef CLOVE_ES
    if (gl.window_resolve_fbo) {
        gl_resolve_into(gl.window_fbo, gl.window_resolve_fbo, gl.screen_width, gl.screen_height);
        return gl.window_resolve_fbo;
    }
#endif
    return gl.window_fbo;
}

/* offscreen_resize() (offscreen.c:129-139). */
static void gl_offscreen_resize(int width, int height) {
    if (!gl.offscreen.fbo || width <= 0 || height <= 0) {
        return;
    }
    if (width != gl.offscreen.width || height != gl.offscreen.height) {
        gl.offscreen.width = width;
        gl.offscreen.height = height;
        gl_offscreen_allocate_all();
    }
}

/* offscreen_free() (offscreen.c:85-95): calls into GL only when there is
 * something to free, so a start whose GL never loaded shuts down through
 * here too. */
static void gl_offscreen_free(void) {
    if (!gl.offscreen.fbo && !gl.offscreen.color && !gl.offscreen.depth_stencil) {
        return;
    }
    glDeleteFramebuffers(1, &gl.offscreen.fbo);
    glDeleteFramebuffers(1, &gl.offscreen.resolve_fbo);
    glDeleteRenderbuffers(1, &gl.offscreen.color);
    glDeleteRenderbuffers(1, &gl.offscreen.depth_stencil);
    glDeleteRenderbuffers(1, &gl.offscreen.resolve_color);
    memset(&gl.offscreen, 0, sizeof gl.offscreen);
}

/* ==== END SECTION 4 =========================================================================== */

/* ==== SECTION 5: frame and readback (worker A) ================================================ */

/* Master's swap (graphics.c:458-488) and screen readback (:1031-1057), and
 * backend.h's device_projection. The helpers below the prototyped functions
 * are this section's own. */

/* GL has no frame to open: the bound target persists (spec 5.7), so
 * nothing is rebound. Only stream_alloc() (section 6) asks whether a frame
 * is open. */
static void gl_api_begin_frame(void) { gl.in_frame = true; }

/* PRESENT and OFFSCREEN both swap, as graphics_swap() and
 * graphics_presentHidden() do: a hidden run's interval is already 0
 * (set_vsync), and the swap is where macOS and Mesa make a hidden window's
 * own framebuffer follow a new size. Its CPU wait stays in shared code. */
static void gl_api_end_frame(clove_gfx_frame_end how) {
    static bool warned;
    (void)how;
    gl.in_frame = false;
    if (!gl.up) {
        return;
    }
    gl_check("the end of a frame");
    if (!SDL_GL_SwapWindow(gl.window) && !warned) {
        warned = true;
        gl_log("SDL_GL_SwapWindow: %s (said once)", SDL_GetError());
    }
    gl_stream_rewind();
}

/* rect inside the target, of at least one pixel. */
static bool gl_read_rect_ok(const clove_gfx_target *target, const clove_gfx_rect *r) {
    int w = 0;
    int h = 0;
    gl_target_size(target, &w, &h);
    return r->x >= 0 && r->y >= 0 && r->w > 0 && r->h > 0 && r->x <= w - r->w && r->y <= h - r->h;
}

/* GL hands rows back bottom-up; the screen's are flipped in place, top row
 * first (graphics.c:1052-1054), through `swap`, one row. */
static void gl_flip_rows(unsigned char *rgba, int w, int h, unsigned char *swap) {
    size_t row = (size_t)w * GLB_RGBA_BYTES;
    for (int y = 0; y < h / 2; y++) {
        unsigned char *top = rgba + (size_t)y * row;
        unsigned char *bottom = rgba + (size_t)(h - 1 - y) * row;
        memcpy(swap, top, row);
        memcpy(top, bottom, row);
        memcpy(bottom, swap, row);
    }
}

/* graphics_readScreen()'s GL calls (graphics.c:1045-1050), for any target
 * and rect: the READ binding saved, the target bound for reading (the
 * screen resolved first where it has to be, section 4), the pack alignment
 * 1, the read, the binding put back. The screen's rect is flipped to GL's
 * bottom-up rows (y = H - y - h, H the screen's height: the same H as the
 * scissor's and viewport's, section 8) and its rows are flipped after; a
 * canvas's FBO row 0 is its row 0, so neither. Mid-frame GL finishes what
 * was drawn before it reads, and drawing goes on after. */
static bool gl_api_read_pixels(clove_gfx_target *target, const clove_gfx_rect *rect,
                               unsigned char *rgba) {
    if (!gl.up || !rect || !rgba || (target && !gl_owned(target->epoch)) ||
        !gl_read_rect_ok(target, rect)) {
        return false;
    }
    const bool screen = target == CLOVE_GFX_SCREEN;
    const int y = screen ? gl.screen_height - rect->y - rect->h : rect->y;
    unsigned char *swap = screen ? malloc((size_t)rect->w * GLB_RGBA_BYTES) : NULL;
    if (screen && !swap) {
        gl_log("read_pixels: no memory for a row of %d pixels", rect->w);
        return false;
    }
    GLint previous = 0;
    glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &previous);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, screen ? gl_screen_read_fbo() : gl_target_fbo(target));
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(rect->x, y, rect->w, rect->h, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, (GLuint)previous);
    gl_check("read_pixels");
    if (screen) {
        gl_flip_rows(rgba, rect->w, rect->h, swap);
    }
    free(swap);
    return true;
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

/* Submits everything and waits for it (spec 5.7: ios-port's glFinish when
 * the app goes to the background). */
static void gl_api_finish(void) {
    if (gl.up) {
        glFinish();
    }
}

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

/* Master's state calls, each issued as master issues it and every time (no
 * state is cached, section 1): glClear with the clear colour that master
 * sets in graphics_setBackgroundColor() (graphics.c:444, :454-456), the
 * colour mask (graphics.c:887-894), the blend table (graphics.c:907-955),
 * the scissor (graphics.c:957-970) and render.c's depth state
 * (render.c:397-399). Each does nothing while the backend is down: there is
 * no context to call. */

/* The colour channels of an rgba array. */
enum { GLB_R, GLB_G, GLB_B, GLB_A };

/* A blend mode as graphics_setBlendMode() leaves it: glBlendFuncSeparate's
 * four factors, then glBlendEquation's equation. */
typedef struct {
    GLenum src_rgb;
    GLenum dst_rgb;
    GLenum src_alpha;
    GLenum dst_alpha;
    GLenum equation;
} gl_blend_state;

/* graphics.c:907-955, by clove_gfx_blend (docs 5.9). ALPHA's alpha source
 * is ONE, not SRC_ALPHA; SUBTRACTIVE is ADDITIVE's factors with
 * REVERSE_SUBTRACT (master's fallthrough); REPLACE keeps blending on with
 * ONE/ZERO, which is also master's `default:` and so what an unknown mode
 * gets. The eighth, initial state (SRC_ALPHA/ONE_MINUS_SRC_ALPHA for alpha
 * too) is no entry: init's default state (section 3) leaves it, and it lasts
 * until the first blend() call, as master's quirk does (docs 5.14). */
static const gl_blend_state GLB_BLENDS[] = {
    [CLOVE_GFX_BLEND_ADDITIVE] = {GL_SRC_ALPHA, GL_ONE, GL_SRC_ALPHA, GL_ONE, GL_FUNC_ADD},
    [CLOVE_GFX_BLEND_ALPHA] = {GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA,
                               GL_FUNC_ADD},
    [CLOVE_GFX_BLEND_SUBTRACTIVE] = {GL_SRC_ALPHA, GL_ONE, GL_SRC_ALPHA, GL_ONE,
                                     GL_FUNC_REVERSE_SUBTRACT},
    [CLOVE_GFX_BLEND_MULTIPLICATIVE] = {GL_DST_COLOR, GL_ZERO, GL_DST_COLOR, GL_ZERO, GL_FUNC_ADD},
    [CLOVE_GFX_BLEND_PREMULTIPLIED] = {GL_ONE, GL_ONE_MINUS_SRC_ALPHA, GL_ONE,
                                       GL_ONE_MINUS_SRC_ALPHA, GL_FUNC_ADD},
    [CLOVE_GFX_BLEND_REPLACE] = {GL_ONE, GL_ZERO, GL_ONE, GL_ZERO, GL_FUNC_ADD},
    [CLOVE_GFX_BLEND_SCREEN] = {GL_ONE, GL_ONE_MINUS_SRC_COLOR, GL_ONE, GL_ONE_MINUS_SRC_COLOR,
                                GL_FUNC_ADD},
};

/* glDepthFunc's names, by clove_gfx_compare. */
static const GLenum GLB_COMPARES[] = {
    [CLOVE_GFX_COMPARE_NEVER] = GL_NEVER,     [CLOVE_GFX_COMPARE_LESS] = GL_LESS,
    [CLOVE_GFX_COMPARE_EQUAL] = GL_EQUAL,     [CLOVE_GFX_COMPARE_LEQUAL] = GL_LEQUAL,
    [CLOVE_GFX_COMPARE_GREATER] = GL_GREATER, [CLOVE_GFX_COMPARE_NOTEQUAL] = GL_NOTEQUAL,
    [CLOVE_GFX_COMPARE_GEQUAL] = GL_GEQUAL,   [CLOVE_GFX_COMPARE_ALWAYS] = GL_ALWAYS,
};

/* The depth glClear writes. glClearDepth clamps to [0, 1] itself but leaves
 * NaN to the driver; NaN clears to 1, the far plane and GL's default, as on
 * Metal (docs 5.8). A value in range reaches GL unchanged: master never
 * calls glClearDepth, so its clears use that default 1. */
static float gl_clear_depth_value(float depth) {
    if (!(depth <= 1.0f)) {
        return 1.0f;
    }
    return depth < 0 ? 0 : depth;
}

/* glClear semantics (docs 5.8): the whole target whatever the viewport,
 * inside the scissor, through the colour mask; depth only while glDepthMask
 * lets it (the DEPTH bit is passed with writes off too: glClear honours the
 * mask itself, so the main loop's 2D clear clears no depth, as today). A
 * COLOR flag without rgba clears no colour. */
static void gl_api_clear(uint32_t flags, const float rgba[CLOVE_GFX_VEC4_FLOATS], float depth) {
    GLbitfield mask = 0;
    if (!gl.up) {
        return;
    }
    if ((flags & CLOVE_GFX_CLEAR_COLOR) && rgba) {
        glClearColor(rgba[GLB_R], rgba[GLB_G], rgba[GLB_B], rgba[GLB_A]);
        mask |= GL_COLOR_BUFFER_BIT;
    }
    if (flags & CLOVE_GFX_CLEAR_DEPTH) {
        GLB_CLEAR_DEPTH(gl_clear_depth_value(depth));
        mask |= GL_DEPTH_BUFFER_BIT;
    }
    if (mask) {
        glClear(mask);
    }
    gl_check("clear");
}

/* A rectangle as GL takes it for the bound target: a negative size becomes
 * 0 (GL refuses it with GL_INVALID_VALUE and keeps the old box, which master
 * then enabled: an empty box instead), then the screen's flip. */
static void gl_state_rect(const clove_gfx_rect *rect, clove_gfx_rect *out) {
    clove_gfx_rect sized = *rect;
    sized.w = sized.w < 0 ? 0 : sized.w;
    sized.h = sized.h < 0 ? 0 : sized.h;
    gl_flip_rect(gl.bound, &sized, out);
}

/* The full target is master's glViewport(0, 0, w, h) (graphics.c:282,
 * canvas.c:80/85); the flip leaves a full rectangle as it is. */
static void gl_api_viewport(const clove_gfx_rect *rect) {
    clove_gfx_rect box;
    if (!gl.up || !rect) {
        return;
    }
    gl_state_rect(rect, &box);
    glViewport(box.x, box.y, box.w, box.h);
}

/* graphics_clearScissor() and graphics_setScissor(): glScissor, then
 * glEnable, in that order. On the screen the flip turns shared code's
 * top-left y back into the script's bottom-up y, so GL gets exactly the box
 * it gets today (docs 5.1); a canvas's box is passed as it is. A box partly
 * outside the target is left to GL, which clips it. */
static void gl_api_scissor(const clove_gfx_rect *rect) {
    clove_gfx_rect box;
    if (!gl.up) {
        return;
    }
    if (!rect) {
        glDisable(GL_SCISSOR_TEST);
        return;
    }
    gl_state_rect(rect, &box);
    glScissor(box.x, box.y, box.w, box.h);
    glEnable(GL_SCISSOR_TEST);
}

static void gl_api_blend(clove_gfx_blend mode) {
    const gl_blend_state *b = &GLB_BLENDS[CLOVE_GFX_BLEND_REPLACE];
    if (!gl.up) {
        return;
    }
    if ((unsigned)mode < sizeof GLB_BLENDS / sizeof GLB_BLENDS[0]) {
        b = &GLB_BLENDS[mode];
    }
    glBlendFuncSeparate(b->src_rgb, b->dst_rgb, b->src_alpha, b->dst_alpha);
    glBlendEquation(b->equation);
}

static void gl_api_color_mask(bool r, bool g, bool b, bool a) {
    if (gl.up) {
        glColorMask(r ? GL_TRUE : GL_FALSE, g ? GL_TRUE : GL_FALSE, b ? GL_TRUE : GL_FALSE,
                    a ? GL_TRUE : GL_FALSE);
    }
}

/* render.c:397-399's order: the test, the writes, the function. As in GL,
 * the test off also stops depth writes; on a target without depth GL
 * passes every fragment and writes nothing. An unknown compare changes
 * nothing. */
static void gl_api_depth(bool test, bool write, clove_gfx_compare compare) {
    if (!gl.up) {
        return;
    }
    if ((unsigned)compare >= sizeof GLB_COMPARES / sizeof GLB_COMPARES[0]) {
        gl_log("depth: unknown compare %d ignored", (int)compare);
        return;
    }
    if (test) {
        glEnable(GL_DEPTH_TEST);
    } else {
        glDisable(GL_DEPTH_TEST);
    }
    glDepthMask(write ? GL_TRUE : GL_FALSE);
    glDepthFunc(GLB_COMPARES[compare]);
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

/* Master's shader.c, list_shaders.h and graphics_drawArray(). Nothing is
 * printed: the logs go back in the result and shared code prints them. */

/* ---- the LOVE_2D wrapping: list_shaders.h:4-57 byte for byte (these bytes
 * reach the compiler). CLOVE_ES: ios-port's GLSL ES 3.00 preamble (highp,
 * guaranteed in ES 3.0 fragment shaders) and gl_PointSize = 1.0 (ES takes a
 * point's size only from the vertex shader; desktop from glPointSize, 1). */
#ifdef CLOVE_ES
#define GLB_GLSL_VERTEX_PREAMBLE "#version 300 es\nprecision highp float;\n"
#define GLB_GLSL_FRAGMENT_PREAMBLE "#version 300 es\nprecision highp float;\nprecision highp int;\n"
#define GLB_GLSL_POINT_SIZE "  gl_PointSize = 1.0;\n"
#else
#define GLB_GLSL_VERTEX_PREAMBLE "#version 330 core\n"
#define GLB_GLSL_FRAGMENT_PREAMBLE "#version 330 core\n"
#define GLB_GLSL_POINT_SIZE ""
#endif

#define GLB_DEFAULT_SAMPLER "tex" /* LOVE_2D's main sampler */

/* The bodies a NULL source stands for. */
static const char GLB_DEFAULT_POSITION[] =
    "vec4 position(mat4 transform_projection, vec4 vertex_position) {\n"
    "  return transform_projection * vertex_position;\n"
    "}\n";
static const char GLB_DEFAULT_EFFECT[] =
    "vec4 effect( vec4 color, Image tex, vec2 texture_coords, vec2 screen_coords ) {\n"
    "  return Texel(tex, texture_coords) * color;\n"
    "}\n";

/* `extern` (LOVE's uniform) is reserved in GLSL: mapped to uniform. */
static const char GLB_VERTEX_HEADER[] =
    GLB_GLSL_VERTEX_PREAMBLE "#define extern uniform\n"
                             "uniform mat4 projection;\n"
                             "uniform mat4 view;\n"
                             "uniform mat4 model;\n"
                             "uniform mat2 textureRect;\n"
                             "uniform vec2 size;\n"
                             "layout(location = 0) in vec2 vPos;\n"
                             "layout(location = 1) in vec2 vUV;\n"
                             "layout(location = 2) in vec4 vColor;\n"
                             "out vec2 fUV;\n"
                             "out vec4 fColor;\n";

/* Quirk kept (docs 5.14): position() is never called. textureRect: column 0
 * the offset, column 1 the scale; 0.1 is CLOVE_GFX_2D_Z. */
static const char GLB_VERTEX_FOOTER[] =
    "void main() {\n"
    "gl_Position = projection * view * model * vec4(vPos * size, 0.1, 1.0);\n"
    "  fUV = textureRect[0] + vUV * textureRect[1];\n"
    "  fColor = vColor;\n" GLB_GLSL_POINT_SIZE "}\n";

static const char GLB_FRAGMENT_HEADER[] =
    GLB_GLSL_FRAGMENT_PREAMBLE "#define extern uniform\n"
                               "#define Image sampler2D\n"
                               "#define Texel(s, c) texture((s), (c))\n"
                               "in vec2 fUV;\n"
                               "in vec4 fColor;\n"
                               "uniform Image " GLB_DEFAULT_SAMPLER ";\n"
                               "uniform vec4 color;\n"
                               "out vec4 FragColor;\n";

/* Quirk kept (docs 5.14): screen_coords is always (0, 0). */
static const char GLB_FRAGMENT_FOOTER[] =
    "void main() {\n"
    "  FragColor = effect(color * fColor, " GLB_DEFAULT_SAMPLER ", fUV,vec2(0.0, 0.0));\n"
    "}\n";

/* ---- logs and the live shaders --------------------------------------------------------------- */

/* A malloc'd copy: the caller of shader_new frees the logs with free(). */
static char *gl_shader_text(const char *text) {
    size_t size = strlen(text) + 1;
    char *copy = malloc(size);
    return copy ? memcpy(copy, text, size) : NULL;
}

/* A stage's or the program's info log, malloc'd, "" when empty; a stage's
 * is kept on success too (warnings, shader.c:33-40). */
static char *gl_shader_info_log(GLuint object, bool program) {
    GLint length = 0;
    (program ? glGetProgramiv : glGetShaderiv)(object, GL_INFO_LOG_LENGTH, &length);
    char *log = calloc(length > 0 ? (size_t)length : 1, 1);
    if (log && length > 0) {
        (program ? glGetProgramInfoLog : glGetShaderInfoLog)(object, length, NULL, log);
    }
    return log;
}

/* Fails shader_new with `status`, `why` in the program log. */
static bool gl_shader_fail(clove_gfx_shader_result *out, clove_gfx_shader_status status,
                           const char *why) {
    out->status = status;
    free(out->program_log);
    out->program_log = gl_shader_text(why);
    return false;
}

/* Every shader not yet freed, for gl_shader_forget_texture(); kept across
 * shutdown(), which the game's shaders outlive. */
static struct {
    clove_gfx_shader **list;
    int count;
} gl_live_shaders;

static bool gl_shader_remember(clove_gfx_shader *shader) {
    size_t size = ((size_t)gl_live_shaders.count + 1) * sizeof *gl_live_shaders.list;
    clove_gfx_shader **list = realloc(gl_live_shaders.list, size);
    if (list) {
        gl_live_shaders.list = list;
        list[gl_live_shaders.count++] = shader;
    }
    return list != NULL;
}

static void gl_shader_forget_texture(const clove_gfx_texture *texture) {
    for (int i = 0; texture && i < gl_live_shaders.count; i++) {
        clove_gfx_shader *shader = gl_live_shaders.list[i];
        for (int slot = 0; slot < shader->slot_count; slot++) {
            shader->slots[slot] = shader->slots[slot] == texture ? NULL : shader->slots[slot];
        }
    }
}

/* ---- compile and link ------------------------------------------------------------------------ */

/* LOVE_2D: header, body (or the default), footer in one string, as
 * shader.c:70-102 joins them. GLSL_330: the source as it is. */
static char *gl_shader_source(const clove_gfx_shader_desc *desc, bool vertex) {
    const char *body = vertex ? desc->vertex : desc->fragment;
    if (desc->kind == CLOVE_GFX_SHADER_GLSL_330) {
        return gl_shader_text(body);
    }
    const char *parts[] = {vertex ? GLB_VERTEX_HEADER : GLB_FRAGMENT_HEADER,
                           body     ? body
                           : vertex ? GLB_DEFAULT_POSITION
                                    : GLB_DEFAULT_EFFECT,
                           vertex ? GLB_VERTEX_FOOTER : GLB_FRAGMENT_FOOTER};
    size_t lengths[] = {strlen(parts[0]), strlen(parts[1]), strlen(parts[2])};
    char *source = malloc(lengths[0] + lengths[1] + lengths[2] + 1);
    for (size_t i = 0, at = 0; source && i <= 2; at += lengths[i++]) {
        memcpy(source + at, parts[i], lengths[i] + (i == 2));
    }
    return source;
}

/* Compiles one stage into *log and attaches it (shader.c:25-68): the stage
 * object is deleted either way. ES adds ios-port's hint to a failure's log
 * (its shader.c:62-66): what most often breaks a desktop shader there. */
static bool gl_shader_stage(GLuint program, GLenum stage, const char *source, char **log) {
    GLint status = GL_FALSE;
    GLuint id = glCreateShader(stage);
    glShaderSource(id, 1, &source, NULL);
    glCompileShader(id);
    glGetShaderiv(id, GL_COMPILE_STATUS, &status);
    *log = gl_shader_info_log(id, false);
#ifdef CLOVE_ES
    static const char HINT[] = "\n(GLSL ES 3.00 has no implicit int -> float conversion: "
                               "write 1.0, not 1, where a float is meant)";
    char *longer = status == GL_TRUE || !*log ? NULL : realloc(*log, strlen(*log) + sizeof HINT);
    *log = longer ? strcat(longer, HINT) : *log;
#endif
    if (status == GL_TRUE) {
        glAttachShader(program, id);
    }
    glDeleteShader(id);
    return status == GL_TRUE;
}

/* shader.c:236-283: vertex, then fragment, a failure returned at once;
 * LOVE_2D binds the attributes by name before linking (GLSL_330 has its own
 * layout qualifiers); the program log is the link error, or "" as master's. */
static bool gl_shader_compile_link(clove_gfx_shader *shader, const clove_gfx_shader_desc *desc,
                                   clove_gfx_shader_result *out) {
    GLint linked = GL_FALSE;
    for (int i = 0; i < 2; i++) {
        char *source = gl_shader_source(desc, i == 0);
        char **log = i == 0 ? &out->vertex_log : &out->fragment_log;
        bool ok =
            source && gl_shader_stage(shader->program,
                                      i == 0 ? GL_VERTEX_SHADER : GL_FRAGMENT_SHADER, source, log);
        *log = *log ? *log : gl_shader_text("out of memory");
        free(source);
        if (!ok) {
            out->status = i == 0 ? CLOVE_GFX_SHADER_VERTEX_ERROR : CLOVE_GFX_SHADER_FRAGMENT_ERROR;
            return false;
        }
    }
    if (shader->kind == CLOVE_GFX_SHADER_LOVE_2D) {
        glBindAttribLocation(shader->program, 0, "vPos");
        glBindAttribLocation(shader->program, 1, "vUV");
        glBindAttribLocation(shader->program, 2, "vColor");
    }
    glLinkProgram(shader->program);
    glGetProgramiv(shader->program, GL_LINK_STATUS, &linked);
    out->program_log =
        linked == GL_TRUE ? gl_shader_text("") : gl_shader_info_log(shader->program, true);
    out->status = linked == GL_TRUE ? CLOVE_GFX_SHADER_OK : CLOVE_GFX_SHADER_LINK_ERROR;
    return linked == GL_TRUE;
}

/* ---- reflection: readShaderUniforms() and allocateTextureUnits() ----------------------------- */

/* GL's uniform types as clove's; anything else is OTHER (backend.h). */
static const struct {
    GLenum gl;
    clove_gfx_uniform_type type;
} GLB_UNIFORM_TYPES[] = {
    {GL_FLOAT, CLOVE_GFX_UNIFORM_FLOAT},     {GL_FLOAT_VEC2, CLOVE_GFX_UNIFORM_VEC2},
    {GL_FLOAT_VEC3, CLOVE_GFX_UNIFORM_VEC3}, {GL_FLOAT_VEC4, CLOVE_GFX_UNIFORM_VEC4},
    {GL_INT, CLOVE_GFX_UNIFORM_INT},         {GL_INT_VEC2, CLOVE_GFX_UNIFORM_IVEC2},
    {GL_INT_VEC3, CLOVE_GFX_UNIFORM_IVEC3},  {GL_INT_VEC4, CLOVE_GFX_UNIFORM_IVEC4},
    {GL_BOOL, CLOVE_GFX_UNIFORM_BOOL},       {GL_BOOL_VEC2, CLOVE_GFX_UNIFORM_BVEC2},
    {GL_BOOL_VEC3, CLOVE_GFX_UNIFORM_BVEC3}, {GL_BOOL_VEC4, CLOVE_GFX_UNIFORM_BVEC4},
    {GL_FLOAT_MAT2, CLOVE_GFX_UNIFORM_MAT2}, {GL_FLOAT_MAT3, CLOVE_GFX_UNIFORM_MAT3},
    {GL_FLOAT_MAT4, CLOVE_GFX_UNIFORM_MAT4}, {GL_SAMPLER_2D, CLOVE_GFX_UNIFORM_SAMPLER_2D},
};

/* In gl_builtin's order. */
static const char *const GLB_BUILTIN_NAMES[GLB_BUILTIN_COUNT] = {
    GLB_DEFAULT_SAMPLER, "projection", "view", "model", "textureRect", "color", "size"};

/* Clove's type, and whether a LOVE_2D shader's name is a built-in. */
static void gl_uniform_describe(const clove_gfx_shader *shader, GLenum type, clove_gfx_uniform *u) {
    u->type = CLOVE_GFX_UNIFORM_OTHER;
    for (size_t i = 0; i < sizeof GLB_UNIFORM_TYPES / sizeof GLB_UNIFORM_TYPES[0]; i++) {
        u->type = GLB_UNIFORM_TYPES[i].gl == type ? GLB_UNIFORM_TYPES[i].type : u->type;
    }
    for (int i = 0; shader->kind == CLOVE_GFX_SHADER_LOVE_2D && i < GLB_BUILTIN_COUNT; i++) {
        u->flags |= strcmp(u->name, GLB_BUILTIN_NAMES[i]) == 0 ? CLOVE_GFX_UNIFORM_BUILTIN : 0;
    }
}

/* shader.c:184-196: the location of GL's name (an array's element 0), then
 * "[0]" cut off. It waits in `offset` until the sort; then offset is -1. */
static bool gl_reflect_uniform(clove_gfx_shader *shader, GLuint i, GLint longest) {
    clove_gfx_uniform *u = &shader->uniforms[i];
    GLenum type = 0;
    char *name = calloc(longest > 0 ? (size_t)longest : 1, 1);
    if (!name) {
        return false;
    }
    glGetActiveUniform(shader->program, i, longest, NULL, &u->elements, &type, name);
    u->offset = glGetUniformLocation(shader->program, name);
    char *suffix = strstr(name, "[0]");
    if (suffix) {
        *suffix = 0;
    }
    u->name = name;
    u->slot = -1;
    gl_uniform_describe(shader, type, u);
    return true;
}

static int gl_uniform_compare(const void *a, const void *b) {
    return strcmp(((const clove_gfx_uniform *)a)->name, ((const clove_gfx_uniform *)b)->name);
}

/* allocateTextureUnits() (shader.c:204-232): the program in use, every
 * sampler2D but the main one (slot 0; a GLSL_330 one set to 0, its default)
 * glUniform1i'd to units 1, 2, ... in sorted order. Units past the slot
 * limit are set as master sets them but get no slot (docs 5.13). */
static void gl_reflect_slots(clove_gfx_shader *shader, const char *main_sampler) {
    int unit = 0;
    glUseProgram(shader->program);
    for (int i = 0; i < shader->count; i++) {
        clove_gfx_uniform *u = &shader->uniforms[i];
        bool main = u->type == CLOVE_GFX_UNIFORM_SAMPLER_2D && strcmp(u->name, main_sampler) == 0;
        if (main && shader->kind == CLOVE_GFX_SHADER_GLSL_330) {
            glUniform1i(shader->locations[i], 0);
        }
        if (u->type == CLOVE_GFX_UNIFORM_SAMPLER_2D && !main) {
            glUniform1i(shader->locations[i], ++unit);
        }
        if (u->type == CLOVE_GFX_UNIFORM_SAMPLER_2D) {
            u->slot = main ? 0 : unit < CLOVE_GFX_MAX_TEXTURE_SLOTS ? unit : -1;
        }
    }
    shader->slot_count =
        unit < CLOVE_GFX_MAX_TEXTURE_SLOTS ? unit : CLOVE_GFX_MAX_TEXTURE_SLOTS - 1;
}

/* The seven built-in locations (LOVE_2D; -1 for GLSL_330), every active
 * uniform sorted by strcmp (shader.c:199: shared code bsearches it), then the
 * texture units. */
static bool gl_reflect(clove_gfx_shader *shader, const clove_gfx_shader_desc *desc) {
    GLint count = 0;
    GLint longest = 0;
    for (int i = 0; i < GLB_BUILTIN_COUNT; i++) {
        shader->builtins[i] = shader->kind == CLOVE_GFX_SHADER_LOVE_2D
                                  ? glGetUniformLocation(shader->program, GLB_BUILTIN_NAMES[i])
                                  : -1;
    }
    glGetProgramiv(shader->program, GL_ACTIVE_UNIFORMS, &count);
    glGetProgramiv(shader->program, GL_ACTIVE_UNIFORM_MAX_LENGTH, &longest);
    count = count > 0 ? count : 0;
    shader->uniforms = calloc((size_t)count + 1, sizeof *shader->uniforms);
    shader->locations = calloc((size_t)count + 1, sizeof *shader->locations);
    bool ok = shader->uniforms && shader->locations;
    for (GLint i = 0; ok && i < count; i++) {
        ok = gl_reflect_uniform(shader, (GLuint)i, longest);
        shader->count = ok ? i + 1 : shader->count;
    }
    if (!ok) {
        return false;
    }
    qsort(shader->uniforms, (size_t)count, sizeof *shader->uniforms, gl_uniform_compare);
    for (int i = 0; i < count; i++) {
        shader->locations[i] = shader->uniforms[i].offset;
        shader->uniforms[i].offset = -1;
    }
    gl_reflect_slots(shader, desc->main_sampler ? desc->main_sampler : GLB_DEFAULT_SAMPLER);
    return true;
}

/* ---- shader_new, shader_free, shader_use ----------------------------------------------------- */

/* The program (if this context's), the reflection, the struct. */
static void gl_shader_destroy(clove_gfx_shader *shader) {
    if (shader->program && gl_owned(shader->epoch)) {
        glDeleteProgram(shader->program);
    }
    for (int i = 0; i < shader->count; i++) {
        free((void *)shader->uniforms[i].name);
    }
    free(shader->uniforms);
    free(shader->locations);
    free(shader);
}

/* What is refused before any GL call; on ES, GLSL_330 (3D is desktop-only). */
static bool gl_shader_refused(const clove_gfx_shader_desc *desc, clove_gfx_shader_result *out) {
    bool glsl_330 = desc && desc->kind == CLOVE_GFX_SHADER_GLSL_330;
    const char *why =
        !gl.up ? "the GL backend is not running"
        : !desc || (!glsl_330 && desc->kind != CLOVE_GFX_SHADER_LOVE_2D) ? "no shader description"
        : glsl_330 && (!desc->vertex || !desc->fragment) ? "GLSL_330 needs both sources"
                                                         : NULL;
#ifdef CLOVE_ES
    if (!why && glsl_330) {
        return !gl_shader_fail(out, CLOVE_GFX_SHADER_UNSUPPORTED,
                               "3D shaders are desktop-only (GLSL_330 on GL ES)");
    }
#endif
    return why && !gl_shader_fail(out, CLOVE_GFX_SHADER_LINK_ERROR, why);
}

/* graphics_Shader_new(): program, stages, link, reflection. On failure all
 * of it is deleted (master leaked the program); the reflection stays 0. */
static clove_gfx_shader *gl_shader_build(const clove_gfx_shader_desc *desc,
                                         clove_gfx_shader_result *out) {
    clove_gfx_shader *shader = calloc(1, sizeof *shader);
    if (!shader) {
        gl_shader_fail(out, CLOVE_GFX_SHADER_LINK_ERROR, "out of memory");
        return NULL;
    }
    shader->kind = desc->kind;
    shader->epoch = gl.epoch;
    shader->program = glCreateProgram();
    bool ok = gl_shader_compile_link(shader, desc, out);
    if (ok && !(gl_reflect(shader, desc) && gl_shader_remember(shader))) {
        ok = gl_shader_fail(out, CLOVE_GFX_SHADER_LINK_ERROR, "out of memory");
    }
    if (!ok) {
        gl_shader_destroy(shader);
    }
    return ok ? shader : NULL;
}

static clove_gfx_shader *gl_api_shader_new(const clove_gfx_shader_desc *desc,
                                           clove_gfx_reflection *reflection,
                                           clove_gfx_shader_result *result) {
    clove_gfx_shader_result scratch;
    clove_gfx_shader_result *out = result ? result : &scratch;
    clove_gfx_shader *shader = NULL;
    memset(out, 0, sizeof *out);
    if (reflection) {
        memset(reflection, 0, sizeof *reflection);
    }
    if (!gl_shader_refused(desc, out)) {
        shader = gl_shader_build(desc, out);
        gl_check("shader_new");
    }
    if (shader && reflection) {
        reflection->count = shader->count;
        reflection->uniforms = shader->uniforms;
    }
    if (!result) {
        free(scratch.vertex_log);
        free(scratch.fragment_log);
        free(scratch.program_log);
    }
    return shader;
}

static void gl_api_shader_free(clove_gfx_shader *shader) {
    for (int i = 0; shader && i < gl_live_shaders.count; i++) {
        gl_live_shaders.list[i] = gl_live_shaders.list[i] == shader
                                      ? gl_live_shaders.list[--gl_live_shaders.count]
                                      : gl_live_shaders.list[i];
    }
    gl.shader = gl.shader == shader ? NULL : gl.shader;
    if (shader) {
        gl_shader_destroy(shader);
    }
}

/* The program is bound at the draw, as graphics_Shader_activate() does. */
static void gl_api_shader_use(clove_gfx_shader *shader) { gl.shader = shader; }

/* ---- uniforms -------------------------------------------------------------------------------- */

/* One glUniform per declared type, as shader.c:340-391: fv, iv for ints
 * and bools (a float sent to a bool arrives as int32 f != 0, what
 * glUniform1fv stored), matrices column-major, untransposed. */
typedef void (*gl_uniform_sender)(GLint location, GLsizei count, const void *data);

static void gl_send_1f(GLint at, GLsizei n, const void *v) { glUniform1fv(at, n, v); }
static void gl_send_2f(GLint at, GLsizei n, const void *v) { glUniform2fv(at, n, v); }
static void gl_send_3f(GLint at, GLsizei n, const void *v) { glUniform3fv(at, n, v); }
static void gl_send_4f(GLint at, GLsizei n, const void *v) { glUniform4fv(at, n, v); }
static void gl_send_1i(GLint at, GLsizei n, const void *v) { glUniform1iv(at, n, v); }
static void gl_send_2i(GLint at, GLsizei n, const void *v) { glUniform2iv(at, n, v); }
static void gl_send_3i(GLint at, GLsizei n, const void *v) { glUniform3iv(at, n, v); }
static void gl_send_4i(GLint at, GLsizei n, const void *v) { glUniform4iv(at, n, v); }
static void gl_send_m2(GLint at, GLsizei n, const void *v) { glUniformMatrix2fv(at, n, 0, v); }
static void gl_send_m3(GLint at, GLsizei n, const void *v) { glUniformMatrix3fv(at, n, 0, v); }
static void gl_send_m4(GLint at, GLsizei n, const void *v) { glUniformMatrix4fv(at, n, 0, v); }

/* By clove_gfx_uniform_type. None for SAMPLER_2D (its unit is set at
 * creation; a send to it is ignored, docs 5.14) and OTHER (accepted, does
 * nothing, as such sends did nothing before). */
static const gl_uniform_sender GLB_SENDERS[] = {
    [CLOVE_GFX_UNIFORM_FLOAT] = gl_send_1f, [CLOVE_GFX_UNIFORM_VEC2] = gl_send_2f,
    [CLOVE_GFX_UNIFORM_VEC3] = gl_send_3f,  [CLOVE_GFX_UNIFORM_VEC4] = gl_send_4f,
    [CLOVE_GFX_UNIFORM_INT] = gl_send_1i,   [CLOVE_GFX_UNIFORM_IVEC2] = gl_send_2i,
    [CLOVE_GFX_UNIFORM_IVEC3] = gl_send_3i, [CLOVE_GFX_UNIFORM_IVEC4] = gl_send_4i,
    [CLOVE_GFX_UNIFORM_BOOL] = gl_send_1i,  [CLOVE_GFX_UNIFORM_BVEC2] = gl_send_2i,
    [CLOVE_GFX_UNIFORM_BVEC3] = gl_send_3i, [CLOVE_GFX_UNIFORM_BVEC4] = gl_send_4i,
    [CLOVE_GFX_UNIFORM_MAT2] = gl_send_m2,  [CLOVE_GFX_UNIFORM_MAT3] = gl_send_m3,
    [CLOVE_GFX_UNIFORM_MAT4] = gl_send_m4,  [CLOVE_GFX_UNIFORM_OTHER] = NULL,
};

/* glUseProgram, then the glUniform (shader.c:370), at element 0's location
 * or at "name[first]"'s, the string fhapi passes today. Counts are GL's:
 * past an array's end the rest is dropped, more than one on a non-array
 * writes nothing (GL's error), as today. */
static void gl_api_shader_uniform(clove_gfx_shader *shader, int index, int first, int count,
                                  const void *data) {
    enum { INDEX_ROOM = 16 }; /* "[", an int, "]", NUL */
    if (!shader || !gl_owned(shader->epoch) || index < 0 || index >= shader->count || first < 0 ||
        count <= 0 || !data || !GLB_SENDERS[shader->uniforms[index].type]) {
        return;
    }
    GLint location = shader->locations[index];
    if (first > 0) {
        size_t size = strlen(shader->uniforms[index].name) + INDEX_ROOM;
        char *element = malloc(size);
        location = -1;
        if (element) {
            snprintf(element, size, "%s[%d]", shader->uniforms[index].name, first);
            location = glGetUniformLocation(shader->program, element);
            free(element);
        }
    }
    glUseProgram(shader->program);
    GLB_SENDERS[shader->uniforms[index].type](location, count, data);
}

/* graphics_Shader_sendTexture(): kept until changed, bound at the draw.
 * Slot 0 and slots the shader lacks are ignored. */
static void gl_api_shader_texture(clove_gfx_shader *shader, int slot, clove_gfx_texture *texture) {
    if (shader && slot >= 1 && slot <= shader->slot_count) {
        shader->slots[slot - 1] = texture;
    }
}

/* ---- draw ------------------------------------------------------------------------------------ */

/* By clove_gfx_primitive. */
static const GLenum GLB_PRIMITIVES[] = {GL_POINTS, GL_LINES, GL_LINE_STRIP, GL_TRIANGLES,
                                        GL_TRIANGLE_STRIP};

/* A skipped draw is logged once per reason. */
static bool gl_draw_skipped(bool *logged, const char *why) {
    if (!*logged) {
        gl_log("draw skipped (logged once): %s", why);
    }
    *logged = true;
    return false;
}

static bool gl_draw_valid(const clove_gfx_draw *d) {
    const clove_gfx_shader *s = gl.shader;
    bool indexed = d->index_type != CLOVE_GFX_INDEX_NONE;
    bool ok = s && gl_owned(s->epoch) && d->vertex_buffer && gl_owned(d->vertex_buffer->epoch) &&
              (s->kind != CLOVE_GFX_SHADER_LOVE_2D || d->builtins) &&
              (unsigned)d->primitive <= CLOVE_GFX_TRIANGLE_STRIP &&
              (unsigned)d->layout <= CLOVE_GFX_LAYOUT_3D &&
              (unsigned)d->index_type <= CLOVE_GFX_INDEX_U32 &&
              (!indexed || (d->index_buffer && gl_owned(d->index_buffer->epoch)));
    static bool logged;
    return ok || gl_draw_skipped(&logged, "no shader or vertex buffer of this init(), no "
                                          "built-ins, no index buffer, or an unknown enum");
}

/* Vertices (non-indexed) or indices inside their buffer, after the upload.
 * False only where master's GL read out of bounds: parity is untouched. */
static bool gl_draw_in_range(const clove_gfx_draw *d) {
    uint64_t stride = d->layout == CLOVE_GFX_LAYOUT_3D ? sizeof(clove_gfx_vertex_3d)
                                                       : sizeof(clove_gfx_vertex_2d);
    uint64_t index = d->index_type == CLOVE_GFX_INDEX_U16 ? sizeof(uint16_t) : sizeof(uint32_t);
    bool ok =
        d->index_type == CLOVE_GFX_INDEX_NONE
            ? d->vertex_offset + ((uint64_t)d->first + d->count) * stride <= d->vertex_buffer->size
            : d->vertex_offset <= d->vertex_buffer->size &&
                  d->index_offset + d->count * index <= d->index_buffer->size;
    static bool logged;
    return ok || gl_draw_skipped(&logged, "past the end of its vertex or index buffer");
}

/* A byte offset as glVertexAttribPointer and glDrawElements take it. */
static const void *gl_draw_offset(size_t bytes) { return (const void *)(uintptr_t)bytes; }

/* graphics.c:506-511: enable, then point, each; render.c:317-321 points all
 * three first, the same state. Floats, not normalised (docs 5.4). */
static void gl_draw_attributes(clove_gfx_layout layout, size_t offset) {
    bool d3 = layout == CLOVE_GFX_LAYOUT_3D;
    const GLint sizes[] = {d3 ? CLOVE_GFX_VEC3_FLOATS : 2, 2, CLOVE_GFX_VEC4_FLOATS};
    const size_t at[] = {
        d3 ? offsetof(clove_gfx_vertex_3d, pos) : offsetof(clove_gfx_vertex_2d, pos),
        d3 ? offsetof(clove_gfx_vertex_3d, uv) : offsetof(clove_gfx_vertex_2d, uv),
        d3 ? offsetof(clove_gfx_vertex_3d, color) : offsetof(clove_gfx_vertex_2d, color)};
    GLsizei stride = (GLsizei)(d3 ? sizeof(clove_gfx_vertex_3d) : sizeof(clove_gfx_vertex_2d));
    for (GLuint i = 0; i <= 2; i++) {
        glEnableVertexAttribArray(i);
        glVertexAttribPointer(i, sizes[i], GL_FLOAT, GL_FALSE, stride,
                              gl_draw_offset(offset + at[i]));
    }
}

/* shader.c:306-323, in its order; textureRect as master's rectMat, a mat2 of
 * the vec4 (column 0 offset, 1 scale). GL ignores location -1, as today. */
static void gl_set_builtins(const clove_gfx_shader *shader, const clove_gfx_builtins *b) {
    const GLint *at = shader->builtins;
    glUniform1i(at[GLB_BUILTIN_TEX], 0);
    glUniformMatrix4fv(at[GLB_BUILTIN_PROJECTION], 1, GL_FALSE, b->projection);
    glUniformMatrix4fv(at[GLB_BUILTIN_VIEW], 1, GL_FALSE, b->view);
    glUniformMatrix4fv(at[GLB_BUILTIN_MODEL], 1, GL_FALSE, b->model);
    glUniformMatrix2fv(at[GLB_BUILTIN_TEXTURE_RECT], 1, GL_FALSE, b->texture_rect);
    glUniform4fv(at[GLB_BUILTIN_COLOR], 1, b->color);
    glUniform2fv(at[GLB_BUILTIN_SIZE], 1, b->size);
}

/* shader.c:325-336's units, but every slot, white where none is set (docs
 * 5.14: master left what the unit had); then unit 0, the draw's texture
 * (master's caller bound it; white for NULL, docs 5.14). */
static clove_gfx_texture *gl_live_texture(clove_gfx_texture *texture) {
    return texture && gl_owned(texture->epoch) ? texture : NULL;
}

static void gl_bind_slots(const clove_gfx_shader *shader, clove_gfx_texture *texture) {
    for (int slot = 1; slot <= shader->slot_count; slot++) {
        glActiveTexture(GL_TEXTURE0 + (GLenum)slot);
        gl_texture_bind(gl_live_texture(shader->slots[slot - 1]));
    }
    glActiveTexture(GL_TEXTURE0);
    gl_texture_bind(gl_live_texture(texture));
}

/* Lines get their width around the call as geometry.c:118-121 (core GL
 * refuses above 1: 1 pixel, as today). The index buffer goes into gl.vao. */
static void gl_draw_call(const clove_gfx_draw *d) {
    GLenum mode = GLB_PRIMITIVES[d->primitive];
    bool line = d->primitive == CLOVE_GFX_LINES || d->primitive == CLOVE_GFX_LINE_STRIP;
    if (line) {
        glLineWidth(d->line_width);
    }
    if (d->index_type == CLOVE_GFX_INDEX_NONE) {
        glDrawArrays(mode, (GLint)d->first, (GLsizei)d->count);
    } else {
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, d->index_buffer->id);
        glDrawElements(mode, (GLsizei)d->count,
                       d->index_type == CLOVE_GFX_INDEX_U16 ? GL_UNSIGNED_SHORT : GL_UNSIGNED_INT,
                       gl_draw_offset(d->index_offset));
    }
    if (line) {
        glLineWidth(1.0f);
    }
}

/* graphics_drawArray() and graphics_Shader_activate(): our vertex array
 * (master bound its default one when none was bound), the stream uploads,
 * the attributes, the program and built-ins, the textures, the call. */
static void gl_api_draw(const clove_gfx_draw *draw) {
    if (!gl.up || !draw || !gl_draw_valid(draw)) {
        return;
    }
    const clove_gfx_shader *shader = gl.shader;
    glBindVertexArray(gl.vao);
    gl_stream_flush(draw->vertex_buffer);
    if (draw->index_type != CLOVE_GFX_INDEX_NONE) {
        gl_stream_flush(draw->index_buffer);
    }
    if (!gl_draw_in_range(draw)) {
        return;
    }
    glBindBuffer(GL_ARRAY_BUFFER, draw->vertex_buffer->id);
    gl_draw_attributes(draw->layout, draw->vertex_offset);
    glUseProgram(shader->program);
    if (shader->kind == CLOVE_GFX_SHADER_LOVE_2D) {
        gl_set_builtins(shader, draw->builtins);
    }
    gl_bind_slots(shader, draw->texture);
    gl_draw_call(draw);
    gl_check("draw");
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
