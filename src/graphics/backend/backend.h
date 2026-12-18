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
 * tests/gfx_backend/check.sh compiles it on its own as strict C99, C++11
 * and Objective-C with ARC. Phase 0b-c puts the existing OpenGL code behind
 * it (src/graphics/backend/gl/); the Metal backend, one file
 * (src/graphics/backend/metal/metal_backend.m, under 5,000 lines), is being
 * built against this draft.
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
 *     API wants z from 0 to w converts in its vertex stage, in one place:
 *     Metal by SPIRV-Cross's depth fix-up in every shader it translates
 *     (every shader: no MSL is written by hand, built-ins included). The
 *     projection on the CPU only flips a canvas's y (device_projection).
 *   - Writes (buffer_write, texture_write) are ordered as OpenGL orders them,
 *     at any time, in a frame or outside one: a draw issued before a write
 *     sees the old data, one issued after it the new. A write never waits
 *     for the GPU.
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

/* Bumped on any change to this header that a backend has to follow.
 * 2: CLOVE_GFX_UNIFORM_OTHER, and the rules the GL backend's review settled
 * (texture_write's NULL rect, screen_samples, PRESENT_PACES in hidden runs,
 * target_free of the bound canvas, ownership at shutdown). */
#define CLOVE_GFX_INTERFACE_VERSION 2

/* Offsets that stream_alloc() returns and that a Metal backend binds are
 * multiples of this: Metal's constant-buffer offset alignment on macOS and in
 * the iOS Simulator (Apple: "generally, iOS requires an alignment of 4
 * bytes" on devices; LÖVE uses 16 there). 256 everywhere keeps one rule. */
#define CLOVE_GFX_RING_ALIGNMENT 256

/* Frames a backend may have queued on the GPU while the CPU records the next
 * one. A GL backend has none of its own (the driver's). */
#define CLOVE_GFX_FRAMES_IN_FLIGHT 3

/* Texture slots a shader may sample: slot 0 is the draw's own texture, the
 * rest are the shader's extra samplers in alphabetical order of their names.
 * 16 is Metal's sampler limit per stage. love.graphics.getMaxTextureUnits()
 * reports caps.max_texture_slots from phase 0c on (GL's
 * GL_MAX_COMBINED_TEXTURE_IMAGE_UNITS before: a script-visible change). */
#define CLOVE_GFX_MAX_TEXTURE_SLOTS 16

/* The 2D depth range. Every 2D vertex stays at z = 0.1 in eye space, as
 * today, but the near plane moves from 0.1 to -100: 0.1 then lands at
 * z = 0.001 in OpenGL's clip space and 0.5005 in Metal's, not exactly on
 * the near plane (a rounding away from being clipped, and the iOS Simulator
 * has no depth clamp). Only the z row of the projection changes, so x and y
 * are bit for bit today's; whatever a script moves with translate(x, y, z)
 * or scale(x, y, z) to an eye z from 0.1 to 100 is still drawn, and so is
 * what it moves to an eye z from -100 to 0.1, which was clipped before. */
#define CLOVE_GFX_2D_Z 0.1f
#define CLOVE_GFX_2D_Z_NEAR (-100.0f)
#define CLOVE_GFX_2D_Z_FAR 100.0f

/* The float counts of this header's arrays: a column-major 4x4 matrix, a
 * vec4 (an RGBA colour, a texture rect) and a 3D position. */
#define CLOVE_GFX_MAT4_FLOATS 16
#define CLOVE_GFX_VEC4_FLOATS 4
#define CLOVE_GFX_VEC3_FLOATS 3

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
 * in docs/GRAPHICS_BACKEND.md and must match graphics.c's today. A backend
 * also has an eighth, internal state that no call selects: the one init()
 * leaves (ALPHA, but SRC_ALPHA / ONE_MINUS_SRC_ALPHA for alpha too), which
 * lasts until the first blend() call. A pipeline cache keys it apart. */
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
    float color[CLOVE_GFX_VEC4_FLOATS];
} clove_gfx_vertex_2d; /* 32 bytes, the same as graphics_Vertex */

typedef struct {
    float pos[CLOVE_GFX_VEC3_FLOATS];
    float uv[2];
    float color[CLOVE_GFX_VEC4_FLOATS];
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
    CLOVE_GFX_WINDOW_HIGH_DENSITY = 1u << 4, /* iOS: pixels, not points */
    /* CLOVE_HIDDEN=offscreen, with WINDOW_HIDDEN: never draw into the hidden
     * window's own framebuffer (GL; Metal never does). */
    CLOVE_GFX_WINDOW_OFFSCREEN = 1u << 5,
    /* Created hidden (SDL_WINDOW_HIDDEN) for shared code to show with the
     * first frame, and in every other way a shown window: no hidden run,
     * none of WINDOW_HIDDEN's screen, pacing or caps. The backend never
     * shows the window itself. Mutually exclusive with WINDOW_HIDDEN (a
     * hidden run never shows late); given both, the run is hidden. */
    CLOVE_GFX_WINDOW_SHOW_LATER = 1u << 6
};

/* clove_gfx_caps.flags: capabilities shared code adapts to. */
enum {
    /* Lines wider than 1 are drawn by shared code as triangles (the ios-port
     * branch's buildWideLine); without it the width goes in the draw and the
     * backend does what its API does (desktop core GL: 1 pixel). */
    CLOVE_GFX_CAP_WIDE_LINES_AS_TRIANGLES = 1u << 0,
    /* end_frame(CLOVE_GFX_PRESENT) waits for the display when vsync is on.
     * Without it shared code paces the frame on the CPU, as ios_pace() does
     * on iOS GL and graphics_presentHidden() in a hidden run. Never set in a
     * hidden run (CLOVE_GFX_WINDOW_HIDDEN), on any backend: nothing waits
     * there, so shared code paces it. */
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
    CLOVE_GFX_UNIFORM_SAMPLER_2D,
    /* A type this list cannot name (uint and uvecN, samplerCube, sampler3D,
     * array and shadow samplers, non-square matrices). Reflected, so a
     * lookup by name finds it as glGetUniformLocation does; shader_uniform()
     * and shader_texture() on it are accepted and do nothing, as such sends
     * did nothing before the backends. */
    CLOVE_GFX_UNIFORM_OTHER
} clove_gfx_uniform_type;

/* clove_gfx_uniform.flags */
enum {
    /* One of the per-draw built-ins of a LOVE_2D shader (projection, view,
     * model, textureRect, size, color, tex). Listed so a lookup by name finds
     * it, as glGetUniformLocation does; shader_uniform() on it lasts only
     * until the next draw, which sets it again. Its offset is -1: it is not
     * in the user block. tex is the only BUILTIN sampler: a GLSL_330
     * shader's main sampler (the 3D world's "atlas") takes slot 0 but is not
     * BUILTIN, as that kind has no built-ins. */
    CLOVE_GFX_UNIFORM_BUILTIN = 1u << 0
};

/* How shader_new() treats its sources. */
typedef enum {
    /* LÖVE-style bodies: the vertex source defines position() (or is NULL),
     * the fragment source effect() (or is NULL). The backend wraps them in
     * its own dialect's header and footer: today's list_shaders.h text for
     * GLSL 3.30 and GLSL ES 3.00, and for translation to MSL shaderxc's
     * "#version 330 core" variant, with the built-ins in a std140 block.
     * Uses the built-in block and LAYOUT_2D. */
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
    /* What a backend refuses, named in the log: on a translating backend a
     * uniform with an initialiser (refused, never pre-filled), a named
     * uniform block, a user block over 64 KB; on GL ES a GLSL_330 shader
     * ("3D shaders are desktop-only"). */
    CLOVE_GFX_SHADER_UNSUPPORTED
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
    /* Samples per pixel for the screen; the backend falls back to fewer
     * (down to 0) when the system refuses one (Metal: a count the device
     * does not support, or 2 in the iOS Simulator), and reports what it got
     * in caps.screen_samples. */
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
    int max_texture_slots; /* <= CLOVE_GFX_MAX_TEXTURE_SLOTS; getMaxTextureUnits() */
    float max_anisotropy;  /* 1 without anisotropy */
    int screen_samples;    /* what the screen has: 1 when single-sampled, never 0
                            * (GL: max(1, GL_SAMPLES)) */
    uint32_t flags;        /* CLOVE_GFX_CAP_* */
} clove_gfx_caps;

typedef struct {
    int width;
    int height;
    clove_gfx_format format;
    /* Room for a mip chain now. Only a hint: texture_mipmaps() gives any
     * texture a chain when it first needs one, as GL does. */
    bool mipmaps;
    bool render_target; /* a canvas's colour texture */
    /* Tightly packed rows, top row first, or NULL for zeros (transparent
     * black) on every backend: a glyph page's padding around each glyph is
     * never written and is sampled at the glyph's edges, and a canvas may be
     * drawn before anything clears it. */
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
    float projection[CLOVE_GFX_MAT4_FLOATS]; /* after device_projection() */
    float view[CLOVE_GFX_MAT4_FLOATS];
    float model[CLOVE_GFX_MAT4_FLOATS];
    float texture_rect[CLOVE_GFX_VEC4_FLOATS];
    float size[2];
    /* Reserved, 8 bytes at offset 216: kept free for a target height and a
     * flip flag, should gl_FragCoord's origin ever be emulated (it is not:
     * the translator only reports a shader that reads it, and the flip is
     * the backend's to decide). */
    float pad_[2];
    float color[CLOVE_GFX_VEC4_FLOATS];
} clove_gfx_builtins;

typedef struct {
    const char *name; /* without "[0]" */
    /* The declared type. A bool is a 32-bit integer in a SPIR-V block, and
     * SPIRV-Cross reports it as uint: CLove has no uint uniforms (no send
     * reaches one on GL), so a backend that translates reports uint as BOOL
     * (uvecN as BVECN). */
    clove_gfx_uniform_type type;
    int elements; /* array length, 1 for a scalar */
    /* Where it lives in the shader's user block on backends that have one
     * (Metal): a std140 block, glslang's layout for a SPIR-V uniform block,
     * so a bool takes 4 bytes, an array element of a scalar or vector 16, a
     * mat3 column 16. Byte offset of element 0; bytes from one element to
     * the next (0 unless an array); bytes from one matrix column to the next
     * (0 unless a matrix). shader_uniform() scatters CLove's tightly packed
     * values along these strides. All -1/0 for samplers, for BUILTIN
     * members and on GL. */
    int offset;
    int array_stride;
    int matrix_stride;
    /* Texture slot of a sampler (0 for the draw's own, 1.. for the others in
     * alphabetical order); -1 for everything else. */
    int slot;
    uint32_t flags; /* CLOVE_GFX_UNIFORM_* */
} clove_gfx_uniform;

/* What a shader takes, sorted by name (strcmp), so shared code can bsearch it
 * as graphics_Shader_getUniform() does today. Owned by the shader, valid
 * until shader_free(). GL lists the uniforms the driver keeps active, as
 * glGetActiveUniform does; a translating backend lists every one declared,
 * used or not. */
typedef struct {
    int count;
    const clove_gfx_uniform *uniforms;
    /* Bytes, rounded up to a multiple of 16 (MSL rounds a struct's size up
     * to its alignment, and Metal's debug layer checks a bound length
     * against it); 0 on GL. */
    int user_block_size;
} clove_gfx_reflection;

typedef struct {
    clove_gfx_shader_kind kind;
    const char *vertex;   /* LOVE_2D: NULL for the default position() */
    const char *fragment; /* LOVE_2D: NULL for the default effect() */
    /* The sampler that slot 0 (the draw's texture) binds: NULL for "tex",
     * the LOVE_2D name; the 3D world shader says "atlas". */
    const char *main_sampler;
} clove_gfx_shader_desc;

/* What shader_new() says, on success too: love.graphics.getShaderWarnings()
 * returns the three logs under "vertex shader:", "pixel shader:" and
 * "program:". Each is malloc'd or NULL; the caller frees them. GL: each
 * stage's compile log, and the program log empty, as shader.c keeps them
 * today. A translating backend: the translator's log of each stage, and in
 * the program log what linking, translation and the platform's compiler
 * said. On failure the log of the step that failed says why. */
typedef struct {
    clove_gfx_shader_status status;
    char *vertex_log;
    char *fragment_log;
    char *program_log;
} clove_gfx_shader_result;

typedef struct {
    clove_gfx_primitive primitive;
    clove_gfx_layout layout;
    clove_gfx_buffer *vertex_buffer;
    size_t vertex_offset;           /* bytes */
    clove_gfx_buffer *index_buffer; /* NULL with CLOVE_GFX_INDEX_NONE */
    /* Bytes, a multiple of 4 (Metal requires it). Shared code guarantees it;
     * until it does, a backend that needs it copies misaligned indices into
     * its ring. */
    size_t index_offset;
    clove_gfx_index_type index_type;
    uint32_t first; /* first vertex of a non-indexed draw */
    uint32_t count; /* indices, or vertices when non-indexed */
    /* Slot 0. NULL: a 1x1 white texture. (Today a textureless mesh drawn
     * with a custom shader samples whatever GL texture unit 0 last had,
     * which depends on unrelated uploads; that is not kept.) The bound
     * canvas's own colour texture, in any slot, is a feedback loop that GL
     * leaves undefined: Metal samples white instead and logs it once. */
    clove_gfx_texture *texture;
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

    /* Creates the window (SDL_WINDOW_OPENGL or SDL_WINDOW_METAL) and the
     * context or device, and sets the state shared code expects: blending on
     * with today's initial factors (ALPHA for colour, and SRC_ALPHA /
     * ONE_MINUS_SRC_ALPHA for alpha too until the first blend() call: a
     * quirk kept for parity, the spec's 5.14), no depth test and no depth
     * writes, no scissor, full colour mask, the screen bound, the viewport
     * the whole window. Falls back to fewer samples itself. On success
     * *window is always a window, also in a hidden run
     * (CLOVE_GFX_WINDOW_HIDDEN): a window that is never shown, where Metal
     * makes no CAMetalLayer and GL may draw into an offscreen framebuffer;
     * hidden runs keep starting SDL's video, and shared code asks the
     * window for sizes, DPI, the safe area and events either way. A
     * windowless start, *window left NULL, exists only in a backend's own
     * unit tests. Returns false, with nothing left behind and no window,
     * when this backend cannot run here (no Metal device, no GL 3.3): the
     * registry then tries the next one. Logs why. SDL's video subsystem must
     * already be initialised: a backend never initialises or quits SDL. */
    bool (*init)(const clove_gfx_init_desc *desc, struct SDL_Window **window);
    /* Waits for the GPU, runs the deferred frees, destroys the backend's own
     * objects (internal shaders and textures, caches, its buffers) and the
     * context and the window. The game's buffers, textures, targets and
     * shaders stay as they are: one freed after shutdown is destroyed at
     * once, never twice; one never freed is the game's leak, as on GL. */
    void (*shutdown)(void);
    void (*caps)(clove_gfx_caps *out);
    /* The window is now width x height points, pixel_width x pixel_height
     * pixels: resize the screen (a hidden offscreen framebuffer, a Metal
     * screen texture and drawable size). Its contents are undefined after.
     * Shared code then sets the viewport and re-sends the scissor, whose
     * top-left conversion depends on the screen's height. The sizes are the
     * ones master gives glViewport (graphics_updateViewport(): the size asked
     * of SDL_SetWindowSize, or a PIXEL_SIZE_CHANGED event's), not an SDL
     * query right after SDL_SetWindowSize: on X11 that still reports the old
     * size until the next event pump. */
    void (*resize)(int width, int height, int pixel_width, int pixel_height);
    /* 1 waits for the display at present, 0 does not. Metal on iOS has no
     * switch for it (CAMetalLayer.displaySyncEnabled is macOS only): 0 is
     * ignored there, as presenting on iOS GL always waits too. */
    void (*set_vsync)(int interval);

    /* --- Frame (5) ------------------------------------------------------- */

    /* Opens a frame. Shared code calls it before the first state, clear,
     * draw or write of a frame (lazily, so love_update may draw). It does
     * not rebind the screen: the bound target persists across frames.
     * Metal waits here for a free frame slot and rewinds that slot's ring
     * region, after moving out the buffers still living there that no draw
     * touched since (see buffer_write): what a frame put in the ring is gone
     * CLOVE_GFX_FRAMES_IN_FLIGHT frames later. */
    void (*begin_frame)(void);
    /* Closes the frame. PRESENT: a GL backend swaps; a Metal backend takes
     * the drawable now, as late as it can, draws the screen texture into it
     * in a render pass of its own (the drawable is framebuffer-only: no blit
     * may touch it) and presents through the command buffer -- and when the
     * window is minimised or occluded, or nextDrawable gives nothing, it
     * skips that pass and the present and still commits. OFFSCREEN (a hidden
     * run): finishes the frame and shows nothing (GL swaps the never-shown
     * window with the swap interval at 0, where its own framebuffer follows
     * a resize; Metal commits). Frees deferred until this frame completes on
     * the GPU are queued here. */
    void (*end_frame)(clove_gfx_frame_end how);
    /* Copies rect of target into rgba, RGBA8, rows top-down, tightly packed:
     * the same bytes on every backend (GL flips the screen's rows; Metal
     * converts BGRA). Reads the multisampled screen resolved. Any target,
     * whichever is bound (a screenshot reads the screen while a canvas may
     * be bound). At any time after init(), also outside a frame (GL on a
     * shown window's own framebuffer: outside a frame that is what the last
     * swap left, which GL leaves undefined; a hidden run uses the window's
     * framebuffer only where its probe saw it kept). Mid-frame
     * (a screenshot is taken after love_draw, before the swap) it finishes
     * what was drawn, waits for it (Metal: commits the frame's upload work
     * before its drawing, as finish() does), reads, and lets drawing
     * continue on top. False if rect is outside the target or memory runs
     * out. */
    bool (*read_pixels)(clove_gfx_target *target, const clove_gfx_rect *rect, unsigned char *rgba);
    /* Turns shared code's projection -- top-down for every target: ortho(0,
     * w, h, 0) -- into what this backend's shaders take for target. GL: a
     * canvas gets its y row negated (exactly the old ortho(0, w, 0, h), bit
     * for bit), the screen is unchanged. Metal: unchanged for every target.
     * Only the y flip lives here; the depth range does not (see the spec). */
    void (*device_projection)(const float projection[CLOVE_GFX_MAT4_FLOATS],
                              const clove_gfx_target *target, float out[CLOVE_GFX_MAT4_FLOATS]);
    /* Submits everything recorded so far and waits until the GPU has done
     * it (glFinish). Shared code calls it when an iOS app goes to the
     * background, where iOS ends an app with GPU work in flight, and draws
     * nothing until the app is back. Metal: commits the frame's upload
     * command buffer, then its render command buffer, and waits for both;
     * the frame stays open and later work goes to a new pair. */
    void (*finish)(void);

    /* --- Buffers (4) ----------------------------------------------------- */

    /* size bytes; data may be NULL (undefined contents). */
    clove_gfx_buffer *(*buffer_new)(clove_gfx_buffer_kind kind, clove_gfx_usage usage, size_t size,
                                    const void *data);
    /* Writes size bytes at offset, with glBufferData/glBufferSubData
     * semantics: if the buffer was used by a draw this frame, or by a frame
     * still on the GPU, the backend renames it (new storage; with KEEP the
     * old contents are copied over first) instead of writing in place, so no
     * draw already issued sees the new bytes and nothing waits. A buffer
     * keeps its contents for as long as it lives, whether it is drawn every
     * frame, skipped for many or written outside any frame (love_load). On
     * Metal a renamed DYNAMIC or STREAM buffer lives in a
     * CLOVE_GFX_RING_ALIGNMENT-aligned region of the current frame's ring
     * (a STATIC one in dedicated storage). Draws never bind an earlier
     * frame's ring region: at bind time the backend moves such a buffer
     * first (copied forward into this frame's ring if it was written in the
     * previous frame, else into dedicated storage, once), and begin_frame()'s
     * rewind moves the residents no draw touched since. offset + size <= the
     * buffer's size; a bigger buffer is buffer_free() and buffer_new(). */
    void (*buffer_write)(clove_gfx_buffer *buffer, size_t offset, const void *data, size_t size,
                         uint32_t flags);
    /* Deferred until no frame on the GPU uses it. NULL is ignored. */
    void (*buffer_free)(clove_gfx_buffer *buffer);
    /* Memory for size bytes of transient vertex or index data: fill it
     * through the returned pointer, then draw from (*buffer, *offset) before
     * the next stream_alloc() of the same kind (the GL backend uploads a
     * stream chunk at its draw, as geometry.c uploads each shape, and starts
     * the chunk over at the next allocation; Metal keeps it until
     * end_frame()). *offset is a multiple of CLOVE_GFX_RING_ALIGNMENT. For
     * geometry that changes every draw (shapes, wide lines). NULL outside a
     * frame and when out of memory. */
    void *(*stream_alloc)(clove_gfx_buffer_kind kind, size_t size, clove_gfx_buffer **buffer,
                          size_t *offset);

    /* --- Textures (5) ---------------------------------------------------- */

    /* Sampler state starts as GL leaves what CLove does not set:
     * LINEAR/LINEAR (every creation site sets these), no mips, REPEAT/REPEAT,
     * no anisotropy, bias 0. REPEAT matters: canvases and a font's first
     * glyph page never set a wrap mode, so they sample with GL's default
     * REPEAT, and a canvas drawn scaled shows it at its edges (shader_hdr:
     * pixels (189, 250) and (100, 289) are 27,27,28 and 29,29,29 over a
     * background of 32). Images set CLAMP themselves. NULL on failure. */
    clove_gfx_texture *(*texture_new)(const clove_gfx_texture_desc *desc);
    /* Replaces rect of level 0 (NULL: all of level 0) with tightly packed
     * rows, top row first, in the texture's format. GL semantics at any time, in a frame or outside
     * one: ordered like glTexSubImage2D, draws issued before it still sample
     * the old texels (glyphs added to a page mid-frame, a vector image
     * re-rasterized between two draws, love.image.refresh()). Metal takes
     * the cheapest path that keeps that order: in place when no GPU work
     * uses the texture; a spare backing for a whole write to a busy one; the
     * upload command buffer, committed before the frame, for a region the
     * frame has not used, neither sampled nor drawn into as a target (a
     * pending clear of that canvas counts as a write and rules this out too);
     * a pass break last. A new size or format is texture_free() and
     * texture_new(), after which shared code sends the sampler state it
     * keeps again. */
    void (*texture_write)(clove_gfx_texture *texture, const clove_gfx_rect *rect,
                          const void *pixels);
    /* Rebuilds the mip chain from level 0, ordered like texture_write(), as
     * glGenerateMipmap. A texture made without room for a chain gets one
     * first, behind the same handle: Metal makes a new MTLTexture with every
     * level, copies level 0 into it on the GPU and drops the old one
     * (deferred); its sampler state, and any target drawing into it, stay.
     * Shared code calls it after every texture_sampler() whose mip is not
     * NONE (as setFilter does today) and after every write of level 0 while
     * the texture's mip is not NONE; a mip filter never samples levels that
     * were not built. */
    void (*texture_mipmaps)(clove_gfx_texture *texture);
    void (*texture_sampler)(clove_gfx_texture *texture, const clove_gfx_sampler *sampler);
    /* Deferred until no frame on the GPU uses it. NULL is ignored. */
    void (*texture_free)(clove_gfx_texture *texture);

    /* --- Targets (4) ----------------------------------------------------- */

    /* A canvas: draws into color (made with render_target), one sample per
     * pixel, with a depth buffer only if depth is true. It leaves the bound
     * target as it was; master's graphics_Canvas_new() bound the screen
     * afterwards, which shared code repeats with set_target(SCREEN) and no
     * viewport, for parity (docs 5.14). */
    clove_gfx_target *(*target_new)(clove_gfx_texture *color, bool depth);
    /* Deferred like texture_free(); does not free the colour texture.
     * Freeing the bound canvas binds the screen (never GL's framebuffer 0,
     * which a hidden offscreen screen is not). */
    void (*target_free)(clove_gfx_target *target);
    /* Where the next draws and clears go: a canvas or CLOVE_GFX_SCREEN. It
     * persists across frames (begin_frame() does not rebind the screen).
     * Keeps the viewport, scissor, blend, mask and depth state; shared code
     * sets the viewport and re-sends the scissor converted for the new
     * target (and after resize(), for the screen). */
    void (*set_target)(clove_gfx_target *target);
    /* Clears the bound target as glClear does: the whole target whatever the
     * viewport, only inside the scissor box when one is set, only the
     * channels the colour mask lets through, no blending, and the depth only
     * while depth writes are on (glDepthMask: 2D keeps them off, so the main
     * loop's clear of colour and depth clears no depth in 2D). At any point
     * in the frame. A Metal backend uses a load action only at the start of
     * a pass with no scissor and a full mask, and otherwise draws a quad
     * inside the pass over the whole target, with blending off, depth compare
     * ALWAYS and the current mask, scissor and depth writes -- the 3D
     * view-model layer clears depth mid-pass. depth is 0..1 in GL's
     * window-space sense (1 = far). DEPTH on a target without depth is
     * ignored. */
    void (*clear)(uint32_t flags, const float rgba[CLOVE_GFX_VEC4_FLOATS], float depth);

    /* --- State (5) ------------------------------------------------------- */

    /* A negative width or height keeps the viewport set before (GL refuses
     * it, as master's glViewport was refused). */
    void (*viewport)(const clove_gfx_rect *rect);
    /* NULL turns the scissor off. A box partly outside the target is clipped
     * to it; an empty one makes draws and clears do nothing. A negative
     * width or height keeps the box set before and still turns the scissor
     * on, as master's refused glScissor followed by its glEnable. */
    void (*scissor)(const clove_gfx_rect *rect);
    void (*blend)(clove_gfx_blend mode);
    void (*color_mask)(bool r, bool g, bool b, bool a);
    /* Depth test, depth writes and the compare function. Ignored while the
     * bound target has no depth buffer. As in GL, a draw writes depth only
     * with the test on (Metal: test off is compare ALWAYS with writes off);
     * clear() honours write alone. */
    void (*depth)(bool test, bool write, clove_gfx_compare compare);

    /* --- Shaders (5) ----------------------------------------------------- */

    /* Compiles (GL) or translates and compiles (Metal, through shaderxc) a
     * shader. On success fills *reflection and returns the shader; on
     * failure returns NULL. Either way *result has the status and the logs.
     * result may be NULL. A translating backend refuses a uniform with an
     * initialiser and a named uniform block (UNSUPPORTED). It translates
     * every shader it runs from the same GLSL as GL, its own ones (made in
     * init()) and the built-ins too: no MSL is written by hand. It caches
     * what it translated. Shared code makes the built-ins (2D default, plain
     * colour, 3D world) at start-up, not at their first draw. */
    clove_gfx_shader *(*shader_new)(const clove_gfx_shader_desc *desc,
                                    clove_gfx_reflection *reflection,
                                    clove_gfx_shader_result *result);
    void (*shader_free)(clove_gfx_shader *shader);
    /* The shader the next draws use. */
    void (*shader_use)(clove_gfx_shader *shader);
    /* Sets count elements of reflection.uniforms[index], from element first
     * on (a script's "name[2]" is first = 2; shared code parses it, as
     * glGetUniformLocation does today), as its declared type, from CLove's
     * packing: floats for the float types, int32 for ints and bools,
     * matrices column-major and tightly packed (mat3 is 9 floats); the
     * backend converts. count is in elements of the declared type
     * (shaderxc_pack's count, by contrast, is in scalar values). first +
     * count <= elements. Which sends reach which types is shared code's rule
     * (the spec's 5.10); a float sent to a bool becomes int32 (f != 0.0f),
     * as glUniform1fv on a bool does. CLOVE_GFX_UNIFORM_OTHER: accepted,
     * nothing happens. The value lasts until it is set again, across draws
     * and frames, as in a GL program; on Metal it goes into the shader's CPU
     * copy of its user block, scattered along the reflected strides (floats
     * through shaderxc_pack, ints and bools by the backend), and is uploaded
     * at the next draw that uses the shader, only if it changed (or if its
     * last upload sits in a ring region of an earlier frame). */
    void (*shader_uniform)(clove_gfx_shader *shader, int index, int first, int count,
                           const void *data);
    /* The texture an extra sampler slot (1..) samples; NULL, or a slot never
     * set, samples a 1x1 white texture. Lasts until changed, like a uniform.
     * Shared code clears every slot that holds a texture it frees. */
    void (*shader_texture)(clove_gfx_shader *shader, int slot, clove_gfx_texture *texture);

    /* --- Draw (1) -------------------------------------------------------- */

    /* One draw with the current target, state and shader. On Metal it picks
     * (or builds) the pipeline state for (shader, layout, blend -- the seven
     * modes or the initial state --, colour mask, target colour format,
     * sample count, depth format), not the primitive topology, which the
     * pipeline leaves unspecified because every vertex function writes the
     * point size (1.0); and the depth state for (test, write, compare). */
    void (*draw)(const clove_gfx_draw *draw);
} clove_gfx_backend;

/* ------------------------------------------------------------------------ */
/* The registry (backend.c)                                                  */
/* ------------------------------------------------------------------------ */

/* The backend in use after clove_gfx_start(), NULL before. Shared code calls
 * clove_gfx->draw(...) and so on. */
extern const clove_gfx_backend *clove_gfx;

/* Tries the backends built in, in order -- Metal, then GL -- and keeps the
 * first whose init() succeeds. CLOVE_GFX=gl or CLOVE_GFX=metal in the
 * environment tries only that one (and fails if it cannot run). Returns
 * false when none could start. Metal is built in only with
 * -DCLOVE_GFX_METAL=ON, which stays off by default until phase 2 makes it
 * the macOS default; until then every build that does not ask for Metal runs
 * GL. */
bool clove_gfx_start(const clove_gfx_init_desc *desc, struct SDL_Window **window);

/* shutdown() on the backend in use; clove_gfx is NULL afterwards. */
void clove_gfx_stop(void);

#ifdef __cplusplus
}
#endif

#endif /* CLOVE_GFX_BACKEND_H */
