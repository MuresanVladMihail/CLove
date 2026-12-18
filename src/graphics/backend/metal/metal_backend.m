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

/* ==== SECTION 1: declarations, shared by every section ======================================== */

/* Owned by the lead. A worker who needs a change here asks for it. */

/* MTLSamplerDescriptor.lodBias exists only in the macOS 26 and iOS 26 SDKs.
 * Code that touches it needs this at compile time AND @available(macOS 26.0,
 * iOS 26.0, *) at run time; a build with an older SDK never claims
 * CLOVE_GFX_CAP_LOD_BIAS (sections 3 and 6). */
#if (defined(__MAC_OS_X_VERSION_MAX_ALLOWED) && __MAC_OS_X_VERSION_MAX_ALLOWED >= 260000) ||       \
    (defined(__IPHONE_OS_VERSION_MAX_ALLOWED) && __IPHONE_OS_VERSION_MAX_ALLOWED >= 260000)
#define METAL_SDK_HAS_LOD_BIAS 1
#else
#define METAL_SDK_HAS_LOD_BIAS 0
#endif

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
#define METAL_NO_OFFSET ((size_t) - 1)

/* The blend state before the first blend() call (docs 5.14): ALPHA for the
 * colour channels and SRC_ALPHA / ONE_MINUS_SRC_ALPHA for alpha too. It sits
 * after the seven clove_gfx_blend values, so a blend fits in 3 bits. */
#define METAL_BLEND_INITIAL 7
#define METAL_BLEND_STATES 8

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
    uint8_t layout;       /* clove_gfx_layout */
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
static void metal_api_finish(void);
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
static void metal_api_shader_uniform(clove_gfx_shader *shader, int index, int first, int count,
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
 * *_shutdown is safe after a failed or skipped *_init.
 *
 * Ownership at shutdown, one rule for buffers, textures, targets and shaders
 * (review 2026-12-18): shutdown destroys only the backend's own objects
 * (internal shaders, the white texture, caches, the ring, the
 * draw filter's references) after waiting for the GPU, and runs the
 * deferred-free queue. The game's objects stay as they are; a free of one
 * after shutdown destroys it at once (nothing is on the GPU any more), never
 * twice. Objects the game never frees are the game's leak, as on GL. */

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
 * NULL (section 6). Never NULL after init. */
static clove_gfx_texture *metal_white_texture(void);

/* texture_free() calls it before deferring: every shader slot that holds
 * `texture` is cleared (section 8), as GL forgets a deleted name. */
static void metal_shader_forget_texture(const clove_gfx_texture *texture);

/* target_free() calls it before deferring (section 4): if `target` is
 * bound, the pass ends (pending clears run) and the screen is bound, as GL
 * falls back to framebuffer 0 when the bound FBO is deleted. */
static void metal_frame_forget_target(const clove_gfx_target *target);
/* The bound target's description is stale (section 4): resize, and section 6
 * when the bound canvas's colour gets a new backing (texture_mipmaps). */
static void metal_frame_target_changed(void);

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
    uint32_t epoch; /* the init() it was made in (metal_owned) */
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
    uint32_t epoch; /* the init() it was made in (metal_owned) */
    int width;
    int height;
    clove_gfx_format format;     /* as asked */
    MTLPixelFormat pixel_format; /* RGBA8Unorm, R8Unorm, RG8Unorm (or RGBA8 when expanded) */
    bool expanded;               /* ALPHA8 / LUMINANCE_ALPHA8 stored as RGBA8 (no swizzle) */
    bool render_target;          /* a canvas's colour: private storage, never renamed */
    int mip_levels;              /* 1 without mipmaps */
    __strong id<MTLTexture> mtl; /* the current backing */
    __strong id<MTLSamplerState> sampler;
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
    uint32_t epoch;                /* the init() it was made in (metal_owned) */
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
    uint32_t epoch; /* the init() it was made in (metal_owned) */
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
/* What a draw binds for a sampler without a slot (section 8): a 1x1 black
 * texture of the type the MSL declares, and its sampler. nil on failure. */
static id<MTLTexture> metal_shader_dummy(const shaderxc_Texture *texture,
                                         __strong id<MTLSamplerState> *sampler);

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

/* Counts init()s, never 0, and outlives shutdown, unlike metal_g: every
 * buffer, texture, target and shader records the one it was made in. */
static uint32_t metal_epoch;

/* Whether an object made at `epoch` may be used: the backend is up and the
 * object is of this init(). One of an earlier init() is destroyed at once
 * when freed (its GPU work ended with that shutdown) and refused elsewhere,
 * as on GL. */
static bool metal_owned(uint32_t epoch) { return metal_g.up && epoch == metal_epoch; }

/* ==== END SECTION 1 =========================================================================== */

/* ==== SECTION 2: logging and counters ========================================================= */

/* ---- logging and counters ------------------------------------------------- */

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
            return f->is_size ? (int64_t) * (const size_t *)base : (int64_t) * (const int *)base;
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

/* The device: init and shutdown, caps, the window and its CAMetalLayer, the
 * screen textures, resize, vsync, iOS backgrounding (docs 9, 10).
 *
 * init(): device, features, queue; the window (hidden: never a CAMetalLayer,
 * a hidden SDL_WINDOW_METAL window (docs 9), none only in the backend's own
 * tests, CLOVE_METAL_TEST_WINDOWLESS=1; shown: SDL_Metal_CreateView's layer); the screen
 * in pixels; the frame semaphore, serial 1, up = true (a module's init may use
 * the table); the modules in section 1's order. Only the device, the queue
 * and the screen are essential. A failure undoes everything through the same
 * code as shutdown, which destroys only the backend's own objects (section
 * 1). Test-only: CLOVE_METAL_TEST_LAYER=1 gives a hidden run a CAMetalLayer
 * in no window, which still hands out drawables. */

#include <SDL3/SDL_events.h>
#include <SDL3/SDL_init.h>
#include <SDL3/SDL_metal.h>
#include <SDL3/SDL_video.h>

/* Section 4 helpers that this section calls (all worker A's). */
static void metal_frame_finish(void);  /* ends an open frame, waits for the GPU */
static void metal_frame_suspend(void); /* the app leaves the screen: see below */

/* Room for the strings caps() hands out; they live as long as the backend. */
enum { METAL_NAME_LEN = 128 };
static char metal_renderer_name[METAL_NAME_LEN];
static char metal_api_version_name[METAL_NAME_LEN];

enum { METAL_TEXTURE_SIZE_LARGE = 16384, METAL_TEXTURE_SIZE_SMALL = 8192 };
#define METAL_MAX_ANISOTROPY 16.0f

/* Apple GPU families probed for the name in caps, newest first. */
enum { METAL_APPLE_FAMILIES = 10 };

/* ---- helpers ---------------------------------------------------------------- */

static bool metal_env_on(const char *name) {
    const char *v = getenv(name);
    return v && v[0] == '1';
}

/* "Metal Apple9", "Metal Mac2": the newest family the GPU supports. */
static void metal_family_name(id<MTLDevice> device) {
    int apple = 0;
    for (int i = METAL_APPLE_FAMILIES; i > 0 && !apple; i--) {
        apple = [device supportsFamily:(MTLGPUFamily)(MTLGPUFamilyApple1 + i - 1)] ? i : 0;
    }
    if (apple) {
        snprintf(metal_api_version_name, sizeof metal_api_version_name, "Metal Apple%d", apple);
    } else {
        snprintf(metal_api_version_name, sizeof metal_api_version_name, "%s",
                 [device supportsFamily:MTLGPUFamilyMac2] ? "Metal Mac2" : "Metal");
    }
    const char *renderer = device.name.UTF8String;
    snprintf(metal_renderer_name, sizeof metal_renderer_name, "%s", renderer ? renderer : "?");
}

/* Apple's feature set tables, as ANGLE reads them: texture swizzle, the
 * combined store-and-resolve action and 16384-texel textures need Apple3+ or
 * Mac2. The Simulator reports Apple2: no swizzle there (ANGLE's rule), but
 * store-and-resolve works (msaa_readback and present_layer passed in the
 * iPhone 17 Pro Max Simulator, iOS 26.2, 2026-12-18), so MSAA stays on. */
static bool metal_family3(id<MTLDevice> device) {
    return [device supportsFamily:MTLGPUFamilyApple3] || [device supportsFamily:MTLGPUFamilyMac2];
}

static void metal_features_read(id<MTLDevice> device) {
    metal_features *f = &metal_g.features;
    bool large = metal_family3(device);
    f->swizzle = large && !TARGET_OS_SIMULATOR && !metal_env_on("CLOVE_METAL_NO_SWIZZLE");
#if TARGET_OS_IPHONE
    f->unified_memory = true;
#else
    f->unified_memory = device.hasUnifiedMemory;
#endif
    f->lod_bias = false; /* the SDK (section 6 compiles the property in) and the OS */
#if METAL_SDK_HAS_LOD_BIAS
    if (@available(macOS 26.0, iOS 26.0, *)) {
        f->lod_bias = true;
    }
#endif
    f->max_texture_size = large ? METAL_TEXTURE_SIZE_LARGE : METAL_TEXTURE_SIZE_SMALL;
    f->max_anisotropy = METAL_MAX_ANISOTROPY;
    f->platform = TARGET_OS_IPHONE ? SHADERXC_MSL_IOS : SHADERXC_MSL_MACOS;
}

/* ---- the screen ------------------------------------------------------------- */

/* The most samples up to `asked` that the GPU can render with: 8, 4, 2 or 1;
 * 1 without store-and-resolve (a pass break must be able to resume). */
static int metal_screen_samples(int asked) {
    if (!metal_family3(metal_g.device) && !TARGET_OS_SIMULATOR) {
        return 1;
    }
    for (int s = METAL_MAX_SAMPLES; s > 1; s /= 2) {
        bool refused = TARGET_OS_SIMULATOR && s == 2; /* docs 10: never 2 in the Simulator */
        if (s <= asked && !refused && [metal_g.device supportsTextureSampleCount:(NSUInteger)s]) {
            return s;
        }
    }
    return 1;
}

static id<MTLTexture> metal_screen_texture(MTLPixelFormat format, int w, int h, int samples,
                                           MTLTextureUsage usage) {
    MTLTextureDescriptor *d = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:format
                                                                                 width:(NSUInteger)w
                                                                                height:(NSUInteger)h
                                                                             mipmapped:NO];
    if (!d) {
        return nil;
    }
    if (samples > 1) {
        d.textureType = MTLTextureType2DMultisample;
        d.sampleCount = (NSUInteger)samples;
    }
    d.storageMode = MTLStorageModePrivate;
    d.usage = usage;
    return [metal_g.device newTextureWithDescriptor:d];
}

/* Makes a screen of w x h pixels into *out; false (logged) leaves *out as it
 * was, so a failed resize keeps the old screen. */
static bool metal_screen_make(int w, int h, int samples, metal_screen *out) {
    const MTLTextureUsage target = MTLTextureUsageRenderTarget;
    const MTLTextureUsage sampled = MTLTextureUsageRenderTarget | MTLTextureUsageShaderRead;
    int max = metal_g.features.max_texture_size;
    if (w <= 0 || h <= 0 || w > max || h > max) {
        metal_log("the screen cannot be %d x %d pixels", w, h);
        return false;
    }
    metal_screen s = {0};
    s.width = w;
    s.height = h;
    s.samples = samples;
    s.color = metal_screen_texture(MTLPixelFormatBGRA8Unorm, w, h, samples,
                                   samples > 1 ? target : sampled);
    if (samples > 1) {
        s.resolve = metal_screen_texture(MTLPixelFormatBGRA8Unorm, w, h, 1, sampled);
    }
    s.depth = metal_screen_texture(MTLPixelFormatDepth32Float, w, h, samples, target);
    if (!s.color || !s.depth || (samples > 1 && !s.resolve)) {
        metal_log("the screen textures (%d x %d, %d samples) could not be made", w, h, samples);
        return false;
    }
    s.color.label = @"clove screen";
    *out = s;
    return true;
}

/* ---- the window and the layer ----------------------------------------------- */

static SDL_WindowFlags metal_window_flags(const clove_gfx_init_desc *desc) {
    SDL_WindowFlags flags = 0;
    flags |= (desc->flags & CLOVE_GFX_WINDOW_RESIZABLE) ? SDL_WINDOW_RESIZABLE : 0;
    flags |= (desc->flags & CLOVE_GFX_WINDOW_FULLSCREEN) ? SDL_WINDOW_FULLSCREEN : 0;
    flags |= (desc->flags & CLOVE_GFX_WINDOW_BORDERLESS) ? SDL_WINDOW_BORDERLESS : 0;
    flags |= (desc->flags & CLOVE_GFX_WINDOW_HIGH_DENSITY) ? SDL_WINDOW_HIGH_PIXEL_DENSITY : 0;
    /* SHOW_LATER: made hidden, shown by shared code with its first frame */
    flags |= (desc->flags & CLOVE_GFX_WINDOW_SHOW_LATER) ? SDL_WINDOW_HIDDEN : 0;
    return flags;
}

static bool metal_window_create(const clove_gfx_init_desc *desc, SDL_WindowFlags flags) {
    const char *title = desc->title ? desc->title : "CLove";
    metal_g.window = SDL_CreateWindow(title, desc->width, desc->height, flags);
    if (!metal_g.window) {
        metal_log("the window could not be made: %s", SDL_GetError());
        return false;
    }
    metal_g.owns_window = true;
    return true;
}

/* SDL's video is up, as backend.h asks; else refused (logged), as GL refuses,
 * but for a hidden run of the backend's own tests, which may go windowless. */
static bool metal_video_up(bool hidden) {
    if (SDL_WasInit(SDL_INIT_VIDEO) || (hidden && metal_env_on("CLOVE_METAL_TEST_WINDOWLESS"))) {
        return true;
    }
    metal_log("a window needs SDL's video, which is not initialised");
    return false;
}

static bool metal_window_shown(const clove_gfx_init_desc *desc) {
    if (!metal_video_up(false) ||
        !metal_window_create(desc, SDL_WINDOW_METAL | metal_window_flags(desc))) {
        return false;
    }
    metal_g.view = SDL_Metal_CreateView(metal_g.window);
    if (!metal_g.view) {
        metal_log("SDL_Metal_CreateView failed: %s", SDL_GetError());
        return false;
    }
    void *layer = SDL_Metal_GetLayer(metal_g.view);
    metal_g.layer = layer ? (__bridge CAMetalLayer *)layer : nil;
    if (!metal_g.layer) {
        metal_log("SDL_Metal_GetLayer returned no layer");
        return false;
    }
    return true;
}

static bool metal_window_hidden(const clove_gfx_init_desc *desc) {
    const SDL_WindowFlags hidden = SDL_WINDOW_HIDDEN | SDL_WINDOW_METAL;
    metal_g.hidden = true;
    if (!metal_video_up(true) || (SDL_WasInit(SDL_INIT_VIDEO) &&
                                  !metal_window_create(desc, hidden | metal_window_flags(desc)))) {
        return false;
    }
    if (metal_env_on("CLOVE_METAL_TEST_LAYER")) {
        metal_g.layer = [CAMetalLayer layer];
        if (!metal_g.layer) {
            metal_log("CLOVE_METAL_TEST_LAYER: the layer could not be made");
            return false;
        }
    }
    return true;
}

/* The screen's size in pixels: the window's, or the desc's when windowless. */
static void metal_window_pixels(const clove_gfx_init_desc *desc, int *w, int *h) {
    *w = desc->width;
    *h = desc->height;
    int pw = 0;
    int ph = 0;
    if (metal_g.window && SDL_GetWindowSizeInPixels(metal_g.window, &pw, &ph) && pw > 0 && ph > 0) {
        *w = pw;
        *h = ph;
    }
}

static void metal_layer_setup(void) {
    CAMetalLayer *layer = metal_g.layer;
    if (!layer) {
        return;
    }
    layer.device = metal_g.device;
    layer.pixelFormat = MTLPixelFormatBGRA8Unorm;
    layer.framebufferOnly = YES;
    layer.drawableSize = CGSizeMake(metal_g.screen.width, metal_g.screen.height);
#if !TARGET_OS_IPHONE
    layer.displaySyncEnabled = metal_g.vsync != 0;
#endif
}

/* ---- init and shutdown ------------------------------------------------------- */

static bool metal_init_device(void) {
    metal_g.device = MTLCreateSystemDefaultDevice();
    if (!metal_g.device) {
        metal_log("no Metal device");
        return false;
    }
    metal_features_read(metal_g.device);
    metal_family_name(metal_g.device);
    metal_g.queue = [metal_g.device newCommandQueue];
    if (!metal_g.queue) {
        metal_log("the command queue could not be made");
        return false;
    }
    return true;
}

static bool metal_init_screen(const clove_gfx_init_desc *desc) {
    bool hidden = (desc->flags & CLOVE_GFX_WINDOW_HIDDEN) != 0;
    if (!(hidden ? metal_window_hidden(desc) : metal_window_shown(desc))) {
        return false;
    }
    int w = 0;
    int h = 0;
    metal_window_pixels(desc, &w, &h);
    if (!metal_screen_make(w, h, metal_screen_samples(desc->msaa_samples), &metal_g.screen)) {
        return false;
    }
    metal_layer_setup();
    return true;
}

static bool metal_init_frame(void) {
    metal_g.frame.slots = dispatch_semaphore_create(CLOVE_GFX_FRAMES_IN_FLIGHT);
    if (!metal_g.frame.slots) {
        metal_log("the frame semaphore could not be made");
        return false;
    }
    metal_g.frame.serial = 1; /* the screen is bound: metal_g starts zeroed */
    return true;
}

/* ---- iOS backgrounding -------------------------------------------------------- */

/* From SDL_EVENT_DID_ENTER_BACKGROUND to SDL_EVENT_WILL_ENTER_FOREGROUND (only
 * iOS sends them) iOS refuses GPU work. On the way in, section 4 commits what
 * is recorded (uploads first) and waits for it, as Apple asks; meanwhile it
 * drops frames and reads (logged once) and holds uploads, in staging of their
 * own, until the first commit after the app is back. WILL_ENTER_BACKGROUND
 * (the app resigning active: a call, the Control Center) changes nothing. */
static bool metal_background;

static bool SDLCALL metal_app_events(void *userdata, SDL_Event *event) {
    (void)userdata;
    if (event->type == SDL_EVENT_DID_ENTER_BACKGROUND && metal_g.up && !metal_background) {
        metal_frame_suspend();
        metal_background = true;
    } else if (event->type == SDL_EVENT_WILL_ENTER_FOREGROUND ||
               event->type == SDL_EVENT_DID_ENTER_FOREGROUND) {
        metal_background = false;
    }
    return true;
}

/* Undoes whatever init made, in reverse; safe at any point of a failed init.
 * In the background, uploads still held are dropped with the backend. */
static void metal_teardown(void) {
    SDL_RemoveEventWatch(metal_app_events, NULL);
    if (metal_g.queue && metal_g.frame.slots) {
        metal_frame_finish();
    }
    metal_background = false;
    metal_deferred_collect(UINT64_MAX);
    metal_shaders_shutdown();
    metal_state_shutdown();
    metal_textures_shutdown();
    metal_ring_shutdown();
    metal_deferred_collect(UINT64_MAX);
    metal_g.screen = (metal_screen){0};
    metal_g.layer = nil;
    if (metal_g.view) {
        SDL_Metal_DestroyView(metal_g.view);
    }
    if (metal_g.window && metal_g.owns_window) {
        SDL_DestroyWindow(metal_g.window);
    }
    metal_g = (metal_globals){0};
}

static void metal_init_report(void) {
    const char *mode = !metal_g.hidden ? "window" : metal_g.window ? "hidden window" : "windowless";
    metal_log("%s (%s), %d x %d, %d sample%s, %s%s", metal_renderer_name, metal_api_version_name,
              metal_g.screen.width, metal_g.screen.height, metal_g.screen.samples,
              metal_g.screen.samples == 1 ? "" : "s", mode,
              metal_g.hidden && metal_g.layer ? ", test layer" : "");
}

static bool metal_api_init(const clove_gfx_init_desc *desc, struct SDL_Window **window) {
    @autoreleasepool {
        if (metal_g.up) {
            metal_log("init: the backend is already up"); /* *window stays the caller's */
            return false;
        }
        if (window) {
            *window = NULL;
        }
        if (!desc) {
            metal_log("init: no description");
            return false;
        }
        metal_g.vsync = desc->swap_interval;
        if (!metal_init_device() || !metal_init_screen(desc) || !metal_init_frame()) {
            metal_teardown();
            return false;
        }
        metal_epoch += metal_epoch == UINT32_MAX ? 2 : 1; /* never 0 */
        metal_g.up = true;
        if (!metal_ring_init() || !metal_textures_init() || !metal_state_init() ||
            !metal_shaders_init()) {
            metal_log("init: a module failed to start");
            metal_teardown();
            return false;
        }
        if (!SDL_AddEventWatch(metal_app_events, NULL)) {
            metal_log("init: no watch for iOS backgrounding: %s", SDL_GetError());
        }
        metal_init_report();
        if (window) {
            *window = metal_g.window;
        }
        return true;
    }
}

static void metal_api_shutdown(void) {
    @autoreleasepool {
        if (!metal_g.up) {
            return;
        }
        metal_teardown();
    }
}

/* ---- caps, resize, vsync, projection ------------------------------------------ */

static void metal_api_caps(clove_gfx_caps *out) {
    if (!out) {
        return;
    }
    memset(out, 0, sizeof *out);
    out->name = "metal";
    out->api_version = metal_g.up ? metal_api_version_name : "Metal";
    out->shading_version = "MSL 2.1";
    out->vendor = "Apple";
    out->renderer = metal_g.up ? metal_renderer_name : "";
    out->max_texture_size = metal_g.features.max_texture_size;
    out->max_texture_slots = CLOVE_GFX_MAX_TEXTURE_SLOTS;
    out->max_anisotropy = metal_g.up ? metal_g.features.max_anisotropy : 1.0f;
    out->screen_samples = metal_g.screen.samples > 1 ? metal_g.screen.samples : 1;
    /* A hidden run never waits for a display: shared code paces it. */
    out->flags = metal_g.layer && !metal_g.hidden ? CLOVE_GFX_CAP_PRESENT_PACES : 0;
    out->flags |= CLOVE_GFX_CAP_ANISOTROPY;
    if (metal_g.features.lod_bias) {
        out->flags |= CLOVE_GFX_CAP_LOD_BIAS;
    }
#if TARGET_OS_IPHONE
    out->flags |= CLOVE_GFX_CAP_WIDE_LINES_AS_TRIANGLES;
#endif
}

/* A new screen at the new pixel size (queued command buffers keep the old
 * one alive); an open screen pass ends first, as glClear would have run. */
static void metal_api_resize(int width, int height, int pixel_width, int pixel_height) {
    @autoreleasepool {
        (void)width;
        (void)height;
        if (!metal_g.up) {
            return;
        }
        if (metal_g.frame.target == CLOVE_GFX_SCREEN) {
            metal_pass_end();
        }
        metal_screen next;
        if (!metal_screen_make(pixel_width, pixel_height, metal_g.screen.samples, &next)) {
            return;
        }
        metal_g.screen = next;
        if (metal_g.layer) {
            metal_g.layer.drawableSize = CGSizeMake(pixel_width, pixel_height);
        }
        if (metal_g.frame.target == CLOVE_GFX_SCREEN) {
            metal_frame_target_changed();
        }
    }
}

/* macOS: the layer's display sync; iOS always syncs, so it is only kept. */
static void metal_api_set_vsync(int interval) {
    metal_g.vsync = interval;
#if !TARGET_OS_IPHONE
    if (metal_g.layer) {
        metal_g.layer.displaySyncEnabled = interval != 0;
    }
#endif
}

/* Metal's framebuffer and texture rows start at the top: no flip; the depth
 * range is the translator's (docs 5.2, 5.3). Unchanged for every target. */
static void metal_api_device_projection(const float projection[16], const clove_gfx_target *target,
                                        float out[16]) {
    (void)target;
    if (projection && out && projection != out) {
        memmove(out, projection, sizeof(float[16]));
    }
}

/* ==== END SECTION 3 =========================================================================== */

/* ==== SECTION 4: frame, encoders, present, readback (worker A) ================================ */

/* The frame: frames in flight, command buffers, the encoder state machine,
 * targets as passes see them, present and readback (docs 5.7, 5.8, 9, 10).
 *
 * Frames. begin_frame() commits uploads made outside a frame, waits for a
 * free slot, collects deferred frees, rewinds the slot's ring and makes the
 * render command buffer. The frame's last render command buffer publishes
 * the serial (metal_g.frame.completed, never backwards) and signals the
 * semaphore when it completes. A frame without a command buffer (or dropped:
 * iOS background, CLOVE_METAL_TEST_DROP_FRAME=<serial> in tests) is
 * inactive: everything is dropped (logged once) and end_frame() waits for the
 * last committed work before it signals, so the next frames never rewind a
 * ring slot still on the GPU.
 *
 *   NONE --metal_pass_render()--> RENDER --metal_pass_blit()--> BLIT
 *     ^                             |  ^                           |
 *     |                             |  +----metal_pass_render()----+
 *     +------metal_pass_end()-------+------------------------------+
 *
 * Opening a render pass marks a canvas's texture and target used; a pending
 * clear becomes its load action. A clear never ends a pass; set_target to
 * another target, read_pixels, end_frame, resize and forget_target do.
 *
 * Uploads: one upload command buffer, committed before the render one, so
 * its blits run before every draw of the frame (hazard tracking orders them
 * after earlier frames' reads); outside a frame, by metal_upload_flush(). In
 * the iOS background it is held, never dropped (section 3).
 *
 * Present: nextDrawable at end_frame(PRESENT) only, and not while SDL reports
 * the window minimised or occluded; no drawable skips the copy and the
 * present (present_skipped), still commits. The PRESENT shader draws a
 * full-screen triangle (vPos in clip space as gl_Position = vec4(vPos, 0, 1),
 * vUV with v = 0 at the top) sampling the resolved screen, linear and clamped
 * (scaled during a live resize). Without a layer PRESENT is OFFSCREEN.
 *
 * read_pixels, any time after init: the pass ends (a break if a render
 * encoder was open), a blit copies the rect into a shared buffer, uploads
 * and the render command buffer are committed and waited for, BGRA becomes
 * RGBA. A new render command buffer (same serial) continues the frame.
 */

/* begin_frame() ran, its end_frame() has not (an inactive frame too). */
static bool metal_frame_begun;

/* Bytes per pixel; red in BGRA order; alpha in both orders. */
enum { METAL_PIXEL_BYTES = 4, METAL_BGRA_RED = 2, METAL_ALPHA = 3 };

/* Vertices of the present pass's full-screen triangle. */
enum { METAL_PRESENT_VERTICES = 3 };

/* Every colour channel, for a pipeline key's mask. */
#define METAL_MASK_ALL 0xFu

/* Logs `what` once per run of the process: per-call failures that would flood. */
static void metal_frame_log_once(bool *done, const char *what) {
    if (!*done) {
        *done = true;
        metal_log("%s", what);
    }
}

/* ---- serials --------------------------------------------------------------- */

static uint64_t metal_frame_serial(void) { return metal_g.frame.serial; }

static uint64_t metal_frame_completed(void) {
    return __atomic_load_n(&metal_g.frame.completed, __ATOMIC_ACQUIRE);
}

static bool metal_frame_active(void) { return metal_g.frame.active; }

/* One queue: the last committed command buffer completes last. Draining and
 * refilling the semaphore (but the recording frame's slot) then makes sure
 * every completion handler has run and the completed serial is final. */
static void metal_frame_wait_idle(void) {
    metal_frame *f = &metal_g.frame;
    if (f->last_committed) {
        [f->last_committed waitUntilCompleted];
    }
    if (!f->slots) {
        return;
    }
    int free_slots = CLOVE_GFX_FRAMES_IN_FLIGHT - (metal_frame_begun ? 1 : 0);
    for (int i = 0; i < free_slots; i++) {
        dispatch_semaphore_wait(f->slots, DISPATCH_TIME_FOREVER);
    }
    for (int i = 0; i < free_slots; i++) {
        dispatch_semaphore_signal(f->slots);
    }
}

/* ---- uploads --------------------------------------------------------------- */

static id<MTLBlitCommandEncoder> metal_upload_blit(void) {
    static bool logged;
    metal_frame *f = &metal_g.frame;
    if (!metal_g.up) {
        return nil;
    }
    if (!f->upload) {
        f->upload = [metal_g.queue commandBuffer];
        f->upload.label = @"clove uploads";
    }
    if (f->upload && !f->upload_blit) {
        f->upload_blit = [f->upload blitCommandEncoder];
    }
    if (!f->upload_blit) {
        metal_frame_log_once(&logged, "the upload command buffer or its encoder failed");
    }
    return f->upload_blit;
}

static void metal_upload_barrier(void) {
    metal_frame *f = &metal_g.frame;
    if (f->upload_blit) {
        [f->upload_blit endEncoding];
        f->upload_blit = nil;
    }
}

/* Commits the upload command buffer, if any, before whatever comes next. In
 * the background it is held, and later uploads are added to it: their staging
 * is never the ring (no frame is active), so nothing it reads is recycled. */
static void metal_upload_commit(void) {
    metal_frame *f = &metal_g.frame;
    metal_upload_barrier();
    if (f->upload && !metal_background) {
        [f->upload commit];
        f->last_committed = f->upload;
        f->upload = nil;
    }
}

static void metal_upload_flush(void) {
    if (!metal_g.frame.active) {
        metal_upload_commit();
    }
}

/* ---- targets --------------------------------------------------------------- */

static void metal_target_describe(const clove_gfx_target *target, metal_target_desc *out) {
    if (!out) {
        return;
    }
    *out = (metal_target_desc){.handle = target, .samples = 1};
    if (target == CLOVE_GFX_SCREEN) {
        const metal_screen *s = &metal_g.screen;
        out->color = s->color;
        out->resolve = s->resolve;
        out->depth = s->depth;
        out->width = s->width;
        out->height = s->height;
        out->color_format = METAL_COLOR_BGRA8;
        out->samples = s->samples > 1 ? s->samples : 1;
    } else {
        clove_gfx_texture *texture = target->color;
        out->texture = texture;
        out->color = texture ? texture->mtl : nil;
        out->depth = target->depth;
        out->width = texture ? texture->width : 0;
        out->height = texture ? texture->height : 0;
        out->color_format = METAL_COLOR_RGBA8;
    }
    out->depth_format = out->depth ? METAL_DEPTH_FLOAT32 : METAL_DEPTH_NONE;
}

static const metal_target_desc *metal_current_target(void) {
    if (!metal_g.frame.target_desc_valid) {
        metal_target_describe(metal_g.frame.target, &metal_g.frame.target_desc);
        metal_g.frame.target_desc_valid = true;
    }
    return &metal_g.frame.target_desc;
}

/* The cached description drops its references and is made again on use. */
static void metal_frame_target_changed(void) {
    metal_g.frame.target_desc = (metal_target_desc){0};
    metal_g.frame.target_desc_valid = false;
}

static void metal_frame_forget_target(const clove_gfx_target *target) {
    if (target == CLOVE_GFX_SCREEN || metal_g.frame.target != target) {
        return;
    }
    metal_pass_end();
    metal_g.frame.target = CLOVE_GFX_SCREEN;
    metal_frame_target_changed();
}

static void metal_api_set_target(clove_gfx_target *target) {
    @autoreleasepool {
        if (!metal_g.up || target == metal_g.frame.target) {
            return;
        }
        if (target && (!metal_owned(target->epoch) || !target->color || !target->color->mtl)) {
            metal_log("set_target: not a canvas of this init(), or no colour; the target stays");
            return;
        }
        metal_pass_end();
        metal_g.frame.target = target;
        metal_frame_target_changed();
    }
}

/* ---- passes ---------------------------------------------------------------- */

static MTLRenderPassDescriptor *metal_pass_descriptor(const metal_target_desc *d) {
    const metal_frame *f = &metal_g.frame;
    MTLRenderPassDescriptor *rp = [MTLRenderPassDescriptor renderPassDescriptor];
    if (!rp) {
        return nil;
    }
    MTLRenderPassColorAttachmentDescriptor *c = rp.colorAttachments[0];
    c.texture = d->color;
    bool clear = (f->pending_clear & CLOVE_GFX_CLEAR_COLOR) != 0;
    c.loadAction = clear ? MTLLoadActionClear : MTLLoadActionLoad;
    c.clearColor = MTLClearColorMake(f->pending_rgba[0], f->pending_rgba[1], f->pending_rgba[2],
                                     f->pending_rgba[METAL_ALPHA]);
    c.storeAction = MTLStoreActionStore;
    if (d->resolve) {
        c.resolveTexture = d->resolve;
        c.storeAction = MTLStoreActionStoreAndMultisampleResolve;
    }
    if (d->depth) {
        MTLRenderPassDepthAttachmentDescriptor *z = rp.depthAttachment;
        z.texture = d->depth;
        clear = (f->pending_clear & CLOVE_GFX_CLEAR_DEPTH) != 0;
        z.loadAction = clear ? MTLLoadActionClear : MTLLoadActionLoad;
        z.clearDepth = clear ? f->pending_depth : 1.0;
        z.storeAction = MTLStoreActionStore;
    }
    return rp;
}

/* Ends the open encoder, if any, without running a pending clear. */
static void metal_pass_close(void) {
    metal_frame *f = &metal_g.frame;
    if (f->state == METAL_ENCODER_RENDER) {
        [f->render_encoder endEncoding];
    } else if (f->state == METAL_ENCODER_BLIT) {
        [f->blit_encoder endEncoding];
    }
    f->render_encoder = nil;
    f->blit_encoder = nil;
    f->state = METAL_ENCODER_NONE;
}

/* The bookkeeping of a render encoder just opened on the bound target. */
static void metal_pass_opened(const metal_target_desc *d) {
    metal_frame *f = &metal_g.frame;
    f->pending_clear = 0;
    f->state = METAL_ENCODER_RENDER;
    f->pass_had_draws = false;
    metal_g.stats.frame.passes++;
    if (d->texture) {
        metal_texture_mark_used(d->texture, NULL);
        ((clove_gfx_target *)d->handle)->last_used = f->serial;
    }
    metal_draw_on_new_encoder();
}

static id<MTLRenderCommandEncoder> metal_pass_render(void) {
    static bool outside_logged;
    static bool failed_logged;
    metal_frame *f = &metal_g.frame;
    if (!f->active) {
        metal_frame_log_once(&outside_logged, "a draw or clear outside a frame is dropped");
        return nil;
    }
    if (f->state == METAL_ENCODER_RENDER) {
        return f->render_encoder;
    }
    metal_pass_close();
    const metal_target_desc *d = metal_current_target();
    MTLRenderPassDescriptor *rp = d->color ? metal_pass_descriptor(d) : nil;
    f->render_encoder = rp ? [f->render renderCommandEncoderWithDescriptor:rp] : nil;
    if (!f->render_encoder) {
        metal_frame_log_once(&failed_logged, "a render encoder could not be made; draws dropped");
        return nil;
    }
    metal_pass_opened(d);
    return f->render_encoder;
}

static id<MTLBlitCommandEncoder> metal_pass_blit(void) {
    static bool failed_logged;
    metal_frame *f = &metal_g.frame;
    if (!f->active) {
        return nil;
    }
    if (f->state == METAL_ENCODER_BLIT) {
        return f->blit_encoder;
    }
    if (f->state == METAL_ENCODER_RENDER) {
        metal_g.stats.frame.breaks++;
    } else if (f->pending_clear && !metal_pass_render()) {
        return nil; /* the clear must come first: the write is dropped, not reordered */
    }
    metal_pass_close();
    f->blit_encoder = [f->render blitCommandEncoder];
    if (!f->blit_encoder) {
        metal_frame_log_once(&failed_logged, "an in-stream blit encoder could not be made");
        return nil;
    }
    f->state = METAL_ENCODER_BLIT;
    return f->blit_encoder;
}

static void metal_pass_end(void) {
    metal_frame *f = &metal_g.frame;
    if (f->active && f->state == METAL_ENCODER_NONE && f->pending_clear) {
        metal_pass_render();
    }
    metal_pass_close();
    f->pending_clear = 0;
}

static bool metal_pass_open(void) { return metal_g.frame.state == METAL_ENCODER_RENDER; }

static bool metal_pass_clear_pending(void) { return metal_g.frame.pending_clear != 0; }

static void metal_pass_set_pending_clear(uint32_t flags, const float rgba[4], float depth) {
    static bool open_logged;
    metal_frame *f = &metal_g.frame;
    if (!f->active || flags == 0) {
        return;
    }
    if (f->state == METAL_ENCODER_RENDER) {
        metal_frame_log_once(&open_logged, "a load-action clear with a pass open is dropped");
        return;
    }
    metal_pass_close(); /* a later in-stream write opens a new blit after the clear */
    if ((flags & CLOVE_GFX_CLEAR_COLOR) && rgba) {
        memcpy(f->pending_rgba, rgba, sizeof f->pending_rgba);
    }
    if (flags & CLOVE_GFX_CLEAR_DEPTH) {
        f->pending_depth = depth;
    }
    f->pending_clear |= flags & (CLOVE_GFX_CLEAR_COLOR | CLOVE_GFX_CLEAR_DEPTH);
}

/* ---- present --------------------------------------------------------------- */

/* A full-screen triangle in clip space; v = 0 is the top row. */
static const clove_gfx_vertex_2d METAL_PRESENT_TRIANGLE[METAL_PRESENT_VERTICES] = {
    {{-1.0f, -1.0f}, {0.0f, 1.0f}, {1.0f, 1.0f, 1.0f, 1.0f}},
    {{3.0f, -1.0f}, {2.0f, 1.0f}, {1.0f, 1.0f, 1.0f, 1.0f}},
    {{-1.0f, 3.0f}, {0.0f, -1.0f}, {1.0f, 1.0f, 1.0f, 1.0f}},
};

/* The PRESENT shader's pipeline for the drawable and a linear clamping
 * sampler; false (logged once) if either is missing. */
static bool metal_present_state(__strong id<MTLRenderPipelineState> *pipeline,
                                __strong id<MTLSamplerState> *sampler) {
    static bool logged;
    static const clove_gfx_sampler linear = {
        .min = CLOVE_GFX_FILTER_LINEAR, .mag = CLOVE_GFX_FILTER_LINEAR, .max_anisotropy = 1.0f};
    metal_pipeline_key key = {.layout = CLOVE_GFX_LAYOUT_2D,
                              .blend = CLOVE_GFX_BLEND_REPLACE,
                              .color_mask = METAL_MASK_ALL,
                              .color_format = METAL_COLOR_BGRA8,
                              .samples = 1,
                              .depth_format = METAL_DEPTH_NONE};
    clove_gfx_shader *shader = metal_shader_internal(METAL_SHADER_PRESENT);
    *pipeline = shader ? metal_pipeline_get(shader, &key) : nil;
    *sampler = metal_sampler_get(&linear);
    if (!*pipeline || !*sampler) {
        metal_frame_log_once(&logged, "present: no PRESENT pipeline or sampler; nothing shown");
        return false;
    }
    return true;
}

/* Copies the resolved screen into the drawable and presents it. A minimised
 * or occluded window gets none: nextDrawable could block for up to 1 s. */
static void metal_present(void) {
    metal_frame *f = &metal_g.frame;
    id<MTLRenderPipelineState> pipeline = nil;
    id<MTLSamplerState> sampler = nil;
    const SDL_WindowFlags unseen = SDL_WINDOW_MINIMIZED | SDL_WINDOW_OCCLUDED;
    bool shown = !metal_g.window || !(SDL_GetWindowFlags(metal_g.window) & unseen);
    id<CAMetalDrawable> drawable = shown ? [metal_g.layer nextDrawable] : nil;
    id<MTLTexture> target = drawable ? drawable.texture : nil;
    if (!target || !metal_present_state(&pipeline, &sampler)) {
        metal_g.stats.frame.present_skipped++;
        return;
    }
    MTLRenderPassDescriptor *rp = [MTLRenderPassDescriptor renderPassDescriptor];
    rp.colorAttachments[0].texture = target;
    rp.colorAttachments[0].loadAction = MTLLoadActionDontCare;
    rp.colorAttachments[0].storeAction = MTLStoreActionStore;
    id<MTLRenderCommandEncoder> encoder = [f->render renderCommandEncoderWithDescriptor:rp];
    if (!encoder) {
        metal_g.stats.frame.present_skipped++;
        return;
    }
    id<MTLTexture> screen = metal_g.screen.resolve ? metal_g.screen.resolve : metal_g.screen.color;
    [encoder setRenderPipelineState:pipeline];
    [encoder setVertexBytes:METAL_PRESENT_TRIANGLE
                     length:sizeof METAL_PRESENT_TRIANGLE
                    atIndex:METAL_BUFFER_VERTICES];
    [encoder setFragmentTexture:screen atIndex:METAL_TEXTURE_BASE];
    [encoder setFragmentSamplerState:sampler atIndex:METAL_TEXTURE_BASE];
    [encoder drawPrimitives:MTLPrimitiveTypeTriangle
                vertexStart:0
                vertexCount:METAL_PRESENT_VERTICES];
    [encoder endEncoding];
    [f->render presentDrawable:drawable];
    metal_g.stats.frame.passes++;
}

/* ---- table: frame ---------------------------------------------------------- */

/* Frames begin_frame() drops: in the iOS background (section 3), and the
 * test-only CLOVE_METAL_TEST_DROP_FRAME=<serial> (a nil command buffer). */
static bool metal_frame_dropped(uint64_t serial) {
    static bool logged;
    const char *test = getenv("CLOVE_METAL_TEST_DROP_FRAME");
    if (metal_background) {
        metal_frame_log_once(&logged, "in the iOS background: frames are dropped");
    }
    return metal_background || (test && (uint64_t)atoll(test) == serial);
}

static void metal_api_begin_frame(void) {
    @autoreleasepool {
        static bool nested_logged;
        static bool failed_logged;
        metal_frame *f = &metal_g.frame;
        if (metal_frame_begun) {
            metal_frame_log_once(&nested_logged, "begin_frame inside a frame is ignored");
        }
        if (!metal_g.up || metal_frame_begun) {
            return;
        }
        metal_upload_commit();
        dispatch_semaphore_wait(f->slots, DISPATCH_TIME_FOREVER);
        metal_frame_begun = true;
        f->slot = (int)(f->serial % CLOVE_GFX_FRAMES_IN_FLIGHT);
        f->state = METAL_ENCODER_NONE;
        f->pending_clear = 0;
        metal_deferred_collect(metal_frame_completed());
        metal_ring_begin_frame(f->slot);
        bool drop = metal_frame_dropped(f->serial);
        f->render = drop ? nil : [metal_g.queue commandBuffer];
        f->active = f->render != nil;
        if (!f->active && !drop) {
            metal_frame_log_once(&failed_logged, "no command buffer: the frame is dropped");
        }
    }
}

/* Commits the frame's render command buffer with the handler that publishes
 * the serial and frees the slot. */
static void metal_frame_commit(void) {
    metal_frame *f = &metal_g.frame;
    uint64_t serial = f->serial;
    uint64_t *completed = &f->completed;
    dispatch_semaphore_t slots = f->slots;
    [f->render addCompletedHandler:^(id<MTLCommandBuffer> done) {
      NSError *error = done.error;
      if (error) {
          fprintf(stderr, "metal: frame %llu failed on the GPU: %s\n", (unsigned long long)serial,
                  error.localizedDescription.UTF8String);
      }
      uint64_t seen = __atomic_load_n(completed, __ATOMIC_ACQUIRE);
      while (seen < serial && !__atomic_compare_exchange_n(completed, &seen, serial, false,
                                                           __ATOMIC_RELEASE, __ATOMIC_ACQUIRE)) {
      }
      dispatch_semaphore_signal(slots);
    }];
    [f->render commit];
    f->last_committed = f->render;
    f->render = nil;
}

static void metal_api_end_frame(clove_gfx_frame_end how) {
    @autoreleasepool {
        static bool unopened_logged;
        metal_frame *f = &metal_g.frame;
        if (metal_g.up && !metal_frame_begun) {
            metal_frame_log_once(&unopened_logged, "end_frame without begin_frame is ignored");
        }
        if (!metal_g.up || !metal_frame_begun) {
            return;
        }
        if (f->active) {
            metal_pass_end();
            if (how == CLOVE_GFX_PRESENT && metal_g.layer) {
                metal_present();
            }
        }
        metal_upload_commit();
        if (f->active) {
            metal_frame_commit();
        } else {
            [f->last_committed waitUntilCompleted]; /* the frames before keep their slots */
            dispatch_semaphore_signal(f->slots);
        }
        f->active = false;
        metal_frame_begun = false;
        metal_g.stats.last = metal_g.stats.frame;
        metal_g.stats.frame = (metal_frame_stats){0};
        metal_g.stats.frames++;
        f->serial++;
    }
}

/* Shutdown: ends an open frame unpresented, commits uploads, waits for idle. */
static void metal_frame_finish(void) {
    if (metal_frame_begun) {
        metal_api_end_frame(CLOVE_GFX_OFFSCREEN);
    }
    metal_upload_commit();
    metal_frame_wait_idle();
    metal_g.frame.readback = nil;
}

/* ---- read_pixels ----------------------------------------------------------- */

static bool metal_read_rect_ok(const metal_target_desc *d, const clove_gfx_rect *r) {
    return d->color && r->x >= 0 && r->y >= 0 && r->w > 0 && r->h > 0 && r->x <= d->width - r->w &&
           r->y <= d->height - r->h;
}

static bool metal_readback_reserve(size_t bytes) {
    metal_frame *f = &metal_g.frame;
    if (f->readback && f->readback.length >= bytes) {
        return true;
    }
    f->readback = [metal_g.device newBufferWithLength:bytes options:MTLResourceStorageModeShared];
    if (!f->readback || !f->readback.contents) {
        metal_log("read_pixels: no readback buffer of %zu bytes", bytes);
        f->readback = nil;
        return false;
    }
    return true;
}

/* Encodes the copy of rect of src into the readback buffer. */
static bool metal_read_encode(id<MTLCommandBuffer> cb, id<MTLTexture> src,
                              const clove_gfx_rect *r) {
    id<MTLBlitCommandEncoder> blit = cb ? [cb blitCommandEncoder] : nil;
    if (!blit) {
        metal_log("read_pixels: no blit encoder");
        return false;
    }
    NSUInteger row = (NSUInteger)r->w * METAL_PIXEL_BYTES;
    [blit copyFromTexture:src
                     sourceSlice:0
                     sourceLevel:0
                    sourceOrigin:MTLOriginMake((NSUInteger)r->x, (NSUInteger)r->y, 0)
                      sourceSize:MTLSizeMake((NSUInteger)r->w, (NSUInteger)r->h, 1)
                        toBuffer:metal_g.frame.readback
               destinationOffset:0
          destinationBytesPerRow:row
        destinationBytesPerImage:row * (NSUInteger)r->h];
    [blit endEncoding];
    return true;
}

/* Commits cb (uploads first) and waits for it; `what` names the caller in
 * the log. */
static bool metal_commit_wait(id<MTLCommandBuffer> cb, const char *what) {
    metal_upload_commit();
    [cb commit];
    metal_g.frame.last_committed = cb;
    [cb waitUntilCompleted];
    if (cb.status != MTLCommandBufferStatusCompleted) {
        NSError *error = cb.error;
        metal_log("%s: the GPU failed: %s", what,
                  error ? error.localizedDescription.UTF8String : "unknown error");
        return false;
    }
    return true;
}

/* Mid-frame: the frame so far (uploads first) is committed and waited for,
 * and a new render command buffer of the same serial continues it. */
static bool metal_frame_split(id<MTLCommandBuffer> cb, const char *what) {
    metal_frame *f = &metal_g.frame;
    f->render = nil;
    bool ok = metal_commit_wait(cb, what);
    f->render = [metal_g.queue commandBuffer];
    f->active = f->render != nil;
    if (!f->active) {
        metal_log("%s: no command buffer to continue the frame; it is dropped", what);
    }
    return ok;
}

/* DID_ENTER_BACKGROUND (section 3), while the GPU is still allowed: the open
 * frame so far (uploads first) is committed and waited for, and the rest of it
 * records nothing (its end_frame frees its slot); outside a frame, uploads. */
static void metal_frame_suspend(void) {
    metal_frame *f = &metal_g.frame;
    id<MTLCommandBuffer> cb = f->active ? f->render : nil;
    metal_pass_end();
    f->render = nil;
    f->active = false;
    if (cb) {
        metal_commit_wait(cb, "entering the background");
    }
    metal_upload_commit();
    [f->last_committed waitUntilScheduled];
}

/* Mid-frame: the frame so far is committed and read; a new render command
 * buffer of the same serial continues it. */
static bool metal_read_in_frame(id<MTLTexture> src, const clove_gfx_rect *r) {
    metal_frame *f = &metal_g.frame;
    if (f->state == METAL_ENCODER_RENDER) {
        metal_g.stats.frame.breaks++;
    }
    metal_pass_end();
    id<MTLCommandBuffer> cb = f->render;
    if (!metal_read_encode(cb, src, r)) {
        return false;
    }
    return metal_frame_split(cb, "read_pixels");
}

static bool metal_read_alone(id<MTLTexture> src, const clove_gfx_rect *r) {
    id<MTLCommandBuffer> cb = [metal_g.queue commandBuffer];
    if (!cb || !metal_read_encode(cb, src, r)) {
        return false;
    }
    return metal_commit_wait(cb, "read_pixels");
}

/* backend.h finish(): everything recorded so far on the GPU and waited for.
 * Mid-frame the frame is split as read_pixels splits it and stays open;
 * outside one, the uploads are committed and the last frame waited for. In
 * the iOS background no frame is active and uploads stay held (section 3). */
static void metal_api_finish(void) {
    @autoreleasepool {
        metal_frame *f = &metal_g.frame;
        if (!metal_g.up) {
            return;
        }
        if (!f->active) {
            metal_upload_commit();
            if (f->last_committed) {
                [f->last_committed waitUntilCompleted];
            }
            return;
        }
        if (f->state == METAL_ENCODER_RENDER) {
            metal_g.stats.frame.breaks++;
        }
        metal_pass_end();
        metal_frame_split(f->render, "finish");
    }
}

/* The readback buffer's rows into rgba, swapping BGRA to RGBA. */
static void metal_read_copy(unsigned char *rgba, size_t pixels, bool bgra) {
    const unsigned char *src = metal_g.frame.readback.contents;
    if (!bgra) {
        memcpy(rgba, src, pixels * METAL_PIXEL_BYTES);
        return;
    }
    for (size_t i = 0; i < pixels; i++, src += METAL_PIXEL_BYTES, rgba += METAL_PIXEL_BYTES) {
        rgba[0] = src[METAL_BGRA_RED];
        rgba[1] = src[1];
        rgba[METAL_BGRA_RED] = src[0];
        rgba[METAL_ALPHA] = src[METAL_ALPHA];
    }
}

static bool metal_api_read_pixels(clove_gfx_target *target, const clove_gfx_rect *rect,
                                  unsigned char *rgba) {
    @autoreleasepool {
        metal_target_desc d;
        if (!metal_g.up || !rect || !rgba || metal_background) {
            return false;
        }
        metal_target_describe(target, &d);
        if (!metal_read_rect_ok(&d, rect)) {
            return false;
        }
        size_t pixels = (size_t)rect->w * (size_t)rect->h;
        if (!metal_readback_reserve(pixels * METAL_PIXEL_BYTES)) {
            return false;
        }
        id<MTLTexture> src = d.resolve ? d.resolve : d.color;
        bool ok =
            metal_g.frame.active ? metal_read_in_frame(src, rect) : metal_read_alone(src, rect);
        if (ok) {
            metal_read_copy(rgba, pixels, d.color_format == METAL_COLOR_BGRA8);
        }
        return ok;
    }
}

/* ==== END SECTION 4 =========================================================================== */

/* ==== SECTION 5: ring, buffers, deferred frees (worker B) ===================================== */

/* The Metal backend's buffers: GL write semantics by renaming, the per-frame
 * ring, stream_alloc and the deferred-free queue.
 * Worker B (docs/GRAPHICS_BACKEND.md 5.6; metal-plan.md).
 *
 * The ring: per frame slot, chunks of shared MTLBuffer (not write-combined,
 * so KEEP and the moves below read them back fast). Each chunk is also the
 * clove_gfx_buffer that stream_alloc() hands out (stream_chunk; storage = the
 * whole chunk; static storage, never freed). metal_ring_alloc() bumps an
 * offset and adds a chunk of twice the size when full (ring_grows); the next
 * rewind of the slot merges its chunks into one.
 *
 * A region of frame F is recycled when F + FRAMES_IN_FLIGHT begins, while
 * F+1 and F+2 may still be on the GPU, so no draw of theirs may bind it:
 * metal_buffer_binding() first moves a buffer whose storage is an earlier
 * frame's region (copied forward into this frame's ring while it still
 * changes, else into dedicated storage), and the rewind moves the slot's
 * residents that no draw touched since. Both count buffer_evacuations.
 *
 * buffer_write(b, offset, data, size, flags): b->last_used is about the
 * current storage (a rename or move resets it to 0; command buffers retain
 * the old one). Idle (last_used <= completed): memcpy in place. Otherwise
 * rename: DYNAMIC and STREAM into a 256-aligned region of this frame's ring
 * (linked into the slot's residents), STATIC and anything outside a frame
 * into a new dedicated buffer; KEEP copies the bytes outside the written
 * range first, DISCARD leaves them undefined. Counts buffer_renames. A failed
 * rename drops the write (logged): never under a queued draw, never a wait.
 *
 * Frees go through metal_defer_destroy(); metal_deferred_collect() runs those
 * whose frame completed. While the backend is down, destroys run at once.
 */

static size_t metal_align_up(size_t n, size_t align) { return (n + align - 1) & ~(align - 1); }

/* ---- state ----------------------------------------------------------------- */

/* The largest single ring allocation accepted. */
#define METAL_RING_MAX_ALLOC ((size_t)1 << 30)

/* Entries the deferred-free queue starts with; it doubles when full. */
#define METAL_DEFERRED_INITIAL 64

/* One frame slot's ring. */
typedef struct {
    clove_gfx_buffer chunks[METAL_RING_MAX_CHUNKS]; /* storage = the whole chunk */
    int count;                                      /* chunks made */
    int current;                                    /* the chunk allocations come from */
    size_t offset;                                  /* next free byte in chunks[current] */
    clove_gfx_buffer *residents; /* buffers whose storage is a region of this slot */
} metal_ring_slot;

/* A free waiting for the GPU. */
typedef struct {
    metal_destroy_fn destroy;
    void *object;
    uint64_t last_used;
} metal_deferred;

static metal_ring_slot metal_ring[CLOVE_GFX_FRAMES_IN_FLIGHT];
static int metal_ring_now = -1; /* the slot of the frame being recorded */
static metal_deferred *metal_deferred_queue;
static int metal_deferred_count;
static int metal_deferred_capacity;

/* ---- storage --------------------------------------------------------------- */

/* Dedicated storage: a shared MTLBuffer of `size` bytes, copied from data
 * when given. False when Metal refuses (logged). */
static bool metal_storage_new(size_t size, const void *data, metal_region *out) {
    id<MTLBuffer> buffer = nil;
    *out = (metal_region){0};
    if (metal_g.device && size > 0) {
        buffer = data ? [metal_g.device newBufferWithBytes:data
                                                    length:size
                                                   options:MTLResourceStorageModeShared]
                      : [metal_g.device newBufferWithLength:size
                                                    options:MTLResourceStorageModeShared];
    }
    if (!buffer || !buffer.contents) {
        metal_log("a buffer of %zu bytes could not be made", size);
        return false;
    }
    out->buffer = buffer;
    out->cpu = buffer.contents;
    return true;
}

/* Takes b out of its slot's residents (a short walk: one frame's renames). */
static void metal_ring_unlink(clove_gfx_buffer *b) {
    if (b->ring_slot >= 0 && b->ring_slot < CLOVE_GFX_FRAMES_IN_FLIGHT) {
        clove_gfx_buffer **link = &metal_ring[b->ring_slot].residents;
        while (*link && *link != b) {
            link = &(*link)->ring_next;
        }
        if (*link) {
            *link = b->ring_next;
        }
    }
    b->ring_next = NULL;
    b->ring_slot = -1;
}

/* Puts b into the current slot's residents (its storage is now a region). */
static void metal_ring_link(clove_gfx_buffer *b) {
    if (b->ring_slot == metal_ring_now) {
        return;
    }
    metal_ring_unlink(b);
    b->ring_slot = metal_ring_now;
    b->ring_next = metal_ring[metal_ring_now].residents;
    metal_ring[metal_ring_now].residents = b;
}

/* ---- ring ------------------------------------------------------------------ */

/* Adds a chunk of `size` bytes to slot r. */
static bool metal_ring_chunk_new(metal_ring_slot *r, size_t size) {
    clove_gfx_buffer *chunk;
    if (r->count >= METAL_RING_MAX_CHUNKS) {
        metal_log("the ring is full (%d chunks); allocation of %zu bytes refused", r->count, size);
        return false;
    }
    chunk = &r->chunks[r->count];
    *chunk = (clove_gfx_buffer){0};
    if (!metal_storage_new(size, NULL, &chunk->storage)) {
        return false;
    }
    chunk->epoch = metal_epoch;
    chunk->kind = CLOVE_GFX_BUFFER_VERTEX;
    chunk->usage = CLOVE_GFX_USAGE_STREAM;
    chunk->size = size;
    chunk->storage.serial = metal_frame_serial();
    chunk->ring_slot = -1;
    chunk->stream_chunk = true;
    r->count++;
    return true;
}

static bool metal_ring_init(void) {
    for (int i = 0; i < CLOVE_GFX_FRAMES_IN_FLIGHT; i++) {
        metal_ring[i] = (metal_ring_slot){0};
        if (!metal_ring_chunk_new(&metal_ring[i], METAL_RING_INITIAL_SIZE)) {
            return false;
        }
    }
    metal_ring_now = -1;
    return true;
}

static void metal_ring_shutdown(void) {
    /* Anything queued since section 3 collected (a module freeing what it
     * held) goes now: the GPU is idle. */
    metal_deferred_collect(UINT64_MAX);
    free(metal_deferred_queue);
    metal_deferred_queue = NULL;
    metal_deferred_count = metal_deferred_capacity = 0;
    metal_g.stats.deferred_pending = 0;
    for (int i = 0; i < CLOVE_GFX_FRAMES_IN_FLIGHT; i++) {
        while (metal_ring[i].residents) {
            metal_ring_unlink(metal_ring[i].residents);
        }
        metal_ring[i] = (metal_ring_slot){0};
    }
    metal_ring_now = -1;
}

/* Moves every resident of r into dedicated storage before its region is
 * reused. A buffer whose move fails loses its storage (and its bytes). */
static void metal_ring_evacuate(metal_ring_slot *r) {
    clove_gfx_buffer *b = r->residents;
    r->residents = NULL;
    while (b) {
        clove_gfx_buffer *next = b->ring_next;
        metal_region moved;
        b->ring_next = NULL;
        b->ring_slot = -1;
        if (!metal_storage_new(b->size, b->storage.cpu, &moved)) {
            metal_log("a buffer could not leave the ring: its contents are lost");
        }
        metal_g.stats.frame.buffer_evacuations += moved.buffer != nil;
        b->storage = moved; /* empty on failure: it binds nothing until written */
        b->last_used = 0;
        b = next;
    }
}

/* Merges r's chunks into one of their total size. On failure the chunks
 * stay (allocations walk them in order). */
static void metal_ring_merge(metal_ring_slot *r) {
    size_t total = 0;
    metal_region merged;
    if (r->count <= 1) {
        return;
    }
    for (int i = 0; i < r->count; i++) {
        total += r->chunks[i].size;
    }
    if (!metal_storage_new(total, NULL, &merged)) {
        return;
    }
    for (int i = 1; i < r->count; i++) {
        r->chunks[i] = (clove_gfx_buffer){0};
    }
    r->chunks[0].storage = merged;
    r->chunks[0].size = total;
    r->count = 1;
}

static void metal_ring_begin_frame(int slot) {
    metal_ring_slot *r;
    if (slot < 0 || slot >= CLOVE_GFX_FRAMES_IN_FLIGHT) {
        metal_log("metal_ring_begin_frame: slot %d out of range", slot);
        return;
    }
    r = &metal_ring[slot];
    metal_ring_evacuate(r);
    metal_ring_merge(r);
    for (int i = 0; i < r->count; i++) {
        r->chunks[i].storage.serial = metal_frame_serial();
        r->chunks[i].last_used = 0;
    }
    r->current = 0;
    r->offset = 0;
    metal_ring_now = slot;
}

/* Fits size bytes at `align` into the current chunk or a later one; false
 * when none has room, leaving the free room for smaller requests. */
static bool metal_ring_fit(metal_ring_slot *r, size_t size, size_t align, metal_region *out,
                           clove_gfx_buffer **chunk_out) {
    for (int i = r->current; i < r->count; i++) {
        clove_gfx_buffer *chunk = &r->chunks[i];
        size_t from = i == r->current ? r->offset : 0;
        size_t at = metal_align_up(from, align);
        if (at <= chunk->size && size <= chunk->size - at) {
            metal_g.stats.frame.ring_bytes += at - from + size;
            r->current = i;
            r->offset = at + size;
            out->buffer = chunk->storage.buffer;
            out->offset = at;
            out->cpu = (uint8_t *)chunk->storage.cpu + at;
            out->serial = metal_frame_serial();
            *chunk_out = chunk;
            return true;
        }
    }
    return false;
}

/* metal_ring_alloc, also saying which chunk (stream_alloc's handle). */
static bool metal_ring_alloc_chunk(size_t size, size_t align, metal_region *out,
                                   clove_gfx_buffer **chunk) {
    metal_ring_slot *r;
    *out = (metal_region){0};
    if (!metal_frame_active() || metal_ring_now < 0 || size == 0 || size > METAL_RING_MAX_ALLOC) {
        return false;
    }
    r = &metal_ring[metal_ring_now];
    align = align ? align : 1;
    if (metal_ring_fit(r, size, align, out, chunk)) {
        return true;
    }
    size_t grow = r->count > 0 ? r->chunks[r->count - 1].size * 2 : METAL_RING_INITIAL_SIZE;
    size_t need = metal_align_up(size, CLOVE_GFX_RING_ALIGNMENT);
    if (!metal_ring_chunk_new(r, grow > need ? grow : need)) {
        return false;
    }
    metal_g.stats.frame.ring_grows++;
    r->current = r->count - 1;
    r->offset = 0;
    return metal_ring_fit(r, size, align, out, chunk);
}

static bool metal_ring_alloc(size_t size, size_t align, metal_region *out) {
    clove_gfx_buffer *chunk = NULL;
    metal_region unused;
    return metal_ring_alloc_chunk(size, align, out ? out : &unused, &chunk);
}

static bool metal_staging_alloc(size_t size, metal_region *out) {
    if (!out) {
        return false;
    }
    /* Outside a frame the next slot's ring may still be on the GPU, so the
     * staging is a buffer of its own (the command buffer retains it). */
    return metal_ring_alloc(size, CLOVE_GFX_RING_ALIGNMENT, out) ||
           metal_storage_new(size, NULL, out);
}

/* ---- deferred frees -------------------------------------------------------- */

static bool metal_deferred_push(metal_destroy_fn destroy, void *object, uint64_t last_used) {
    if (metal_deferred_count == metal_deferred_capacity) {
        int capacity =
            metal_deferred_capacity ? metal_deferred_capacity * 2 : METAL_DEFERRED_INITIAL;
        metal_deferred *queue = realloc(metal_deferred_queue, sizeof *queue * (size_t)capacity);
        if (!queue) {
            return false;
        }
        metal_deferred_queue = queue;
        metal_deferred_capacity = capacity;
    }
    metal_deferred_queue[metal_deferred_count++] = (metal_deferred){destroy, object, last_used};
    metal_g.stats.deferred_pending = metal_deferred_count;
    return true;
}

static void metal_defer_destroy(metal_destroy_fn destroy, void *object, uint64_t last_used) {
    if (!destroy || !object) {
        return;
    }
    if (!metal_g.up || last_used <= metal_frame_completed()) {
        destroy(object);
        return;
    }
    if (!metal_deferred_push(destroy, object, last_used)) {
        metal_log("the deferred-free queue cannot grow: waiting for the GPU");
        metal_frame_wait_idle();
        destroy(object);
    }
}

static void metal_deferred_collect(uint64_t completed) {
    /* The queue is taken whole first, so a destroy function that frees
     * something else (and queues it) cannot disturb the walk. */
    metal_deferred *entries = metal_deferred_queue;
    int count = metal_deferred_count;
    if (count == 0) {
        return;
    }
    metal_deferred_queue = NULL;
    metal_deferred_count = metal_deferred_capacity = 0;
    for (int i = 0; i < count; i++) {
        metal_deferred e = entries[i];
        if (e.last_used > completed && !metal_deferred_push(e.destroy, e.object, e.last_used)) {
            metal_log("the deferred-free queue cannot grow: waiting for the GPU");
            metal_frame_wait_idle();
            completed = UINT64_MAX;
        }
        if (e.last_used <= completed) {
            e.destroy(e.object);
        }
    }
    free(entries);
    metal_g.stats.deferred_pending = metal_deferred_count;
}

/* ---- buffers --------------------------------------------------------------- */

static void metal_buffer_destroy(void *object) {
    clove_gfx_buffer *b = object;
    b->storage.buffer = nil;
    free(b);
}

/* Moves b to new storage: a region of this frame's ring when `ring` and the
 * ring has room, else a dedicated buffer. The old bytes outside [skip,
 * skip + skip_size) are copied unless `discard`. False: no memory (logged). */
static bool metal_buffer_move(clove_gfx_buffer *b, bool ring, size_t skip, size_t skip_size,
                              bool discard) {
    metal_region fresh;
    ring = ring && metal_ring_alloc(b->size, CLOVE_GFX_RING_ALIGNMENT, &fresh);
    if (!ring && !metal_storage_new(b->size, NULL, &fresh)) {
        return false;
    }
    if (!discard && b->storage.cpu) {
        size_t end = skip + skip_size;
        memcpy(fresh.cpu, b->storage.cpu, skip);
        memcpy((uint8_t *)fresh.cpu + end, (const uint8_t *)b->storage.cpu + end, b->size - end);
    }
    if (ring) {
        metal_ring_link(b);
    } else {
        metal_ring_unlink(b);
    }
    b->storage = fresh;
    return true;
}

static bool metal_buffer_binding(clove_gfx_buffer *buffer, metal_binding *out) {
    if (!out) {
        return false;
    }
    *out = (metal_binding){0};
    if (!buffer || buffer->size == 0 || !buffer->storage.buffer) {
        return false;
    }
    /* An earlier frame's region: move first (see the section's comment). */
    if (buffer->storage.serial != 0 && buffer->storage.serial != metal_frame_serial() &&
        !buffer->stream_chunk && metal_frame_active()) {
        bool changing = buffer->last_written + 1 >= metal_frame_serial();
        if (!metal_buffer_move(buffer, changing, 0, 0, false)) {
            return false; /* never bind the earlier region: the draw is skipped */
        }
        metal_g.stats.frame.buffer_evacuations++;
    }
    out->buffer = buffer->storage.buffer;
    out->offset = buffer->storage.offset;
    buffer->last_used = metal_frame_serial();
    return true;
}

static clove_gfx_buffer *metal_api_buffer_new(clove_gfx_buffer_kind kind, clove_gfx_usage usage,
                                              size_t size, const void *data) {
    @autoreleasepool {
        clove_gfx_buffer *b;
        if (!metal_g.device || size == 0) {
            metal_log("buffer_new: %s", size ? "the backend is not running" : "size 0");
            return NULL;
        }
        b = calloc(1, sizeof *b);
        if (!b) {
            metal_log("buffer_new: out of memory");
            return NULL;
        }
        b->epoch = metal_epoch;
        b->kind = kind;
        b->usage = usage;
        b->size = size;
        b->ring_slot = -1;
        if (!metal_storage_new(size, data, &b->storage)) {
            free(b);
            return NULL;
        }
        return b;
    }
}

static void metal_api_buffer_write(clove_gfx_buffer *buffer, size_t offset, const void *data,
                                   size_t size, uint32_t flags) {
    @autoreleasepool {
        if (!buffer || !data || size == 0 || !metal_owned(buffer->epoch)) {
            return; /* one of an earlier init(): refused */
        }
        if (buffer->stream_chunk || offset > buffer->size || size > buffer->size - offset) {
            metal_log("buffer_write refused: %s", buffer->stream_chunk
                                                      ? "a stream_alloc handle is not writable"
                                                      : "the range is outside the buffer");
            return;
        }
        if (buffer->last_used > metal_frame_completed() || !buffer->storage.cpu) {
            bool ring = buffer->usage != CLOVE_GFX_USAGE_STATIC;
            if (!metal_buffer_move(buffer, ring, offset, size, flags & CLOVE_GFX_WRITE_DISCARD)) {
                metal_log("buffer_write dropped: no memory to rename %zu bytes", buffer->size);
                return;
            }
            buffer->last_used = 0;
            metal_g.stats.frame.buffer_renames++;
        }
        memcpy((uint8_t *)buffer->storage.cpu + offset, data, size);
        buffer->last_written = metal_frame_serial();
    }
}

static void metal_api_buffer_free(clove_gfx_buffer *buffer) {
    @autoreleasepool {
        if (!buffer) {
            return;
        }
        if (buffer->stream_chunk) {
            metal_log("buffer_free refused: a stream_alloc handle belongs to the ring");
            return;
        }
        if (!metal_owned(buffer->epoch)) {
            metal_buffer_destroy(buffer); /* after shutdown or of an earlier init() */
            return;
        }
        metal_ring_unlink(buffer);
        metal_defer_destroy(metal_buffer_destroy, buffer, buffer->last_used);
    }
}

static void *metal_api_stream_alloc(clove_gfx_buffer_kind kind, size_t size,
                                    clove_gfx_buffer **buffer, size_t *offset) {
    @autoreleasepool {
        clove_gfx_buffer *chunk = NULL;
        metal_region region;
        (void)kind; /* Metal binds vertices and indices from any buffer */
        if (buffer) {
            *buffer = NULL;
        }
        if (offset) {
            *offset = 0;
        }
        if (!buffer || !offset ||
            !metal_ring_alloc_chunk(size, CLOVE_GFX_RING_ALIGNMENT, &region, &chunk)) {
            return NULL;
        }
        *buffer = chunk;
        *offset = region.offset;
        return region.cpu;
    }
}

/* ==== END SECTION 5 =========================================================================== */

/* ==== SECTION 6: textures, samplers, targets (worker B) ======================================= */

/* The Metal backend's textures, samplers and canvases (targets).
 * Worker B (docs/GRAPHICS_BACKEND.md 5.6, 5.11, 10; metal-plan.md).
 *
 * ALPHA8 is R8Unorm swizzled to (1, 1, 1, r), LUMINANCE_ALPHA8 RG8Unorm to
 * (r, r, r, g); without features.swizzle both are RGBA8, expanded on the CPU
 * at every upload. Only canvases are render targets (Metal forbids that with
 * a swizzle). texture_write takes the cheapest of the four paths of section 1
 * that keeps GL's order (docs 5.6); t->last_used covers every GPU use of the
 * current backing. UPLOAD needs: outside a frame, or rect unused this frame,
 * no in-stream write to t this frame, and no pending clear on t as the bound
 * canvas (an earlier write the upload command buffer would overtake).
 * Overlapping blits to t get a new encoder, so they stay ordered.
 * texture_mipmaps takes UPLOAD or INSTREAM; a texture made without a chain
 * gets one first, as glGenerateMipmap does. Live canvases are listed:
 * target_free refuses an unknown one, texture_free of a live canvas's colour
 * waits for its target_free. After shutdown frees destroy at once.
 */

/* Sampler states cached; past this, entries are replaced in turn. */
#define METAL_SAMPLER_CACHE 64
/* Staged rows are padded to this (copyFromBuffer's row stride). */
#define METAL_STAGING_ROW_ALIGN 4
/* Bytes of zeros staged for a new canvas; its rows are copied in bands. */
#define METAL_ZERO_BAND ((size_t)1 << 20)

/* Texel channels and the RGBA8 texel. */
enum { TEXEL_R, TEXEL_G, TEXEL_B, TEXEL_A, TEXEL_RGBA };
#define METAL_TEXEL_MAX 255

typedef struct {
    clove_gfx_sampler desc; /* normalised */
    __strong id<MTLSamplerState> state;
} metal_sampler_entry;

/* A live canvas; free_color: texture_free was called on its colour. */
typedef struct {
    clove_gfx_target *target;
    bool free_color;
} metal_target_entry;

/* What GL leaves when CLove sets nothing (backend.h, spec 5.11): canvases and
 * a font's first glyph page set only their filters and sample with GL's
 * default REPEAT. */
static const clove_gfx_sampler METAL_SAMPLER_DEFAULT = {.min = CLOVE_GFX_FILTER_LINEAR,
                                                        .mag = CLOVE_GFX_FILTER_LINEAR,
                                                        .wrap_u = CLOVE_GFX_WRAP_REPEAT,
                                                        .wrap_v = CLOVE_GFX_WRAP_REPEAT,
                                                        .max_anisotropy = 1.0f};

static metal_sampler_entry metal_samplers[METAL_SAMPLER_CACHE];
static int metal_sampler_count;
static clove_gfx_texture *metal_white;
static metal_target_entry *metal_targets; /* grown one entry at a time */
static int metal_target_count;

static bool metal_rect_overlap(const clove_gfx_rect *a, const clove_gfx_rect *b) {
    return a->x < b->x + b->w && b->x < a->x + a->w && a->y < b->y + b->h && b->y < a->y + a->h;
}

static void metal_rect_union(clove_gfx_rect *a, const clove_gfx_rect *b) {
    int x1 = a->x + a->w > b->x + b->w ? a->x + a->w : b->x + b->w;
    int y1 = a->y + a->h > b->y + b->h ? a->y + a->h : b->y + b->h;
    a->x = a->x < b->x ? a->x : b->x;
    a->y = a->y < b->y ? a->y : b->y;
    a->w = x1 - a->x;
    a->h = y1 - a->y;
}

/* Bytes per texel of the caller's rows (expanded false) or of the backing. */
static size_t metal_texel_bytes(clove_gfx_format format, bool expanded) {
    return expanded || format == CLOVE_GFX_FORMAT_RGBA8 ? TEXEL_RGBA
           : format == CLOVE_GFX_FORMAT_ALPHA8          ? 1
                                                        : 2;
}

/* Copies w x h texels of tightly packed rows into dst (rows `stride` apart),
 * expanding ALPHA8 to (255, 255, 255, a) and LUMINANCE_ALPHA8 to (l, l, l, a)
 * when the texture is stored as RGBA8. */
static void metal_texels_copy(const clove_gfx_texture *t, uint8_t *dst, size_t stride,
                              const uint8_t *src, int w, int h) {
    size_t row = (size_t)w * metal_texel_bytes(t->format, false);
    bool alpha = t->format == CLOVE_GFX_FORMAT_ALPHA8;
    for (int y = 0; y < h; y++, dst += stride, src += row) {
        if (!t->expanded) {
            memcpy(dst, src, row);
            continue;
        }
        for (int x = 0; x < w; x++) {
            uint8_t *o = dst + (size_t)x * TEXEL_RGBA;
            uint8_t l = alpha ? METAL_TEXEL_MAX : src[x * 2];
            o[TEXEL_R] = o[TEXEL_G] = o[TEXEL_B] = l;
            o[TEXEL_A] = alpha ? src[x] : src[x * 2 + 1];
        }
    }
}

static id<MTLSamplerState> metal_sampler_build(const clove_gfx_sampler *s) {
    MTLSamplerDescriptor *d = [MTLSamplerDescriptor new];
    if (!d) {
        return nil;
    }
    d.minFilter = s->min == CLOVE_GFX_FILTER_LINEAR ? MTLSamplerMinMagFilterLinear
                                                    : MTLSamplerMinMagFilterNearest;
    d.magFilter = s->mag == CLOVE_GFX_FILTER_LINEAR ? MTLSamplerMinMagFilterLinear
                                                    : MTLSamplerMinMagFilterNearest;
    d.mipFilter = s->mip == CLOVE_GFX_MIP_NONE      ? MTLSamplerMipFilterNotMipmapped
                  : s->mip == CLOVE_GFX_MIP_NEAREST ? MTLSamplerMipFilterNearest
                                                    : MTLSamplerMipFilterLinear;
    d.sAddressMode = s->wrap_u == CLOVE_GFX_WRAP_REPEAT ? MTLSamplerAddressModeRepeat
                                                        : MTLSamplerAddressModeClampToEdge;
    d.tAddressMode = s->wrap_v == CLOVE_GFX_WRAP_REPEAT ? MTLSamplerAddressModeRepeat
                                                        : MTLSamplerAddressModeClampToEdge;
    d.maxAnisotropy = (NSUInteger)__builtin_lroundf(s->max_anisotropy);
#if METAL_SDK_HAS_LOD_BIAS
    if (@available(macOS 26.0, iOS 26.0, *)) {
        d.lodBias = s->lod_bias; /* 0 unless supported and mipmapped (metal_sampler_get) */
    }
#endif
    return [metal_g.device newSamplerStateWithDescriptor:d];
}

static id<MTLSamplerState> metal_sampler_get(const clove_gfx_sampler *desc) {
    clove_gfx_sampler key; /* no padding: compared with memcmp */
    float most = metal_g.features.max_anisotropy > 1.0f ? metal_g.features.max_anisotropy : 1.0f;
    id<MTLSamplerState> state;
    if (!desc || !metal_g.device) {
        return nil;
    }
    key = *desc;
    key.max_anisotropy = __builtin_isfinite(key.max_anisotropy) && key.max_anisotropy > 1.0f
                             ? (key.max_anisotropy < most ? key.max_anisotropy : most)
                             : 1.0f; /* NaN and infinity too */
    /* As gltools.c: a bias only with mipmaps; none without the API. */
    bool bias =
        METAL_SDK_HAS_LOD_BIAS && metal_g.features.lod_bias && desc->mip != CLOVE_GFX_MIP_NONE;
    key.lod_bias = bias && __builtin_isfinite(desc->lod_bias) ? desc->lod_bias : 0.0f;
    for (int i = 0; i < metal_sampler_count; i++) {
        if (memcmp(&metal_samplers[i].desc, &key, sizeof key) == 0) {
            return metal_samplers[i].state;
        }
    }
    state = metal_sampler_build(&key);
    if (!state) {
        metal_log("a sampler state could not be made");
        return nil;
    }
    int slot = metal_sampler_count < METAL_SAMPLER_CACHE
                   ? metal_sampler_count++
                   : metal_g.stats.samplers % METAL_SAMPLER_CACHE;
    metal_g.stats.samplers++; /* textures keep the states they hold */
    metal_samplers[slot].desc = key;
    metal_samplers[slot].state = state;
    return state;
}

/* A new backing for t: its format, size, mips, storage and swizzle. */
static id<MTLTexture> metal_texture_backing(const clove_gfx_texture *t) {
    MTLTextureDescriptor *d =
        [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:t->pixel_format
                                                           width:(NSUInteger)t->width
                                                          height:(NSUInteger)t->height
                                                       mipmapped:t->mip_levels > 1];
    id<MTLTexture> texture = nil;
    if (d) {
        d.mipmapLevelCount = (NSUInteger)t->mip_levels;
        d.usage = MTLTextureUsageShaderRead | (t->render_target ? MTLTextureUsageRenderTarget : 0);
#if TARGET_OS_OSX
        d.storageMode = t->render_target                  ? MTLStorageModePrivate
                        : metal_g.features.unified_memory ? MTLStorageModeShared
                                                          : MTLStorageModeManaged;
#else
        d.storageMode = t->render_target ? MTLStorageModePrivate : MTLStorageModeShared;
#endif
        if (!t->expanded && t->format != CLOVE_GFX_FORMAT_RGBA8) {
            bool alpha = t->format == CLOVE_GFX_FORMAT_ALPHA8; /* (1, 1, 1, r), else (r, r, r, g) */
            MTLTextureSwizzle c = alpha ? MTLTextureSwizzleOne : MTLTextureSwizzleRed;
            d.swizzle = MTLTextureSwizzleChannelsMake(
                c, c, c, alpha ? MTLTextureSwizzleRed : MTLTextureSwizzleGreen);
        }
        texture = [metal_g.device newTextureWithDescriptor:d];
    }
    if (!texture) {
        metal_log("a %dx%d texture could not be made", t->width, t->height);
    }
    return texture;
}

static void metal_texture_destroy(void *object) {
    clove_gfx_texture *t = object;
    if (!t) {
        return;
    }
    t->mtl = nil;
    t->sampler = nil;
    for (int i = 0; i < METAL_TEXTURE_SPARES; i++) {
        t->spare[i] = nil;
    }
    free(t);
}

/* RENAME: an idle backing replaces the busy one, which is parked in a free
 * spare place, else over the oldest spare (its command buffers retain it). */
static bool metal_texture_rename(clove_gfx_texture *t) {
    uint64_t completed = metal_frame_completed();
    id<MTLTexture> fresh = nil;
    int park = 0;
    for (int i = 0; i < METAL_TEXTURE_SPARES && !fresh; i++) {
        if (t->spare[i] && t->spare_last_used[i] <= completed) {
            fresh = t->spare[i];
            t->spare[i] = nil;
        }
    }
    fresh = fresh ? fresh : metal_texture_backing(t);
    if (!fresh) {
        return false;
    }
    for (int i = 0; i < METAL_TEXTURE_SPARES && t->spare[park]; i++) {
        park = !t->spare[i] || t->spare_last_used[i] < t->spare_last_used[park] ? i : park;
    }
    t->spare[park] = t->mtl;
    t->spare_last_used[park] = t->last_used;
    t->mtl = fresh;
    t->last_used = t->used_serial = t->instream_serial = t->upload_serial = 0;
    return true;
}

/* The cheapest path that keeps GL's order for a write of r (cpu: false for
 * texture_mipmaps, which has no CPU path). */
static metal_write_path metal_write_choose(const clove_gfx_texture *t, const clove_gfx_rect *r,
                                           bool cpu) {
    uint64_t serial = metal_frame_serial();
    bool busy = t->last_used > metal_frame_completed();
    bool whole = r->x == 0 && r->y == 0 && r->w == t->width && r->h == t->height;
    bool sampled = t->used_serial == serial && metal_rect_overlap(&t->used, r);
    const clove_gfx_target *bound = metal_g.frame.target; /* its pending clear: an earlier write */
    bool ordered =
        t->instream_serial == serial || (bound && bound->color == t && metal_pass_clear_pending());
    if (cpu && !t->render_target && !busy) {
        return METAL_WRITE_DIRECT;
    }
    if (cpu && whole && !t->render_target && t->mip_levels == 1) {
        return METAL_WRITE_RENAME;
    }
    if (!metal_frame_active() || (!sampled && !ordered)) {
        return METAL_WRITE_UPLOAD;
    }
    return METAL_WRITE_INSTREAM;
}

/* DIRECT and RENAME: replaceRegion into t's (idle) backing. */
static bool metal_write_cpu(clove_gfx_texture *t, const clove_gfx_rect *r, const void *pixels) {
    size_t stride = (size_t)r->w * metal_texel_bytes(t->format, t->expanded);
    void *expanded = NULL;
    if (t->expanded) {
        expanded = malloc(stride * (size_t)r->h);
        if (!expanded) {
            metal_log("texture write dropped: out of memory");
            return false;
        }
        metal_texels_copy(t, expanded, stride, pixels, r->w, r->h);
    }
    [t->mtl replaceRegion:MTLRegionMake2D((NSUInteger)r->x, (NSUInteger)r->y, (NSUInteger)r->w,
                                          (NSUInteger)r->h)
              mipmapLevel:0
                withBytes:expanded ? expanded : pixels
              bytesPerRow:stride];
    free(expanded);
    return true;
}

/* The blit encoder for an UPLOAD or INSTREAM write of r into t, after the
 * barriers that keep overlapping writes in order. Records the write. nil on
 * failure (section 4 logs it). */
static id<MTLBlitCommandEncoder> metal_write_encoder(clove_gfx_texture *t, const clove_gfx_rect *r,
                                                     metal_write_path path) {
    uint64_t serial = metal_frame_serial();
    id<MTLBlitCommandEncoder> blit;
    if (path == METAL_WRITE_UPLOAD) {
        bool again = t->upload_serial == serial;
        if (again && metal_rect_overlap(&t->upload_box, r)) {
            metal_upload_barrier();
        }
        blit = metal_upload_blit();
        if (blit && again) {
            metal_rect_union(&t->upload_box, r);
        } else if (blit) {
            t->upload_box = *r;
            t->upload_serial = serial;
        }
    } else {
        if (t->instream_serial == serial && metal_g.frame.state == METAL_ENCODER_BLIT) {
            metal_pass_end();
        }
        blit = metal_pass_blit();
        t->instream_serial = blit ? serial : t->instream_serial;
    }
    t->last_used = blit ? serial : t->last_used;
    return blit;
}

/* UPLOAD and INSTREAM: stage the texels (rows padded) and blit them; with
 * pixels NULL, build the mip chain instead. */
static bool metal_write_gpu(clove_gfx_texture *t, const clove_gfx_rect *r, const void *pixels,
                            metal_write_path path) {
    size_t stride = metal_align_up((size_t)r->w * metal_texel_bytes(t->format, t->expanded),
                                   METAL_STAGING_ROW_ALIGN);
    metal_region staged = {0};
    id<MTLBlitCommandEncoder> blit;
    if (pixels && !metal_staging_alloc(stride * (size_t)r->h, &staged)) {
        metal_log("texture write dropped: no staging memory");
        return false;
    }
    if (pixels) {
        metal_texels_copy(t, staged.cpu, stride, pixels, r->w, r->h);
    }
    blit = metal_write_encoder(t, r, path);
    if (!blit) {
        metal_log("texture write dropped: no blit encoder");
        return false;
    }
    if (!pixels) {
        [blit generateMipmapsForTexture:t->mtl];
    } else {
        [blit copyFromBuffer:staged.buffer
                   sourceOffset:staged.offset
              sourceBytesPerRow:stride
            sourceBytesPerImage:stride * (size_t)r->h
                     sourceSize:MTLSizeMake((NSUInteger)r->w, (NSUInteger)r->h, 1)
                      toTexture:t->mtl
               destinationSlice:0
               destinationLevel:0
              destinationOrigin:MTLOriginMake((NSUInteger)r->x, (NSUInteger)r->y, 0)];
    }
    if (!metal_frame_active()) {
        metal_upload_flush();
    }
    return true;
}

static void metal_write_count(const clove_gfx_texture *t, const clove_gfx_rect *r,
                              metal_write_path path, const char *what) {
    static const char *const NAMES[METAL_WRITE_PATHS] = {"direct", "rename", "upload", "instream"};
    metal_g.stats.frame.writes[path]++;
    if (metal_debug()) {
        metal_log("%s %dx%d at (%d, %d) of %dx%d: %s", what, r->w, r->h, r->x, r->y, t->width,
                  t->height, NAMES[path]);
    }
}

static int metal_mip_levels(int w, int h) {
    return w > 1 || h > 1 ? 1 + metal_mip_levels(w / 2, h / 2) : 1;
}

/* texture_mipmaps on a texture made without a chain: as glGenerateMipmap, it
 * gets one. A backing with every level takes level 0 by a blit ordered like
 * any write (path); the old one stays with the draws that used it. A canvas
 * keeps RenderTarget usage; when it is the bound target's colour, its pass
 * ends (the copy came after its draws and pending clear) and section 4
 * describes the new backing at the next pass. */
static bool metal_texture_add_chain(clove_gfx_texture *t, metal_write_path path) {
    const clove_gfx_rect all = {0, 0, t->width, t->height};
    const clove_gfx_target *bound = metal_g.frame.target;
    bool drawn_into = bound != CLOVE_GFX_SCREEN && bound->color == t;
    t->mip_levels = metal_mip_levels(t->width, t->height);
    id<MTLTexture> fresh = t->mip_levels > 1 ? metal_texture_backing(t) : nil;
    id<MTLBlitCommandEncoder> blit = fresh ? metal_write_encoder(t, &all, path) : nil;
    if (!blit) {
        t->mip_levels = 1;
        return false;
    }
    [blit copyFromTexture:t->mtl
              sourceSlice:0
              sourceLevel:0
                toTexture:fresh
         destinationSlice:0
         destinationLevel:0
               sliceCount:1
               levelCount:1];
    if (drawn_into) {
        metal_pass_end();
    }
    t->mtl = fresh;
    if (drawn_into) {
        metal_frame_target_changed();
    }
    for (int i = 0; i < METAL_TEXTURE_SPARES; i++) {
        t->spare[i] = nil; /* one level: no longer a rename candidate */
    }
    metal_write_count(t, &all, path, "texture_mipmaps: a chain for");
    return true;
}

/* A 1x1 RGBA8 texture of (grey, grey, grey, 1). */
static clove_gfx_texture *metal_texture_solid(uint8_t grey) {
    const uint8_t rgba[TEXEL_RGBA] = {grey, grey, grey, METAL_TEXEL_MAX};
    const clove_gfx_texture_desc desc = {1, 1, CLOVE_GFX_FORMAT_RGBA8, false, false, NULL};
    const clove_gfx_rect all = {0, 0, 1, 1};
    clove_gfx_texture *t = metal_api_texture_new(&desc);
    if (t) {
        metal_write_cpu(t, &all, rgba); /* RGBA8 has no expansion to fail */
    }
    return t;
}

static bool metal_textures_init(void) {
    metal_white = metal_texture_solid(METAL_TEXEL_MAX);
    if (!metal_white) {
        metal_log("the white texture could not be made");
    }
    return metal_white != NULL;
}

/* Only the backend's own: the solid textures, the cache, and colours the
 * game freed while their canvas lived (the canvases stay the game's). */
static void metal_textures_shutdown(void) {
    for (int i = 0; i < metal_target_count; i++) {
        if (metal_targets[i].free_color) {
            metal_texture_destroy(metal_targets[i].target->color);
            metal_targets[i].target->color = NULL;
        }
    }
    free(metal_targets);
    metal_targets = NULL;
    metal_target_count = 0;
    for (int i = 0; i < METAL_SAMPLER_CACHE; i++) {
        metal_samplers[i].state = nil;
    }
    metal_sampler_count = 0;
    metal_texture_destroy(metal_white);
    metal_white = NULL;
}

static clove_gfx_texture *metal_white_texture(void) { return metal_white; }

static void metal_texture_mark_used(clove_gfx_texture *texture, const clove_gfx_rect *rect) {
    uint64_t serial = metal_frame_serial();
    if (!texture) {
        return;
    }
    clove_gfx_rect r = rect ? *rect : (clove_gfx_rect){0, 0, texture->width, texture->height};
    if (texture->used_serial == serial) {
        metal_rect_union(&texture->used, &r);
    } else {
        texture->used = r;
        texture->used_serial = serial;
    }
    texture->last_used = serial;
}

static void metal_texture_binding(clove_gfx_texture *texture, __strong id<MTLTexture> *mtl,
                                  __strong id<MTLSamplerState> *sampler) {
    clove_gfx_texture *t = texture ? texture : metal_white;
    metal_texture_mark_used(t, NULL);
    if (mtl) {
        *mtl = t ? t->mtl : nil;
    }
    if (sampler) {
        *sampler = t ? t->sampler : nil;
    }
}

/* desc is one texture_new can make (logged when not). */
static bool metal_texture_desc_ok(const clove_gfx_texture_desc *desc) {
    int most = metal_g.features.max_texture_size;
    if (!desc || !metal_g.device) {
        return false;
    }
    if (desc->width <= 0 || desc->height <= 0 || desc->width > most || desc->height > most ||
        desc->format < CLOVE_GFX_FORMAT_RGBA8 || desc->format > CLOVE_GFX_FORMAT_LUMINANCE_ALPHA8 ||
        (desc->render_target && desc->format != CLOVE_GFX_FORMAT_RGBA8)) {
        metal_log("texture_new refused: %dx%d (at most %d), format %d, canvas %d", desc->width,
                  desc->height, most, (int)desc->format, (int)desc->render_target);
        return false;
    }
    return true;
}

/* texture_new's zeros (pixels NULL; a new MTLTexture is not zeroed). Nothing
 * uses a new texture yet. A canvas (RGBA8, private) takes them by UPLOAD,
 * before every draw of the frame (or committed now outside one), in bands of
 * rows from one zeroed staging region of at most METAL_ZERO_BAND bytes. */
static bool metal_texture_zero_canvas(clove_gfx_texture *t) {
    const clove_gfx_rect all = {0, 0, t->width, t->height};
    size_t row = (size_t)t->width * TEXEL_RGBA; /* a multiple of METAL_STAGING_ROW_ALIGN */
    int band = row < METAL_ZERO_BAND ? (int)(METAL_ZERO_BAND / row) : 1;
    band = band < t->height ? band : t->height;
    metal_region zeros = {0};
    if (!metal_staging_alloc(row * (size_t)band, &zeros)) {
        return false;
    }
    memset(zeros.cpu, 0, row * (size_t)band);
    id<MTLBlitCommandEncoder> blit = metal_write_encoder(t, &all, METAL_WRITE_UPLOAD);
    for (int y = 0; blit && y < t->height; y += band) {
        int rows = t->height - y < band ? t->height - y : band;
        [blit copyFromBuffer:zeros.buffer
                   sourceOffset:zeros.offset
              sourceBytesPerRow:row
            sourceBytesPerImage:row * (size_t)rows
                     sourceSize:MTLSizeMake((NSUInteger)t->width, (NSUInteger)rows, 1)
                      toTexture:t->mtl
               destinationSlice:0
               destinationLevel:0
              destinationOrigin:MTLOriginMake(0, (NSUInteger)y, 0)];
    }
    metal_upload_flush();
    return blit != nil;
}

/* Any other texture takes them DIRECT, in its own format, so an expanded
 * ALPHA8 holds (255, 255, 255, 0), what GL's swizzled R8 samples. */
static bool metal_texture_zero(clove_gfx_texture *t) {
    const clove_gfx_rect all = {0, 0, t->width, t->height};
    void *zeros = t->render_target ? NULL
                                   : calloc((size_t)t->width * (size_t)t->height,
                                            metal_texel_bytes(t->format, false));
    bool ok =
        t->render_target ? metal_texture_zero_canvas(t) : zeros && metal_write_cpu(t, &all, zeros);
    free(zeros);
    if (!ok) {
        metal_log("texture_new: the new %dx%d texture could not be zeroed", t->width, t->height);
    }
    return ok;
}

static clove_gfx_texture *metal_api_texture_new(const clove_gfx_texture_desc *desc) {
    static const MTLPixelFormat FORMATS[] = {MTLPixelFormatRGBA8Unorm, MTLPixelFormatR8Unorm,
                                             MTLPixelFormatRG8Unorm}; /* by clove_gfx_format */
    @autoreleasepool {
        clove_gfx_texture *t;
        if (!metal_texture_desc_ok(desc) || !(t = calloc(1, sizeof *t))) {
            return NULL;
        }
        t->epoch = metal_epoch;
        t->width = desc->width;
        t->height = desc->height;
        t->format = desc->format;
        t->expanded = desc->format != CLOVE_GFX_FORMAT_RGBA8 && !metal_g.features.swizzle;
        t->pixel_format = FORMATS[t->expanded ? CLOVE_GFX_FORMAT_RGBA8 : desc->format];
        t->render_target = desc->render_target;
        t->mip_levels = desc->mipmaps ? metal_mip_levels(t->width, t->height) : 1;
        t->sampler = metal_sampler_get(&METAL_SAMPLER_DEFAULT);
        t->mtl = metal_texture_backing(t);
        if (!t->mtl || !t->sampler || (!desc->pixels && !metal_texture_zero(t))) {
            metal_texture_destroy(t);
            return NULL;
        }
        metal_api_texture_write(t, NULL, desc->pixels); /* NULL: zeroed above */
        return t;
    }
}

static void metal_api_texture_write(clove_gfx_texture *texture, const clove_gfx_rect *rect,
                                    const void *pixels) {
    @autoreleasepool {
        clove_gfx_rect r;
        metal_write_path path;
        if (!texture || !pixels || !texture->mtl || !metal_owned(texture->epoch)) {
            return;
        }
        r = rect ? *rect : (clove_gfx_rect){0, 0, texture->width, texture->height};
        if (r.x < 0 || r.y < 0 || r.w <= 0 || r.h <= 0 || r.x > texture->width - r.w ||
            r.y > texture->height - r.h) {
            metal_log("texture_write refused: %dx%d at (%d, %d) is outside the %dx%d texture", r.w,
                      r.h, r.x, r.y, texture->width, texture->height);
            return;
        }
        path = metal_write_choose(texture, &r, true);
        if (path == METAL_WRITE_RENAME && !metal_texture_rename(texture)) {
            path = metal_write_choose(texture, &r, false);
        }
        if (path <= METAL_WRITE_RENAME ? metal_write_cpu(texture, &r, pixels)
                                       : metal_write_gpu(texture, &r, pixels, path)) {
            metal_write_count(texture, &r, path, "texture_write");
        }
    }
}

static void metal_api_texture_mipmaps(clove_gfx_texture *texture) {
    @autoreleasepool {
        clove_gfx_rect all;
        metal_write_path path;
        if (!texture || !texture->mtl || !metal_owned(texture->epoch)) {
            return;
        }
        all = (clove_gfx_rect){0, 0, texture->width, texture->height};
        path = metal_write_choose(texture, &all, false);
        if (texture->mip_levels == 1 && !metal_texture_add_chain(texture, path)) {
            return;
        }
        if (metal_write_gpu(texture, &all, NULL, path)) {
            metal_write_count(texture, &all, path, "texture_mipmaps");
        }
    }
}

static void metal_api_texture_sampler(clove_gfx_texture *texture,
                                      const clove_gfx_sampler *sampler) {
    @autoreleasepool {
        if (!texture || !sampler || !metal_owned(texture->epoch)) {
            metal_log("texture_sampler: no texture, no sampler, or a texture of another init(); "
                      "nothing changes");
            return;
        }
        id<MTLSamplerState> state = metal_sampler_get(sampler);
        texture->sampler = state ? state : texture->sampler;
    }
}

/* The registry entry of `target`, or (target NULL) of the first live canvas
 * that draws into `color`; NULL if none. */
static metal_target_entry *metal_targets_find(const clove_gfx_target *target,
                                              const clove_gfx_texture *color) {
    for (int i = 0; i < metal_target_count; i++) {
        metal_target_entry *e = &metal_targets[i];
        if (e->target == target || (!target && e->target->color == color)) {
            return e;
        }
    }
    return NULL;
}

static void metal_api_texture_free(clove_gfx_texture *texture) {
    @autoreleasepool {
        metal_target_entry *canvas;
        if (!texture || texture == metal_white) {
            return;
        }
        if (!metal_owned(texture->epoch)) {
            metal_texture_destroy(texture); /* after shutdown or of an earlier init() */
            return;
        }
        canvas = texture->render_target ? metal_targets_find(NULL, texture) : NULL;
        if (canvas) {
            metal_log("texture_free: the texture is a live canvas's colour; freed with the canvas");
            canvas->free_color = true;
            return;
        }
        metal_shader_forget_texture(texture);
        metal_defer_destroy(metal_texture_destroy, texture, texture->last_used);
    }
}

static void metal_target_destroy(void *object) {
    clove_gfx_target *target = object;
    target->depth = nil;
    free(target);
}

static bool metal_targets_add(clove_gfx_target *target) {
    metal_target_entry *list =
        realloc(metal_targets, sizeof *list * (size_t)(metal_target_count + 1));
    if (list) {
        metal_targets = list;
        metal_targets[metal_target_count++] = (metal_target_entry){target, false};
    }
    return list != NULL;
}

static clove_gfx_target *metal_api_target_new(clove_gfx_texture *color, bool depth) {
    @autoreleasepool {
        clove_gfx_target *target = NULL;
        MTLTextureDescriptor *d;
        if (!color || !color->render_target || !color->mtl || !metal_owned(color->epoch)) {
            metal_log("target_new refused: the colour texture is not a render target of this "
                      "init()");
            return NULL;
        }
        d = [MTLTextureDescriptor texture2DDescriptorWithPixelFormat:MTLPixelFormatDepth32Float
                                                               width:(NSUInteger)color->width
                                                              height:(NSUInteger)color->height
                                                           mipmapped:NO];
        d.usage = MTLTextureUsageRenderTarget;
        d.storageMode = MTLStorageModePrivate;
        if ((target = calloc(1, sizeof *target))) {
            target->epoch = metal_epoch;
            target->color = color;
            target->depth = depth && d ? [metal_g.device newTextureWithDescriptor:d] : nil;
        }
        if (target && (!depth || target->depth) && metal_targets_add(target)) {
            return target;
        }
        metal_log("target_new: a %dx%d canvas could not be made", color->width, color->height);
        if (target) {
            metal_target_destroy(target);
        }
        return NULL;
    }
}

static void metal_api_target_free(clove_gfx_target *target) {
    @autoreleasepool {
        metal_target_entry *entry = target ? metal_targets_find(target, NULL) : NULL;
        if (target && !metal_owned(target->epoch)) {
            metal_target_destroy(target); /* after shutdown or of an earlier init() */
            return;
        }
        if (!entry) {
            if (target) {
                metal_log("target_free refused: not a live canvas");
            }
            return;
        }
        clove_gfx_texture *color = entry->free_color ? target->color : NULL;
        *entry = metal_targets[--metal_target_count];
        metal_frame_forget_target(target);
        metal_defer_destroy(metal_target_destroy, target, target->last_used);
        metal_api_texture_free(color); /* NULL unless it was freed while the canvas lived */
    }
}

/* ==== END SECTION 6 =========================================================================== */

/* ==== SECTION 7: state, caches, clears (worker C) ============================================= */

/* The Metal backend's state: viewport, scissor, blend, colour mask, depth,
 * the pipeline and depth-stencil caches, and clears (docs/GRAPHICS_BACKEND.md
 * 5.1, 5.8, 5.9, 5.14).
 *
 * State is CPU state (docs 5.9), resolved at the next draw: viewport and
 * scissor when they differ from what the encoder has, pipeline key, depth
 * state. Initial state (docs 5.14): blend METAL_BLEND_INITIAL, full mask, no
 * scissor, depth test and writes off with LESS, the viewport the screen at
 * init (GL's). Viewport and scissor boxes come top-left (docs 5.1) and are
 * kept in GL space as GL keeps them (metal_state_flip); scissor boxes are
 * clipped to the target; an empty box or viewport skips draws. Unknown
 * enums: as GL's backend.
 *
 * Pipelines: per shader, a list of (packed key, state), searched linearly.
 * The input topology stays unspecified: every vertex function writes
 * [[point_size]], which Metal rejects with a triangle or line class.
 *
 * Clears are glClear exactly (docs 5.8). DEPTH is dropped without depth or
 * while depth writes are off, COLOR while the mask is 0; depth is clamped to
 * 0..1 (NaN: 1); the viewport is ignored; an empty scissor box clears nothing.
 * With no render encoder open, the scissor off or whole and a full mask for
 * colour, the clear is a load action (metal_pass_set_pending_clear,
 * clear_loads); otherwise a quad (clear_quads) drawn by metal_draw_encode
 * with METAL_SHADER_CLEAR, REPLACE, the current mask (0 for depth only),
 * depth ALWAYS with writes when clearing depth, the whole target as viewport
 * and the current scissor; clip z = 2 * depth - 1, which the vertex
 * function's fix-up makes window depth `depth`.
 */

/* Bit positions in the packed key. */
enum { KEY_LAYOUT_SHIFT = 0, KEY_BLEND_SHIFT = 2, KEY_MASK_SHIFT = 5 };
enum { KEY_COLOR_SHIFT = 9, KEY_SAMPLES_SHIFT = 11, KEY_DEPTH_SHIFT = 15 };

static uint32_t metal_pipeline_key_pack(const metal_pipeline_key *key) {
    return (uint32_t)key->layout << KEY_LAYOUT_SHIFT | (uint32_t)key->blend << KEY_BLEND_SHIFT |
           (uint32_t)key->color_mask << KEY_MASK_SHIFT |
           (uint32_t)key->color_format << KEY_COLOR_SHIFT |
           (uint32_t)key->samples << KEY_SAMPLES_SHIFT |
           (uint32_t)key->depth_format << KEY_DEPTH_SHIFT;
}

/* metal_pipeline_key.color_mask bits (section 1), and the full mask. */
enum { METAL_CH_R = 1, METAL_CH_G = 2, METAL_CH_B = 4, METAL_CH_A = 8, METAL_CH_ALL = 15 };

/* Depth-stencil states: [0] no test and no writes, then 1 + compare * 2 + write. */
enum {
    METAL_DEPTH_COMPARES = CLOVE_GFX_COMPARE_ALWAYS + 1,
    METAL_DEPTH_STATES = 1 + 2 * METAL_DEPTH_COMPARES
};

/* A clear's quad: its vertices (a strip), and the element of its projection
 * that sets clip z (column-major: column 3, row 2). */
enum { METAL_CLEAR_VERTICES = 4, M_ZW = 14 };

typedef struct {
    clove_gfx_rect viewport; /* GL space, as the scissor box */
    clove_gfx_rect scissor;
    bool scissor_on;
    uint8_t blend; /* clove_gfx_blend, or METAL_BLEND_INITIAL */
    uint8_t mask;  /* METAL_CH_* */
    bool depth_test;
    bool depth_write;
    clove_gfx_compare compare;
    bool clearing; /* a clear's quad is drawn: the whole target is the viewport */
    bool applied;  /* the open encoder has applied_viewport and applied_scissor */
    MTLViewport applied_viewport;
    MTLScissorRect applied_scissor;
    __strong MTLVertexDescriptor *layouts[CLOVE_GFX_LAYOUT_3D + 1];
    __strong id<MTLDepthStencilState> depth_states[METAL_DEPTH_STATES];
} metal_state;

static metal_state metal_st;

/* metal_blend_factors.f: colour source and destination, alpha source and destination. */
enum { BF_SRC_RGB, BF_DST_RGB, BF_SRC_A, BF_DST_A, BF_COUNT };
typedef struct {
    MTLBlendFactor f[BF_COUNT];
    MTLBlendOperation op;
} metal_blend_factors;

/* Docs 5.9's blend factors (colour source and destination, alpha source and
 * destination, equation), by clove_gfx_blend; REPLACE keeps blending on.
 * METAL_BLEND_INITIAL is docs 5.14's quirk: SRC_ALPHA for alpha too. GL's
 * DST_COLOR on alpha is the destination's alpha, as Metal's is. */
#define METAL_BF(sr, dr, sa, da, op)                                                               \
    {                                                                                              \
        {MTLBlendFactor##sr, MTLBlendFactor##dr, MTLBlendFactor##sa, MTLBlendFactor##da},          \
            MTLBlendOperation##op                                                                  \
    }
static const metal_blend_factors METAL_BLENDS[METAL_BLEND_STATES] = {
    [CLOVE_GFX_BLEND_ADDITIVE] = METAL_BF(SourceAlpha, One, SourceAlpha, One, Add),
    [CLOVE_GFX_BLEND_ALPHA] =
        METAL_BF(SourceAlpha, OneMinusSourceAlpha, One, OneMinusSourceAlpha, Add),
    [CLOVE_GFX_BLEND_SUBTRACTIVE] = METAL_BF(SourceAlpha, One, SourceAlpha, One, ReverseSubtract),
    [CLOVE_GFX_BLEND_MULTIPLICATIVE] =
        METAL_BF(DestinationColor, Zero, DestinationColor, Zero, Add),
    [CLOVE_GFX_BLEND_PREMULTIPLIED] =
        METAL_BF(One, OneMinusSourceAlpha, One, OneMinusSourceAlpha, Add),
    [CLOVE_GFX_BLEND_REPLACE] = METAL_BF(One, Zero, One, Zero, Add),
    [CLOVE_GFX_BLEND_SCREEN] = METAL_BF(One, OneMinusSourceColor, One, OneMinusSourceColor, Add),
    [METAL_BLEND_INITIAL] =
        METAL_BF(SourceAlpha, OneMinusSourceAlpha, SourceAlpha, OneMinusSourceAlpha, Add),
};
#undef METAL_BF

/* clove_gfx_compare to Metal, in clove_gfx_compare's order. */
static const MTLCompareFunction METAL_COMPARES[METAL_DEPTH_COMPARES] = {
    MTLCompareFunctionNever,        MTLCompareFunctionLess,    MTLCompareFunctionEqual,
    MTLCompareFunctionLessEqual,    MTLCompareFunctionGreater, MTLCompareFunctionNotEqual,
    MTLCompareFunctionGreaterEqual, MTLCompareFunctionAlways};

/* ---- module ---------------------------------------------------------------- */

/* One vertex layout of docs 5.4: position (2 or 3 floats), uv, float4 colour. */
static MTLVertexDescriptor *metal_state_layout(MTLVertexFormat position, size_t uv, size_t color,
                                               size_t stride) {
    MTLVertexDescriptor *d = [MTLVertexDescriptor vertexDescriptor];
    const MTLVertexFormat formats[] = {position, MTLVertexFormatFloat2, MTLVertexFormatFloat4};
    const size_t offsets[] = {0, uv, color};
    for (int i = 0; d && i < (int)(sizeof formats / sizeof formats[0]); i++) {
        d.attributes[i].format = formats[i];
        d.attributes[i].offset = offsets[i];
        d.attributes[i].bufferIndex = METAL_BUFFER_VERTICES;
    }
    d.layouts[METAL_BUFFER_VERTICES].stride = stride;
    d.layouts[METAL_BUFFER_VERTICES].stepFunction = MTLVertexStepFunctionPerVertex;
    return d;
}

static id<MTLDepthStencilState> metal_state_make_depth(int index) {
    MTLDepthStencilDescriptor *d = [MTLDepthStencilDescriptor new];
    d.depthCompareFunction =
        index == 0 ? MTLCompareFunctionAlways : METAL_COMPARES[(index - 1) / 2];
    d.depthWriteEnabled = index != 0 && (index - 1) % 2 == 1;
    return [metal_g.device newDepthStencilStateWithDescriptor:d];
}

static bool metal_state_init(void) {
    metal_st = (metal_state){0};
    metal_st.blend = METAL_BLEND_INITIAL;
    metal_st.mask = METAL_CH_ALL;
    metal_st.compare = CLOVE_GFX_COMPARE_LESS;
    /* GL's viewport and scissor box start as the window, at the context's
     * creation: also the box a negative scissor keeps when none was set. */
    metal_st.viewport = (clove_gfx_rect){0, 0, metal_g.screen.width, metal_g.screen.height};
    metal_st.scissor = metal_st.viewport;
    metal_st.layouts[CLOVE_GFX_LAYOUT_2D] =
        metal_state_layout(MTLVertexFormatFloat2, offsetof(clove_gfx_vertex_2d, uv),
                           offsetof(clove_gfx_vertex_2d, color), sizeof(clove_gfx_vertex_2d));
    metal_st.layouts[CLOVE_GFX_LAYOUT_3D] =
        metal_state_layout(MTLVertexFormatFloat3, offsetof(clove_gfx_vertex_3d, uv),
                           offsetof(clove_gfx_vertex_3d, color), sizeof(clove_gfx_vertex_3d));
    bool ok = metal_st.layouts[CLOVE_GFX_LAYOUT_2D] && metal_st.layouts[CLOVE_GFX_LAYOUT_3D];
    for (int i = 0; ok && i < METAL_DEPTH_STATES; i++) {
        metal_st.depth_states[i] = metal_state_make_depth(i);
        ok = metal_st.depth_states[i] != nil;
    }
    if (!ok) {
        metal_log("the vertex layouts or depth-stencil states could not be made");
    }
    return ok;
}

static void metal_state_shutdown(void) { metal_st = (metal_state){0}; }

/* ---- pipelines and depth states ---------------------------------------------- */

static metal_pipeline_key metal_state_pipeline_key(clove_gfx_layout layout,
                                                   const metal_target_desc *target) {
    metal_pipeline_key key = {(uint8_t)layout, metal_st.blend, metal_st.mask, 0, 1, 0};
    if (target) {
        key.color_format = (uint8_t)target->color_format;
        key.samples = (uint8_t)(target->samples > 1 ? target->samples : 1);
        key.depth_format = (uint8_t)target->depth_format;
    }
    return key;
}

static MTLColorWriteMask metal_state_write_mask(uint8_t m) {
    return (m & METAL_CH_R ? MTLColorWriteMaskRed : 0) |
           (m & METAL_CH_G ? MTLColorWriteMaskGreen : 0) |
           (m & METAL_CH_B ? MTLColorWriteMaskBlue : 0) |
           (m & METAL_CH_A ? MTLColorWriteMaskAlpha : 0);
}

static MTLRenderPipelineDescriptor *metal_pipeline_descriptor(clove_gfx_shader *shader,
                                                              const metal_pipeline_key *key) {
    MTLRenderPipelineDescriptor *d = [MTLRenderPipelineDescriptor new];
    const metal_blend_factors *b = &METAL_BLENDS[key->blend % METAL_BLEND_STATES];
    MTLRenderPipelineColorAttachmentDescriptor *c = d.colorAttachments[0];
    if (!d || !c) {
        return nil;
    }
    d.vertexFunction = shader->vertex;
    d.fragmentFunction = shader->fragment;
    d.vertexDescriptor = key->layout <= CLOVE_GFX_LAYOUT_3D ? metal_st.layouts[key->layout] : nil;
    d.rasterSampleCount = key->samples;
    d.depthAttachmentPixelFormat = key->depth_format == METAL_DEPTH_FLOAT32
                                       ? MTLPixelFormatDepth32Float
                                       : MTLPixelFormatInvalid;
    c.pixelFormat = key->color_format == METAL_COLOR_BGRA8 ? MTLPixelFormatBGRA8Unorm
                                                           : MTLPixelFormatRGBA8Unorm;
    c.blendingEnabled = YES;
    c.sourceRGBBlendFactor = b->f[BF_SRC_RGB];
    c.destinationRGBBlendFactor = b->f[BF_DST_RGB];
    c.sourceAlphaBlendFactor = b->f[BF_SRC_A];
    c.destinationAlphaBlendFactor = b->f[BF_DST_A];
    c.rgbBlendOperation = b->op;
    c.alphaBlendOperation = b->op;
    c.writeMask = metal_state_write_mask(key->color_mask);
    return d;
}

static id<MTLRenderPipelineState> metal_pipeline_build(clove_gfx_shader *shader,
                                                       const metal_pipeline_key *key, char *err,
                                                       size_t errlen) {
    MTLRenderPipelineDescriptor *d = metal_pipeline_descriptor(shader, key);
    NSError *error = nil;
    id<MTLRenderPipelineState> state =
        d && metal_g.device ? [metal_g.device newRenderPipelineStateWithDescriptor:d error:&error]
                            : nil;
    const char *why = error ? error.localizedDescription.UTF8String : NULL;
    metal_g.stats.frame.pipelines_built++;
    if (!state) {
        snprintf(err, errlen, "%s", why ? why : "no pipeline descriptor");
        metal_log("a pipeline state could not be made (key %#x): %s", metal_pipeline_key_pack(key),
                  why ? why : "no pipeline descriptor");
    } else if (metal_debug()) {
        metal_log("pipeline built: key %#x", metal_pipeline_key_pack(key));
    }
    return state;
}

/* The cached state for key, else built (a failure's text into err) and
 * cached; past the cache's size it replaces the entry its key picks. */
static id<MTLRenderPipelineState> metal_pipeline_find(clove_gfx_shader *shader,
                                                      const metal_pipeline_key *key, char *err,
                                                      size_t errlen) {
    uint32_t packed = key ? metal_pipeline_key_pack(key) : 0;
    for (int i = 0; shader && key && i < shader->pipeline_count; i++) {
        if (shader->pipelines[i].key == packed) {
            return shader->pipelines[i].state;
        }
    }
    if (!shader || !key) {
        return nil;
    }
    int at = shader->pipeline_count < METAL_PIPELINES_PER_SHADER
                 ? shader->pipeline_count++
                 : (int)(packed % METAL_PIPELINES_PER_SHADER);
    shader->pipelines[at] =
        (metal_pipeline_entry){packed, metal_pipeline_build(shader, key, err, errlen)};
    return shader->pipelines[at].state;
}

static id<MTLRenderPipelineState> metal_pipeline_get(clove_gfx_shader *shader,
                                                     const metal_pipeline_key *key) {
    return metal_pipeline_find(shader, key, NULL, 0);
}

/* The pipeline key fields of the screen and of a canvas without depth. */
static void metal_pipeline_targets(metal_target_desc *screen, metal_target_desc *canvas) {
    *screen =
        (metal_target_desc){.color_format = METAL_COLOR_BGRA8,
                            .depth_format = METAL_DEPTH_FLOAT32,
                            .samples = metal_g.screen.samples > 1 ? metal_g.screen.samples : 1};
    *canvas = (metal_target_desc){.color_format = METAL_COLOR_RGBA8, .samples = 1};
}

/* Builds the state a new shader's first screen draw needs (initial blend,
 * full mask), at once: what GL's link step rejects fails here, with the
 * reason in err (section 8 then refuses the shader). */
static bool metal_pipeline_check(clove_gfx_shader *shader, char *err, size_t errlen) {
    metal_target_desc screen;
    metal_target_desc canvas;
    metal_pipeline_targets(&screen, &canvas);
    metal_pipeline_key key = metal_state_pipeline_key(
        shader->kind == CLOVE_GFX_SHADER_GLSL_330 ? CLOVE_GFX_LAYOUT_3D : CLOVE_GFX_LAYOUT_2D,
        &screen);
    key.blend = METAL_BLEND_INITIAL;
    key.color_mask = METAL_CH_ALL;
    return metal_pipeline_find(shader, &key, err, errlen) != nil;
}

static void metal_pipeline_prebuild(clove_gfx_shader *shader) {
    const char *env = getenv("CLOVE_METAL_PREBUILD");
    metal_target_desc targets[2];
    if (!shader || (env && env[0] == '0')) {
        return;
    }
    metal_pipeline_targets(&targets[0], &targets[1]);
    clove_gfx_layout layout =
        shader->kind == CLOVE_GFX_SHADER_GLSL_330 ? CLOVE_GFX_LAYOUT_3D : CLOVE_GFX_LAYOUT_2D;
    for (int t = 0; t < 2; t++) {
        metal_pipeline_key key = metal_state_pipeline_key(layout, &targets[t]);
        key.color_mask = METAL_CH_ALL;
        for (int blend = 0; blend < METAL_BLEND_STATES; blend++) {
            key.blend = (uint8_t)blend;
            if (!metal_pipeline_get(shader, &key)) {
                return; /* the others would fail the same way; logged once */
            }
        }
    }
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
    int index = 0;
    bool has_depth = target && target->depth_format != METAL_DEPTH_NONE;
    if (has_depth && test && compare >= CLOVE_GFX_COMPARE_NEVER &&
        compare <= CLOVE_GFX_COMPARE_ALWAYS) {
        index = 1 + (int)compare * 2 + (write ? 1 : 0);
    }
    return metal_st.depth_states[index];
}

static id<MTLDepthStencilState> metal_state_depth_state(const metal_target_desc *target) {
    return metal_depth_state_get(metal_st.depth_test, metal_st.depth_write, metal_st.compare,
                                 target);
}

/* ---- viewport and scissor ---------------------------------------------------- */

/* A box between top-left and GL space (docs 5.1, gl_flip_rect): its own inverse,
 * flipped with the screen's height on the screen, as it is on a canvas. */
static clove_gfx_rect metal_state_flip(clove_gfx_rect r, bool screen) {
    r.y = screen ? metal_g.screen.height - r.y - r.h : r.y;
    return r;
}

/* The scissor box clipped to the target (the whole target when the scissor
 * is off). False when it is empty. */
static bool metal_state_scissor_box(const metal_target_desc *t, MTLScissorRect *out) {
    const clove_gfx_rect s = metal_state_flip(metal_st.scissor, t->handle == CLOVE_GFX_SCREEN);
    bool on = metal_st.scissor_on;
    long long x0 = on && s.x > 0 ? s.x : 0;
    long long y0 = on && s.y > 0 ? s.y : 0;
    long long x1 = on && (long long)s.x + s.w < t->width ? (long long)s.x + s.w : t->width;
    long long y1 = on && (long long)s.y + s.h < t->height ? (long long)s.y + s.h : t->height;
    if (x1 <= x0 || y1 <= y0) {
        return false;
    }
    *out = (MTLScissorRect){(NSUInteger)x0, (NSUInteger)y0, (NSUInteger)(x1 - x0),
                            (NSUInteger)(y1 - y0)};
    return true;
}

static bool metal_state_apply(id<MTLRenderCommandEncoder> encoder) {
    const metal_target_desc *t = metal_current_target();
    MTLScissorRect box;
    if (!encoder || !t || !metal_state_scissor_box(t, &box)) {
        return false;
    }
    clove_gfx_rect v = metal_st.clearing
                           ? (clove_gfx_rect){0, 0, t->width, t->height}
                           : metal_state_flip(metal_st.viewport, t->handle == CLOVE_GFX_SCREEN);
    MTLViewport viewport = {v.x, v.y, v.w, v.h, 0.0, 1.0};
    if (v.w <= 0 || v.h <= 0) {
        return false;
    }
    if (!metal_st.applied || memcmp(&viewport, &metal_st.applied_viewport, sizeof viewport)) {
        [encoder setViewport:viewport];
        metal_st.applied_viewport = viewport;
    }
    if (!metal_st.applied || memcmp(&box, &metal_st.applied_scissor, sizeof box)) {
        [encoder setScissorRect:box];
        metal_st.applied_scissor = box;
    }
    metal_st.applied = true;
    return true;
}

static void metal_state_encoder_reset(void) { metal_st.applied = false; }

/* ---- clears ------------------------------------------------------------------ */

/* What of flags glClear would change on target t; no colour without rgba, as on GL. */
static uint32_t metal_clear_effective(uint32_t flags, const float rgba[4],
                                      const metal_target_desc *t) {
    flags &= CLOVE_GFX_CLEAR_COLOR | CLOVE_GFX_CLEAR_DEPTH;
    if (t->depth_format == METAL_DEPTH_NONE || !metal_st.depth_write) {
        flags &= ~(uint32_t)CLOVE_GFX_CLEAR_DEPTH;
    }
    if (metal_st.mask == 0 || !rgba) {
        flags &= ~(uint32_t)CLOVE_GFX_CLEAR_COLOR;
    }
    return flags;
}

/* Built-ins that pass the quad's clip-space x, y through and put clip z at
 * 2 * depth - 1 (the vertex function's fix-up makes that window depth). */
static void metal_clear_builtins(clove_gfx_builtins *b, float depth) {
    static const clove_gfx_builtins BASE = {
        .projection = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1},
        .view = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1},
        .model = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1},
        .texture_rect = {0, 0, 1, 1},
        .size = {1, 1},
        .color = {1, 1, 1, 1}};
    *b = BASE;
    b->projection[M_ZW] = 2.0f * depth - 1.0f;
}

/* The whole target in clip space, colour rgba, from stream_alloc. */
static clove_gfx_buffer *metal_clear_vertices(const float rgba[4], size_t *offset) {
    static const float CORNERS[METAL_CLEAR_VERTICES][2] = {{-1, 1}, {1, 1}, {-1, -1}, {1, -1}};
    clove_gfx_buffer *buffer = NULL;
    clove_gfx_vertex_2d *v =
        metal_api_stream_alloc(CLOVE_GFX_BUFFER_VERTEX,
                               sizeof(clove_gfx_vertex_2d) * METAL_CLEAR_VERTICES, &buffer, offset);
    if (!v) {
        return NULL;
    }
    for (int i = 0; i < METAL_CLEAR_VERTICES; i++) {
        v[i] = (clove_gfx_vertex_2d){{CORNERS[i][0], CORNERS[i][1]}, {0, 0}, {0, 0, 0, 0}};
        memcpy(v[i].color, rgba, sizeof v[i].color);
    }
    return buffer;
}

static void metal_clear_quad(uint32_t flags, const float rgba[4], float depth,
                             const metal_target_desc *t) {
    bool clear_depth = (flags & CLOVE_GFX_CLEAR_DEPTH) != 0;
    clove_gfx_draw draw = {0};
    clove_gfx_builtins builtins;
    draw.vertex_buffer = metal_clear_vertices(rgba, &draw.vertex_offset);
    if (!draw.vertex_buffer) {
        metal_log("a clear was dropped: no stream memory for its quad");
        return;
    }
    metal_clear_builtins(&builtins, depth);
    draw.primitive = CLOVE_GFX_TRIANGLE_STRIP;
    draw.layout = CLOVE_GFX_LAYOUT_2D;
    draw.count = METAL_CLEAR_VERTICES;
    draw.builtins = &builtins;
    metal_pipeline_key key = metal_state_pipeline_key(CLOVE_GFX_LAYOUT_2D, t);
    key.blend = CLOVE_GFX_BLEND_REPLACE;
    key.color_mask = flags & CLOVE_GFX_CLEAR_COLOR ? metal_st.mask : 0;
    metal_draw_override o = {
        metal_shader_internal(METAL_SHADER_CLEAR), &key,
        metal_depth_state_get(clear_depth, clear_depth, CLOVE_GFX_COMPARE_ALWAYS, t)};
    int draws = metal_g.stats.frame.draws;
    metal_st.clearing = true;
    metal_draw_encode(&draw, &o);
    metal_st.clearing = false;
    metal_g.stats.frame.clear_quads += metal_g.stats.frame.draws > draws;
}

/* ---- table: state and clears -------------------------------------------------- */

static void metal_api_clear(uint32_t flags, const float rgba[4], float depth) {
    @autoreleasepool {
        static const float NONE[4] = {0, 0, 0, 0}; /* the colour of a depth-only quad */
        MTLScissorRect box;
        const metal_target_desc *t = metal_frame_active() ? metal_current_target() : NULL;
        flags = t ? metal_clear_effective(flags, rgba, t) : 0;
        if (!flags || !metal_state_scissor_box(t, &box)) {
            return;
        }
        rgba = rgba ? rgba : NONE;
        depth = depth >= 0.0f ? (depth <= 1.0f ? depth : 1.0f) : depth < 0.0f ? 0.0f : 1.0f;
        bool whole = box.x == 0 && box.y == 0 && box.width == (NSUInteger)t->width &&
                     box.height == (NSUInteger)t->height;
        bool full_mask = !(flags & CLOVE_GFX_CLEAR_COLOR) || metal_st.mask == METAL_CH_ALL;
        if (!metal_pass_open() && whole && full_mask) {
            metal_pass_set_pending_clear(flags, rgba, depth);
            metal_g.stats.frame.clear_loads++;
            return;
        }
        metal_clear_quad(flags, rgba, depth, t);
    }
}

/* A negative width or height keeps the viewport set before, as GL refuses
 * it (backend.h); NULL too, as GL's backend ignores it. */
static void metal_api_viewport(const clove_gfx_rect *rect) {
    if (rect && rect->w >= 0 && rect->h >= 0) {
        metal_st.viewport = metal_state_flip(*rect, metal_g.frame.target == CLOVE_GFX_SCREEN);
    }
}

/* A negative width or height keeps the box set before and still turns the
 * scissor on, as GL refuses the box and master's glEnable runs anyway
 * (backend.h). */
static void metal_api_scissor(const clove_gfx_rect *rect) {
    metal_st.scissor_on = rect != NULL;
    if (rect && rect->w >= 0 && rect->h >= 0) {
        metal_st.scissor = metal_state_flip(*rect, metal_g.frame.target == CLOVE_GFX_SCREEN);
    }
}

static void metal_api_blend(clove_gfx_blend mode) {
    bool known = mode >= CLOVE_GFX_BLEND_ADDITIVE && mode <= CLOVE_GFX_BLEND_SCREEN;
    metal_st.blend = known ? (uint8_t)mode : CLOVE_GFX_BLEND_REPLACE;
}

static void metal_api_color_mask(bool r, bool g, bool b, bool a) {
    metal_st.mask = (uint8_t)((r ? METAL_CH_R : 0) | (g ? METAL_CH_G : 0) | (b ? METAL_CH_B : 0) |
                              (a ? METAL_CH_A : 0));
}

static void metal_api_depth(bool test, bool write, clove_gfx_compare compare) {
    if (compare < CLOVE_GFX_COMPARE_NEVER || compare > CLOVE_GFX_COMPARE_ALWAYS) {
        return;
    }
    metal_st.depth_test = test;
    metal_st.depth_write = write;
    metal_st.compare = compare;
}

/* ==== END SECTION 7 =========================================================================== */

/* ==== SECTION 8: shaders and uniforms (worker C) ============================================== */

/* The Metal backend's shaders: translation through shaderxc, MSL libraries,
 * reflection, the user block, sampler slots, the internal shaders
 * (docs/GRAPHICS_BACKEND.md 5.5, 5.10, 11).
 *
 * shader_new: shaderxc with section 1's argument table, MSL 2.1,
 * fixupClipSpace (the one depth conversion, docs 5.3) and pointSize (5.5);
 * then the first pipeline is built at once, so a shader GL would not link is
 * refused (LINK_ERROR), and a user block over 64 KB (UNSUPPORTED); the logs
 * are metal_shader_logs'. Caches, round-robin:
 * translations by an FNV-1a hash of (kind, platform, sources, main sampler),
 * keeping their MSL; MTLLibrary objects by a hash of the MSL (~150 ms each
 * when cold). Reflection, sorted by strcmp: uniforms (elements = arraySize or
 * 1, user-block offset, slot -1; CloveBuiltins members BUILTIN, offset -1;
 * structs flattened) and samplers (offset -1, their slot; BUILTIN only
 * LOVE_2D's `tex`; OTHER and slot -1 unless a plain sampler2D). A bool
 * in a block is a uint in SPIR-V, so UINT reports as BOOL (GL's reflection
 * has no uint either). gl_FragCoord is not emulated (docs 5.10).
 *
 * shader_uniform writes 4-byte words (floats, int32 as CLove packs them: no
 * round trip through float) into the CPU copy along the reflected strides;
 * dirty only when a byte changed. As GL: a count above 1 on a non-array
 * writes nothing, on an array the values past its end are ignored.
 *
 * Internal shaders (never freed by the API): CLEAR (LOVE_2D, effect returns
 * color; prebuilt REPLACE, full mask and 0, on the screen and canvases with
 * and without depth) and PRESENT (GLSL 3.30 over LAYOUT_2D: vPos in clip
 * space, vUV passed through, `screen` at slot 0; prebuilt for the drawable).
 * Init also puts the default LOVE_2D shader into both caches.
 */

/* Cache sizes; bytes of a value in a block (a float or an int32), the most
 * rows or columns of a uniform, and the room for a translation's message. */
enum { METAL_XC_CACHE = 64, METAL_LIBRARY_CACHE = 128 };
enum { METAL_WORD = 4, METAL_VECTOR_MAX = 4, METAL_SHADER_ERROR = 4096 };
/* The largest user block (docs 5.10: the Simulator's constant buffers); a
 * cube's faces; the stand-ins' formats: depth, then by shaderxc_BaseType. */
enum { METAL_USER_BLOCK_MAX = 65536, METAL_CUBE_FACES = 6 };
enum { METAL_DUMMY_DEPTH, METAL_DUMMY_FORMATS = SHADERXC_UINT + 1 };

/* FNV-1a, 64 bits. */
#define METAL_FNV_BASIS 0xcbf29ce484222325ull
#define METAL_FNV_PRIME 0x100000001b3ull

/* A cached translation (malloc'd, without SPIR-V) or library. */
typedef struct {
    uint64_t hash;
    shaderxc_Result *xc;
    __strong id<MTLLibrary> library;
} metal_cache_entry;

typedef struct {
    bool up; /* shaderxc_init succeeded */
    clove_gfx_shader *current;
    clove_gfx_shader *internal[METAL_SHADER_INTERNAL_COUNT];
    clove_gfx_shader *live; /* every shader not freed yet, through ->next */
    metal_cache_entry xc[METAL_XC_CACHE];
    int xc_next;
    metal_cache_entry libraries[METAL_LIBRARY_CACHE];
    int library_next;
    __strong id<MTLTexture> dummies[(MTLTextureType3D + 1) * METAL_DUMMY_FORMATS];
    __strong id<MTLSamplerState> dummy_sampler; /* nearest, clamped, compares with NEVER */
} metal_shader_state;

static metal_shader_state metal_sh;

static const char METAL_CLEAR_EFFECT[] =
    "vec4 effect(vec4 color, Image tex, vec2 uv, vec2 screen) { return color; }\n";
static const char METAL_PRESENT_VERTEX[] =
    "#version 330 core\nlayout(location = 0) in vec2 vPos;\nlayout(location = 1) in vec2 vUV;\n"
    "out vec2 fUV;\nvoid main() { fUV = vUV; gl_Position = vec4(vPos, 0.0, 1.0); }\n";
static const char METAL_PRESENT_FRAGMENT[] =
    "#version 330 core\nuniform sampler2D screen;\nin vec2 fUV;\nout vec4 FragColor;\n"
    "void main() { FragColor = texture(screen, fUV); }\n";

static uint64_t metal_fnv(uint64_t h, const void *data, size_t n) {
    const uint8_t *p = data;
    for (size_t i = 0; i < n; i++) {
        h = (h ^ p[i]) * METAL_FNV_PRIME;
    }
    return h;
}

/* A string with its length first, so NULL and "" hash apart. */
static uint64_t metal_fnv_string(uint64_t h, const char *s) {
    uint64_t length = s ? (uint64_t)strlen(s) : UINT64_MAX;
    h = metal_fnv(h, &length, sizeof length);
    return s ? metal_fnv(h, s, (size_t)length) : h;
}

static uint64_t metal_xc_hash(const clove_gfx_shader_desc *desc) {
    uint32_t head[2] = {(uint32_t)desc->kind, (uint32_t)metal_g.features.platform};
    uint64_t h = metal_fnv(METAL_FNV_BASIS, head, sizeof head);
    h = metal_fnv_string(h, desc->vertex);
    h = metal_fnv_string(h, desc->fragment);
    return metal_fnv_string(h, desc->main_sampler);
}

static void metal_xc_drop(metal_cache_entry *e) {
    if (e->xc) {
        shaderxc_free(e->xc);
        free(e->xc);
    }
    *e = (metal_cache_entry){0, NULL, nil};
}

static shaderxc_Status metal_xc_run(const clove_gfx_shader_desc *desc, shaderxc_Result *out,
                                    char *err, size_t errlen) {
    shaderxc_Options o = {.platform = metal_g.features.platform,
                          .builtinBuffer = METAL_BUFFER_BUILTINS,
                          .userBuffer = METAL_BUFFER_USER,
                          .textureBase = METAL_TEXTURE_BASE,
                          .mainSampler = desc->main_sampler,
                          .fixupClipSpace = true,
                          .pointSize = true,
                          .maxUserBlockSize = METAL_USER_BLOCK_MAX};
    if (desc->kind == CLOVE_GFX_SHADER_LOVE_2D) {
        return shaderxc_translateLove(desc->vertex, desc->fragment, &o, out, err, errlen);
    }
    if (!desc->vertex || !desc->fragment) {
        snprintf(err, errlen, "a GLSL 3.30 shader needs both of its sources");
        return SHADERXC_LINK_ERROR;
    }
    return shaderxc_translate(desc->vertex, desc->fragment, &o, out, err, errlen);
}

/* The translation of desc, from the cache or translated now (and cached).
 * NULL on failure, with *status and err set. Valid until the next call. */
static const shaderxc_Result *metal_xc_get(const clove_gfx_shader_desc *desc,
                                           shaderxc_Status *status, char *err, size_t errlen) {
    uint64_t hash = metal_xc_hash(desc);
    for (int i = 0; i < METAL_XC_CACHE; i++) {
        if (metal_sh.xc[i].xc && metal_sh.xc[i].hash == hash) {
            return metal_sh.xc[i].xc;
        }
    }
    shaderxc_Result *xc = calloc(1, sizeof *xc);
    *status = xc ? metal_xc_run(desc, xc, err, errlen) : SHADERXC_LINK_ERROR;
    if (*status != SHADERXC_OK) {
        free(xc);
        return NULL;
    }
    metal_g.stats.shaders_translated++;
    for (int s = 0; s < SHADERXC_STAGES; s++) {
        free(xc->spirv[s]);
        xc->spirv[s] = NULL;
    }
    metal_cache_entry *e = &metal_sh.xc[metal_sh.xc_next];
    metal_sh.xc_next = (metal_sh.xc_next + 1) % METAL_XC_CACHE;
    metal_xc_drop(e);
    *e = (metal_cache_entry){hash, xc, nil};
    return xc;
}

static id<MTLLibrary> metal_library_get(const char *msl, char *err, size_t errlen) {
    uint64_t hash = metal_fnv_string(METAL_FNV_BASIS, msl);
    for (int i = 0; i < METAL_LIBRARY_CACHE; i++) {
        if (metal_sh.libraries[i].library && metal_sh.libraries[i].hash == hash) {
            return metal_sh.libraries[i].library;
        }
    }
    NSString *source = msl ? [NSString stringWithUTF8String:msl] : nil;
    NSError *error = nil;
    id<MTLLibrary> library = nil;
    if (source && metal_g.device) {
        library = [metal_g.device newLibraryWithSource:source options:nil error:&error];
    }
    metal_g.stats.libraries_compiled++;
    if (!library) {
        snprintf(err, errlen, "MSL: %s",
                 error ? error.localizedDescription.UTF8String : "no source or device");
        return nil;
    }
    metal_sh.libraries[metal_sh.library_next] = (metal_cache_entry){hash, NULL, library};
    metal_sh.library_next = (metal_sh.library_next + 1) % METAL_LIBRARY_CACHE;
    return library;
}

static void metal_shader_destroy(void *object) {
    clove_gfx_shader *shader = object;
    if (!shader) {
        return;
    }
    metal_pipeline_release(shader);
    shader->vertex = nil;
    shader->fragment = nil;
    shader->user_upload.buffer = nil;
    shaderxc_free(&shader->xc);
    free(shader->uniforms);
    free(shader->user_block);
    free(shader);
}

static bool metal_shader_functions(clove_gfx_shader *shader, const shaderxc_Result *xc, char *err,
                                   size_t errlen) {
    for (int s = 0; s < SHADERXC_STAGES; s++) {
        id<MTLLibrary> library = metal_library_get(xc->msl[s], err, errlen);
        NSString *name = [NSString stringWithUTF8String:xc->entry[s]];
        id<MTLFunction> function = library && name ? [library newFunctionWithName:name] : nil;
        if (!function) {
            if (library) {
                snprintf(err, errlen, "MSL: no entry point %s", xc->entry[s]);
            }
            return false;
        }
        *(s == SHADERXC_VERTEX ? &shader->vertex : &shader->fragment) = function;
    }
    return true;
}

static clove_gfx_uniform_type metal_uniform_type(const shaderxc_Uniform *u) {
    int rows = u->components >= 1 && u->components <= METAL_VECTOR_MAX ? u->components : 1;
    if (u->columns > 1) { /* mat2..mat4; a non-square matrix has no CLove type */
        return u->columns <= METAL_VECTOR_MAX && u->columns == rows
                   ? (clove_gfx_uniform_type)(CLOVE_GFX_UNIFORM_MAT2 + u->columns - 2)
                   : CLOVE_GFX_UNIFORM_OTHER;
    }
    clove_gfx_uniform_type base = u->baseType == SHADERXC_FLOAT ? CLOVE_GFX_UNIFORM_FLOAT
                                  : u->baseType == SHADERXC_INT ? CLOVE_GFX_UNIFORM_INT
                                                                : CLOVE_GFX_UNIFORM_BOOL;
    return (clove_gfx_uniform_type)(base + rows - 1);
}

static int metal_uniform_compare(const void *a, const void *b) {
    return strcmp(((const clove_gfx_uniform *)a)->name, ((const clove_gfx_uniform *)b)->name);
}

/* The reflection list: names point into shader->xc, so it lives as long as
 * the shader does. */
static bool metal_shader_reflect(clove_gfx_shader *shader) {
    const shaderxc_Result *xc = &shader->xc;
    int count = xc->uniformCount + xc->textureCount;
    shader->uniforms = calloc((size_t)(count > 0 ? count : 1), sizeof *shader->uniforms);
    if (!shader->uniforms) {
        return false;
    }
    for (int i = 0; i < xc->uniformCount; i++) {
        const shaderxc_Uniform *u = &xc->uniforms[i];
        uint32_t flags = u->builtin ? CLOVE_GFX_UNIFORM_BUILTIN : 0;
        int elements = u->arraySize > 0 ? u->arraySize : 1;
        int offset = u->builtin ? -1 : u->offset;
        /* Bytes between elements and between columns: 0 unless an array or
         * a matrix, and 0 for a built-in (backend.h). */
        int array_stride = !u->builtin && u->arraySize > 0 ? u->arrayStride : 0;
        int matrix_stride = !u->builtin && u->columns > 1 ? u->matrixStride : 0;
        shader->uniforms[i] =
            (clove_gfx_uniform){u->name,      metal_uniform_type(u), elements, offset,
                                array_stride, matrix_stride,         -1,       flags};
    }
    for (int i = 0; i < xc->textureCount; i++) {
        const shaderxc_Texture *t = &xc->textures[i];
        bool builtin = shader->kind == CLOVE_GFX_SHADER_LOVE_2D && t->slot == 0;
        uint32_t flags = builtin ? CLOVE_GFX_UNIFORM_BUILTIN : 0;
        clove_gfx_uniform_type type =
            t->slot >= 0 ? CLOVE_GFX_UNIFORM_SAMPLER_2D : CLOVE_GFX_UNIFORM_OTHER; /* no slot */
        shader->uniforms[xc->uniformCount + i] =
            (clove_gfx_uniform){t->name, type, 1, -1, 0, 0, t->slot, flags};
    }
    qsort(shader->uniforms, (size_t)count, sizeof *shader->uniforms, metal_uniform_compare);
    shader->uniform_count = count;
    return true;
}

/* The user block's CPU copy and the sampler slots. */
static bool metal_shader_storage(clove_gfx_shader *shader, char *err, size_t errlen) {
    for (int i = 0; i < shader->xc.textureCount; i++) {
        const shaderxc_Texture *t = &shader->xc.textures[i];
        int at = t->mslTexture - METAL_TEXTURE_BASE; /* the slot of a sampler2D, past them else */
        if (at < 0 || at >= CLOVE_GFX_MAX_TEXTURE_SLOTS) {
            snprintf(err, errlen, "too many samplers (%s)", t->name);
            return false;
        }
        shader->slot_count = t->slot + 1 > shader->slot_count ? t->slot + 1 : shader->slot_count;
    }
    if (shader->xc.userBlockSize <= 0) {
        return true;
    }
    shader->user_block_size =
        (int)metal_align_up((size_t)shader->xc.userBlockSize, METAL_UNIFORM_ROUNDING);
    shader->user_block = calloc(1, (size_t)shader->user_block_size);
    shader->user_dirty = true;
    if (!shader->user_block) {
        snprintf(err, errlen, "out of memory for the uniform block");
    }
    return shader->user_block != NULL;
}

/* shaderxc_Status to clove_gfx_shader_status (the same order today). */
static clove_gfx_shader_status metal_shader_status(shaderxc_Status status) {
    static const clove_gfx_shader_status MAP[] = {
        [SHADERXC_OK] = CLOVE_GFX_SHADER_OK,
        [SHADERXC_VERTEX_ERROR] = CLOVE_GFX_SHADER_VERTEX_ERROR,
        [SHADERXC_FRAGMENT_ERROR] = CLOVE_GFX_SHADER_FRAGMENT_ERROR,
        [SHADERXC_LINK_ERROR] = CLOVE_GFX_SHADER_LINK_ERROR,
        [SHADERXC_UNSUPPORTED] = CLOVE_GFX_SHADER_UNSUPPORTED};
    return status <= SHADERXC_UNSUPPORTED ? MAP[status] : CLOVE_GFX_SHADER_LINK_ERROR;
}

/* Translates, compiles and reflects desc; no pipelines. NULL on failure,
 * with *status and err set. */
static clove_gfx_shader *metal_shader_make(const clove_gfx_shader_desc *desc,
                                           clove_gfx_shader_status *status, char *err,
                                           size_t errlen) {
    shaderxc_Status xs = SHADERXC_LINK_ERROR;
    const shaderxc_Result *xc = metal_sh.up && desc ? metal_xc_get(desc, &xs, err, errlen) : NULL;
    clove_gfx_shader *shader = xc ? calloc(1, sizeof *shader) : NULL;
    *status = metal_shader_status(xs);
    if (!shader) {
        if (xc || !err[0]) {
            snprintf(err, errlen, "%s",
                     !desc         ? "no shader description"
                     : metal_sh.up ? "out of memory"
                                   : "the backend is not running");
            *status = CLOVE_GFX_SHADER_LINK_ERROR;
        }
        return NULL;
    }
    shader->epoch = metal_epoch;
    shader->kind = desc->kind;
    shader->xc = *xc;
    memset(shader->xc.msl, 0, sizeof shader->xc.msl); /* the cache owns the strings */
    memset(shader->xc.warnings, 0, sizeof shader->xc.warnings);
    bool ok = metal_shader_functions(shader, xc, err, errlen) && metal_shader_reflect(shader) &&
              metal_shader_storage(shader, err, errlen);
    if (!ok) {
        *status = CLOVE_GFX_SHADER_LINK_ERROR;
        metal_shader_destroy(shader);
        return NULL;
    }
    shader->uses_fragcoord = xc->usesFragCoord;
    if (shader->uses_fragcoord && metal_debug()) {
        metal_log("a shader reads gl_FragCoord: its y counts from the top (not emulated)");
    }
    shader->next = metal_sh.live;
    metal_sh.live = shader;
    return shader;
}

static void metal_shader_unlink(const clove_gfx_shader *shader) {
    for (clove_gfx_shader **p = &metal_sh.live; *p; p = &(*p)->next) {
        if (*p == shader) {
            *p = shader->next;
            return;
        }
    }
}

/* ---- module ---------------------------------------------------------------- */

/* The clear quads' pipelines: REPLACE, full mask and mask 0, on the screen,
 * a canvas and a canvas with depth. */
static void metal_shaders_prebuild_clear(clove_gfx_shader *clear) {
    enum { SCREEN, CANVAS, DEEP_CANVAS, TARGETS };
    metal_target_desc targets[TARGETS];
    metal_pipeline_targets(&targets[SCREEN], &targets[CANVAS]);
    targets[DEEP_CANVAS] = targets[CANVAS];
    targets[DEEP_CANVAS].depth_format = METAL_DEPTH_FLOAT32;
    for (int t = 0; t < TARGETS; t++) {
        metal_pipeline_key key = metal_state_pipeline_key(CLOVE_GFX_LAYOUT_2D, &targets[t]);
        key.blend = CLOVE_GFX_BLEND_REPLACE;
        key.color_mask = METAL_CH_ALL;
        metal_pipeline_get(clear, &key);
        key.color_mask = 0;
        metal_pipeline_get(clear, &key);
    }
}

static bool metal_shaders_make_internal(char *err, size_t errlen) {
    const clove_gfx_shader_desc descs[METAL_SHADER_INTERNAL_COUNT] = {
        [METAL_SHADER_CLEAR] = {CLOVE_GFX_SHADER_LOVE_2D, NULL, METAL_CLEAR_EFFECT, NULL},
        [METAL_SHADER_PRESENT] = {CLOVE_GFX_SHADER_GLSL_330, METAL_PRESENT_VERTEX,
                                  METAL_PRESENT_FRAGMENT, "screen"}};
    clove_gfx_shader_status status;
    for (int i = 0; i < METAL_SHADER_INTERNAL_COUNT; i++) {
        metal_sh.internal[i] = metal_shader_make(&descs[i], &status, err, errlen);
        if (!metal_sh.internal[i]) {
            return false;
        }
    }
    metal_shaders_prebuild_clear(metal_sh.internal[METAL_SHADER_CLEAR]);
    metal_pipeline_key present = {
        CLOVE_GFX_LAYOUT_2D, CLOVE_GFX_BLEND_REPLACE, METAL_CH_ALL, METAL_COLOR_BGRA8, 1,
        METAL_DEPTH_NONE};
    return metal_pipeline_get(metal_sh.internal[METAL_SHADER_PRESENT], &present) != nil;
}

static bool metal_shaders_init(void) {
    char err[METAL_SHADER_ERROR] = "";
    const clove_gfx_shader_desc fallback = {CLOVE_GFX_SHADER_LOVE_2D, NULL, NULL, NULL};
    shaderxc_Status status;
    metal_sh = (metal_shader_state){0};
    metal_sh.up = shaderxc_init();
    metal_sh.dummy_sampler =
        [metal_g.device newSamplerStateWithDescriptor:[MTLSamplerDescriptor new]];
    const shaderxc_Result *xc = metal_sh.up && metal_shaders_make_internal(err, sizeof err)
                                    ? metal_xc_get(&fallback, &status, err, sizeof err)
                                    : NULL; /* the default shader, warmed into both caches */
    if (!xc || !metal_library_get(xc->msl[SHADERXC_VERTEX], err, sizeof err) ||
        !metal_library_get(xc->msl[SHADERXC_FRAGMENT], err, sizeof err)) {
        metal_log("the shaders could not start: %s", err[0] ? err : "translator or pipeline");
        return false;
    }
    return true;
}

/* Destroys only the backend's own shaders (section 1's ownership rule): a
 * game shader stays the game's, and its shader_free after shutdown destroys
 * it at once (metal_defer_destroy), once. */
static void metal_shaders_shutdown(void) {
    for (int i = 0; i < METAL_SHADER_INTERNAL_COUNT; i++) {
        metal_shader_destroy(metal_sh.internal[i]);
    }
    metal_draw_on_new_encoder(); /* the draw filter drops its Metal objects */
    for (int i = 0; i < METAL_XC_CACHE; i++) {
        metal_xc_drop(&metal_sh.xc[i]);
    }
    if (metal_sh.up) {
        shaderxc_shutdown();
    }
    metal_sh = (metal_shader_state){0};
}

static clove_gfx_shader *metal_shader_internal(metal_internal_shader which) {
    return which >= 0 && which < METAL_SHADER_INTERNAL_COUNT ? metal_sh.internal[which] : NULL;
}

static clove_gfx_shader *metal_shader_current(void) { return metal_sh.current; }

/* Black (0, 0, 0, 1) as GL's incomplete texture, in the format the MSL
 * samples (an integer sampler's alpha is 1). A shadow sampler's is a depth
 * texture never written: the sampler compares with NEVER, so it reads 0, as
 * GL's incomplete one. Made on first use, kept until shutdown. */
static id<MTLTexture> metal_shader_dummy(const shaderxc_Texture *t,
                                         __strong id<MTLSamplerState> *sampler) {
    static const MTLTextureType TYPES[SHADERXC_DIMS][2] = {
        [SHADERXC_DIM_1D] = {MTLTextureType1D, MTLTextureType1DArray},
        [SHADERXC_DIM_2D] = {MTLTextureType2D, MTLTextureType2DArray},
        [SHADERXC_DIM_3D] = {MTLTextureType3D, MTLTextureType3D},
        [SHADERXC_DIM_CUBE] = {MTLTextureTypeCube, MTLTextureTypeCubeArray},
        [SHADERXC_DIM_RECT] = {MTLTextureType2D, MTLTextureType2DArray},
        [SHADERXC_DIM_BUFFER] = {MTLTextureType2D, MTLTextureType2D}}; /* MSL 2.1: a texture2d */
    static const MTLPixelFormat FORMATS[METAL_DUMMY_FORMATS] = {
        MTLPixelFormatDepth32Float, [SHADERXC_FLOAT] = MTLPixelFormatRGBA8Unorm,
        [SHADERXC_INT] = MTLPixelFormatRGBA8Sint, [SHADERXC_UINT] = MTLPixelFormatRGBA8Uint};
    int format = t->depth ? METAL_DUMMY_DEPTH : (int)t->sampledType % METAL_DUMMY_FORMATS;
    MTLTextureType type = TYPES[t->dimension % SHADERXC_DIMS][t->arrayed];
    __strong id<MTLTexture> *out = &metal_sh.dummies[type * METAL_DUMMY_FORMATS + format];
    if (!*out && metal_g.device) {
        MTLTextureDescriptor *d = [MTLTextureDescriptor new];
        const uint8_t px[] = {0, 0, 0, format == SHADERXC_FLOAT ? UINT8_MAX : 1}; /* black */
        const MTLRegion r = MTLRegionMake3D(0, 0, 0, 1, 1, 1);
        const NSUInteger n = sizeof px;
        bool cube = type == MTLTextureTypeCube || type == MTLTextureTypeCubeArray;
        d.textureType = type;
        d.pixelFormat = FORMATS[format];
        d.storageMode = format == METAL_DUMMY_DEPTH ? MTLStorageModePrivate : d.storageMode;
        *out = [metal_g.device newTextureWithDescriptor:d];
        for (NSUInteger s = 0; format && s < (cube ? METAL_CUBE_FACES : 1); s++) {
            [*out replaceRegion:r mipmapLevel:0 slice:s withBytes:px bytesPerRow:n bytesPerImage:n];
        }
        if (!*out) {
            metal_log("sampler %s: no stand-in texture; its draws are skipped", t->name);
        }
    }
    *sampler = metal_sh.dummy_sampler;
    return *out;
}

static bool metal_shader_user_binding(clove_gfx_shader *shader, metal_binding *out) {
    *out = (metal_binding){nil, 0};
    if (!shader || !shader->user_block) {
        return false;
    }
    if (shader->user_dirty || !shader->user_upload.buffer ||
        shader->user_upload.serial != metal_frame_serial()) {
        metal_region region;
        if (!metal_ring_alloc((size_t)shader->user_block_size, CLOVE_GFX_RING_ALIGNMENT, &region) ||
            !region.cpu) {
            metal_log("a draw was dropped: no ring memory for its uniforms");
            return false;
        }
        memcpy(region.cpu, shader->user_block, (size_t)shader->user_block_size);
        shader->user_upload = region;
        shader->user_dirty = false;
    }
    out->buffer = shader->user_upload.buffer;
    out->offset = shader->user_upload.offset;
    return true;
}

static void metal_shader_forget_texture(const clove_gfx_texture *texture) {
    for (clove_gfx_shader *s = metal_sh.live; s && texture; s = s->next) {
        for (int i = 0; i < CLOVE_GFX_MAX_TEXTURE_SLOTS; i++) {
            if (s->slots[i] == texture) {
                s->slots[i] = NULL;
            }
        }
    }
}

/* ---- table: shaders ---------------------------------------------------------- */

/* The three logs (docs 5.10): on success (xc: the cached translation) each
 * stage's warnings and an empty program log, as GL's; on failure err in the
 * log of the step that failed: a stage's compile error in its own, the rest
 * (linking, refusals, Metal's compiler, the pipeline) in the program log. */
static void metal_shader_logs(clove_gfx_shader_result *result, const shaderxc_Result *xc,
                              clove_gfx_shader_status status, const char *err) {
    const char *logs[SHADERXC_STAGES + 1] = {NULL, NULL, err[0] ? err : NULL}; /* + program */
    if (status == CLOVE_GFX_SHADER_VERTEX_ERROR || status == CLOVE_GFX_SHADER_FRAGMENT_ERROR) {
        logs[status == CLOVE_GFX_SHADER_VERTEX_ERROR ? SHADERXC_VERTEX : SHADERXC_FRAGMENT] =
            logs[SHADERXC_STAGES];
        logs[SHADERXC_STAGES] = NULL;
    }
    for (int s = 0; xc && s <= SHADERXC_STAGES; s++) {
        logs[s] = s < SHADERXC_STAGES && xc->warnings[s] ? xc->warnings[s] : "";
    }
    result->status = xc ? CLOVE_GFX_SHADER_OK : status;
    result->vertex_log = logs[SHADERXC_VERTEX] ? strdup(logs[SHADERXC_VERTEX]) : NULL;
    result->fragment_log = logs[SHADERXC_FRAGMENT] ? strdup(logs[SHADERXC_FRAGMENT]) : NULL;
    result->program_log = logs[SHADERXC_STAGES] ? strdup(logs[SHADERXC_STAGES]) : NULL;
}

static clove_gfx_shader *metal_api_shader_new(const clove_gfx_shader_desc *desc,
                                              clove_gfx_reflection *reflection,
                                              clove_gfx_shader_result *result) {
    @autoreleasepool {
        char err[METAL_SHADER_ERROR] = "";
        clove_gfx_shader_status status = CLOVE_GFX_SHADER_LINK_ERROR;
        clove_gfx_shader *shader = metal_shader_make(desc, &status, err, sizeof err);
        if (shader && !metal_pipeline_check(shader, err, sizeof err)) {
            metal_shader_unlink(shader); /* GL's link step would refuse it */
            metal_shader_destroy(shader);
            shader = NULL;
            status = CLOVE_GFX_SHADER_LINK_ERROR;
        }
        metal_pipeline_prebuild(shader);
        if (reflection) {
            *reflection = shader ? (clove_gfx_reflection){shader->uniform_count, shader->uniforms,
                                                          shader->user_block_size}
                                 : (clove_gfx_reflection){0, NULL, 0};
        }
        if (result) { /* a hit in the translation cache, which keeps the warnings */
            shaderxc_Status xs;
            metal_shader_logs(result, shader ? metal_xc_get(desc, &xs, err, sizeof err) : NULL,
                              status, err);
        }
        return shader;
    }
}

static void metal_api_shader_free(clove_gfx_shader *shader) {
    @autoreleasepool {
        if (!shader || shader == metal_sh.internal[METAL_SHADER_CLEAR] ||
            shader == metal_sh.internal[METAL_SHADER_PRESENT]) {
            return;
        }
        metal_sh.current = metal_sh.current == shader ? NULL : metal_sh.current;
        metal_draw_forget_shader(shader);
        metal_shader_unlink(shader);
        if (!metal_owned(shader->epoch)) {
            metal_shader_destroy(shader); /* after shutdown or of an earlier init() */
            return;
        }
        metal_defer_destroy(metal_shader_destroy, shader, shader->last_used);
    }
}

static void metal_api_shader_use(clove_gfx_shader *shader) { metal_sh.current = shader; }

/* The shaderxc uniform behind reflection entry `index`: its name points into
 * shader->xc.uniforms (metal_shader_reflect), which gives the position. NULL
 * for a sampler or a bad index. */
static const shaderxc_Uniform *metal_uniform_source(const clove_gfx_shader *shader, int index) {
    if (index < 0 || index >= shader->uniform_count) {
        return NULL;
    }
    uintptr_t name = (uintptr_t)shader->uniforms[index].name;
    uintptr_t first = (uintptr_t)&shader->xc.uniforms[0];
    uintptr_t end = (uintptr_t)&shader->xc.uniforms[shader->xc.uniformCount];
    if (name < first || name >= end) {
        return NULL;
    }
    return &shader->xc.uniforms[(name - first) / sizeof(shaderxc_Uniform)];
}

static void metal_api_shader_uniform(clove_gfx_shader *shader, int index, int first, int count,
                                     const void *data) {
    const shaderxc_Uniform *u =
        shader && data && metal_owned(shader->epoch) ? metal_uniform_source(shader, index) : NULL;
    static bool logged;
    if (!u || u->builtin || !shader->user_block || count <= 0 || first < 0 ||
        metal_uniform_type(u) == CLOVE_GFX_UNIFORM_OTHER) {
        return; /* OTHER: accepted, nothing happens (backend.h) */
    }
    if (u->arraySize == 0 && (count > 1 || first > 0)) { /* GL: INVALID_OPERATION, nothing */
        if (!logged) {
            metal_log("shader_uniform: count %d from %d on %s, not an array: not set", count, first,
                      u->name);
        }
        logged = true;
        return;
    }
    int elements = u->arraySize > 0 ? u->arraySize : 1;
    if (first >= elements) {
        return; /* "name[n]" past the end: GL's location -1 */
    }
    int columns = u->columns > 0 ? u->columns : 1;
    int rows = u->components > 0 ? u->components : 1;
    int column_stride = u->matrixStride > 0 ? u->matrixStride : rows * METAL_WORD;
    int element_stride = u->arrayStride > 0 ? u->arrayStride : column_stride * columns;
    const uint8_t *src = data;
    count = count < elements - first ? count : elements - first; /* past the end: dropped */
    for (int e = first; e < first + count; e++) {
        for (int c = 0; c < columns; c++) {
            for (int r = 0; r < rows; r++, src += METAL_WORD) {
                long at = (long)u->offset + (long)e * element_stride + (long)c * column_stride +
                          (long)r * METAL_WORD;
                if (at < 0 || at + METAL_WORD > shader->user_block_size) {
                    return;
                }
                if (memcmp(shader->user_block + at, src, METAL_WORD) != 0) {
                    memcpy(shader->user_block + at, src, METAL_WORD);
                    shader->user_dirty = true;
                }
            }
        }
    }
}

static void metal_api_shader_texture(clove_gfx_shader *shader, int slot,
                                     clove_gfx_texture *texture) {
    if (shader && slot > 0 && slot < CLOVE_GFX_MAX_TEXTURE_SLOTS && metal_owned(shader->epoch) &&
        (!texture || metal_owned(texture->epoch))) {
        shader->slots[slot] = texture;
    }
}

/* ==== END SECTION 8 =========================================================================== */

/* ==== SECTION 9: draw (worker C) ============================================================== */

/* The Metal backend's draw: one path for the game's draws and the clears'
 * quads. Worker C (docs/GRAPHICS_BACKEND.md 5.4, 5.5, 5.10;
 * metal-plan.md).
 *
 * metal_draw_encode(draw, override):
 *   1. Inside an active frame, with a shader (override's, else the current
 *      one; none: logged once, skipped), a vertex buffer, count > 0, known
 *      primitive, layout and index type, built-ins for a LOVE_2D shader; a
 *      non-indexed draw's vertices inside the buffer (else logged once).
 *   2. Pipeline: metal_pipeline_get(shader, override key or
 *      metal_state_pipeline_key(draw->layout, target)); nil: skipped.
 *   3. encoder = metal_pass_render(); nil: skipped.
 *   4. Viewport and scissor: metal_state_apply(); false (empty scissor or
 *      viewport): skipped. A clear's quad gets the whole target as viewport
 *      from section 7, which draws it.
 *   5. Depth state: override's, else metal_state_depth_state(target).
 *   6. Vertices: metal_buffer_binding() at [[buffer(0)]], offset +
 *      draw->vertex_offset (setVertexBufferOffset when only the offset
 *      changed).
 *   7. Built-ins (a shader with CloveBuiltins): 240 bytes with setVertexBytes
 *      and setFragmentBytes at [[buffer(1)]], skipped when the encoder already
 *      has the same bytes.
 *   8. User block: metal_shader_user_binding() at [[buffer(2)]], both stages.
 *   9. Textures: slot 0 draw->texture (NULL: white), slots 1.. the shader's
 *      (unset or cleared: white too, docs 5.14); the bound canvas's
 *      own texture: white, logged once
 *      (Metal forbids sampling an attachment; GL leaves it undefined).
 *      metal_texture_binding() per slot (it marks the texture used); a
 *      sampler without one gets metal_shader_dummy()'s stand-in of its type.
 *  10. Primitive: POINTS, LINES, LINE_STRIP, TRIANGLES, TRIANGLE_STRIP map
 *      one to one; line_width is ignored (macOS draws 1 pixel, iOS gets wide
 *      lines as triangles from shared code, docs 5.12).
 *  11. Indexed: metal_buffer_binding(index buffer), the range checked
 *      against the MTLBuffer; an offset that is not a multiple of 4 (Metal's
 *      rule; shared code keeps 4, coordinator answer 12) is copied into a ring
 *      region first. drawIndexedPrimitives; else drawPrimitives(first, count).
 *      Mark the shader used (last_used), count the draw.
 * Redundant-state filter: the last pipeline, depth state, vertex buffer and
 * offset, built-in bytes, user block region and per-slot texture and sampler
 * set on this encoder; metal_draw_on_new_encoder() clears it.
 */

/* What the open encoder was last given. */
typedef struct {
    __strong id<MTLRenderPipelineState> pipeline;
    __strong id<MTLDepthStencilState> depth;
    __strong id<MTLBuffer> vertices;
    size_t vertex_offset;
    __strong id<MTLBuffer> user;
    size_t user_offset;
    bool has_builtins;
    clove_gfx_builtins builtins;
    __strong id<MTLTexture> textures[CLOVE_GFX_MAX_TEXTURE_SLOTS];
    __strong id<MTLSamplerState> samplers[CLOVE_GFX_MAX_TEXTURE_SLOTS];
} metal_draw_filter;

static metal_draw_filter metal_dr;

static const MTLPrimitiveType METAL_PRIMITIVES[] = {
    [CLOVE_GFX_POINTS] = MTLPrimitiveTypePoint,
    [CLOVE_GFX_LINES] = MTLPrimitiveTypeLine,
    [CLOVE_GFX_LINE_STRIP] = MTLPrimitiveTypeLineStrip,
    [CLOVE_GFX_TRIANGLES] = MTLPrimitiveTypeTriangle,
    [CLOVE_GFX_TRIANGLE_STRIP] = MTLPrimitiveTypeTriangleStrip,
};

/* Index sizes in bytes, and the offset alignment Metal wants. */
enum { METAL_INDEX16 = 2, METAL_INDEX32 = 4, METAL_INDEX_ALIGN = 4 };

/* Logs msg the first time only. */
static void metal_draw_once(bool *logged, const char *msg) {
    if (!*logged) {
        *logged = true;
        metal_log("%s", msg);
    }
}

static void metal_draw_on_new_encoder(void) {
    metal_dr = (metal_draw_filter){.pipeline = nil};
    metal_state_encoder_reset();
}

/* The filter keeps no shader, only Metal objects; the shader's pipeline may
 * be among them, so the next draw sets its own. */
static void metal_draw_forget_shader(const clove_gfx_shader *shader) {
    (void)shader;
    metal_dr.pipeline = nil;
}

/* The shader a draw uses, or NULL when the draw must be skipped (logged). */
static clove_gfx_shader *metal_draw_shader(const clove_gfx_draw *draw,
                                           const metal_draw_override *override) {
    static bool no_shader;
    static bool bad_draw;
    clove_gfx_shader *shader = override ? override->shader : metal_shader_current();
    if (!shader) {
        metal_draw_once(&no_shader, "draws without a shader are skipped");
        return NULL;
    }
    bool ok = draw->primitive >= CLOVE_GFX_POINTS && draw->primitive <= CLOVE_GFX_TRIANGLE_STRIP &&
              draw->layout >= CLOVE_GFX_LAYOUT_2D && draw->layout <= CLOVE_GFX_LAYOUT_3D &&
              draw->index_type >= CLOVE_GFX_INDEX_NONE && draw->index_type <= CLOVE_GFX_INDEX_U32 &&
              (draw->index_type == CLOVE_GFX_INDEX_NONE || draw->index_buffer) &&
              (shader->xc.builtinBlockSize == 0 || draw->builtins) && metal_owned(shader->epoch) &&
              metal_owned(draw->vertex_buffer->epoch) &&
              (!draw->index_buffer || metal_owned(draw->index_buffer->epoch)) &&
              (!draw->texture || metal_owned(draw->texture->epoch));
    if (!ok) {
        metal_draw_once(&bad_draw, "draws with a bad primitive, layout or index type, a LOVE_2D "
                                   "shader without built-ins, or objects of an earlier init(), "
                                   "are skipped");
    }
    return ok ? shader : NULL;
}

static void metal_draw_pipeline(id<MTLRenderCommandEncoder> enc,
                                id<MTLRenderPipelineState> pipeline,
                                id<MTLDepthStencilState> depth) {
    if (pipeline != metal_dr.pipeline) {
        [enc setRenderPipelineState:pipeline];
        metal_dr.pipeline = pipeline;
    }
    if (depth && depth != metal_dr.depth) {
        [enc setDepthStencilState:depth];
        metal_dr.depth = depth;
    }
}

/* Binds the vertices; a non-indexed draw must lie inside its buffer. */
static bool metal_draw_vertices(id<MTLRenderCommandEncoder> enc, const clove_gfx_draw *draw) {
    static bool out_of_range;
    size_t size = draw->vertex_buffer->size;
    size_t stride = draw->layout == CLOVE_GFX_LAYOUT_3D ? sizeof(clove_gfx_vertex_3d)
                                                        : sizeof(clove_gfx_vertex_2d);
    size_t need = ((size_t)draw->first + draw->count) * stride;
    bool fits = draw->vertex_offset < size &&
                (draw->index_type != CLOVE_GFX_INDEX_NONE || need <= size - draw->vertex_offset);
    metal_binding b;
    if (!fits || !metal_buffer_binding(draw->vertex_buffer, &b) || !b.buffer ||
        b.offset + draw->vertex_offset >= b.buffer.length) {
        metal_draw_once(&out_of_range, "draws reading past the end of their vertex buffer are "
                                       "skipped");
        return false;
    }
    size_t offset = b.offset + draw->vertex_offset;
    if (b.buffer != metal_dr.vertices) {
        [enc setVertexBuffer:b.buffer offset:offset atIndex:METAL_BUFFER_VERTICES];
        metal_dr.vertices = b.buffer;
    } else if (offset != metal_dr.vertex_offset) {
        [enc setVertexBufferOffset:offset atIndex:METAL_BUFFER_VERTICES];
    }
    metal_dr.vertex_offset = offset;
    return true;
}

static bool metal_draw_uniforms(id<MTLRenderCommandEncoder> enc, const clove_gfx_draw *draw,
                                clove_gfx_shader *shader) {
    metal_binding user;
    if (shader->xc.builtinBlockSize > 0 &&
        (!metal_dr.has_builtins ||
         memcmp(&metal_dr.builtins, draw->builtins, sizeof metal_dr.builtins) != 0)) {
        [enc setVertexBytes:draw->builtins
                     length:sizeof *draw->builtins
                    atIndex:METAL_BUFFER_BUILTINS];
        [enc setFragmentBytes:draw->builtins
                       length:sizeof *draw->builtins
                      atIndex:METAL_BUFFER_BUILTINS];
        metal_dr.builtins = *draw->builtins;
        metal_dr.has_builtins = true;
    }
    if (!shader->user_block) {
        return true;
    }
    if (!metal_shader_user_binding(shader, &user)) {
        return false;
    }
    if (user.buffer != metal_dr.user) {
        [enc setVertexBuffer:user.buffer offset:user.offset atIndex:METAL_BUFFER_USER];
        [enc setFragmentBuffer:user.buffer offset:user.offset atIndex:METAL_BUFFER_USER];
        metal_dr.user = user.buffer;
    } else if (user.offset != metal_dr.user_offset) {
        [enc setVertexBufferOffset:user.offset atIndex:METAL_BUFFER_USER];
        [enc setFragmentBufferOffset:user.offset atIndex:METAL_BUFFER_USER];
    }
    metal_dr.user_offset = user.offset;
    return true;
}

/* [[texture(at)]] and [[sampler(at)]], unless the encoder has them. */
static void metal_draw_bind(id<MTLRenderCommandEncoder> enc, int at, id<MTLTexture> mtl,
                            id<MTLSamplerState> sampler) {
    if (mtl != metal_dr.textures[at]) {
        [enc setFragmentTexture:mtl atIndex:(NSUInteger)(METAL_TEXTURE_BASE + at)];
        metal_dr.textures[at] = mtl;
    }
    if (sampler != metal_dr.samplers[at]) {
        [enc setFragmentSamplerState:sampler atIndex:(NSUInteger)(METAL_TEXTURE_BASE + at)];
        metal_dr.samplers[at] = sampler;
    }
}

static bool metal_draw_textures(id<MTLRenderCommandEncoder> enc, const clove_gfx_draw *draw,
                                clove_gfx_shader *shader, const metal_target_desc *target) {
    static bool feedback;
    for (int slot = 0; slot < shader->slot_count; slot++) {
        clove_gfx_texture *texture = slot == 0 ? draw->texture : shader->slots[slot];
        id<MTLTexture> mtl = nil;
        id<MTLSamplerState> sampler = nil;
        if (texture && texture == target->texture) {
            metal_draw_once(&feedback, "a draw samples the canvas it draws into: it samples "
                                       "white instead");
            texture = metal_white_texture();
        }
        metal_texture_binding(texture, &mtl, &sampler); /* NULL, slot 0 or an extra: white */
        if (!mtl || !sampler) {
            return false;
        }
        metal_draw_bind(enc, slot, mtl, sampler);
    }
    for (int i = 0; i < shader->xc.textureCount; i++) { /* no slot: a stand-in of its type */
        const shaderxc_Texture *t = &shader->xc.textures[i];
        id<MTLSamplerState> sampler = nil;
        id<MTLTexture> mtl = t->slot < 0 ? metal_shader_dummy(t, &sampler) : nil;
        if (mtl && sampler) {
            metal_draw_bind(enc, t->mslTexture - METAL_TEXTURE_BASE, mtl, sampler);
        } else if (t->slot < 0) {
            return false;
        }
    }
    return true;
}

/* The index buffer and offset to draw from: as bound, or copied into the
 * ring when the offset is not a multiple of 4. */
static bool metal_draw_indices(const clove_gfx_draw *draw, metal_binding *out) {
    static bool out_of_range;
    size_t size = draw->index_type == CLOVE_GFX_INDEX_U16 ? METAL_INDEX16 : METAL_INDEX32;
    size_t bytes = (size_t)draw->count * size;
    if (!metal_buffer_binding(draw->index_buffer, out) || !out->buffer) {
        return false;
    }
    size_t offset = out->offset + draw->index_offset;
    if (offset > out->buffer.length || bytes > out->buffer.length - offset) {
        metal_draw_once(&out_of_range, "indexed draws past the end of their buffer are skipped");
        return false;
    }
    out->offset = offset;
    if (offset % METAL_INDEX_ALIGN == 0) {
        return true;
    }
    metal_region copy;
    const uint8_t *src = out->buffer.contents;
    if (!src || !metal_ring_alloc(bytes, METAL_INDEX_ALIGN, &copy) || !copy.cpu) {
        return false;
    }
    memcpy(copy.cpu, src + offset, bytes);
    out->buffer = copy.buffer;
    out->offset = copy.offset;
    return true;
}

static bool metal_draw_issue(id<MTLRenderCommandEncoder> enc, const clove_gfx_draw *draw) {
    MTLPrimitiveType type = METAL_PRIMITIVES[draw->primitive];
    metal_binding indices;
    if (draw->index_type == CLOVE_GFX_INDEX_NONE) {
        [enc drawPrimitives:type vertexStart:draw->first vertexCount:draw->count];
        return true;
    }
    if (!metal_draw_indices(draw, &indices)) {
        return false;
    }
    [enc drawIndexedPrimitives:type
                    indexCount:draw->count
                     indexType:draw->index_type == CLOVE_GFX_INDEX_U16 ? MTLIndexTypeUInt16
                                                                       : MTLIndexTypeUInt32
                   indexBuffer:indices.buffer
             indexBufferOffset:indices.offset];
    return true;
}

static void metal_draw_encode(const clove_gfx_draw *draw, const metal_draw_override *override) {
    clove_gfx_shader *shader =
        draw && metal_frame_active() && draw->vertex_buffer && draw->count > 0
            ? metal_draw_shader(draw, override)
            : NULL;
    const metal_target_desc *target = shader ? metal_current_target() : NULL;
    if (!target) {
        return;
    }
    metal_pipeline_key key =
        override && override->key ? *override->key : metal_state_pipeline_key(draw->layout, target);
    id<MTLRenderPipelineState> pipeline = metal_pipeline_get(shader, &key);
    id<MTLRenderCommandEncoder> enc = pipeline ? metal_pass_render() : nil;
    if (!enc || !metal_state_apply(enc)) {
        return;
    }
    metal_draw_pipeline(enc, pipeline,
                        override ? override->depth_state : metal_state_depth_state(target));
    if (!metal_draw_vertices(enc, draw) || !metal_draw_uniforms(enc, draw, shader) ||
        !metal_draw_textures(enc, draw, shader, target) || !metal_draw_issue(enc, draw)) {
        return;
    }
    shader->last_used = metal_frame_serial();
    metal_g.stats.frame.draws++;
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
    .finish = metal_api_finish,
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
