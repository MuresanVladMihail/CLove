/*
#   clove
#
#   Copyright (C) 2026 Muresan Vlad
#
#   This project is free software; you can redistribute it and/or modify it
#   under the terms of the MIT license. See LICENSE.md for details.
*/

/* CLove's graphics backend interface -- DRAFT, phase 0a.
 *
 * The binding contract is docs/GRAPHICS_BACKEND.md; this header is its C
 * half, and the two change together. Nothing in the engine includes it yet:
 * CMake globs only the .c files directly in src/graphics, and
 * tests/gfx_backend/check.sh compiles it on its own as strict C99. Phase
 * 0b-c puts the existing OpenGL code behind it (src/graphics/backend/gl/),
 * phase 1 adds Metal (src/graphics/backend/metal/).
 *
 * Shape: shared code (the .c files in src/graphics, the API level) calls one
 * function table, `clove_gfx`, chosen at start by the registry in
 * backend.c. A backend is one `const clove_gfx_backend` that fills the
 * table. Shared code never asks which backend it has: what differs is a
 * capability (clove_gfx_caps) or lives behind the table. Everything a backend
 * owns is an opaque handle.
 *
 * Conventions every backend implements the same way (the spec explains each):
 *   - Rectangles (viewport, scissor, readback) have a top-left origin, in the
 *     target's rows as they are displayed (the screen) or sampled with v = 0
 *     at the top (a canvas). Shared code turns the script's bottom-up screen
 *     scissor into this; a GL backend flips back for the screen only.
 *   - Clip space is OpenGL's (z from -w to w) everywhere above this line.
 *     Matrices are column-major float[16], as CMath's mat4x4. A backend whose
 *     API wants z from 0 to w converts in its vertex stage, in one place.
 *   - Writes (buffer_write, texture_write) are ordered as OpenGL orders them:
 *     a draw issued before a write sees the old data, one issued after it the
 *     new. A write never waits for the GPU.
 *   - Nothing is read back from the GPU except pixels by read_pixels().
 *     Filter, wrap and uniform values are kept on the CPU by whoever set them.
 *   - Not thread-safe: the main thread only, as a GL context is.
 */
#ifndef CLOVE_GFX_BACKEND_H
#define CLOVE_GFX_BACKEND_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

struct SDL_Window;

/* Bumped on any change to this header that a backend has to follow. */
#define CLOVE_GFX_INTERFACE_VERSION 1

/* Offsets that stream_alloc() returns and that a Metal backend binds are
 * multiples of this: Metal's constant-buffer offset alignment on macOS and in
 * the iOS Simulator (16 on iOS devices; 256 everywhere keeps one rule). */
#define CLOVE_GFX_RING_ALIGNMENT 256

/* Frames a backend may have queued on the GPU while the CPU records the next
 * one. A GL backend has none of its own (the driver's). */
#define CLOVE_GFX_FRAMES_IN_FLIGHT 3

/* Texture slots a shader may sample: slot 0 is the draw's own texture, the
 * rest are the shader's extra samplers in alphabetical order of their names. */
#define CLOVE_GFX_MAX_TEXTURE_SLOTS 16

/* The z of every 2D vertex, in the 2D projection's eye space (near 0.1, far
 * 100): the middle of the depth range, where it lands on z = 0 in OpenGL's
 * clip space and 0.5 in Metal's, instead of exactly on the near plane, where
 * 0.1 put it. Depth testing is off in 2D, so moving it changes no pixel. */
#define CLOVE_GFX_2D_Z_NEAR 0.1f
#define CLOVE_GFX_2D_Z_FAR 100.0f
#define CLOVE_GFX_2D_Z ((CLOVE_GFX_2D_Z_NEAR + CLOVE_GFX_2D_Z_FAR) * 0.5f)

/* ------------------------------------------------------------------------ */
/* Opaque handles                                                            */
/* ------------------------------------------------------------------------ */

typedef struct clove_gfx_buffer clove_gfx_buffer;
typedef struct clove_gfx_texture clove_gfx_texture;
typedef struct clove_gfx_target clove_gfx_target;
typedef struct clove_gfx_shader clove_gfx_shader;

/* The screen as a target: the window's framebuffer, the hidden offscreen one
 * (CLOVE_HIDDEN=1), SDL's UIKit framebuffer on iOS GL, or Metal's offscreen
 * screen texture that end_frame() copies into the drawable. */
#define CLOVE_GFX_SCREEN ((clove_gfx_target *)0)

/* ------------------------------------------------------------------------ */
/* Enumerations (CLove's own values; no API's constants cross this line)     */
/* ------------------------------------------------------------------------ */

typedef enum { CLOVE_GFX_BUFFER_VERTEX, CLOVE_GFX_BUFFER_INDEX } clove_gfx_buffer_kind;

/* A hint for where the data lives. Every usage has the same write semantics. */
typedef enum {
    CLOVE_GFX_USAGE_STATIC,  /* written once or rarely (image quads, models) */
    CLOVE_GFX_USAGE_DYNAMIC, /* rewritten now and then (batches, meshes) */
    CLOVE_GFX_USAGE_STREAM   /* rewritten every frame (particles) */
} clove_gfx_usage;

/* buffer_write() flags. */
enum {
    /* Bytes outside the written range keep their contents. */
    CLOVE_GFX_WRITE_KEEP = 0,
    /* Bytes outside the written range become undefined: glBufferData(NULL)
     * followed by the write, as a batch upload does today. */
    CLOVE_GFX_WRITE_DISCARD = 1u << 0
};

/* Texture formats. What a shader samples is fixed per format, so a backend
 * without swizzles expands ALPHA8 and LUMINANCE_ALPHA8 to RGBA8 on upload.
 * RGB images are expanded to RGBA8 by shared code (alpha 255), which samples
 * the same as GL's RGB8. */
typedef enum {
    CLOVE_GFX_FORMAT_RGBA8,           /* samples (r, g, b, a) */
    CLOVE_GFX_FORMAT_ALPHA8,          /* one channel; samples (1, 1, 1, r) */
    CLOVE_GFX_FORMAT_LUMINANCE_ALPHA8 /* two channels; samples (r, r, r, g) */
} clove_gfx_format;

typedef enum { CLOVE_GFX_FILTER_NEAREST, CLOVE_GFX_FILTER_LINEAR } clove_gfx_filter;

typedef enum {
    CLOVE_GFX_MIP_NONE,
    CLOVE_GFX_MIP_NEAREST,
    CLOVE_GFX_MIP_LINEAR
} clove_gfx_mip_filter;

typedef enum { CLOVE_GFX_WRAP_CLAMP, CLOVE_GFX_WRAP_REPEAT } clove_gfx_wrap;

/* The seven blend modes, in graphics_BlendMode's order. Factors per mode are
 * in docs/GRAPHICS_BACKEND.md and must match graphics.c's today. */
typedef enum {
    CLOVE_GFX_BLEND_ADDITIVE,
    CLOVE_GFX_BLEND_ALPHA,
    CLOVE_GFX_BLEND_SUBTRACTIVE,
    CLOVE_GFX_BLEND_MULTIPLICATIVE,
    CLOVE_GFX_BLEND_PREMULTIPLIED,
    CLOVE_GFX_BLEND_REPLACE,
    CLOVE_GFX_BLEND_SCREEN
} clove_gfx_blend;

typedef enum {
    CLOVE_GFX_COMPARE_NEVER,
    CLOVE_GFX_COMPARE_LESS,
    CLOVE_GFX_COMPARE_EQUAL,
    CLOVE_GFX_COMPARE_LEQUAL,
    CLOVE_GFX_COMPARE_GREATER,
    CLOVE_GFX_COMPARE_NOTEQUAL,
    CLOVE_GFX_COMPARE_GEQUAL,
    CLOVE_GFX_COMPARE_ALWAYS
} clove_gfx_compare;

/* No fans and no loops: shared code turns a fan into a triangle list
 * (0, i, i + 1) and a loop into a strip that repeats its first vertex. */
typedef enum {
    CLOVE_GFX_POINTS,
    CLOVE_GFX_LINES,
    CLOVE_GFX_LINE_STRIP,
    CLOVE_GFX_TRIANGLES,
    CLOVE_GFX_TRIANGLE_STRIP
} clove_gfx_primitive;

typedef enum {
    CLOVE_GFX_INDEX_NONE, /* a non-indexed draw */
    CLOVE_GFX_INDEX_U16,
    CLOVE_GFX_INDEX_U32
} clove_gfx_index_type;

/* The vertex layouts. Fixed: a backend builds its vertex descriptors from
 * these and nothing else. Colour is four floats in both, and values above
 * 1.0 must reach the shader unchanged (Idolbreakers carries its hit flash in
 * the red channel, up to about 3.0). */
typedef enum {
    CLOVE_GFX_LAYOUT_2D, /* clove_gfx_vertex_2d, locations 0 pos, 1 uv, 2 colour */
    CLOVE_GFX_LAYOUT_3D  /* clove_gfx_vertex_3d, the same locations */
} clove_gfx_layout;

typedef struct {
    float pos[2];
    float uv[2];
    float color[4];
} clove_gfx_vertex_2d; /* 32 bytes, the same as graphics_Vertex */

typedef struct {
    float pos[3];
    float uv[2];
    float color[4];
} clove_gfx_vertex_3d; /* 36 bytes, the same as render.c's Vertex */

/* clear() flags. */
enum { CLOVE_GFX_CLEAR_COLOR = 1u << 0, CLOVE_GFX_CLEAR_DEPTH = 1u << 1 };

/* What end_frame() does with the frame. */
typedef enum {
    CLOVE_GFX_PRESENT,  /* to the window */
    CLOVE_GFX_OFFSCREEN /* a hidden run: finish the frame, show nothing */
} clove_gfx_frame_end;

/* init() flags. */
enum {
    CLOVE_GFX_WINDOW_HIDDEN = 1u << 0, /* CLOVE_HIDDEN=1: never shown */
    CLOVE_GFX_WINDOW_RESIZABLE = 1u << 1,
    CLOVE_GFX_WINDOW_FULLSCREEN = 1u << 2,
    CLOVE_GFX_WINDOW_BORDERLESS = 1u << 3,
    CLOVE_GFX_WINDOW_HIGH_DENSITY = 1u << 4 /* iOS: pixels, not points */
};

/* clove_gfx_caps.flags: capabilities shared code adapts to. */
enum {
    /* Lines wider than 1 are drawn by shared code as triangles (the ios-port
     * branch's buildWideLine); without it the width goes in the draw and the
     * backend does what its API does (desktop core GL: 1 pixel). */
    CLOVE_GFX_CAP_WIDE_LINES_AS_TRIANGLES = 1u << 0,
    /* end_frame(CLOVE_GFX_PRESENT) waits for the display when vsync is on.
     * Without it shared code paces the frame on the CPU, as ios_pace() does
     * on iOS GL and graphics_presentHidden() in a hidden run. */
    CLOVE_GFX_CAP_PRESENT_PACES = 1u << 1,
    /* clove_gfx_sampler.lod_bias is honoured (GL desktop; Metal from
     * macOS/iOS 26). Without it the bias is ignored. */
    CLOVE_GFX_CAP_LOD_BIAS = 1u << 2,
    /* Anisotropic filtering is available (max_anisotropy > 1). */
    CLOVE_GFX_CAP_ANISOTROPY = 1u << 3
};

/* A shader's uniform types, as reflection reports them. */
typedef enum {
    CLOVE_GFX_UNIFORM_FLOAT,
    CLOVE_GFX_UNIFORM_VEC2,
    CLOVE_GFX_UNIFORM_VEC3,
    CLOVE_GFX_UNIFORM_VEC4,
    CLOVE_GFX_UNIFORM_INT,
    CLOVE_GFX_UNIFORM_IVEC2,
    CLOVE_GFX_UNIFORM_IVEC3,
    CLOVE_GFX_UNIFORM_IVEC4,
    CLOVE_GFX_UNIFORM_BOOL,
    CLOVE_GFX_UNIFORM_BVEC2,
    CLOVE_GFX_UNIFORM_BVEC3,
    CLOVE_GFX_UNIFORM_BVEC4,
    CLOVE_GFX_UNIFORM_MAT2,
    CLOVE_GFX_UNIFORM_MAT3,
    CLOVE_GFX_UNIFORM_MAT4,
    CLOVE_GFX_UNIFORM_SAMPLER_2D
} clove_gfx_uniform_type;

/* clove_gfx_uniform.flags */
enum {
    /* One of the per-draw built-ins (projection, view, model, textureRect,
     * size, color, tex). Listed so a lookup by name finds it, as
     * glGetUniformLocation does; shader_uniform() on it lasts only until the
     * next draw, which sets it again. */
    CLOVE_GFX_UNIFORM_BUILTIN = 1u << 0
};

/* How shader_new() treats its sources. */
typedef enum {
    /* LÖVE-style bodies: the vertex source defines position() (or is NULL),
     * the fragment source effect() (or is NULL). The backend wraps them in
     * its own dialect's header and footer: today's list_shaders.h text for
     * GLSL 3.30 and GLSL ES 3.00, a #version 450 variant for translation to
     * MSL. Uses the built-in block and LAYOUT_2D. */
    CLOVE_GFX_SHADER_LOVE_2D,
    /* Complete GLSL 3.30 core sources, used as they are (the 3D world
     * shader). No built-in block; every uniform is the shader's own. */
    CLOVE_GFX_SHADER_GLSL_330
} clove_gfx_shader_kind;

typedef enum {
    CLOVE_GFX_SHADER_OK,
    CLOVE_GFX_SHADER_VERTEX_ERROR,
    CLOVE_GFX_SHADER_FRAGMENT_ERROR,
    CLOVE_GFX_SHADER_LINK_ERROR, /* also a translation failure on Metal */
    CLOVE_GFX_SHADER_UNSUPPORTED /* a dialect gap the translator refuses */
} clove_gfx_shader_status;

/* ------------------------------------------------------------------------ */
/* Plain structs                                                             */
/* ------------------------------------------------------------------------ */

/* Pixels, top-left origin (see the conventions above). */
typedef struct {
    int x;
    int y;
    int w;
    int h;
} clove_gfx_rect;

typedef struct {
    const char *title;
    int width; /* points on desktop, as SDL_CreateWindow takes them */
    int height;
    uint32_t flags; /* CLOVE_GFX_WINDOW_* */
    /* Samples per pixel for the screen; the backend falls back to 0 when the
     * system refuses, and reports what it got in caps.screen_samples. */
    int msaa_samples;
    int swap_interval; /* 1 = vsync, 0 = off */
} clove_gfx_init_desc;

typedef struct {
    const char *name;        /* "gl" or "metal": for logs, never compared */
    const char *api_version; /* GL_VERSION, or "Metal" and the GPU family */
    const char *shading_version;
    const char *vendor;
    const char *renderer;
    int max_texture_size;
    int max_texture_slots; /* <= CLOVE_GFX_MAX_TEXTURE_SLOTS */
    float max_anisotropy;  /* 1 without anisotropy */
    int screen_samples;    /* what the screen actually has */
    uint32_t flags;        /* CLOVE_GFX_CAP_* */
} clove_gfx_caps;

typedef struct {
    int width;
    int height;
    clove_gfx_format format;
    bool mipmaps;       /* room for a mip chain; texture_mipmaps() fills it */
    bool render_target; /* a canvas's colour texture */
    /* Tightly packed rows, top row first, or NULL for undefined contents. */
    const void *pixels;
} clove_gfx_texture_desc;

/* A texture's sampling state, kept on the texture (GL texture parameters;
 * Metal: a cached MTLSamplerState). */
typedef struct {
    clove_gfx_filter min;
    clove_gfx_filter mag;
    clove_gfx_mip_filter mip;
    clove_gfx_wrap wrap_u;
    clove_gfx_wrap wrap_v;
    float max_anisotropy; /* 1 = off */
    float lod_bias;       /* see CLOVE_GFX_CAP_LOD_BIAS */
} clove_gfx_sampler;

/* The per-draw built-ins of a LOVE_2D shader, laid out as the std140 block
 *
 *   layout(std140) uniform CloveBuiltins {
 *       mat4 projection; mat4 view; mat4 model;
 *       vec4 textureRect;  // offset in xy, scale in zw (GLSL 3.30: a mat2)
 *       vec2 size;
 *       vec4 color;
 *   };
 *
 * 240 bytes: a Metal backend passes it with setVertexBytes and
 * setFragmentBytes (under 4 KB, no buffer); a GL backend sets the loose
 * uniforms of today's header from it, one glUniform call each. */
typedef struct {
    float projection[16]; /* after device_projection() */
    float view[16];
    float model[16];
    float texture_rect[4];
    float size[2];
    float pad_[2];
    float color[4];
} clove_gfx_builtins;

typedef struct {
    const char *name; /* without "[0]" */
    clove_gfx_uniform_type type;
    int elements; /* array length, 1 for a scalar */
    /* Byte offset in the shader's user block on backends that have one
     * (Metal); -1 for samplers and on GL. */
    int offset;
    /* Texture slot of a sampler (0 for the draw's own, 1.. for the others in
     * alphabetical order); -1 for everything else. */
    int slot;
    uint32_t flags; /* CLOVE_GFX_UNIFORM_* */
} clove_gfx_uniform;

/* What a shader takes, sorted by name (strcmp), so shared code can bsearch it
 * as graphics_Shader_getUniform() does today. Owned by the shader, valid
 * until shader_free(). */
typedef struct {
    int count;
    const clove_gfx_uniform *uniforms;
    int user_block_size; /* bytes; 0 on GL */
} clove_gfx_reflection;

typedef struct {
    clove_gfx_shader_kind kind;
    const char *vertex;   /* LOVE_2D: NULL for the default position() */
    const char *fragment; /* LOVE_2D: NULL for the default effect() */
    /* The sampler that slot 0 (the draw's texture) binds: NULL for "tex",
     * the LOVE_2D name; the 3D world shader says "atlas". */
    const char *main_sampler;
} clove_gfx_shader_desc;

typedef struct {
    clove_gfx_shader_status status;
    /* The compiler's or translator's log, malloc'd, or NULL. The caller frees
     * it. */
    char *log;
} clove_gfx_shader_result;

typedef struct {
    clove_gfx_primitive primitive;
    clove_gfx_layout layout;
    clove_gfx_buffer *vertex_buffer;
    size_t vertex_offset;           /* bytes */
    clove_gfx_buffer *index_buffer; /* NULL with CLOVE_GFX_INDEX_NONE */
    size_t index_offset;            /* bytes */
    clove_gfx_index_type index_type;
    uint32_t first;                     /* first vertex of a non-indexed draw */
    uint32_t count;                     /* indices, or vertices when non-indexed */
    clove_gfx_texture *texture;         /* slot 0; NULL: a 1x1 white texture */
    const clove_gfx_builtins *builtins; /* NULL for a GLSL_330 shader */
    float line_width; /* LINES and LINE_STRIP; see CLOVE_GFX_CAP_WIDE_LINES_AS_TRIANGLES */
} clove_gfx_draw;

/* ------------------------------------------------------------------------ */
/* The function table: one per backend (the members), picked by the registry */
/* ------------------------------------------------------------------------ */

typedef struct clove_gfx_backend {
    /* "gl", "metal": what CLOVE_GFX=<name> picks. */
    const char *name;

    /* --- Device (5) ------------------------------------------------------ */

    /* Creates the window (SDL_WINDOW_OPENGL or SDL_WINDOW_METAL, hidden when
     * asked) and the context or device, and sets the state shared code
     * expects: blending on with today's initial factors (ALPHA for colour,
     * and SRC_ALPHA / ONE_MINUS_SRC_ALPHA for alpha too until the first
     * blend() call: a quirk kept for parity, the spec's 5.14), no depth test
     * and no depth writes, no scissor, full colour mask, the screen bound,
     * the viewport the whole window. Falls back to fewer samples itself.
     * Returns false, with nothing left behind and no window, when this
     * backend cannot run here (no Metal device, no GL 3.3): the registry
     * then tries the next one. Logs why. */
    bool (*init)(const clove_gfx_init_desc *desc, struct SDL_Window **window);
    /* Waits for the GPU, frees everything the backend still holds (deferred
     * frees too) and destroys the context and the window. */
    void (*shutdown)(void);
    void (*caps)(clove_gfx_caps *out);
    /* The window is now width x height points, pixel_width x pixel_height
     * pixels: resize the screen (a hidden offscreen framebuffer, a Metal
     * screen texture and drawable size). Its contents are undefined after. */
    void (*resize)(int width, int height, int pixel_width, int pixel_height);
    /* 1 waits for the display at present, 0 does not. */
    void (*set_vsync)(int interval);

    /* --- Frame (4) ------------------------------------------------------- */

    /* Opens a frame. Shared code calls it before the first state, clear,
     * draw or write of a frame (lazily, so love_update may draw). Metal waits
     * here for a free frame slot and rewinds that slot's ring region. */
    void (*begin_frame)(void);
    /* Closes the frame. PRESENT: a GL backend swaps; a Metal backend takes
     * the drawable now, as late as it can, copies the screen into it and
     * presents -- and when there is no drawable (window hidden by the system,
     * minimised) it skips the copy and the present and still commits.
     * OFFSCREEN: commits (glFlush) and shows nothing. Frees deferred until
     * this frame completes on the GPU are queued here. */
    void (*end_frame)(clove_gfx_frame_end how);
    /* Copies rect of target into rgba, RGBA8, rows top-down, tightly packed:
     * the same bytes on every backend (GL flips the screen's rows; Metal
     * converts BGRA). Reads the multisampled screen resolved. May be called
     * mid-frame (a screenshot is taken after love_draw, before the swap): it
     * finishes what was drawn, waits for it, reads, and lets drawing continue
     * on top. False if rect is outside the target or memory runs out. */
    bool (*read_pixels)(clove_gfx_target *target, const clove_gfx_rect *rect, unsigned char *rgba);
    /* Turns shared code's projection -- top-down for every target: ortho(0,
     * w, h, 0) -- into what this backend's shaders take for target. GL: a
     * canvas gets its y row negated (exactly the old ortho(0, w, 0, h), bit
     * for bit), the screen is unchanged. Metal: unchanged for every target.
     * Only the y flip lives here; the depth range does not (see the spec). */
    void (*device_projection)(const float projection[16], const clove_gfx_target *target,
                              float out[16]);

    /* --- Buffers (4) ----------------------------------------------------- */

    /* size bytes; data may be NULL (undefined contents). */
    clove_gfx_buffer *(*buffer_new)(clove_gfx_buffer_kind kind, clove_gfx_usage usage, size_t size,
                                    const void *data);
    /* Writes size bytes at offset, with glBufferData/glBufferSubData
     * semantics: if the buffer was used by a draw this frame, or by a frame
     * still on the GPU, the backend renames it (new storage; with KEEP the
     * old contents are copied over first) instead of writing in place, so no
     * draw already issued sees the new bytes and nothing waits. On Metal a
     * DYNAMIC or STREAM buffer's new storage is a CLOVE_GFX_RING_ALIGNMENT-
     * aligned region of the frame's ring. offset + size <= the buffer's size. */
    void (*buffer_write)(clove_gfx_buffer *buffer, size_t offset, const void *data, size_t size,
                         uint32_t flags);
    /* Deferred until no frame on the GPU uses it. NULL is ignored. */
    void (*buffer_free)(clove_gfx_buffer *buffer);
    /* Memory for size bytes of transient vertex or index data, valid until
     * end_frame(): fill it through the returned pointer, then draw from
     * (*buffer, *offset). *offset is a multiple of CLOVE_GFX_RING_ALIGNMENT.
     * For geometry that changes every draw (shapes, wide lines). NULL when
     * out of memory. */
    void *(*stream_alloc)(clove_gfx_buffer_kind kind, size_t size, clove_gfx_buffer **buffer,
                          size_t *offset);

    /* --- Textures (5) ---------------------------------------------------- */

    /* Sampler state starts as LINEAR/LINEAR, no mips, CLAMP/CLAMP, no
     * anisotropy, bias 0. NULL on failure. */
    clove_gfx_texture *(*texture_new)(const clove_gfx_texture_desc *desc);
    /* Replaces rect of level 0 with tightly packed rows, top row first, in
     * the texture's format. Ordered like glTexSubImage2D: draws issued before
     * it still sample the old texels (glyphs added to a page mid-frame, a
     * vector image re-rasterized between two draws, love.image.refresh()). */
    void (*texture_write)(clove_gfx_texture *texture, const clove_gfx_rect *rect,
                          const void *pixels);
    /* Rebuilds the mip chain from level 0, ordered like texture_write(). */
    void (*texture_mipmaps)(clove_gfx_texture *texture);
    void (*texture_sampler)(clove_gfx_texture *texture, const clove_gfx_sampler *sampler);
    /* Deferred until no frame on the GPU uses it. NULL is ignored. */
    void (*texture_free)(clove_gfx_texture *texture);

    /* --- Targets (4) ----------------------------------------------------- */

    /* A canvas: draws into color (made with render_target), one sample per
     * pixel, with a depth buffer only if depth is true. */
    clove_gfx_target *(*target_new)(clove_gfx_texture *color, bool depth);
    /* Deferred like texture_free(); does not free the colour texture. */
    void (*target_free)(clove_gfx_target *target);
    /* Where the next draws and clears go: a canvas or CLOVE_GFX_SCREEN. Keeps
     * the viewport, scissor, blend, mask and depth state; shared code sets
     * the viewport and re-sends the scissor converted for the new target. */
    void (*set_target)(clove_gfx_target *target);
    /* Clears the bound target as glClear does: only inside the scissor box
     * when one is set, only the channels the colour mask lets through, at
     * any point in the frame. A Metal backend uses a load action only at the
     * start of a pass with no scissor and a full mask, and otherwise draws a
     * quad inside the pass (colour and/or depth, depth compare ALWAYS) -- the
     * 3D view-model layer clears depth mid-pass. depth is 0..1 in GL's
     * window-space sense (1 = far). DEPTH on a target without depth is
     * ignored. */
    void (*clear)(uint32_t flags, const float rgba[4], float depth);

    /* --- State (5) ------------------------------------------------------- */

    void (*viewport)(const clove_gfx_rect *rect);
    /* NULL turns the scissor off. A box partly outside the target is clipped
     * to it; an empty one makes draws and clears do nothing. */
    void (*scissor)(const clove_gfx_rect *rect);
    void (*blend)(clove_gfx_blend mode);
    void (*color_mask)(bool r, bool g, bool b, bool a);
    /* Depth test, depth writes and the compare function. Ignored while the
     * bound target has no depth buffer. */
    void (*depth)(bool test, bool write, clove_gfx_compare compare);

    /* --- Shaders (5) ----------------------------------------------------- */

    /* Compiles (GL) or translates and compiles (Metal, through shaderxc) a
     * shader. On success fills *reflection and returns the shader; on
     * failure returns NULL and says why in *result. result may be NULL. */
    clove_gfx_shader *(*shader_new)(const clove_gfx_shader_desc *desc,
                                    clove_gfx_reflection *reflection,
                                    clove_gfx_shader_result *result);
    void (*shader_free)(clove_gfx_shader *shader);
    /* The shader the next draws use. */
    void (*shader_use)(clove_gfx_shader *shader);
    /* Sets count elements of reflection.uniforms[index], starting at element
     * 0, from CLove's packing: floats, int32 for ints and bools, matrices
     * column-major and tightly packed (mat3 is 9 floats). The value lasts
     * until it is set again, across draws and frames, as in a GL program; on
     * Metal it goes into the shader's CPU copy of its user block, uploaded at
     * the next draw that uses the shader, only if it changed (or if its last
     * upload sits in a ring region of an earlier frame). */
    void (*shader_uniform)(clove_gfx_shader *shader, int index, int count, const void *data);
    /* The texture an extra sampler slot (1..) samples; NULL unbinds. Lasts
     * until changed, like a uniform. */
    void (*shader_texture)(clove_gfx_shader *shader, int slot, clove_gfx_texture *texture);

    /* --- Draw (1) -------------------------------------------------------- */

    /* One draw with the current target, state and shader. On Metal it picks
     * (or builds) the pipeline state for (shader, layout, blend, colour
     * mask, target colour format, sample count, depth format) and the depth
     * state for (test, write, compare), and every vertex function writes the
     * point size (1.0). */
    void (*draw)(const clove_gfx_draw *draw);
} clove_gfx_backend;

/* ------------------------------------------------------------------------ */
/* The registry (backend.c)                                                  */
/* ------------------------------------------------------------------------ */

/* The backend in use after clove_gfx_start(), NULL before. Shared code calls
 * clove_gfx->draw(...) and so on. */
extern const clove_gfx_backend *clove_gfx;

/* Tries the registered backends in order -- Metal, then GL -- and keeps the
 * first whose init() succeeds. CLOVE_GFX=gl or CLOVE_GFX=metal in the
 * environment tries only that one (and fails if it cannot run). Returns
 * false when none could start. */
bool clove_gfx_start(const clove_gfx_init_desc *desc, struct SDL_Window **window);

/* shutdown() on the backend in use; clove_gfx is NULL afterwards. */
void clove_gfx_stop(void);

#ifdef __cplusplus
}
#endif

#endif /* CLOVE_GFX_BACKEND_H */
