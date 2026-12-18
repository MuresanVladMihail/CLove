/*
#   clove
#
#   Copyright (C) 2026 Muresan Vlad
#
#   This project is free software; you can redistribute it and/or modify it
#   under the terms of the MIT license. See LICENSE.md for details.
*/

/* CLove's Metal backend: the whole of it, one file for macOS and iOS
 * (docs/GRAPHICS_BACKEND.md section 10; the owner's decision: one file while
 * it stays under 5,000 lines). Objective-C with ARC, Metal and QuartzCore,
 * and the run-time translator src/graphics/shaderxc for every shader.
 *
 * Map of the sections (each opens with a SECTION line and closes with an END
 * SECTION line, so a section can be cut out and pasted back by script; the
 * work plan, metal-plan.md, gives each a worker and a line budget):
 *
 *   1  Declarations: constants, types, the global state and a prototype of
 *      every function, with its contract. The contracts between sections.
 *   2  Logging and counters
 *   3  Device: init, shutdown, caps, the window and its CAMetalLayer, the
 *      screen textures, resize, vsync, device_projection        (worker A)
 *   4  Frame: frames in flight, command buffers, the encoder state machine,
 *      targets as passes see them, present, read_pixels         (worker A)
 *   5  Ring, buffers, stream_alloc, deferred frees                (worker B)
 *   6  Textures, formats, GL-ordered writes, samplers, targets    (worker B)
 *   7  State, pipeline and depth-stencil caches, clears           (worker C)
 *   8  Shaders: translation, MSL libraries, reflection, uniforms  (worker C)
 *   9  Draw                                                       (worker C)
 *  10  The clove_gfx_metal table
 *
 * Every internal function is static and prototyped in section 1, so the
 * sections can come in any order and only section 1 is shared: it is
 * complete before the workers start, and only the lead changes it.
 *
 * Rules every section follows:
 *   - ARC. A struct holding a strong Metal object is malloc'd by its section
 *     and freed only by that section's destroy function, which sets each
 *     strong field to nil first (ARC does not see free()).
 *   - Every table function (metal_api_*) wraps its body in @autoreleasepool.
 *   - Every Metal call that can return nil is checked; a failure is logged
 *     with metal_log() and the call fails safely (nothing drawn, NULL
 *     returned). The backend never asserts and never dereferences nil.
 *   - Main thread only, as backend.h says. The one exception is the command
 *     buffers' completion handlers (section 4): they touch only the atomic
 *     completed serial and the frame semaphore, and log errors to stderr.
 *   - Every struct field names the section that writes it; any other section
 *     only reads it.
 *   - The conventions of docs/GRAPHICS_BACKEND.md section 5 bind every
 *     section: top-left rectangles, GL clip space above the interface (the
 *     0..1 depth fix-up is the translator's, never the CPU's), GL-ordered
 *     writes.
 */
#import <Foundation/Foundation.h>
#import <Metal/Metal.h>
#import <QuartzCore/CAMetalLayer.h>
#include <TargetConditionals.h>
#include <dispatch/dispatch.h>

#include <stdarg.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../backend.h"
#include "shaderxc.h"

/* While sections are still stubs, some of their static functions have no
 * caller yet. The lead removes this once every section is in. */
#pragma clang diagnostic ignored "-Wunused-function"

/* ==== SECTION 1: declarations, shared by every section ======================================== */

/* Owned by the lead. A worker who needs a change here asks for it. */

/* The member of the registry (docs 3), defined in section 10. backend.c
 * names it under CLOVE_GFX_METAL; tests/gfx_metal calls it directly. */
extern const clove_gfx_backend clove_gfx_metal;

/* ---- constants ------------------------------------------------------------ */

/* The argument table of docs/GRAPHICS_BACKEND.md 5.10, as shaderxc_Options
 * receives it (section 8) and as section 9 binds it. */
enum {
    METAL_BUFFER_VERTICES = 0, /* [[buffer(0)]]: stage_in, from the layout */
    METAL_BUFFER_BUILTINS = 1, /* [[buffer(1)]]: clove_gfx_builtins, set*Bytes */
    METAL_BUFFER_USER = 2,     /* [[buffer(2)]]: the user block, a ring region */
    METAL_TEXTURE_BASE = 0     /* [[texture(slot)]], [[sampler(slot)]] */
};

/* Ring sizes (section 5). A slot's ring starts with one chunk of this
 * size; when a frame needs more, it adds chunks of twice the last size, and
 * the next time the slot is used its chunks are merged into one. */
#define METAL_RING_INITIAL_SIZE (1u << 20)
#define METAL_RING_MAX_CHUNKS 8

/* MSL rounds a struct's size up to its alignment, and the debug layer checks
 * a bound length against it: user blocks are allocated and bound in
 * multiples of this (the spike's finding). */
#define METAL_UNIFORM_ROUNDING 16

/* Retired texture backings kept per texture for whole-texture rewrites
 * (section 6), reused once their frame has completed. */
#define METAL_TEXTURE_SPARES 4

/* Pipeline states one shader may cache (section 7). Prebuilding takes 16
 * (8 blend states x screen and canvas); the rest come from masks, canvases
 * with depth and the 3D layout. A full cache logs once and builds uncached. */
#define METAL_PIPELINES_PER_SHADER 64

/* MSAA sample counts the screen may get, best first (section 3). */
#define METAL_MAX_SAMPLES 8

/* A ring offset no allocation returns. */
#define METAL_NO_OFFSET ((size_t)-1)

/* The blend state before the first blend() call (docs 5.14): ALPHA for the
 * colour channels and SRC_ALPHA / ONE_MINUS_SRC_ALPHA for alpha too. It sits
 * after the seven clove_gfx_blend values, so a blend fits in 3 bits. */
#define METAL_BLEND_INITIAL 7
#define METAL_BLEND_STATES 8

/* metal_pipeline_key.layout: no vertex input (none used yet; reserved for an
 * internal full-screen pass that generates its vertices). */
#define METAL_LAYOUT_NONE 2

/* Colour formats a pipeline can target. */
typedef enum {
    METAL_COLOR_BGRA8, /* the screen, and the CAMetalLayer's drawable */
    METAL_COLOR_RGBA8  /* canvases (docs 5.11) */
} metal_color_format;

typedef enum {
    METAL_DEPTH_NONE,   /* a canvas made without depth */
    METAL_DEPTH_FLOAT32 /* the screen, and canvases made with depth */
} metal_depth_format;

/* Which built-in, backend-internal shader (section 8). They are CLove
 * GLSL translated by shaderxc at init, like every other shader: no MSL is
 * written by hand anywhere in the backend. */
typedef enum {
    /* LOVE_2D with effect() returning `color`: the quads of mid-pass clears. */
    METAL_SHADER_CLEAR,
    /* GLSL 3.30, LAYOUT_2D: samples slot 0 at the vertex uv, writes it as it
     * is. Copies the resolved screen into the drawable at present. */
    METAL_SHADER_PRESENT,
    METAL_SHADER_INTERNAL_COUNT
} metal_internal_shader;

/* How texture_write() and texture_mipmaps() reached the texture, cheapest
 * first (section 6; the spike's four strategies). */
typedef enum {
    METAL_WRITE_DIRECT,   /* replaceRegion: no GPU work, queued or running, uses it */
    METAL_WRITE_RENAME,   /* whole texture, busy: an idle spare backing */
    METAL_WRITE_UPLOAD,   /* not used this frame: blit in the upload command buffer */
    METAL_WRITE_INSTREAM, /* used this frame: end the pass, blit, resume (a break) */
    METAL_WRITE_PATHS
} metal_write_path;

/* ---- counters ------------------------------------------------------------- */

/* Per-frame counters, for tests and CLOVE_GFX_DEBUG=1 logs. Each field is
 * incremented by the section named. Section 4 copies `frame` into `last`
 * and zeroes it at end_frame. */
typedef struct {
    int passes;      /* render encoders opened (section 4) */
    int breaks;      /* render encoders ended mid-target for a blit or a read (section 4) */
    int draws;       /* draw calls encoded, clears' quads included (section 9) */
    int clear_loads; /* clears done as load actions (section 7) */
    int clear_quads; /* clears done as quads (section 7) */
    int writes[METAL_WRITE_PATHS]; /* texture writes and mip builds by path (section 6) */
    int buffer_renames;            /* buffer_write() that moved storage (section 5) */
    /* buffers moved out of an earlier frame's ring region: copied forward or
     * into dedicated storage, at a draw or at a rewind (section 5) */
    int buffer_evacuations;
    int pipelines_built; /* render pipeline states created (section 7) */
    int present_skipped; /* end_frame(PRESENT) without a drawable (section 4) */
    size_t ring_bytes;   /* ring bytes used this frame (section 5) */
    int ring_grows;      /* chunks added this frame (section 5) */
} metal_frame_stats;

typedef struct {
    metal_frame_stats frame; /* the frame being recorded */
    metal_frame_stats last;  /* the last frame ended */
    uint64_t frames;         /* frames ended (section 4) */
    int shaders_translated;  /* shaderxc runs, cache misses (section 8) */
    int libraries_compiled;  /* newLibraryWithSource calls, cache misses (section 8) */
    int deferred_pending;    /* frees waiting for the GPU (section 5) */
    int samplers;            /* MTLSamplerStates built, sampler cache misses (section 6) */
} metal_stats;

/* The one function besides the table that the file exports, for
 * tests/gfx_metal (which declares it itself; there is no header). A counter
 * by name: "passes", "breaks", "draws", "clear_loads", "clear_quads",
 * "writes.direct", "writes.rename", "writes.upload", "writes.instream",
 * "buffer_renames", "buffer_evacuations", "pipelines_built",
 * "present_skipped", "ring_bytes", "ring_grows" of the frame being recorded;
 * the same with "last." in front for the last frame ended; and "frames",
 * "shaders_translated", "libraries_compiled", "deferred_pending", "samplers". -1 for an
 * unknown name or while the backend is down. Section 2. */
int64_t clove_gfx_metal_stat(const char *name);

/* ---- the pipeline key (section 7 builds and reads it) ------------------------ */

typedef struct {
    uint8_t layout;       /* clove_gfx_layout, or METAL_LAYOUT_NONE */
    uint8_t blend;        /* clove_gfx_blend, or METAL_BLEND_INITIAL */
    uint8_t color_mask;   /* bit 0 red, 1 green, 2 blue, 3 alpha */
    uint8_t color_format; /* metal_color_format */
    uint8_t samples;      /* 1, 2, 4 or 8 */
    uint8_t depth_format; /* metal_depth_format */
} metal_pipeline_key;

/* The key as one integer, for the per-shader cache's comparisons
 * (section 7). Two keys pack equal exactly when every field is equal. */
static uint32_t metal_pipeline_key_pack(const metal_pipeline_key *key);

/* ---- logging (section 2) -------------------------------------------- */

/* One line to stderr, prefixed "metal: ", newline added. */
static void metal_log(const char *fmt, ...)
#if defined(__GNUC__) || defined(__clang__)
    __attribute__((format(printf, 1, 2)))
#endif
    ;

/* CLOVE_GFX_DEBUG=1: pipeline builds, cache misses, write paths are logged. */
static bool metal_debug(void);

/* The stubs' and unfinished paths' message: "metal: <what> is not
 * implemented", logged once per distinct `what` (a function name). */
static void metal_not_implemented(const char *what);

/* ---- the 33 table functions ---------------------------------------------- */
/* Each is the backend.h entry of the same name, with that contract; the table
 * clove_gfx_metal in section 10 points at them. The section is named. */

/* Section 3 */
static bool metal_api_init(const clove_gfx_init_desc *desc, struct SDL_Window **window);
static void metal_api_shutdown(void);
static void metal_api_caps(clove_gfx_caps *out);
static void metal_api_resize(int width, int height, int pixel_width, int pixel_height);
static void metal_api_set_vsync(int interval);
static void metal_api_device_projection(const float projection[16], const clove_gfx_target *target,
                                        float out[16]);

/* Section 4 */
static void metal_api_begin_frame(void);
static void metal_api_end_frame(clove_gfx_frame_end how);
static bool metal_api_read_pixels(clove_gfx_target *target, const clove_gfx_rect *rect,
                                  unsigned char *rgba);
static void metal_api_set_target(clove_gfx_target *target);

/* Section 5 */
static clove_gfx_buffer *metal_api_buffer_new(clove_gfx_buffer_kind kind, clove_gfx_usage usage,
                                              size_t size, const void *data);
static void metal_api_buffer_write(clove_gfx_buffer *buffer, size_t offset, const void *data,
                                   size_t size, uint32_t flags);
static void metal_api_buffer_free(clove_gfx_buffer *buffer);
static void *metal_api_stream_alloc(clove_gfx_buffer_kind kind, size_t size,
                                    clove_gfx_buffer **buffer, size_t *offset);

/* Section 6 */
static clove_gfx_texture *metal_api_texture_new(const clove_gfx_texture_desc *desc);
static void metal_api_texture_write(clove_gfx_texture *texture, const clove_gfx_rect *rect,
                                    const void *pixels);
static void metal_api_texture_mipmaps(clove_gfx_texture *texture);
static void metal_api_texture_sampler(clove_gfx_texture *texture, const clove_gfx_sampler *sampler);
static void metal_api_texture_free(clove_gfx_texture *texture);
static clove_gfx_target *metal_api_target_new(clove_gfx_texture *color, bool depth);
static void metal_api_target_free(clove_gfx_target *target);

/* Section 7 */
static void metal_api_clear(uint32_t flags, const float rgba[4], float depth);
static void metal_api_viewport(const clove_gfx_rect *rect);
static void metal_api_scissor(const clove_gfx_rect *rect);
static void metal_api_blend(clove_gfx_blend mode);
static void metal_api_color_mask(bool r, bool g, bool b, bool a);
static void metal_api_depth(bool test, bool write, clove_gfx_compare compare);

/* Section 8 */
static clove_gfx_shader *metal_api_shader_new(const clove_gfx_shader_desc *desc,
                                              clove_gfx_reflection *reflection,
                                              clove_gfx_shader_result *result);
static void metal_api_shader_free(clove_gfx_shader *shader);
static void metal_api_shader_use(clove_gfx_shader *shader);
static void metal_api_shader_uniform(clove_gfx_shader *shader, int index, int count,
                                     const void *data);
static void metal_api_shader_texture(clove_gfx_shader *shader, int slot,
                                     clove_gfx_texture *texture);

/* Section 9 */
static void metal_api_draw(const clove_gfx_draw *draw);

/* ---- frame serials (section 4) ---------------------------------------- */

/* Every frame has a serial, from 1. A resource records the serial of the last
 * frame that used it; it is idle once metal_frame_completed() has reached
 * that serial. These three are what every "busy?" test in B and C uses. */

/* The frame being recorded, or outside a frame the one the next
 * begin_frame() opens. */
static uint64_t metal_frame_serial(void);
/* The newest frame whose GPU work has completed (0 before any). Atomic. */
static uint64_t metal_frame_completed(void);
/* Between begin_frame() and end_frame(), with a command buffer to record
 * into. False also for a frame whose command buffer could not be made: every
 * draw, clear and in-frame write is then dropped (logged once). */
static bool metal_frame_active(void);

/* ---- deferred frees (section 5) -------------------------------------- */

/* A resource's destroy function: frees it for real (nils its Metal objects,
 * free()s the struct). */
typedef void (*metal_destroy_fn)(void *object);

/* Calls destroy(object) once no frame on the GPU can use it: at once if
 * last_used <= metal_frame_completed(), otherwise from the queue that
 * metal_deferred_collect() drains. Called by buffer_free, texture_free,
 * target_free and shader_free after they have dropped every CPU reference
 * the backend keeps to the object (bound target, shader slots, encoder
 * filters). Never fails: if the queue cannot grow, it waits for the GPU
 * (metal_frame_wait_idle) and destroys at once. */
static void metal_defer_destroy(metal_destroy_fn destroy, void *object, uint64_t last_used);
/* Destroys every queued object whose frame has completed. Section 4
 * calls it in begin_frame() with metal_frame_completed(); shutdown with
 * UINT64_MAX after waiting for the GPU. */
static void metal_deferred_collect(uint64_t completed);

/* ---- the ring (section 5) -------------------------------------------- */

/* Slot `slot` (serial % CLOVE_GFX_FRAMES_IN_FLIGHT) starts a frame. Its last
 * frame has completed (section 4 waited on the semaphore), so its regions
 * may be reused. Draws never bind an earlier frame's region:
 * metal_buffer_binding moves such a buffer first (copied forward while it
 * still changes, else into dedicated storage), and this rewind moves the
 * residents no draw touched since, so no draw ever reads a recycled region
 * (docs 5.6). Then the chunks are merged if the last frame grew, and the
 * offset rewinds.
 * Called by metal_api_begin_frame() only. */
static void metal_ring_begin_frame(int slot);

static bool metal_ring_init(void);     /* metal_api_init, before anything allocates */
static void metal_ring_shutdown(void); /* metal_api_shutdown, after the GPU is idle */

/* ---- module start and stop ------------------------------------------------ */
/* metal_api_init() calls the *_init functions in this order, after the
 * device, the queue and the screen exist; metal_api_shutdown() calls the
 * *_shutdown functions in reverse, after waiting for the GPU. A failed init
 * logs why and returns false; init then shuts down what had started. Every
 * *_shutdown is safe after a failed or skipped *_init. */

static bool metal_textures_init(void); /* section 6: samplers, the 1x1 white texture */
static void metal_textures_shutdown(void);
static bool metal_state_init(void); /* section 7: vertex descriptors, default state (docs 5.14) */
static void metal_state_shutdown(void);
static bool metal_shaders_init(void); /* section 8: shaderxc_init, internal shaders, caches */
static void metal_shaders_shutdown(void);

/* ---- texture bookkeeping shared by B and C (C types only) ------------------ */

/* Records that GPU work of the current frame reads or writes `texture`
 * (section 6). rect: the texels touched, or NULL for all of it.
 * Section 9 calls it for every texture a draw binds (NULL: user shaders
 * may sample anywhere; the spike's UV-hull refinement is a phase-2
 * optimisation); section 4 for a canvas when a render encoder opens on
 * it. Drives the write-path choice (metal_api_texture_write). */
static void metal_texture_mark_used(clove_gfx_texture *texture, const clove_gfx_rect *rect);

/* The 1x1 white RGBA8 texture that slot 0 samples for a draw with texture
 * NULL, and any unset slot (section 6). Never NULL after init. */
static clove_gfx_texture *metal_white_texture(void);

/* texture_free() calls it before deferring: every shader slot that holds
 * `texture` is cleared (section 8), as GL forgets a deleted name. */
static void metal_shader_forget_texture(const clove_gfx_texture *texture);

/* target_free() calls it before deferring (section 4): if `target` is
 * bound, the pass ends (pending clears run) and the screen is bound, as GL
 * falls back to framebuffer 0 when the bound FBO is deleted. */
static void metal_frame_forget_target(const clove_gfx_target *target);

/* shader_free() calls it before deferring (section 9 and section 8
 * forget it as the current shader). */
static void metal_draw_forget_shader(const clove_gfx_shader *shader);

/* ---- encoder hooks between A and C ---------------------------------------- */

/* Section 4 calls it right after it opens a render encoder: the encoder
 * has default state, so section 9 drops its redundant-state filter and
 * section 7 marks the viewport and scissor dirty (section 9). */
static void metal_draw_on_new_encoder(void);

/* The bound target's pending clear (section 4). A load-action clear is
 * only recorded when no render encoder is open on the bound target; it runs
 * when the next one opens (MTLLoadActionClear), or when the pass ends with no
 * draw. A second pending clear merges into the first (its flags added, its
 * values replacing). Section 7 calls it; nothing else does. */
static void metal_pass_set_pending_clear(uint32_t flags, const float rgba[4], float depth);
/* Whether a clear is pending on the bound target (section 4). A pending
 * clear is a write that is not encoded yet, so section 6 treats it as an
 * earlier use: a write to that texture must go in-stream (the spike's fix). */
static bool metal_pass_clear_pending(void);
/* Whether a render encoder is open on the bound target (section 4). */
static bool metal_pass_open(void);
/* Ends whatever encoder is open in the render command buffer; a pending clear
 * with no draw is executed by an empty render pass first (section 4).
 * Called by set_target, read_pixels, end_frame, resize and
 * metal_frame_forget_target. */
static void metal_pass_end(void);

/* Waits until every committed command buffer has completed (section 4):
 * shutdown, a full deferred-free queue. Never called per frame. */
static void metal_frame_wait_idle(void);

/* ---- small helpers --------------------------------------------------------- */

/* Rounds n up to a multiple of `align` (a power of two). Section 5. */
static size_t metal_align_up(size_t n, size_t align);

/* ---- Metal-typed declarations ---------------------------------------------- */

/* ---- regions and bindings -------------------------------------------------- */

/* A piece of GPU-visible memory: a ring region of frame `serial`, or (serial
 * 0) a dedicated buffer. cpu points at byte `offset` of `buffer`. */
typedef struct {
    __strong id<MTLBuffer> buffer;
    size_t offset;
    void *cpu;
    uint64_t serial;
} metal_region;

/* Allocates size bytes of the current frame's ring at an `align`-aligned
 * offset (section 5). False outside a frame or out of memory (logged).
 * The region is valid until its frame completes. Used for buffer renames,
 * stream_alloc, user blocks (align CLOVE_GFX_RING_ALIGNMENT) and texture
 * staging. */
static bool metal_ring_alloc(size_t size, size_t align, metal_region *out);

/* Staging memory for a texture upload (section 5): a ring region inside
 * a frame, otherwise a new shared MTLBuffer of its own. False on failure. */
static bool metal_staging_alloc(size_t size, metal_region *out);

/* ---- buffers (section 5) ---------------------------------------------- */

struct clove_gfx_buffer {
    clove_gfx_buffer_kind kind;
    clove_gfx_usage usage;
    size_t size;
    /* Where the bytes are now: a ring region (storage.serial = its frame)
     * or a dedicated MTLBuffer (storage.serial = 0). */
    metal_region storage;
    /* serial of the last frame whose draws read the CURRENT storage; a
     * rename or a move resets it to 0. Only section 5 reads it. */
    uint64_t last_used;
    uint64_t last_written; /* serial of the last buffer_write */
    /* The ring slot list this buffer sits in while its storage is a ring
     * region (for metal_ring_begin_frame's evacuation), else unlinked. */
    struct clove_gfx_buffer *ring_next;
    int ring_slot; /* -1 when not in a ring list */
    /* A stream chunk's handle (stream_alloc): owned by the ring, never
     * written or freed through the API (both are refused and logged). */
    bool stream_chunk;
};

/* What a draw binds for a buffer: `buffer` at `offset` (add the draw's own
 * vertex_offset or index_offset). May move the buffer's storage first, when
 * it is a ring region of an earlier frame (see the ring). Marks it used by
 * the current frame (last_used = metal_frame_serial()). False for a NULL or
 * empty buffer.
 * Section 9 calls it once per buffer per draw. */
typedef struct {
    __strong id<MTLBuffer> buffer;
    size_t offset;
} metal_binding;

static bool metal_buffer_binding(clove_gfx_buffer *buffer, metal_binding *out);

/* ---- textures, samplers, targets (section 6) ------------------------- */

struct clove_gfx_texture {
    int width;
    int height;
    clove_gfx_format format;     /* as asked */
    MTLPixelFormat pixel_format; /* RGBA8Unorm, R8Unorm, RG8Unorm (or RGBA8 when expanded) */
    bool expanded;               /* ALPHA8 / LUMINANCE_ALPHA8 stored as RGBA8 (no swizzle) */
    bool render_target;          /* a canvas's colour: private storage, never renamed */
    int mip_levels;              /* 1 without mipmaps */
    __strong id<MTLTexture> mtl; /* the current backing */
    __strong id<MTLSamplerState> sampler;
    clove_gfx_sampler sampler_desc;
    uint64_t last_used;  /* serial of the last frame whose GPU work touched the backing */
    clove_gfx_rect used; /* texels touched this frame (valid while used_serial is current) */
    uint64_t used_serial;
    uint64_t instream_serial;  /* a frame with an in-stream write: later writes stay in-stream */
    uint64_t upload_serial;    /* a frame with writes pending in the upload command buffer */
    clove_gfx_rect upload_box; /* their bounding box */
    __strong id<MTLTexture> spare[METAL_TEXTURE_SPARES];
    uint64_t spare_last_used[METAL_TEXTURE_SPARES];
};

struct clove_gfx_target {
    clove_gfx_texture *color;      /* not owned (target_free leaves it) */
    __strong id<MTLTexture> depth; /* Depth32Float, private, or nil */
    uint64_t last_used;
};

/* The cached sampler state for desc (section 6). nil on failure. Used
 * by texture_new/texture_sampler, and by section 4's present (linear,
 * clamp). */
static id<MTLSamplerState> metal_sampler_get(const clove_gfx_sampler *desc);

/* What a draw binds for a texture: its current backing and sampler. Marks it
 * used (metal_texture_mark_used, whole texture). A NULL texture gives the
 * white texture. Section 9 calls it once per bound slot per draw. */
static void metal_texture_binding(clove_gfx_texture *texture, __strong id<MTLTexture> *mtl,
                                  __strong id<MTLSamplerState> *sampler);

/* ---- the bound target, as passes and pipelines see it (section 4) ------ */

typedef struct {
    const clove_gfx_target *handle;  /* CLOVE_GFX_SCREEN (NULL) for the screen */
    clove_gfx_texture *texture;      /* a canvas's colour texture; NULL for the screen */
    __strong id<MTLTexture> color;   /* the colour attachment (multisampled on an MSAA screen) */
    __strong id<MTLTexture> resolve; /* the screen's resolve texture, nil without MSAA */
    __strong id<MTLTexture> depth;   /* nil without depth */
    int width;
    int height;
    metal_color_format color_format;
    metal_depth_format depth_format;
    int samples;
} metal_target_desc;

/* Fills *out for `target` (section 4). The screen's fields come from
 * metal_g.screen, a canvas's from its clove_gfx_target. */
static void metal_target_describe(const clove_gfx_target *target, metal_target_desc *out);
/* The bound target, described (section 4). Valid until set_target,
 * resize or target_free. */
static const metal_target_desc *metal_current_target(void);

/* ---- encoders (section 4) ---------------------------------------------- */

/* The open render encoder of the bound target, opening it if needed: load
 * action CLEAR for a pending clear, otherwise LOAD; store STORE (canvas) or
 * STORE_AND_MULTISAMPLE_RESOLVE (MSAA screen, so a break can resume and the
 * resolve texture is always current). Opening one ends an open blit encoder,
 * marks a canvas used, counts a pass and calls metal_draw_on_new_encoder().
 * nil outside a frame or on failure (logged). Called by section 9 for
 * every draw. */
static id<MTLRenderCommandEncoder> metal_pass_render(void);

/* A blit encoder in the render command buffer, ordered after every draw
 * encoded so far: ends an open render encoder (a break when the target stays
 * bound), runs a pending clear first, and stays open for consecutive
 * in-stream writes until the next metal_pass_render(). Section 6's
 * in-stream path; nil outside a frame or on failure. */
static id<MTLBlitCommandEncoder> metal_pass_blit(void);

/* A blit encoder in this frame's upload command buffer (created on demand,
 * committed in end_frame -- and in read_pixels -- before the render command
 * buffer, so it runs before every draw of the frame). Outside a frame: a
 * command buffer of its own, committed by metal_upload_flush(). nil on
 * failure. Section 6's upload path. */
static id<MTLBlitCommandEncoder> metal_upload_blit(void);
/* Ends the upload blit encoder, so that the next upload starts a new one:
 * two writes to overlapping texels keep their order (section 4). */
static void metal_upload_barrier(void);
/* Commits pending uploads made outside a frame (section 4). Called by
 * texture_new/texture_write after an upload outside a frame. */
static void metal_upload_flush(void);

/* ---- shaders (section 8) ---------------------------------------------- */

/* One cached pipeline state of a shader (written by section 7 only). */
typedef struct {
    uint32_t key;                              /* metal_pipeline_key_pack() */
    __strong id<MTLRenderPipelineState> state; /* nil: the build failed (not retried) */
} metal_pipeline_entry;

struct clove_gfx_shader {
    clove_gfx_shader_kind kind;
    /* Section 8: translation results kept for reflection and binding
     * (MSL and SPIR-V freed after compiling). */
    shaderxc_Result xc;
    __strong id<MTLFunction> vertex;
    __strong id<MTLFunction> fragment;
    clove_gfx_uniform *uniforms; /* reflection, sorted by strcmp, malloc'd */
    int uniform_count;
    /* The user block's CPU copy (section 8): size rounded up to
     * METAL_UNIFORM_ROUNDING, dirty after shader_uniform(), uploaded into the
     * ring at the next draw when dirty or when the last upload belongs to an
     * earlier frame. */
    uint8_t *user_block;
    int user_block_size;
    bool user_dirty;
    metal_region user_upload;
    /* Extra sampler slots 1.. (shader_texture); slot 0 is the draw's. */
    clove_gfx_texture *slots[CLOVE_GFX_MAX_TEXTURE_SLOTS];
    int slot_count;      /* highest slot the MSL declares + 1 */
    bool uses_fragcoord; /* shaderxc's usesFragCoord: logged, not emulated */
    uint64_t last_used;
    /* Section 7: the pipeline cache. */
    metal_pipeline_entry pipelines[METAL_PIPELINES_PER_SHADER];
    int pipeline_count;
    /* Section 8: the list of live shaders (for forget_texture). */
    struct clove_gfx_shader *next;
};

/* A backend-internal shader, made at init (section 8). */
static clove_gfx_shader *metal_shader_internal(metal_internal_shader which);
/* The shader shader_use() set, or NULL (section 8). */
static clove_gfx_shader *metal_shader_current(void);
/* Uploads the shader's user block if it is dirty or its last upload belongs
 * to an earlier frame, and says where it is (section 8). False when the
 * shader has no user block, or the ring is out of memory (logged). */
static bool metal_shader_user_binding(clove_gfx_shader *shader, metal_binding *out);

/* ---- state, pipelines, depth states (section 7) ------------------------ */

/* The current blend, mask and depth formats of the bound target, for a draw
 * with `layout` (section 7). */
static metal_pipeline_key metal_state_pipeline_key(clove_gfx_layout layout,
                                                   const metal_target_desc *target);
/* The pipeline state for (shader, key): from the shader's cache, else built
 * (vertex descriptor from the layout, blend table of docs 5.9, colour mask,
 * formats, sample count; input primitive topology left unspecified, because
 * every vertex function writes [[point_size]]). A failure is logged once and
 * cached as nil. */
static id<MTLRenderPipelineState> metal_pipeline_get(clove_gfx_shader *shader,
                                                     const metal_pipeline_key *key);
/* Builds the common pipelines of a new shader (docs 5.9): layout 2D (or 3D
 * for GLSL_330), every blend state, full mask, for the screen's formats and
 * for a canvas (RGBA8, 1 sample, no depth). Section 8 calls it from
 * shader_new; CLOVE_METAL_PREBUILD=0 turns it off for measurements. */
static void metal_pipeline_prebuild(clove_gfx_shader *shader);
/* Drops a shader's pipeline states (section 8 calls it on destroy). */
static void metal_pipeline_release(clove_gfx_shader *shader);
/* The depth-stencil state for (test, write, compare); a target without depth
 * gets the disabled state (compare ALWAYS, no writes). As GL, test off means
 * no depth writes. Cached; built at init. */
static id<MTLDepthStencilState> metal_depth_state_get(bool test, bool write,
                                                      clove_gfx_compare compare,
                                                      const metal_target_desc *target);
/* The current depth state for the bound target. */
static id<MTLDepthStencilState> metal_state_depth_state(const metal_target_desc *target);
/* Sets the viewport and the clipped scissor on `encoder` if they changed or
 * the encoder is new. False when the scissor box is empty: the draw or clear
 * must be skipped (docs 5.1). Section 9 calls it before every draw. */
static bool metal_state_apply(id<MTLRenderCommandEncoder> encoder);
/* Marks viewport and scissor dirty (metal_draw_on_new_encoder calls it). */
static void metal_state_encoder_reset(void);

/* ---- draws with overrides (section 9) ----------------------------------- */

/* A draw that departs from the current state: clear quads (section 7). */
typedef struct {
    clove_gfx_shader *shader;                      /* instead of the current shader */
    const metal_pipeline_key *key;                 /* instead of metal_state_pipeline_key() */
    __strong id<MTLDepthStencilState> depth_state; /* instead of the current one */
    bool full_viewport; /* the whole target, as glClear ignores the viewport */
} metal_draw_override;

/* The one draw path (section 9): metal_api_draw is
 * metal_draw_encode(draw, NULL). Opens the render encoder, applies state,
 * binds buffers, built-ins, the user block and textures (white for NULL; a
 * texture that is the bound target's colour is replaced by white and logged
 * once: Metal forbids sampling an attachment), and encodes. */
static void metal_draw_encode(const clove_gfx_draw *draw, const metal_draw_override *override);

/* ---- the global state ------------------------------------------------------ */

/* The screen (section 3 writes it at init and resize). */
typedef struct {
    int width; /* pixels */
    int height;
    int samples;                     /* what the screen got: 1, 2, 4 or 8 */
    __strong id<MTLTexture> color;   /* BGRA8Unorm, `samples` samples */
    __strong id<MTLTexture> resolve; /* BGRA8Unorm, 1 sample; nil when samples == 1 */
    __strong id<MTLTexture> depth;   /* Depth32Float, `samples` samples */
} metal_screen;

/* What this GPU can do, read once at init (section 3). */
typedef struct {
    bool swizzle;        /* texture swizzle: ALPHA8/LUMINANCE_ALPHA8 as R8/RG8 */
    bool unified_memory; /* shared storage textures; else managed (Intel Macs) */
    bool lod_bias;       /* MTLSamplerDescriptor.lodBias (macOS/iOS 26) */
    int max_texture_size;
    float max_anisotropy;
    shaderxc_Platform platform; /* SHADERXC_MSL_MACOS or SHADERXC_MSL_IOS */
} metal_features;

/* The frame (section 4 writes it). */
typedef enum {
    METAL_ENCODER_NONE,   /* nothing open (outside a frame, or between passes) */
    METAL_ENCODER_RENDER, /* a render encoder on the bound target */
    METAL_ENCODER_BLIT    /* an in-stream blit encoder in the render command buffer */
} metal_encoder_state;

typedef struct {
    __strong dispatch_semaphore_t slots;  /* CLOVE_GFX_FRAMES_IN_FLIGHT */
    uint64_t serial;                      /* see metal_frame_serial() */
    uint64_t completed;                   /* atomic; see metal_frame_completed() */
    bool active;                          /* see metal_frame_active() */
    int slot;                             /* serial % CLOVE_GFX_FRAMES_IN_FLIGHT */
    __strong id<MTLCommandBuffer> render; /* the frame's render command buffer */
    __strong id<MTLCommandBuffer> upload; /* the frame's upload command buffer, or nil */
    __strong id<MTLBlitCommandEncoder> upload_blit;
    __strong id<MTLCommandBuffer> last_committed; /* for metal_frame_wait_idle */
    metal_encoder_state state;
    __strong id<MTLRenderCommandEncoder> render_encoder;
    __strong id<MTLBlitCommandEncoder> blit_encoder;
    const clove_gfx_target *target; /* the bound target (persists across frames) */
    metal_target_desc target_desc;
    bool target_desc_valid;
    uint32_t pending_clear; /* CLOVE_GFX_CLEAR_* flags */
    float pending_rgba[4];
    float pending_depth;
    bool pass_had_draws;             /* the open render encoder encoded a draw */
    __strong id<MTLBuffer> readback; /* shared, grown on demand */
} metal_frame;

typedef struct {
    bool up; /* init succeeded */
    /* Section 3 */
    __strong id<MTLDevice> device;
    __strong id<MTLCommandQueue> queue;
    struct SDL_Window *window;    /* NULL in a windowless hidden run */
    void *view;                   /* SDL_MetalView, NULL when hidden */
    __strong CAMetalLayer *layer; /* nil when hidden */
    bool hidden;
    bool owns_window;
    int vsync;
    metal_features features;
    metal_screen screen;
    /* Section 4 */
    metal_frame frame;
    /* every section, its own counters (see metal_frame_stats) */
    metal_stats stats;
} metal_globals;

/* The one instance. Each section keeps its further state (ring, caches,
 * current shader, state) in statics of its own, declared at the top of the
 * section; only what several sections read lives here. */
static metal_globals metal_g;

/* ==== END SECTION 1 =========================================================================== */

/* ==== SECTION 2: logging and counters ========================================================= */

/* ---- logging and counters ------------------------------------------------- */

/* Distinct "not implemented" messages remembered, so each is logged once. */
#define METAL_NOT_IMPLEMENTED_MAX 64

static void metal_log(const char *fmt, ...) {
    va_list args;
    va_start(args, fmt);
    fputs("metal: ", stderr);
    vfprintf(stderr, fmt, args);
    fputc('\n', stderr);
    va_end(args);
}

static bool metal_debug(void) {
    static int cached = -1;
    if (cached < 0) {
        const char *v = getenv("CLOVE_GFX_DEBUG");
        cached = v && v[0] == '1';
    }
    return cached == 1;
}

static void metal_not_implemented(const char *what) {
    static const char *seen[METAL_NOT_IMPLEMENTED_MAX];
    static int count;
    for (int i = 0; i < count; i++) {
        if (seen[i] == what || strcmp(seen[i], what) == 0) {
            return;
        }
    }
    if (count < METAL_NOT_IMPLEMENTED_MAX) {
        seen[count++] = what;
    }
    metal_log("%s is not implemented", what);
}

/* One counter of clove_gfx_metal_stat(): its name and where it is. */
typedef struct {
    const char *name;
    size_t offset;
    bool is_size; /* a size_t, not an int */
} metal_stat_field;

static const metal_stat_field METAL_FRAME_FIELDS[] = {
    {"passes", offsetof(metal_frame_stats, passes), false},
    {"breaks", offsetof(metal_frame_stats, breaks), false},
    {"draws", offsetof(metal_frame_stats, draws), false},
    {"clear_loads", offsetof(metal_frame_stats, clear_loads), false},
    {"clear_quads", offsetof(metal_frame_stats, clear_quads), false},
    {"writes.direct", offsetof(metal_frame_stats, writes[METAL_WRITE_DIRECT]), false},
    {"writes.rename", offsetof(metal_frame_stats, writes[METAL_WRITE_RENAME]), false},
    {"writes.upload", offsetof(metal_frame_stats, writes[METAL_WRITE_UPLOAD]), false},
    {"writes.instream", offsetof(metal_frame_stats, writes[METAL_WRITE_INSTREAM]), false},
    {"buffer_renames", offsetof(metal_frame_stats, buffer_renames), false},
    {"buffer_evacuations", offsetof(metal_frame_stats, buffer_evacuations), false},
    {"pipelines_built", offsetof(metal_frame_stats, pipelines_built), false},
    {"present_skipped", offsetof(metal_frame_stats, present_skipped), false},
    {"ring_bytes", offsetof(metal_frame_stats, ring_bytes), true},
    {"ring_grows", offsetof(metal_frame_stats, ring_grows), false},
};

static int64_t metal_frame_stat(const metal_frame_stats *stats, const char *name) {
    size_t count = sizeof METAL_FRAME_FIELDS / sizeof METAL_FRAME_FIELDS[0];
    for (size_t i = 0; i < count; i++) {
        const metal_stat_field *f = &METAL_FRAME_FIELDS[i];
        if (strcmp(f->name, name) == 0) {
            const char *base = (const char *)stats + f->offset;
            return f->is_size ? (int64_t)*(const size_t *)base : (int64_t)*(const int *)base;
        }
    }
    return -1;
}

int64_t clove_gfx_metal_stat(const char *name) {
    static const char LAST[] = "last.";
    const metal_stats *s = &metal_g.stats;
    if (!metal_g.up || !name) {
        return -1;
    }
    if (strncmp(name, LAST, sizeof LAST - 1) == 0) {
        return metal_frame_stat(&s->last, name + sizeof LAST - 1);
    }
    if (strcmp(name, "frames") == 0) {
        return (int64_t)s->frames;
    }
    if (strcmp(name, "shaders_translated") == 0) {
        return s->shaders_translated;
    }
    if (strcmp(name, "libraries_compiled") == 0) {
        return s->libraries_compiled;
    }
    if (strcmp(name, "deferred_pending") == 0) {
        return s->deferred_pending;
    }
    if (strcmp(name, "samplers") == 0) {
        return s->samplers;
    }
    return metal_frame_stat(&s->frame, name);
}

/* ==== END SECTION 2 =========================================================================== */

/* ==== SECTION 3: device (worker A) ============================================================ */

/* The Metal backend's device: the function table, the window and its
 * CAMetalLayer, the screen textures, capabilities and the logging helpers.
 * Worker A (docs/GRAPHICS_BACKEND.md section 10; metal-plan.md).
 *
 * What init() does, in order (each step checked; on failure everything
 * already made is undone through the same code as shutdown, so a false
 * return leaves nothing behind, docs 3):
 *   1. MTLCreateSystemDefaultDevice(); nil: "no Metal device", false.
 *   2. Features (metal_features): swizzle and unified memory from the GPU
 *      family tables (supportsFamily:), lodBias where @available(macOS 26,
 *      iOS 26), max texture size, anisotropy 16. A missing alternative (no
 *      swizzle) is a fallback, not a failure (docs 10).
 *   3. The command queue.
 *   4. The window:
 *      - CLOVE_GFX_WINDOW_HIDDEN: no CAMetalLayer, ever. If SDL's video is up
 *        (SDL_WasInit(SDL_INIT_VIDEO)), a hidden SDL window without
 *        SDL_WINDOW_METAL, so shared code has a window to ask sizes of;
 *        otherwise no window at all (*window = NULL; tests/gfx_metal runs
 *        this way). Shared code has set SDL_HINT_MAC_BACKGROUND_APP.
 *      - Otherwise SDL_CreateWindow with SDL_WINDOW_METAL and the desc's
 *        flags, SDL_Metal_CreateView, SDL_Metal_GetLayer; the layer gets the
 *        device, BGRA8Unorm, framebufferOnly YES, displaySyncEnabled from
 *        swap_interval (macOS; iOS always syncs) and drawableSize in pixels.
 *   5. The screen (metal_screen): BGRA8Unorm colour with the samples asked
 *      for (falling back 8 -> 4 -> 2 -> 1 by supportsTextureSampleCount:), a
 *      1-sample BGRA8Unorm resolve texture when samples > 1, a Depth32Float
 *      depth texture with the same samples; all private, pixel-sized
 *      (SDL_GetWindowSizeInPixels, or the desc's size when windowless).
 *   6. metal_ring_init, metal_textures_init, metal_state_init,
 *      metal_shaders_init (the order of section 1).
 *   7. The frame semaphore (CLOVE_GFX_FRAMES_IN_FLIGHT), serial 1, the
 *      screen bound, metal_g.up = true. One log line: device name, samples,
 *      hidden or not.
 */

/* ---- device ---------------------------------------------------------------- */

static bool metal_api_init(const clove_gfx_init_desc *desc, struct SDL_Window **window) {
    @autoreleasepool {
        if (window) {
            *window = NULL;
        }
        (void)desc;
        /* Worker A: the steps in this section's opening comment. Until then init
         * fails, which the registry reads as "this backend cannot run here"
         * and leaves nothing behind. */
        metal_not_implemented("metal_api_init");
        return false;
    }
}

static void metal_api_shutdown(void) {
    @autoreleasepool {
        /* Worker A: metal_pass_end, end an open frame without presenting,
         * metal_frame_wait_idle, metal_deferred_collect(UINT64_MAX), the
         * *_shutdown functions in reverse order, the screen, the layer and
         * view (SDL_Metal_DestroyView), the window if this backend made it,
         * then metal_g zeroed (ARC releases every strong field). Safe when
         * init failed or never ran. */
        if (!metal_g.up) {
            return;
        }
        metal_not_implemented("metal_api_shutdown");
    }
}

static void metal_api_caps(clove_gfx_caps *out) {
    if (!out) {
        return;
    }
    /* Worker A: name "metal", api_version "Metal" + the GPU family,
     * shading_version "MSL 2.1", vendor "Apple", renderer = device.name,
     * max_texture_size and max_anisotropy from metal_features,
     * max_texture_slots CLOVE_GFX_MAX_TEXTURE_SLOTS, screen_samples, flags
     * PRESENT_PACES | ANISOTROPY, LOD_BIAS when features.lod_bias,
     * WIDE_LINES_AS_TRIANGLES on iOS only (docs 5.13). */
    memset(out, 0, sizeof *out);
    out->name = "metal";
    metal_not_implemented("metal_api_caps");
}

static void metal_api_resize(int width, int height, int pixel_width, int pixel_height) {
    @autoreleasepool {
        /* Worker A: end an open pass on the screen, recreate the screen
         * textures at pixel size (the old ones stay alive while queued
         * command buffers retain them), set layer.drawableSize, refresh the
         * bound target's description. Contents are undefined after. */
        (void)width;
        (void)height;
        (void)pixel_width;
        (void)pixel_height;
        metal_not_implemented("metal_api_resize");
    }
}

static void metal_api_set_vsync(int interval) {
    /* Worker A: layer.displaySyncEnabled = interval != 0 on macOS; on iOS
     * presents always wait for the display, so it is only remembered. */
    metal_g.vsync = interval;
    metal_not_implemented("metal_api_set_vsync");
}

/* Metal's framebuffer and texture rows both start at the top, so a canvas
 * needs no flip, and the depth range is the translator's business (docs 5.2,
 * 5.3): the projection passes through unchanged for every target. */
static void metal_api_device_projection(const float projection[16], const clove_gfx_target *target,
                                        float out[16]) {
    (void)target;
    if (projection && out && projection != out) {
        memmove(out, projection, sizeof(float[16]));
    }
}

/* ==== END SECTION 3 =========================================================================== */

/* ==== SECTION 4: frame, encoders, present, readback (worker A) ================================ */

/* The Metal backend's frame: frames in flight, command buffers, the encoder
 * state machine, targets as passes see them, present and readback.
 * Worker A (docs/GRAPHICS_BACKEND.md 5.7, 5.8, 9, 10; metal-plan.md).
 *
 * Frames. begin_frame() waits on the semaphore for a free slot (at most
 * CLOVE_GFX_FRAMES_IN_FLIGHT frames queued), sets slot = serial % frames,
 * calls metal_deferred_collect(completed) and metal_ring_begin_frame(slot),
 * and makes the render command buffer. The frame's last committed render
 * command buffer carries a completion handler that stores the serial into
 * metal_g.frame.completed (atomic, release) and signals the semaphore; any
 * earlier one (read_pixels splits a frame) has none. If the command buffer
 * cannot be made, the frame is inactive: everything is dropped, logged once,
 * and end_frame() signals the semaphore itself.
 *
 * The encoder state machine (metal_encoder_state):
 *
 *   NONE --metal_pass_render()--> RENDER --metal_pass_blit()--> BLIT
 *     ^                             |  ^                           |
 *     |                             |  +----metal_pass_render()----+
 *     +------metal_pass_end()-------+------------------------------+
 *
 *   - metal_pass_render(): from NONE or BLIT opens a render encoder on the
 *     bound target (load CLEAR when a clear is pending, else LOAD; colour
 *     store STORE, or STORE_AND_MULTISAMPLE_RESOLVE into screen.resolve on an
 *     MSAA screen; depth load CLEAR/LOAD, store STORE), counts a pass, marks
 *     a canvas used, calls metal_draw_on_new_encoder().
 *   - metal_pass_blit(): from RENDER ends the encoder (a break), from NONE
 *     with a pending clear first runs it in an empty pass, then opens a blit
 *     encoder in the render command buffer.
 *   - metal_pass_end(): ends either; a pending clear with no draw runs in an
 *     empty pass. set_target (to another target), read_pixels, end_frame,
 *     resize and metal_frame_forget_target call it. A clear never does
 *     (docs 5.8).
 *
 * Uploads. The upload command buffer is made on the first upload of a frame
 * and committed before the render command buffer (end_frame, read_pixels),
 * so its blits run before every draw of the frame; Metal's hazard tracking
 * orders them after earlier frames' reads (tracked resources, one queue).
 *
 * Present (end_frame(PRESENT)), the drawable taken as late as possible
 * (docs 5.7): metal_pass_end(); drawable = [layer nextDrawable]; nil: skip
 * the copy and the present (count present_skipped), still commit. Otherwise
 * a render pass on drawable.texture (load DONT_CARE) draws a full-screen
 * triangle with metal_shader_internal(METAL_SHADER_PRESENT) sampling the
 * resolved screen (linear, clamp; scaled when the drawable's size differs
 * during a live resize), then presentDrawable. Hidden runs have no layer.
 *
 * read_pixels(target, rect, rgba): rect inside the target or false;
 * metal_pass_end(); a blit copies rect of the readable texture (canvas
 * colour, screen.resolve, or screen.color without MSAA) into the shared
 * readback buffer; commit upload then render command buffers, wait; BGRA to
 * RGBA for the screen; rows are already top-down. Mid-frame, a new render
 * command buffer (same serial) continues the frame and the next draw opens
 * with LOAD. Outside a frame, a command buffer of its own.
 */

/* ---- serials --------------------------------------------------------------- */

static uint64_t metal_frame_serial(void) { return metal_g.frame.serial; }

static uint64_t metal_frame_completed(void) {
    return __atomic_load_n(&metal_g.frame.completed, __ATOMIC_ACQUIRE);
}

static bool metal_frame_active(void) { return metal_g.frame.active; }

static void metal_frame_wait_idle(void) {
    /* Worker A: [metal_g.frame.last_committed waitUntilCompleted] (one queue,
     * so the last committed command buffer completes last). */
    metal_not_implemented("metal_frame_wait_idle");
}

/* ---- table: frame ---------------------------------------------------------- */

static void metal_api_begin_frame(void) {
    @autoreleasepool {
        metal_not_implemented("metal_api_begin_frame");
    }
}

static void metal_api_end_frame(clove_gfx_frame_end how) {
    @autoreleasepool {
        (void)how;
        metal_not_implemented("metal_api_end_frame");
    }
}

static bool metal_api_read_pixels(clove_gfx_target *target, const clove_gfx_rect *rect,
                                  unsigned char *rgba) {
    @autoreleasepool {
        (void)target;
        (void)rect;
        (void)rgba;
        metal_not_implemented("metal_api_read_pixels");
        return false;
    }
}

static void metal_api_set_target(clove_gfx_target *target) {
    @autoreleasepool {
        /* Worker A: same target: nothing. Otherwise metal_pass_end(), bind,
         * describe it (metal_target_describe), mark viewport and scissor
         * dirty -- shared code re-sends both (docs 5.1). The binding persists
         * across frames, as a GL framebuffer binding does. */
        (void)target;
        metal_not_implemented("metal_api_set_target");
    }
}

/* ---- targets --------------------------------------------------------------- */

static void metal_target_describe(const clove_gfx_target *target, metal_target_desc *out) {
    if (!out) {
        return;
    }
    *out = (metal_target_desc){0};
    out->handle = target;
    out->samples = 1;
    metal_not_implemented("metal_target_describe");
}

static const metal_target_desc *metal_current_target(void) {
    if (!metal_g.frame.target_desc_valid) {
        metal_target_describe(metal_g.frame.target, &metal_g.frame.target_desc);
        metal_g.frame.target_desc_valid = true;
    }
    return &metal_g.frame.target_desc;
}

static void metal_frame_forget_target(const clove_gfx_target *target) {
    (void)target;
    metal_not_implemented("metal_frame_forget_target");
}

/* ---- passes ---------------------------------------------------------------- */

static id<MTLRenderCommandEncoder> metal_pass_render(void) {
    metal_not_implemented("metal_pass_render");
    return nil;
}

static id<MTLBlitCommandEncoder> metal_pass_blit(void) {
    metal_not_implemented("metal_pass_blit");
    return nil;
}

static void metal_pass_end(void) { metal_not_implemented("metal_pass_end"); }

static bool metal_pass_open(void) { return metal_g.frame.state == METAL_ENCODER_RENDER; }

static bool metal_pass_clear_pending(void) { return metal_g.frame.pending_clear != 0; }

static void metal_pass_set_pending_clear(uint32_t flags, const float rgba[4], float depth) {
    (void)flags;
    (void)rgba;
    (void)depth;
    metal_not_implemented("metal_pass_set_pending_clear");
}

/* ---- uploads --------------------------------------------------------------- */

static id<MTLBlitCommandEncoder> metal_upload_blit(void) {
    metal_not_implemented("metal_upload_blit");
    return nil;
}

static void metal_upload_barrier(void) { metal_not_implemented("metal_upload_barrier"); }

static void metal_upload_flush(void) { metal_not_implemented("metal_upload_flush"); }

/* ==== END SECTION 4 =========================================================================== */

/* ==== SECTION 5: ring, buffers, deferred frees (worker B) ===================================== */

/* The Metal backend's buffers: GL write semantics by renaming, the per-frame
 * ring, stream_alloc and the deferred-free queue.
 * Worker B (docs/GRAPHICS_BACKEND.md 5.6; metal-plan.md).
 *
 * The ring: one per frame slot, a list of shared MTLBuffers (default CPU
 * cache mode, not write-combined, so a KEEP rename and an evacuation can read
 * them back). metal_ring_alloc() bumps an offset; when the chunk is full it
 * adds one of twice the size (ring_grows). metal_ring_begin_frame(slot) first
 * moves every buffer still resident in the slot into dedicated storage
 * (buffer_evacuations), then merges the slot's chunks into one of their total
 * size and rewinds.
 *
 * buffer_new: dedicated storage (a shared MTLBuffer of `size`, filled from
 * data when given). Creation is allowed outside a frame.
 *
 * buffer_write(b, offset, data, size, flags), offset + size <= b->size:
 *   - idle (b->last_used <= metal_frame_completed()) and dedicated: memcpy in
 *     place. Also in place when the storage is a region of the current frame
 *     that no draw has used since it was written (last_used < serial).
 *   - otherwise rename: DYNAMIC and STREAM into a 256-aligned region of the
 *     current frame's ring (linked into the slot's resident list), STATIC
 *     into a new dedicated buffer; with KEEP the old bytes are copied first
 *     (the whole buffer, from memory the GPU only reads), with DISCARD only
 *     the written range is defined. Count buffer_renames.
 *   Never writes under a queued draw, never waits for the GPU.
 *
 * stream_alloc(kind, size, &buffer, &offset): a 256-aligned ring region; the
 * returned handle is the ring chunk's own clove_gfx_buffer (stream_chunk),
 * whose storage is the whole chunk, so a draw binds (chunk, region offset +
 * draw offset). Valid until end_frame. NULL outside a frame.
 *
 * Frees: buffer_free and the other frees go through metal_defer_destroy();
 * metal_deferred_collect() runs the destroy functions whose frame completed.
 */

static size_t metal_align_up(size_t n, size_t align) { return (n + align - 1) & ~(align - 1); }

/* ---- ring ------------------------------------------------------------------ */

static bool metal_ring_init(void) {
    metal_not_implemented("metal_ring_init");
    return false;
}

static void metal_ring_shutdown(void) {
    /* Worker B: drop every chunk (nil), unlink residents. Safe after a failed
     * or skipped init. */
}

static void metal_ring_begin_frame(int slot) {
    (void)slot;
    metal_not_implemented("metal_ring_begin_frame");
}

static bool metal_ring_alloc(size_t size, size_t align, metal_region *out) {
    (void)size;
    (void)align;
    if (out) {
        *out = (metal_region){0};
    }
    metal_not_implemented("metal_ring_alloc");
    return false;
}

static bool metal_staging_alloc(size_t size, metal_region *out) {
    (void)size;
    if (out) {
        *out = (metal_region){0};
    }
    metal_not_implemented("metal_staging_alloc");
    return false;
}

/* ---- deferred frees -------------------------------------------------------- */

static void metal_defer_destroy(metal_destroy_fn destroy, void *object, uint64_t last_used) {
    (void)last_used;
    /* Worker B: queue it. The stub destroys at once: until frames exist,
     * nothing can be on the GPU. */
    if (destroy && object) {
        destroy(object);
    }
}

static void metal_deferred_collect(uint64_t completed) {
    (void)completed;
    metal_not_implemented("metal_deferred_collect");
}

/* ---- buffers --------------------------------------------------------------- */

static bool metal_buffer_binding(clove_gfx_buffer *buffer, metal_binding *out) {
    (void)buffer;
    if (out) {
        *out = (metal_binding){0};
    }
    metal_not_implemented("metal_buffer_binding");
    return false;
}

static clove_gfx_buffer *metal_api_buffer_new(clove_gfx_buffer_kind kind, clove_gfx_usage usage,
                                              size_t size, const void *data) {
    @autoreleasepool {
        (void)kind;
        (void)usage;
        (void)size;
        (void)data;
        metal_not_implemented("metal_api_buffer_new");
        return NULL;
    }
}

static void metal_api_buffer_write(clove_gfx_buffer *buffer, size_t offset, const void *data,
                                   size_t size, uint32_t flags) {
    @autoreleasepool {
        (void)buffer;
        (void)offset;
        (void)data;
        (void)size;
        (void)flags;
        metal_not_implemented("metal_api_buffer_write");
    }
}

static void metal_api_buffer_free(clove_gfx_buffer *buffer) {
    @autoreleasepool {
        if (!buffer) {
            return;
        }
        metal_not_implemented("metal_api_buffer_free");
    }
}

static void *metal_api_stream_alloc(clove_gfx_buffer_kind kind, size_t size,
                                    clove_gfx_buffer **buffer, size_t *offset) {
    @autoreleasepool {
        (void)kind;
        (void)size;
        if (buffer) {
            *buffer = NULL;
        }
        if (offset) {
            *offset = 0;
        }
        metal_not_implemented("metal_api_stream_alloc");
        return NULL;
    }
}

/* ==== END SECTION 5 =========================================================================== */

/* ==== SECTION 6: textures, samplers, targets (worker B) ======================================= */

/* The Metal backend's textures, samplers and canvases (targets).
 * Worker B (docs/GRAPHICS_BACKEND.md 5.6, 5.11, 10; metal-plan.md).
 *
 * Formats (docs 5.11): RGBA8 -> RGBA8Unorm; ALPHA8 -> R8Unorm with swizzle
 * (ONE, ONE, ONE, RED); LUMINANCE_ALPHA8 -> RG8Unorm with swizzle (RED, RED,
 * RED, GREEN). Without features.swizzle (or with CLOVE_METAL_NO_SWIZZLE=1, for
 * tests) both are stored as RGBA8 and expanded on the CPU at every upload.
 * Storage: canvases (render_target) private with RenderTarget | ShaderRead;
 * the rest shared (unified memory) or managed (Intel Macs). mipmaps: a full
 * chain, built by texture_mipmaps() (generateMipmapsForTexture).
 *
 * texture_write(t, rect, pixels), GL-ordered (docs 5.6), the cheapest path
 * that keeps the order, as the spike proved it:
 *   1. DIRECT: not a canvas, idle (t->last_used <= completed), no pending
 *      upload or in-stream write this frame: replaceRegion.
 *   2. RENAME: the whole texture, busy, not a canvas, no mips: an idle spare
 *      backing (or a new one), replaceRegion into it; the busy one is parked
 *      as a spare until its frame completes.
 *   3. UPLOAD: rect not used this frame (t->used), no in-stream write this
 *      frame, and not the bound target with a pending clear
 *      (metal_pass_clear_pending): stage the rows (metal_staging_alloc) and
 *      blit in metal_upload_blit(); an overlap with this frame's earlier
 *      uploads first calls metal_upload_barrier().
 *   4. INSTREAM: otherwise: stage, blit in metal_pass_blit() (ends the pass;
 *      the next draw resumes with LOAD), set instream_serial.
 * Count each in metal_g.stats.frame.writes[]. texture_mipmaps() follows the
 * same rules without the CPU paths (UPLOAD or INSTREAM).
 *
 * Samplers: a small cache keyed by the whole clove_gfx_sampler (min, mag,
 * mip, wrap u/v, anisotropy, lod bias when features.lod_bias); the default of
 * a new texture is LINEAR/LINEAR, no mips, CLAMP/CLAMP, anisotropy 1, bias 0.
 *
 * Targets: target_new(color, depth) checks color->render_target, makes a
 * Depth32Float private texture of the same size when depth is true.
 * target_free calls metal_frame_forget_target() and defers. texture_free
 * calls metal_shader_forget_texture() and defers.
 */

/* ---- module ---------------------------------------------------------------- */

static bool metal_textures_init(void) {
    metal_not_implemented("metal_textures_init");
    return false;
}

static void metal_textures_shutdown(void) {
    /* Worker B: free the white texture, drop the sampler cache. Safe after a
     * failed or skipped init. */
}

static clove_gfx_texture *metal_white_texture(void) {
    metal_not_implemented("metal_white_texture");
    return NULL;
}

static id<MTLSamplerState> metal_sampler_get(const clove_gfx_sampler *desc) {
    (void)desc;
    metal_not_implemented("metal_sampler_get");
    return nil;
}

static void metal_texture_mark_used(clove_gfx_texture *texture, const clove_gfx_rect *rect) {
    (void)texture;
    (void)rect;
    metal_not_implemented("metal_texture_mark_used");
}

static void metal_texture_binding(clove_gfx_texture *texture, __strong id<MTLTexture> *mtl,
                                  __strong id<MTLSamplerState> *sampler) {
    (void)texture;
    if (mtl) {
        *mtl = nil;
    }
    if (sampler) {
        *sampler = nil;
    }
    metal_not_implemented("metal_texture_binding");
}

/* ---- table: textures -------------------------------------------------------- */

static clove_gfx_texture *metal_api_texture_new(const clove_gfx_texture_desc *desc) {
    @autoreleasepool {
        (void)desc;
        metal_not_implemented("metal_api_texture_new");
        return NULL;
    }
}

static void metal_api_texture_write(clove_gfx_texture *texture, const clove_gfx_rect *rect,
                                    const void *pixels) {
    @autoreleasepool {
        (void)texture;
        (void)rect;
        (void)pixels;
        metal_not_implemented("metal_api_texture_write");
    }
}

static void metal_api_texture_mipmaps(clove_gfx_texture *texture) {
    @autoreleasepool {
        (void)texture;
        metal_not_implemented("metal_api_texture_mipmaps");
    }
}

static void metal_api_texture_sampler(clove_gfx_texture *texture,
                                      const clove_gfx_sampler *sampler) {
    @autoreleasepool {
        (void)texture;
        (void)sampler;
        metal_not_implemented("metal_api_texture_sampler");
    }
}

static void metal_api_texture_free(clove_gfx_texture *texture) {
    @autoreleasepool {
        if (!texture) {
            return;
        }
        metal_not_implemented("metal_api_texture_free");
    }
}

/* ---- table: targets ---------------------------------------------------------- */

static clove_gfx_target *metal_api_target_new(clove_gfx_texture *color, bool depth) {
    @autoreleasepool {
        (void)color;
        (void)depth;
        metal_not_implemented("metal_api_target_new");
        return NULL;
    }
}

static void metal_api_target_free(clove_gfx_target *target) {
    @autoreleasepool {
        if (!target) {
            return;
        }
        metal_not_implemented("metal_api_target_free");
    }
}

/* ==== END SECTION 6 =========================================================================== */

/* ==== SECTION 7: state, caches, clears (worker C) ============================================= */

/* The Metal backend's state: viewport, scissor, blend, colour mask, depth,
 * the pipeline and depth-stencil caches, and clears.
 * Worker C (docs/GRAPHICS_BACKEND.md 5.1, 5.8, 5.9, 5.14;
 * metal-plan.md).
 *
 * State is CPU state (docs 5.9): viewport(), scissor(), blend(), color_mask()
 * and depth() store values and mark them dirty; metal_state_apply() puts the
 * viewport and the scissor on the encoder at the next draw, and the
 * pipeline key and depth state are looked up there. Initial state (init,
 * docs 5.14): blend METAL_BLEND_INITIAL, full mask, no scissor, depth test
 * and writes off with LESS, the viewport the whole bound target.
 *
 * Scissor: rectangles arrive top-left in the bound target's pixels (docs
 * 5.1); clipped to the target here (Metal refuses a rectangle outside the
 * attachment); empty: draws and clears are skipped.
 *
 * Blend table (docs 5.9), colour then alpha factors, ADD unless noted:
 *   ALPHA           SRC_ALPHA, 1-SRC_ALPHA   | ONE, 1-SRC_ALPHA
 *   ADDITIVE        SRC_ALPHA, ONE           | SRC_ALPHA, ONE
 *   SUBTRACTIVE     SRC_ALPHA, ONE           | SRC_ALPHA, ONE  (REVERSE_SUBTRACT)
 *   MULTIPLICATIVE  DST_COLOR, ZERO          | DST_COLOR, ZERO
 *   PREMULTIPLIED   ONE, 1-SRC_ALPHA         | ONE, 1-SRC_ALPHA
 *   SCREEN          ONE, 1-SRC_COLOR         | ONE, 1-SRC_COLOR
 *   REPLACE         ONE, ZERO                | ONE, ZERO       (blending stays on)
 *   INITIAL         SRC_ALPHA, 1-SRC_ALPHA   | SRC_ALPHA, 1-SRC_ALPHA
 * (MULTIPLICATIVE's alpha DST_COLOR is MTLBlendFactorDestinationColor applied
 * to alpha, as GL's glBlendFunc(GL_DST_COLOR, GL_ZERO) does.)
 *
 * Clears (docs 5.8), clear(flags, rgba, depth):
 *   - DEPTH is dropped on a target without depth, and when depth writes are
 *     off (glClear honours glDepthMask).
 *   - No render encoder open on the bound target (metal_pass_open() false),
 *     no scissor, full mask: metal_pass_set_pending_clear() -- a load action
 *     when the pass opens (clear_loads).
 *   - Otherwise a quad (clear_quads) through metal_draw_encode() with an
 *     override: shader METAL_SHADER_CLEAR, blend REPLACE, the current mask
 *     (mask 0 for a depth-only clear), depth state ALWAYS with writes on when
 *     clearing depth (else the disabled state), the whole target as viewport,
 *     the current scissor. Four vertices from stream_alloc in clip space with
 *     colour rgba; the built-ins' projection maps them as they are and puts
 *     clip z at 2 * depth - 1, which the translated vertex function turns into
 *     window depth `depth`.
 */

/* Bit positions in the packed key. */
enum {
    KEY_LAYOUT_SHIFT = 0,
    KEY_BLEND_SHIFT = 2,
    KEY_MASK_SHIFT = 5,
    KEY_COLOR_SHIFT = 9,
    KEY_SAMPLES_SHIFT = 11,
    KEY_DEPTH_SHIFT = 15
};

static uint32_t metal_pipeline_key_pack(const metal_pipeline_key *key) {
    return (uint32_t)key->layout << KEY_LAYOUT_SHIFT | (uint32_t)key->blend << KEY_BLEND_SHIFT |
           (uint32_t)key->color_mask << KEY_MASK_SHIFT |
           (uint32_t)key->color_format << KEY_COLOR_SHIFT |
           (uint32_t)key->samples << KEY_SAMPLES_SHIFT |
           (uint32_t)key->depth_format << KEY_DEPTH_SHIFT;
}

/* ---- module ---------------------------------------------------------------- */

static bool metal_state_init(void) {
    metal_not_implemented("metal_state_init");
    return false;
}

static void metal_state_shutdown(void) {
    /* Worker C: drop the vertex descriptors and depth-stencil states. Safe
     * after a failed or skipped init. */
}

/* ---- pipelines and depth states ---------------------------------------------- */

static metal_pipeline_key metal_state_pipeline_key(clove_gfx_layout layout,
                                                   const metal_target_desc *target) {
    metal_pipeline_key key = {0};
    key.layout = (uint8_t)layout;
    key.samples = 1;
    (void)target;
    metal_not_implemented("metal_state_pipeline_key");
    return key;
}

static id<MTLRenderPipelineState> metal_pipeline_get(clove_gfx_shader *shader,
                                                     const metal_pipeline_key *key) {
    (void)shader;
    (void)key;
    metal_not_implemented("metal_pipeline_get");
    return nil;
}

static void metal_pipeline_prebuild(clove_gfx_shader *shader) {
    (void)shader;
    metal_not_implemented("metal_pipeline_prebuild");
}

static void metal_pipeline_release(clove_gfx_shader *shader) {
    if (!shader) {
        return;
    }
    for (int i = 0; i < shader->pipeline_count; i++) {
        shader->pipelines[i].state = nil;
    }
    shader->pipeline_count = 0;
}

static id<MTLDepthStencilState> metal_depth_state_get(bool test, bool write,
                                                      clove_gfx_compare compare,
                                                      const metal_target_desc *target) {
    (void)test;
    (void)write;
    (void)compare;
    (void)target;
    metal_not_implemented("metal_depth_state_get");
    return nil;
}

static id<MTLDepthStencilState> metal_state_depth_state(const metal_target_desc *target) {
    (void)target;
    metal_not_implemented("metal_state_depth_state");
    return nil;
}

static bool metal_state_apply(id<MTLRenderCommandEncoder> encoder) {
    (void)encoder;
    metal_not_implemented("metal_state_apply");
    return false;
}

static void metal_state_encoder_reset(void) { metal_not_implemented("metal_state_encoder_reset"); }

/* ---- table: state and clears -------------------------------------------------- */

static void metal_api_clear(uint32_t flags, const float rgba[4], float depth) {
    @autoreleasepool {
        (void)flags;
        (void)rgba;
        (void)depth;
        metal_not_implemented("metal_api_clear");
    }
}

static void metal_api_viewport(const clove_gfx_rect *rect) {
    (void)rect;
    metal_not_implemented("metal_api_viewport");
}

static void metal_api_scissor(const clove_gfx_rect *rect) {
    (void)rect;
    metal_not_implemented("metal_api_scissor");
}

static void metal_api_blend(clove_gfx_blend mode) {
    (void)mode;
    metal_not_implemented("metal_api_blend");
}

static void metal_api_color_mask(bool r, bool g, bool b, bool a) {
    (void)r;
    (void)g;
    (void)b;
    (void)a;
    metal_not_implemented("metal_api_color_mask");
}

static void metal_api_depth(bool test, bool write, clove_gfx_compare compare) {
    (void)test;
    (void)write;
    (void)compare;
    metal_not_implemented("metal_api_depth");
}

/* ==== END SECTION 7 =========================================================================== */

/* ==== SECTION 8: shaders and uniforms (worker C) ============================================== */

/* The Metal backend's shaders: translation through shaderxc, MSL libraries,
 * reflection, the user block, extra sampler slots, the internal shaders.
 * Worker C (docs/GRAPHICS_BACKEND.md 5.5, 5.10, 11; metal-plan.md).
 *
 * shader_new(desc, reflection, result):
 *   - shaderxc_Options: platform from metal_features, MSL 2.1 (0 = default),
 *     builtinBuffer METAL_BUFFER_BUILTINS, userBuffer METAL_BUFFER_USER,
 *     textureBase METAL_TEXTURE_BASE, mainSampler desc->main_sampler,
 *     fixupClipSpace true (the one 0..1 depth conversion, docs 5.3),
 *     flipVertexY false, pointSize true (docs 5.5).
 *   - LOVE_2D: shaderxc_translateLove(desc->vertex, desc->fragment);
 *     GLSL_330: shaderxc_translate(desc->vertex, desc->fragment). A failure
 *     maps shaderxc_Status to clove_gfx_shader_status, the message goes into
 *     result->log (malloc'd), NULL is returned.
 *   - Caches, in memory: the translation by a 64-bit FNV-1a hash of (kind,
 *     vertex, fragment, main sampler, platform); the MTLLibrary of each stage
 *     by a hash of its MSL text (newLibraryWithSource costs ~150 ms cold).
 *   - Functions by xc.entry[stage]; nil: LINK_ERROR with the name.
 *   - Reflection (clove_gfx_reflection, sorted by strcmp): every
 *     shaderxc_Uniform (type from baseType/components/columns, elements =
 *     arraySize or 1, offset into the user block, slot -1, BUILTIN for
 *     CloveBuiltins members, whose offset is -1) and every shaderxc_Texture
 *     (SAMPLER_2D, offset -1, its slot; BUILTIN for the main sampler of a
 *     LOVE_2D shader). user_block_size as shaderxc reports it.
 *   - The user block's CPU copy, its size rounded up to
 *     METAL_UNIFORM_ROUNDING; slot_count = highest texture slot + 1.
 *   - gl_FragCoord (xc.usesFragCoord): not emulated (docs 5.10, 18 Q6). On
 *     Metal its y counts from the top of every target; on GL from the bottom
 *     of the screen and the top of a canvas, so only the screen differs. The
 *     shader records it and, under CLOVE_GFX_DEBUG=1, logs it once.
 *   - metal_pipeline_prebuild(shader), then link into the live list.
 *
 * shader_uniform(shader, index, count, data): BUILTIN members and samplers
 * are ignored (the draw sets the former, shader_texture the latter); others
 * are written into the CPU copy along the reflected strides by base type --
 * floats as floats, ints and bools as int32 straight from CLove's packing (no
 * round trip through float, which shaderxc_pack would make) -- and mark it
 * dirty. count is in elements, so count * components * columns values.
 *
 * Internal shaders, made by metal_shaders_init(): METAL_SHADER_CLEAR (LOVE_2D,
 * effect returns color) and METAL_SHADER_PRESENT (GLSL 3.30 pair over
 * LAYOUT_2D: gl_Position from vPos, uv passed through, one sampler at slot 0).
 * init also translates the default LOVE_2D shader (NULL, NULL) so that shared
 * code's first shader_new hits the cache.
 */

/* ---- module ---------------------------------------------------------------- */

static bool metal_shaders_init(void) {
    metal_not_implemented("metal_shaders_init");
    return false;
}

static void metal_shaders_shutdown(void) {
    /* Worker C: free the internal shaders and every live shader still listed,
     * drop the caches, shaderxc_shutdown(). Safe after a failed or skipped
     * init. */
}

static clove_gfx_shader *metal_shader_internal(metal_internal_shader which) {
    (void)which;
    metal_not_implemented("metal_shader_internal");
    return NULL;
}

static clove_gfx_shader *metal_shader_current(void) {
    metal_not_implemented("metal_shader_current");
    return NULL;
}

static bool metal_shader_user_binding(clove_gfx_shader *shader, metal_binding *out) {
    (void)shader;
    if (out) {
        *out = (metal_binding){0};
    }
    metal_not_implemented("metal_shader_user_binding");
    return false;
}

static void metal_shader_forget_texture(const clove_gfx_texture *texture) {
    (void)texture;
    metal_not_implemented("metal_shader_forget_texture");
}

/* ---- table: shaders ---------------------------------------------------------- */

static clove_gfx_shader *metal_api_shader_new(const clove_gfx_shader_desc *desc,
                                              clove_gfx_reflection *reflection,
                                              clove_gfx_shader_result *result) {
    @autoreleasepool {
        (void)desc;
        if (reflection) {
            memset(reflection, 0, sizeof *reflection);
        }
        if (result) {
            result->status = CLOVE_GFX_SHADER_LINK_ERROR;
            result->log = NULL;
        }
        metal_not_implemented("metal_api_shader_new");
        return NULL;
    }
}

static void metal_api_shader_free(clove_gfx_shader *shader) {
    @autoreleasepool {
        if (!shader) {
            return;
        }
        metal_not_implemented("metal_api_shader_free");
    }
}

static void metal_api_shader_use(clove_gfx_shader *shader) {
    (void)shader;
    metal_not_implemented("metal_api_shader_use");
}

static void metal_api_shader_uniform(clove_gfx_shader *shader, int index, int count,
                                     const void *data) {
    (void)shader;
    (void)index;
    (void)count;
    (void)data;
    metal_not_implemented("metal_api_shader_uniform");
}

static void metal_api_shader_texture(clove_gfx_shader *shader, int slot,
                                     clove_gfx_texture *texture) {
    (void)shader;
    (void)slot;
    (void)texture;
    metal_not_implemented("metal_api_shader_texture");
}

/* ==== END SECTION 8 =========================================================================== */

/* ==== SECTION 9: draw (worker C) ============================================================== */

/* The Metal backend's draw: one path for the game's draws and the clears'
 * quads. Worker C (docs/GRAPHICS_BACKEND.md 5.4, 5.5, 5.10;
 * metal-plan.md).
 *
 * metal_draw_encode(draw, override):
 *   1. Inside an active frame, with a shader (override's, else the current
 *      one; none: logged once, skipped), a vertex buffer, count > 0.
 *   2. encoder = metal_pass_render(); nil: skipped.
 *   3. Viewport (the whole target with override->full_viewport) and scissor:
 *      metal_state_apply(); false (empty scissor): skipped.
 *   4. Pipeline: metal_pipeline_get(shader, override key or
 *      metal_state_pipeline_key(draw->layout, target)); nil: skipped. Depth
 *      state: override's, else metal_state_depth_state(target).
 *   5. Vertices: metal_buffer_binding() at [[buffer(0)]], offset +
 *      draw->vertex_offset (setVertexBufferOffset when only the offset
 *      changed).
 *   6. Built-ins (LOVE_2D, draw->builtins not NULL): 240 bytes with
 *      setVertexBytes and setFragmentBytes at [[buffer(1)]], skipped when the
 *      encoder already has the same bytes.
 *   7. User block: metal_shader_user_binding() at [[buffer(2)]], both stages.
 *   8. Textures: slot 0 draw->texture, slots 1.. the shader's; NULL: the
 *      white texture; the bound canvas's own texture: white, logged once.
 *      metal_texture_binding() per slot (it marks the texture used).
 *   9. Primitive: POINTS, LINES, LINE_STRIP, TRIANGLES, TRIANGLE_STRIP map
 *      one to one; line_width is ignored (macOS draws 1 pixel, iOS gets wide
 *      lines as triangles from shared code, docs 5.12).
 *  10. Indexed: metal_buffer_binding(index buffer); index offset must be a
 *      multiple of 4 (Metal); if it is not, the indices are copied into a
 *      ring region first. drawIndexedPrimitives; else drawPrimitives(first,
 *      count). Mark the shader used (last_used), count the draw.
 * Redundant-state filter: the last pipeline, depth state, vertex buffer,
 * built-in bytes, user block region and per-slot texture and sampler set on
 * this encoder; metal_draw_on_new_encoder() clears it.
 */

static void metal_draw_on_new_encoder(void) { metal_not_implemented("metal_draw_on_new_encoder"); }

static void metal_draw_forget_shader(const clove_gfx_shader *shader) {
    (void)shader;
    metal_not_implemented("metal_draw_forget_shader");
}

static void metal_draw_encode(const clove_gfx_draw *draw, const metal_draw_override *override) {
    (void)draw;
    (void) override;
    metal_not_implemented("metal_draw_encode");
}

static void metal_api_draw(const clove_gfx_draw *draw) {
    @autoreleasepool {
        metal_draw_encode(draw, NULL);
    }
}

/* ==== END SECTION 9 =========================================================================== */

/* ==== SECTION 10: the clove_gfx_metal table =================================================== */

const clove_gfx_backend clove_gfx_metal = {
    .name = "metal",
    .init = metal_api_init,
    .shutdown = metal_api_shutdown,
    .caps = metal_api_caps,
    .resize = metal_api_resize,
    .set_vsync = metal_api_set_vsync,
    .begin_frame = metal_api_begin_frame,
    .end_frame = metal_api_end_frame,
    .read_pixels = metal_api_read_pixels,
    .device_projection = metal_api_device_projection,
    .buffer_new = metal_api_buffer_new,
    .buffer_write = metal_api_buffer_write,
    .buffer_free = metal_api_buffer_free,
    .stream_alloc = metal_api_stream_alloc,
    .texture_new = metal_api_texture_new,
    .texture_write = metal_api_texture_write,
    .texture_mipmaps = metal_api_texture_mipmaps,
    .texture_sampler = metal_api_texture_sampler,
    .texture_free = metal_api_texture_free,
    .target_new = metal_api_target_new,
    .target_free = metal_api_target_free,
    .set_target = metal_api_set_target,
    .clear = metal_api_clear,
    .viewport = metal_api_viewport,
    .scissor = metal_api_scissor,
    .blend = metal_api_blend,
    .color_mask = metal_api_color_mask,
    .depth = metal_api_depth,
    .shader_new = metal_api_shader_new,
    .shader_free = metal_api_shader_free,
    .shader_use = metal_api_shader_use,
    .shader_uniform = metal_api_shader_uniform,
    .shader_texture = metal_api_shader_texture,
    .draw = metal_api_draw,
};

/* ==== END SECTION 10 ========================================================================== */
