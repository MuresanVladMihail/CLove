/*
#   clove
#
#   Copyright (C) 2026 Muresan Vlad
#
#   This project is free software; you can redistribute it and/or modify it
#   under the terms of the MIT license. See LICENSE.md for details.
*/

/* The harness of tests/gfx_cases (harness.h): checks, drawing helpers,
 * pixels, and gt_main(), which runs every case against the backend a
 * driver hands it.
 *
 * Every case gets its own init() and shutdown(). The run prints one line per
 * case and ends with the backend's ok_word when every case that ran passed
 * (and none is still a TODO); otherwise its fail_word and exit status 1. A
 * case that needs a trait the backend lacks is skipped. If the backend does
 * not start at all, the run stops there: every case would fail the same
 * way. The driver's run.sh sets the environment (dummy audio; for Metal its
 * debug layer, for GL Xvfb in Docker).
 */
#include "harness.h"

#include <SDL3/SDL.h>

#if defined(__APPLE__)
#include <TargetConditionals.h>
#endif

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "../../src/include/stb_image_write.h"

/* Vertices of a quad drawn as a triangle strip, and its corners in order. */
enum { GT_QUAD = 4 };
static const float UNIT_QUAD[GT_QUAD][2] = {{0, 0}, {1.0f, 0}, {0, 1.0f}, {1.0f, 1.0f}};

/* Sizes of text buffers. */
enum { GT_LINE = 256, GT_PATH = 1024 };

/* textureRect: offset in [0] and [1], scale in these two. */
enum { RECT_SCALE_X = 2, RECT_SCALE_Y = 3 };

/* The alpha channel's index. */
enum { CHANNEL_A = 3 };

/* ---- checks ----------------------------------------------------------------- */

const gt_backend *gt_backend_in_use;

static bool verbose(void) {
    const char *v = getenv("GFX_TEST_VERBOSE");
    return v && v[0] == '1';
}

bool gt_has(uint32_t trait) { return (gt_backend_in_use->traits & trait) == trait; }

bool gt_windowless(void) { return gt_has(GT_TRAIT_WINDOWLESS); }

uint32_t gt_hidden_flags(void) {
    const char *v = getenv("GFX_TEST_OFFSCREEN");
    const char *shown = getenv("GFX_TEST_SHOWN");
    bool offscreen = v && strcmp(v, "1") == 0;
    if (shown && strcmp(shown, "1") == 0) {
        return 0;
    }
    return CLOVE_GFX_WINDOW_HIDDEN | (offscreen ? CLOVE_GFX_WINDOW_OFFSCREEN : 0u);
}

int64_t gt_stat(const char *name) {
    return gt_backend_in_use->stat ? gt_backend_in_use->stat(name) : -1;
}

bool gt_todo(gfx_test *t, const char *intent) {
    t->todo = true;
    printf("  TODO %s (%s): %s\n", t->test->name, t->test->owner, intent);
    return false;
}

bool gt_check(gfx_test *t, bool ok, const char *what) {
    if (!ok) {
        t->checks_failed++;
    }
    if (!ok || verbose()) {
        printf("  %s %s\n", ok ? "ok  " : "FAIL", what);
    }
    return ok;
}

bool gt_check_counter(gfx_test *t, bool ok, const char *what) {
    if (gt_backend_in_use->stat) {
        return gt_check(t, ok, what);
    }
    if (verbose()) {
        printf("  skip %s (no counters)\n", what);
    }
    return true;
}

static bool log_set(const char *log) { return log && log[0]; }

const char *gt_result_log(const clove_gfx_shader_result *result, const char *none) {
    if (log_set(result->program_log)) {
        return result->program_log;
    }
    if (log_set(result->fragment_log)) {
        return result->fragment_log;
    }
    return log_set(result->vertex_log) ? result->vertex_log : none;
}

void gt_result_free(clove_gfx_shader_result *result) {
    free(result->vertex_log);
    free(result->fragment_log);
    free(result->program_log);
    result->vertex_log = NULL;
    result->fragment_log = NULL;
    result->program_log = NULL;
}

/* ---- drawing helpers --------------------------------------------------------- */

static const char PLAIN_EFFECT[] =
    "vec4 effect(vec4 color, Image texture, vec2 texture_coords, vec2 screen_cords ) {\n"
    "  return color;\n"
    "}\n";

static clove_gfx_shader *make_shader(gfx_test *t, const char *fragment,
                                     const clove_gfx_reflection **out) {
    static clove_gfx_reflection reflections[2];
    clove_gfx_reflection *reflection = &reflections[fragment ? 0 : 1];
    clove_gfx_shader_desc desc = {CLOVE_GFX_SHADER_LOVE_2D, NULL, fragment, NULL};
    clove_gfx_shader_result result = {CLOVE_GFX_SHADER_OK, NULL, NULL, NULL};
    clove_gfx_shader *shader = t->gfx->shader_new(&desc, reflection, &result);
    if (!shader) {
        printf("  shader_new failed (%d): %s\n", (int)result.status,
               gt_result_log(&result, "(no log)"));
    }
    gt_result_free(&result);
    *out = reflection;
    return shader;
}

bool gt_shaders(gfx_test *t) {
    t->plain = make_shader(t, PLAIN_EFFECT, &t->plain_reflection);
    t->image = make_shader(t, NULL, &t->image_reflection);
    return gt_check(t, t->plain && t->image, "the plain and default shaders compile");
}

void gt_bind(gfx_test *t, clove_gfx_target *target, int w, int h) {
    clove_gfx_rect all = {0, 0, w, h};
    t->gfx->set_target(target);
    t->gfx->viewport(&all);
    t->gfx->scissor(NULL);
    t->target = target;
    t->target_w = w;
    t->target_h = h;
}

/* ortho(0, w, h, 0, near, far), column-major, as CMath builds it. */
static void ortho(float m[GT_MAT4], float w, float h) {
    const float n = CLOVE_GFX_2D_Z_NEAR;
    const float f = CLOVE_GFX_2D_Z_FAR;
    enum { X = 0, Y = 5, Z = 10, TX = 12, TY = 13, TZ = 14, W = 15 };
    memset(m, 0, sizeof(float[GT_MAT4]));
    m[X] = 2.0f / w;
    m[Y] = -2.0f / h;
    m[Z] = 2.0f / (f - n); /* CMath: -2 / (near - far) */
    m[TX] = -1.0f;
    m[TY] = 1.0f;
    m[TZ] = -(f + n) / (f - n);
    m[W] = 1.0f;
}

static void identity(float m[GT_MAT4]) {
    enum { STRIDE = 5, SIZE = 4 };
    memset(m, 0, sizeof(float[GT_MAT4]));
    for (int i = 0; i < SIZE; i++) {
        m[i * STRIDE] = 1.0f;
    }
}

void gt_builtins(const gfx_test *t, clove_gfx_builtins *b) {
    float projection[GT_MAT4];
    memset(b, 0, sizeof *b);
    ortho(projection, (float)t->target_w, (float)t->target_h);
    t->gfx->device_projection(projection, t->target, b->projection);
    identity(b->view);
    identity(b->model);
    b->texture_rect[RECT_SCALE_X] = 1.0f;
    b->texture_rect[RECT_SCALE_Y] = 1.0f;
    b->size[0] = 1.0f;
    b->size[1] = 1.0f;
    for (int i = 0; i < GT_RGBA; i++) {
        b->color[i] = 1.0f;
    }
}

static void draw_stream(gfx_test *t, clove_gfx_primitive primitive, const clove_gfx_vertex_2d *v,
                        int count, clove_gfx_texture *texture, const clove_gfx_builtins *b) {
    clove_gfx_buffer *buffer = NULL;
    size_t offset = 0;
    size_t bytes = sizeof(clove_gfx_vertex_2d) * (size_t)count;
    void *memory = t->gfx->stream_alloc(CLOVE_GFX_BUFFER_VERTEX, bytes, &buffer, &offset);
    if (!gt_check(t, memory != NULL, "stream_alloc returns memory")) {
        return;
    }
    memcpy(memory, v, bytes);
    clove_gfx_draw draw = {0};
    draw.primitive = primitive;
    draw.layout = CLOVE_GFX_LAYOUT_2D;
    draw.vertex_buffer = buffer;
    draw.vertex_offset = offset;
    draw.index_type = CLOVE_GFX_INDEX_NONE;
    draw.count = (uint32_t)count;
    draw.texture = texture;
    draw.builtins = b;
    draw.line_width = 1.0f;
    t->gfx->draw(&draw);
}

/* The quad (x, y, w, h) with uv 0..1 and one colour, in strip order. */
static void quad(clove_gfx_vertex_2d v[GT_QUAD], float x, float y, float w, float h,
                 const float rgba[GT_RGBA]) {
    for (int i = 0; i < GT_QUAD; i++) {
        v[i].pos[0] = x + UNIT_QUAD[i][0] * w;
        v[i].pos[1] = y + UNIT_QUAD[i][1] * h;
        v[i].uv[0] = UNIT_QUAD[i][0];
        v[i].uv[1] = UNIT_QUAD[i][1];
        memcpy(v[i].color, rgba, sizeof v[i].color);
    }
}

void gt_rect(gfx_test *t, float x, float y, float w, float h, const float rgba[GT_RGBA]) {
    clove_gfx_vertex_2d v[GT_QUAD];
    clove_gfx_builtins b;
    quad(v, x, y, w, h, rgba);
    gt_builtins(t, &b);
    t->gfx->shader_use(t->plain);
    draw_stream(t, CLOVE_GFX_TRIANGLE_STRIP, v, GT_QUAD, NULL, &b);
}

void gt_image(gfx_test *t, clove_gfx_shader *shader, clove_gfx_texture *texture, float x, float y,
              float w, float h) {
    static const float white[GT_RGBA] = {1.0f, 1.0f, 1.0f, 1.0f};
    clove_gfx_vertex_2d v[GT_QUAD];
    clove_gfx_builtins b;
    enum { TX = 12, TY = 13 };
    quad(v, 0, 0, 1.0f, 1.0f, white);
    gt_builtins(t, &b);
    b.model[TX] = x;
    b.model[TY] = y;
    b.size[0] = w;
    b.size[1] = h;
    t->gfx->shader_use(shader ? shader : t->image);
    draw_stream(t, CLOVE_GFX_TRIANGLE_STRIP, v, GT_QUAD, texture, &b);
}

void gt_vertices(gfx_test *t, clove_gfx_primitive primitive, const clove_gfx_vertex_2d *vertices,
                 int count) {
    clove_gfx_builtins b;
    gt_builtins(t, &b);
    t->gfx->shader_use(t->plain);
    draw_stream(t, primitive, vertices, count, NULL, &b);
}

/* ---- pixels ------------------------------------------------------------------ */

bool gt_read(gfx_test *t, clove_gfx_target *target, int w, int h) {
    size_t bytes = (size_t)w * (size_t)h * GT_RGBA;
    unsigned char *pixels = realloc(t->pixels, bytes);
    if (!gt_check(t, pixels != NULL, "memory for the readback")) {
        return false;
    }
    t->pixels = pixels;
    t->pixels_w = w;
    t->pixels_h = h;
    memset(pixels, 0, bytes);
    clove_gfx_rect all = {0, 0, w, h};
    return gt_check(t, t->gfx->read_pixels(target, &all, pixels), "read_pixels succeeds");
}

bool gt_expect(gfx_test *t, int x, int y, const unsigned char rgba[GT_RGBA], int tolerance,
               const char *what) {
    char line[GT_LINE];
    if (!t->pixels || x < 0 || y < 0 || x >= t->pixels_w || y >= t->pixels_h) {
        return gt_check(t, false, what);
    }
    const unsigned char *p = t->pixels + ((size_t)y * (size_t)t->pixels_w + (size_t)x) * GT_RGBA;
    bool ok = true;
    for (int i = 0; i < GT_RGBA; i++) {
        ok = ok && abs((int)p[i] - (int)rgba[i]) <= tolerance;
    }
    snprintf(line, sizeof line, "%s at (%d, %d): got %d %d %d %d, want %d %d %d %d", what, x, y,
             p[0], p[1], p[2], p[CHANNEL_A], rgba[0], rgba[1], rgba[2], rgba[CHANNEL_A]);
    return gt_check(t, ok, line);
}

void gt_png(gfx_test *t, const char *suffix) {
    char path[GT_PATH];
    if (!t->pixels || !t->out_dir) {
        return;
    }
    snprintf(path, sizeof path, "%s/%s%s%s.png", t->out_dir, t->test->name, suffix ? "_" : "",
             suffix ? suffix : "");
    if (!stbi_write_png(path, t->pixels_w, t->pixels_h, GT_RGBA, t->pixels,
                        t->pixels_w * GT_RGBA)) {
        printf("  could not write %s\n", path);
    }
}

void gt_bytes(const float rgba[GT_RGBA], unsigned char out[GT_RGBA]) {
    const float scale = 255.0f;
    const float half = 0.5f;
    for (int i = 0; i < GT_RGBA; i++) {
        float c = rgba[i] < 0 ? 0 : rgba[i] > 1.0f ? 1.0f : rgba[i];
        out[i] = (unsigned char)(c * scale + half);
    }
}

/* ---- the run ---------------------------------------------------------------- */

typedef struct {
    const char *out_dir;
    bool list;
    int names;
    char **name;
    int passed;
    int failed;
    int todo;
    int skipped;
    bool started_once;
    bool stop;
} gt_run;

static bool selected(const gt_run *run, const gt_case *c) {
    if (run->names == 0) {
        return true;
    }
    for (int i = 0; i < run->names; i++) {
        if (strcmp(run->name[i], c->name) == 0) {
            return true;
        }
    }
    return false;
}

/* The window flags of the platform, as master asks them: on iOS the window
 * is the device's whole screen at its pixel density (graphics.c's
 * FULLSCREEN | BORDERLESS | HIGH_PIXEL_DENSITY); elsewhere none. */
static uint32_t platform_flags(void) {
#if defined(__APPLE__) && TARGET_OS_IPHONE
    return CLOVE_GFX_WINDOW_FULLSCREEN | CLOVE_GFX_WINDOW_BORDERLESS |
           CLOVE_GFX_WINDOW_HIGH_DENSITY;
#else
    return 0;
#endif
}

/* A window bigger than the cases' screen (iOS: the device's) is used
 * through GT_WIDTH x GT_HEIGHT pixels of it: resize() gives the backend that
 * size, which its flips and its offscreen screen follow. False (printed)
 * for a window smaller than that. */
static bool fit_screen(gfx_test *t, SDL_Window *window) {
    int w = 0;
    int h = 0;
    if (!window || !SDL_GetWindowSizeInPixels(window, &w, &h) ||
        (w == GT_WIDTH && h == GT_HEIGHT)) {
        return true;
    }
    if (w < GT_WIDTH || h < GT_HEIGHT) {
        printf("  the window is %dx%d pixels, smaller than the cases' %dx%d\n", w, h, GT_WIDTH,
               GT_HEIGHT);
        return false;
    }
    t->gfx->resize(GT_WIDTH, GT_HEIGHT, GT_WIDTH, GT_HEIGHT);
    return true;
}

static bool start(gfx_test *t, const gt_case *c, gt_run *run) {
    clove_gfx_init_desc desc = {
        "gfx_test", GT_WIDTH, GT_HEIGHT, gt_hidden_flags() | platform_flags(), c->msaa, 0};
    SDL_Window *window = NULL;
    memset(t, 0, sizeof *t);
    t->test = c;
    t->gfx = gt_backend_in_use->gfx;
    t->out_dir = run->out_dir;
    t->width = GT_WIDTH;
    t->height = GT_HEIGHT;
    if (!t->gfx->init(&desc, &window)) {
        printf("FAIL %s: the %s backend did not start (init returned false)\n", c->name,
               gt_backend_in_use->name);
        run->failed++;
        run->stop = !run->started_once;
        return false;
    }
    run->started_once = true;
    if (!fit_screen(t, window)) {
        t->gfx->shutdown();
        printf("FAIL %s\n", c->name);
        run->failed++;
        return false;
    }
    return true;
}

static void finish(gfx_test *t, bool ok, gt_run *run) {
    if (t->plain) {
        t->gfx->shader_free(t->plain);
    }
    if (t->image) {
        t->gfx->shader_free(t->image);
    }
    t->gfx->shutdown();
    free(t->pixels);
    ok = ok && t->checks_failed == 0 && !t->todo;
    const char *word = t->todo ? "TODO" : ok ? "ok  " : "FAIL";
    printf("%s %s (%s)\n", word, t->test->name, t->test->owner);
    run->todo += t->todo;
    run->passed += ok;
    run->failed += !ok && !t->todo;
}

static void run_list(gt_run *run, const gt_case *cases, int count) {
    for (int i = 0; i < count && !run->stop; i++) {
        gfx_test t;
        if (run->list) {
            printf("%-28s %s\n", cases[i].name, cases[i].owner);
            continue;
        }
        if (!selected(run, &cases[i])) {
            continue;
        }
        if (!gt_has(cases[i].needs)) {
            printf("skip %s (%s): a trait this backend does not have\n", cases[i].name,
                   cases[i].owner);
            run->skipped++;
            continue;
        }
        if (!start(&t, &cases[i], run)) {
            continue;
        }
        finish(&t, cases[i].run(&t), run);
    }
}

static bool parse(gt_run *run, int argc, char **argv) {
    memset(run, 0, sizeof *run);
    run->out_dir = ".";
    run->name = argv + 1;
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--out") == 0 && i + 1 < argc) {
            run->out_dir = argv[++i];
        } else if (strcmp(argv[i], "--list") == 0) {
            run->list = true;
        } else if (argv[i][0] == '-') {
            printf("usage: %s [--out DIR] [--list] [name ...]\n", argv[0]);
            return false;
        } else {
            run->name[run->names++] = argv[i];
        }
    }
    return true;
}

static bool start_sdl(void) {
    /* No window may ever appear: SDL starts as a background app, and its
     * video only when the backend needs a window for its context or when
     * asked (the hidden-window path); audio is the dummy. */
    const char *video = getenv("GFX_TEST_VIDEO");
    bool want_video = !gt_windowless() || (video && video[0] == '1');
    SDL_SetHint(SDL_HINT_MAC_BACKGROUND_APP, "1");
    SDL_SetHint(SDL_HINT_AUDIO_DRIVER, "dummy");
    if (!SDL_Init(want_video ? SDL_INIT_VIDEO : 0)) {
        printf("SDL_Init failed: %s\n", SDL_GetError());
        return false;
    }
    return true;
}

int gt_main(int argc, char **argv, const gt_backend *backend) {
    gt_run run;
    gt_backend_in_use = backend;
    if (!parse(&run, argc, argv) || !start_sdl()) {
        return 1;
    }
    run_list(&run, gt_cases_frame, gt_cases_frame_count);
    run_list(&run, gt_cases_resources, gt_cases_resources_count);
    run_list(&run, gt_cases_draw, gt_cases_draw_count);
    run_list(&run, gt_cases_spike, gt_cases_spike_count);
    SDL_Quit();
    if (run.list) {
        return 0;
    }
    printf("%d passed, %d failed, %d TODO, %d skipped%s\n", run.passed, run.failed, run.todo,
           run.skipped, run.stop ? " (stopped: the backend never started)" : "");
    bool ok = run.failed == 0 && run.todo == 0 && run.passed > 0;
    printf("%s\n", ok ? backend->ok_word : backend->fail_word);
    return ok ? 0 : 1;
}
