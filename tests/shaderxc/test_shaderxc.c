/*
#   clove
#
#   Copyright (C) 2016-2026 Muresan Vlad
#
#   This project is free software; you can redistribute it and/or modify it
#   under the terms of the MIT license. See LICENSE.md for details.
*/

/*
 * The shader translator's test (docs/GRAPHICS_BACKEND.md 5.10 and 11): the
 * engine's own shaders and the kinds of user shaders games write, through
 * glslang and SPIRV-Cross to MSL. It checks the reflection and the Metal
 * argument table the backend relies on, the errors a game must see, and, on
 * a Mac with Metal, that every MSL it produces compiles. No window, no GPU
 * needed off Apple.
 *
 * Prints SHADERXC_TEST_OK and exits 0 when everything passes.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "shaderxc.h"
#include "metal_compile.h"

/* The spec's Metal argument table. */
enum { BUILTIN_BUFFER = 1, USER_BUFFER = 2 };

enum {
    ERR_LEN = 4096,
    LABEL_LEN = 256,
    MAT4_BYTES = 64,
    VEC4_BYTES = 16,
    VEC3 = 3,
    MAT4_COLUMNS = 4,
    SKY_SIZE = 4,
    TEXTURE_RECT_AT = 192,
    SIZE_AT = 208,
    COLOR_AT = 224,
    /* The Metal backend's user-block limit, and a vec4[4097] just past it. */
    BLOCK_LIMIT = 65536,
    BLOCK_PAST = 65552
};

static int failures;
static int metalChecked;

static void check(int ok, char const *what) {
    printf("%s %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok) {
        failures++;
    }
}

static shaderxc_Options options(void) {
    shaderxc_Options o;
    memset(&o, 0, sizeof o);
    o.platform = SHADERXC_MSL_MACOS;
    o.builtinBuffer = BUILTIN_BUFFER;
    o.userBuffer = USER_BUFFER;
    o.fixupClipSpace = true;
    o.pointSize = true;
    return o;
}

static void compileBoth(shaderxc_Result const *r, char const *what) {
    char err[ERR_LEN] = "";
    char label[LABEL_LEN];
    for (int s = 0; s < SHADERXC_STAGES; s++) {
        bool skipped = false;
        bool ok = metal_compile(r->msl[s], &skipped, err, sizeof err);
        if (skipped) {
            return;
        }
        metalChecked++;
        snprintf(label, sizeof label, "%s: %s MSL compiles with Metal %s", what,
                 s == SHADERXC_VERTEX ? "vertex" : "fragment", ok ? "" : err);
        check(ok, label);
    }
}

static bool isBuiltinAt(shaderxc_Result const *r, char const *name, int offset) {
    shaderxc_Uniform const *u = shaderxc_findUniform(r, name);
    return u && u->builtin && u->offset == offset;
}

/* The per-draw built-ins: CloveBuiltins at [[buffer(1)]], 240 bytes. */
static void checkBuiltins(shaderxc_Result const *r, char const *what) {
    char label[LABEL_LEN];
    shaderxc_Texture const *tex = shaderxc_findTexture(r, "tex");
    snprintf(label, sizeof label, "%s: CloveBuiltins is 240 bytes, as clove_gfx_builtins", what);
    check(r->builtinBlockSize == SHADERXC_BUILTIN_BLOCK_SIZE, label);
    snprintf(label, sizeof label, "%s: projection 0, textureRect 192, size 208, color 224", what);
    check(isBuiltinAt(r, "projection", 0) && isBuiltinAt(r, "textureRect", TEXTURE_RECT_AT) &&
              isBuiltinAt(r, "size", SIZE_AT) && isBuiltinAt(r, "color", COLOR_AT),
          label);
    snprintf(label, sizeof label, "%s: tex is slot 0, [[texture(0)]]", what);
    check(tex && tex->slot == 0 && tex->mslTexture == 0, label);
    snprintf(label, sizeof label, "%s: the built-ins are [[buffer(1)]] in both stages", what);
    check(strstr(r->msl[SHADERXC_VERTEX], "[[buffer(1)]]") &&
              strstr(r->msl[SHADERXC_FRAGMENT], "[[buffer(1)]]"),
          label);
    snprintf(label, sizeof label, "%s: writes [[point_size]], reads no gl_FragCoord", what);
    check(strstr(r->msl[SHADERXC_VERTEX], "[[point_size]]") != NULL && !r->usesFragCoord, label);
}

static bool translate(char const *vertex, char const *fragment, shaderxc_Result *r,
                      char const *what) {
    shaderxc_Options o = options();
    char err[ERR_LEN] = "";
    char label[LABEL_LEN];
    bool ok = shaderxc_translateLove(vertex, fragment, &o, r, err, sizeof err) == SHADERXC_OK;
    snprintf(label, sizeof label, "%s translates %s", what, ok ? "" : err);
    check(ok, label);
    return ok;
}

static void testEffect(char const *what, char const *effect) {
    shaderxc_Result r;
    if (translate(NULL, effect, &r, what)) {
        checkBuiltins(&r, what);
        compileBoth(&r, what);
        shaderxc_free(&r);
    }
}

/* tests/fh/test_shader.fh's uniforms: love.shader.send's every shape, in the
 * user block at [[buffer(2)]]. */
static void testUniformTypes(void) {
    static char const effect[] = "extern vec3 tint;"
                                 "extern mat4 warp;"
                                 "extern bool flag;"
                                 "extern int steps;"
                                 "extern Image other;"
                                 "vec4 effect(vec4 color, Image tex, vec2 uv, vec2 screen) {"
                                 "  vec4 p = warp * vec4(uv, 0.0, 1.0) + Texel(other, uv);"
                                 "  float k = flag ? float(steps) : 1.0;"
                                 "  return vec4(tint * k * p.x, 1.0) * color;"
                                 "}";
    shaderxc_Result r;
    if (!translate(NULL, effect, &r, "send shapes")) {
        return;
    }
    shaderxc_Uniform const *tint = shaderxc_findUniform(&r, "tint");
    shaderxc_Uniform const *warp = shaderxc_findUniform(&r, "warp");
    shaderxc_Uniform const *flag = shaderxc_findUniform(&r, "flag");
    shaderxc_Uniform const *steps = shaderxc_findUniform(&r, "steps");
    shaderxc_Texture const *other = shaderxc_findTexture(&r, "other");
    check(tint && !tint->builtin && tint->components == VEC3 && tint->baseType == SHADERXC_FLOAT,
          "send shapes: vec3 in the user block");
    check(warp && warp->columns == MAT4_COLUMNS && warp->size == MAT4_BYTES, "send shapes: mat4");
    check(flag && flag->baseType != SHADERXC_FLOAT, "send shapes: bool is an integer in a block");
    check(steps && steps->baseType == SHADERXC_INT, "send shapes: int");
    check(other && other->slot == 1 && other->mslTexture == 1, "send shapes: other is slot 1");
    check(r.userBlockSize > 0 && strstr(r.msl[SHADERXC_FRAGMENT], "[[buffer(2)]]") != NULL,
          "send shapes: the user block is [[buffer(2)]]");
    check(strcmp(r.uniforms[0].name, r.uniforms[1].name) < 0, "send shapes: sorted by name");
    compileBoth(&r, "send shapes");
    shaderxc_free(&r);
}

/* A vertex body and a fragment body with uniforms of their own: one user
 * block, the same layout in both stages. */
static void testBothStages(void) {
    static char const vertex[] = "extern float wobble;"
                                 "vec4 position(mat4 transform_projection, vec4 vertex_position) {"
                                 "  return transform_projection * vertex_position + wobble;"
                                 "}";
    static char const fragment[] = "extern float amount;"
                                   "vec4 effect(vec4 color, Image tex, vec2 uv, vec2 screen) {"
                                   "  return Texel(tex, uv) * color * amount;"
                                   "}";
    shaderxc_Result r;
    if (!translate(vertex, fragment, &r, "uniforms in both stages")) {
        return;
    }
    check(shaderxc_findUniform(&r, "wobble") && shaderxc_findUniform(&r, "amount"),
          "uniforms in both stages: one user block has both");
    compileBoth(&r, "uniforms in both stages");
    shaderxc_free(&r);
}

/* Uniform arrays, as the 3D world shader's sky[4], and how values are packed. */
static void testArrayAndPack(void) {
    static char const effect[] = "extern vec3 sky[4];"
                                 "vec4 effect(vec4 color, Image tex, vec2 uv, vec2 screen) {"
                                 "  return vec4(sky[1] + sky[3], 1.0) * Texel(tex, uv) * color;"
                                 "}";
    enum { SKY_FLOATS = 12 };
    shaderxc_Result r;
    if (!translate(NULL, effect, &r, "vec3 array")) {
        return;
    }
    shaderxc_Uniform const *sky = shaderxc_findUniform(&r, "sky");
    check(sky && sky->arraySize == SKY_SIZE && sky->arrayStride == VEC4_BYTES,
          "vec3 array: 16-byte stride");
    if (sky) {
        float values[SKY_FLOATS];
        uint8_t *block = calloc(1, (size_t)r.userBlockSize);
        for (int i = 0; i < SKY_FLOATS; i++) {
            values[i] = (float)(i + 1);
        }
        shaderxc_pack(sky, block, values, SKY_FLOATS);
        float third;
        memcpy(&third, block + sky->offset + 2 * sky->arrayStride, sizeof third);
        check(third == values[2 * VEC3], "vec3 array: element 2 starts 32 bytes in");
        free(block);
    }
    compileBoth(&r, "vec3 array");
    shaderxc_free(&r);
}

static void expectFailure(char const *what, char const *vertex, char const *fragment,
                          shaderxc_Status expected, char const *needle) {
    shaderxc_Options o = options();
    shaderxc_Result r;
    char err[ERR_LEN] = "";
    char label[LABEL_LEN];
    shaderxc_Status status = shaderxc_translateLove(vertex, fragment, &o, &r, err, sizeof err);
    snprintf(label, sizeof label, "%s: fails as it should, and the message names '%s'", what,
             needle);
    check(status == expected && strstr(err, needle) != NULL, label);
    if (status == SHADERXC_OK) {
        shaderxc_free(&r);
    }
}

/* A raw GLSL 3.30 pair in the style of src/scene3d/render.c: several uniforms
 * per declaration, int and bool, arrays, discard, gl_FragCoord, GL's depth
 * range hard-coded, and "atlas" as the main sampler. */
static void testRawPair(void) {
    static char const vs[] = "#version 330 core\n"
                             "layout(location=0) in vec3 p; layout(location=1) in vec2 uv;"
                             "uniform vec3 eye, offset; uniform mat3 basis; uniform vec2 lens;"
                             "uniform float size; uniform int layer; out vec2 st;"
                             "void main(){ vec3 q = basis * (offset + p * size - eye);"
                             " gl_Position = vec4(q.xy * lens, q.z * 1.0004 - 0.080016, q.z);"
                             " if (layer == 4) gl_Position.z = gl_Position.w; st = uv; }";
    static char const fs[] = "#version 330 core\n"
                             "in vec2 st; uniform sampler2D atlas; uniform sampler2D noise;"
                             "uniform bool lit; uniform vec3 sky[4]; uniform float grain;"
                             "out vec4 color;"
                             "void main(){ vec4 c = texture(atlas, st); if (c.a < .08) discard;"
                             " vec3 p = fract(gl_FragCoord.xyx * .1031) + texture(noise, st).rgb;"
                             " color = vec4(lit ? sky[0] : c.rgb + p * grain, c.a); }";
    shaderxc_Options o = options();
    shaderxc_Result r;
    char err[ERR_LEN] = "";
    o.mainSampler = "atlas";
    bool ok = shaderxc_translate(vs, fs, &o, &r, err, sizeof err) == SHADERXC_OK;
    check(ok, "raw 3D-style pair: translates");
    if (!ok) {
        printf("     %s\n", err);
        return;
    }
    shaderxc_Texture const *atlas = shaderxc_findTexture(&r, "atlas");
    shaderxc_Texture const *noise = shaderxc_findTexture(&r, "noise");
    check(atlas && atlas->slot == 0 && noise && noise->slot == 1,
          "raw 3D-style pair: atlas is slot 0, noise slot 1");
    check(r.builtinBlockSize == 0 && shaderxc_findUniform(&r, "basis") != NULL,
          "raw 3D-style pair: no built-ins, basis in the user block");
    check(r.usesFragCoord, "raw 3D-style pair: reading gl_FragCoord is reported");
    /* gl_Position is built without the projection uniform, with GL's depth
     * range: the fix-up has to be in the shader. */
    check(strstr(r.msl[SHADERXC_VERTEX], "Adjust clip-space for Metal") != NULL,
          "raw 3D-style pair: the depth fix-up is in the vertex shader");
    compileBoth(&r, "raw 3D-style pair");
    shaderxc_free(&r);
}

/* The 2D vertex z is CLOVE_GFX_2D_Z (backend.h: 0.1), not 50.05: a script's
 * translate(0, 0, 60) or scale(1, 1, 2) must stay inside the 2D projection's
 * -100..100 (docs/GRAPHICS_BACKEND.md 5.3). */
static void testLoveZ(void) {
    static char const needle[] = "vec4(vPos * size, ";
    static float const loveZ = 0.1f;
    char *vertex = shaderxc_wrapLove(SHADERXC_VERTEX, NULL);
    char const *at = vertex ? strstr(vertex, needle) : NULL;
    float z = at ? strtof(at + strlen(needle), NULL) : 0.0f;
    check(at && z == loveZ, "LOVE_2D vertex z is CLOVE_GFX_2D_Z (0.1)");
    free(vertex);
}

static shaderxc_Texture const *expectSampler(shaderxc_Result const *r, char const *name, int slot,
                                             shaderxc_Dimension dimension, bool arrayed,
                                             bool depth) {
    char label[LABEL_LEN];
    shaderxc_Texture const *t = shaderxc_findTexture(r, name);
    snprintf(label, sizeof label, "sampler kinds: %s has slot %d, dimension %d%s%s", name, slot,
             (int)dimension, arrayed ? ", arrayed" : "", depth ? ", depth" : "");
    check(t && t->slot == slot && t->dimension == dimension && t->arrayed == arrayed &&
              t->depth == depth && t->sampledType == SHADERXC_FLOAT,
          label);
    return t;
}

/* Only plain sampler2Ds get slots (GL gives only them texture units); the
 * others get slot -1, their kind, and the MSL indices after the slots, by
 * name. */
static void testSamplerKinds(void) {
    static char const effect[] =
        "uniform highp samplerCube cube;"
        "uniform highp sampler2DShadow shadow;"
        "uniform highp sampler2DArray layers;"
        "uniform highp sampler3D volume;"
        "uniform sampler2D zeta;"
        "uniform highp isampler2D ints;"
        "vec4 effect(vec4 color, Image tex, vec2 uv, vec2 screen) {"
        "  float s = texture(shadow, vec3(uv, 0.5)) + float(texture(ints, uv).x);"
        "  return Texel(tex, uv) * texture(cube, vec3(uv, 1.0)) * s *"
        "         texture(layers, vec3(uv, 0.0)) * texture(volume, vec3(uv, 0.5)) *"
        "         texture(zeta, uv) * color;"
        "}";
    enum { FIRST_OTHER = 2 };
    shaderxc_Result r;
    if (!translate(NULL, effect, &r, "sampler kinds")) {
        return;
    }
    expectSampler(&r, "tex", 0, SHADERXC_DIM_2D, false, false);
    expectSampler(&r, "zeta", 1, SHADERXC_DIM_2D, false, false);
    shaderxc_Texture const *cube = expectSampler(&r, "cube", -1, SHADERXC_DIM_CUBE, false, false);
    expectSampler(&r, "layers", -1, SHADERXC_DIM_2D, true, false);
    expectSampler(&r, "shadow", -1, SHADERXC_DIM_2D, false, true);
    shaderxc_Texture const *volume = expectSampler(&r, "volume", -1, SHADERXC_DIM_3D, false, false);
    shaderxc_Texture const *ints = shaderxc_findTexture(&r, "ints");
    check(ints && ints->slot == -1 && ints->dimension == SHADERXC_DIM_2D &&
              ints->sampledType == SHADERXC_INT,
          "sampler kinds: an isampler2D has no slot either");
    check(cube && cube->mslTexture == FIRST_OTHER && cube->mslSampler == FIRST_OTHER && volume &&
              volume->mslTexture == r.textureCount - 1,
          "sampler kinds: the others follow the slots in MSL, by name");
    compileBoth(&r, "sampler kinds");
    shaderxc_free(&r);
}

static shaderxc_Uniform const *expectMember(shaderxc_Result const *r, char const *name, int offset,
                                            int components) {
    char label[LABEL_LEN];
    shaderxc_Uniform const *u = shaderxc_findUniform(r, name);
    snprintf(label, sizeof label, "struct members: %s at %d, %d components (got %d, %d)", name,
             offset, components, u ? u->offset : -1, u ? u->components : -1);
    check(u && u->offset == offset && u->components == components && !u->builtin, label);
    return u;
}

/* A value packed into member u lands at byte `at` of the block. */
static void checkPackAt(shaderxc_Result const *r, shaderxc_Uniform const *u, int at) {
    static float const value = 0.75f;
    float got = 0.0f;
    uint8_t *block = u ? calloc(1, (size_t)r->userBlockSize) : NULL;
    if (block) {
        shaderxc_pack(u, block, &value, 1);
        memcpy(&got, block + at, sizeof got);
    }
    check(got == value, "struct members: a send lands at the member's offset");
    free(block);
}

/* Structs are flattened under GL's names, with std140 offsets. */
static void testStructs(void) {
    static char const effect[] =
        "struct L { vec3 c; float k; };"
        "struct M { mat3 m; float a[2]; };"
        "struct N { L l; vec2 v; };"
        "extern L lights[2];"
        "extern M one;"
        "extern N nest[2];"
        "vec4 effect(vec4 color, Image tex, vec2 uv, vec2 screen) {"
        "  vec3 c = lights[0].c * lights[1].k + one.m * lights[1].c * one.a[1];"
        "  return vec4(c + nest[1].l.c * nest[0].l.k, nest[1].v.y) * color;"
        "}";
    /* std140: L is 16 bytes; M is mat3 (3 x 16) then float[2] (2 x 16);
     * N is L then vec2 (32 bytes). Members are laid out in declaration
     * order: lights @0, one @32, nest @112. */
    enum { L_SIZE = 16, ONE_AT = 32, ONE_A_AT = 80, NEST_AT = 112, N_SIZE = 32, K_AT = 12 };
    enum { V_AT = 16, VEC2 = 2, ONE_A_STRIDE = 16 };
    shaderxc_Result r;
    if (!translate(NULL, effect, &r, "struct members")) {
        return;
    }
    expectMember(&r, "lights[0].c", 0, VEC3);
    shaderxc_Uniform const *k = expectMember(&r, "lights[1].k", L_SIZE + K_AT, 1);
    shaderxc_Uniform const *m = expectMember(&r, "one.m", ONE_AT, VEC3);
    shaderxc_Uniform const *a = expectMember(&r, "one.a", ONE_A_AT, 1);
    expectMember(&r, "nest[1].l.k", NEST_AT + N_SIZE + K_AT, 1);
    expectMember(&r, "nest[1].v", NEST_AT + N_SIZE + V_AT, VEC2);
    check(!shaderxc_findUniform(&r, "lights") && !shaderxc_findUniform(&r, "nest[0].l"),
          "struct members: no entry for a struct itself");
    check(m && m->columns == VEC3 && m->matrixStride == VEC4_BYTES && a && a->arraySize == 2 &&
              a->arrayStride == ONE_A_STRIDE,
          "struct members: a matrix and an array keep their strides");
    checkPackAt(&r, k, L_SIZE + K_AT);
    compileBoth(&r, "struct members");
    shaderxc_free(&r);
}

/* glslang's warnings stay with the stage that said them. */
static void testWarnings(void) {
    static char const warn[] = "#extension GL_EXT_clove_does_not_exist : warn\n";
    static char const effect[] = "vec4 effect(vec4 c, Image t, vec2 uv, vec2 sc) { return c; }\n";
    char fragment[ERR_LEN];
    shaderxc_Result r;
    snprintf(fragment, sizeof fragment, "%s%s", warn, effect);
    if (translate(NULL, fragment, &r, "a fragment warning")) {
        check(!r.warnings[SHADERXC_VERTEX] && r.warnings[SHADERXC_FRAGMENT] &&
                  strstr(r.warnings[SHADERXC_FRAGMENT], "GL_EXT_clove_does_not_exist"),
              "a fragment warning: in the fragment stage's warnings only");
        shaderxc_free(&r);
    }
    if (translate(NULL, NULL, &r, "no warning")) {
        check(!r.warnings[SHADERXC_VERTEX] && !r.warnings[SHADERXC_FRAGMENT],
              "no warning: none kept");
        shaderxc_free(&r);
    }
}

/* maxUserBlockSize: a larger user block is refused, its size named. */
static void testBlockLimit(void) {
    static char const big[] = "extern vec4 big[4097];"
                              "vec4 effect(vec4 c, Image t, vec2 uv, vec2 sc) {"
                              "  return c * big[4096]; }";
    static char const fits[] = "extern vec4 big[4096];"
                               "vec4 effect(vec4 c, Image t, vec2 uv, vec2 sc) {"
                               "  return c * big[4095]; }";
    shaderxc_Options o = options();
    shaderxc_Result r;
    char err[ERR_LEN] = "";
    char size[LABEL_LEN];
    o.maxUserBlockSize = BLOCK_LIMIT;
    snprintf(size, sizeof size, "%d", BLOCK_PAST);
    shaderxc_Status status = shaderxc_translateLove(NULL, big, &o, &r, err, sizeof err);
    check(status == SHADERXC_UNSUPPORTED && strstr(err, size) != NULL,
          "a 65552-byte user block over a 64 KB limit: refused, its size named");
    if (status == SHADERXC_OK) {
        shaderxc_free(&r);
    }
    status = shaderxc_translateLove(NULL, fits, &o, &r, err, sizeof err);
    check(status == SHADERXC_OK && r.userBlockSize == BLOCK_LIMIT, "a 64 KB user block: accepted");
    if (status == SHADERXC_OK) {
        shaderxc_free(&r);
    }
    o.maxUserBlockSize = 0;
    status = shaderxc_translateLove(NULL, big, &o, &r, err, sizeof err);
    check(status == SHADERXC_OK, "no limit: the 65552-byte block is accepted");
    if (status == SHADERXC_OK) {
        shaderxc_free(&r);
    }
}

static void testIos(void) {
    shaderxc_Options o = options();
    shaderxc_Result r;
    char err[ERR_LEN] = "";
    o.platform = SHADERXC_MSL_IOS;
    bool ok = shaderxc_translateLove(NULL, NULL, &o, &r, err, sizeof err) == SHADERXC_OK;
    check(ok && strstr(r.msl[SHADERXC_VERTEX], "point_size") != NULL,
          "iOS: the default shader translates and writes [[point_size]]");
    if (ok) {
        shaderxc_free(&r);
    }
}

static void testEffects(void) {
    char lightEffect[ERR_LEN];
    testEffect("default", NULL);
    testEffect("plain colour (geometry.c)",
               "vec4 effect(vec4 color, Image texture, vec2 texture_coords, vec2 sc) {\n"
               "  return color;\n}\n");
    testEffect("greyscale (effects.fh)", "vec4 effect(vec4 color, Image tex, vec2 uv, vec2 s) {"
                                         "  vec4 c = Texel(tex, uv) * color;"
                                         "  float g = dot(c.rgb, vec3(0.299, 0.587, 0.114));"
                                         "  return vec4(g, g, g, c.a); }");
    testEffect("wave (effects.fh)",
               "extern float time;"
               "vec4 effect(vec4 color, Image tex, vec2 uv, vec2 screen) {"
               "  vec2 p = uv + vec2(sin(uv.y * 20.0 + time * 4.0) * 0.03, 0.0);"
               "  return Texel(tex, p) * color; }");
    testEffect("colour above 1 decoded (hit flash)",
               "vec4 effect(vec4 c, Image tex, vec2 uv, vec2 screen_coords) {\n"
               "  vec4 p = Texel(tex, uv);\n  float n = floor(c.r * 0.5 + 0.25);\n"
               "  c.r = c.r - 2.0 * n;\n"
               "  return vec4(mix(p.rgb * c.rgb, vec3(1.0), n / 255.0), p.a * c.a);\n}\n");
    /* Shader text built while the game runs, a number spliced in. */
    snprintf(lightEffect, sizeof lightEffect,
             "vec4 effect(vec4 c, Image tex, vec2 uv, vec2 sc) {\n"
             "  float d = length(uv - vec2(0.5)) * 2.0;\n"
             "  return vec4(1.0, 1.0, 1.0, clamp((1.0 - d) * %s, 0.0, 1.0));\n}\n",
             "2.500");
    testEffect("text built at run time (soft light)", lightEffect);
}

static void testFailures(void) {
    expectFailure("uniform initializer", NULL,
                  "extern float k = 1.0;"
                  "vec4 effect(vec4 c, Image t, vec2 uv, vec2 sc) { return c * k; }",
                  SHADERXC_UNSUPPORTED, "initializer");
    expectFailure("fragment syntax error", NULL,
                  "vec4 effect(vec4 c, Image t, vec2 uv, vec2 sc) { return oops; }",
                  SHADERXC_FRAGMENT_ERROR, "oops");
    expectFailure("vertex syntax error", "vec4 position(mat4 m, vec4 v) { return nope; }", NULL,
                  SHADERXC_VERTEX_ERROR, "nope");
    expectFailure("a varying no stage writes", NULL,
                  "in vec3 extra;"
                  "vec4 effect(vec4 c, Image t, vec2 uv, vec2 sc) { return vec4(extra, 1.0); }",
                  SHADERXC_LINK_ERROR, "extra");
    expectFailure("a multisampled sampler", NULL,
                  "uniform sampler2DMS ms;"
                  "vec4 effect(vec4 c, Image t, vec2 uv, vec2 sc) {"
                  "  return c * texelFetch(ms, ivec2(0), 0); }",
                  SHADERXC_UNSUPPORTED, "sampler ms: a multisampled");
    expectFailure("a 1D shadow sampler", NULL,
                  "uniform sampler1DShadow edge;"
                  "vec4 effect(vec4 c, Image t, vec2 uv, vec2 sc) {"
                  "  return c * texture(edge, vec3(uv, 0.5)); }",
                  SHADERXC_UNSUPPORTED, "sampler edge: a 1D shadow");
    expectFailure("named uniform block", NULL,
                  "uniform Light { vec4 tone; };"
                  "vec4 effect(vec4 c, Image t, vec2 uv, vec2 sc) { return c * tone; }",
                  SHADERXC_UNSUPPORTED, "Light");
}

int main(void) {
    check(shaderxc_init(), "glslang starts");
    testEffects();
    testUniformTypes();
    testBothStages();
    testArrayAndPack();
    testRawPair();
    testIos();
    testFailures();
    testLoveZ();
    testSamplerKinds();
    testStructs();
    testWarnings();
    testBlockLimit();
    shaderxc_shutdown();
    printf("Metal compiles checked: %d%s\n", metalChecked, metalChecked ? "" : " (no Metal here)");
    if (failures == 0) {
        printf("SHADERXC_TEST_OK\n");
    }
    return failures == 0 ? 0 : 1;
}
