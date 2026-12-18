/*
#   clove
#
#   Copyright (C) 2016-2026 Muresan Vlad
#
#   This project is free software; you can redistribute it and/or modify it
#   under the terms of the MIT license. See LICENSE.md for details.
*/

#include "shaderxc.h"

#include <glslang/Include/glslang_c_interface.h>
#include <glslang/Public/resource_limits_c.h>
#include <spirv_cross_c.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---- the LOVE-style wrapper ---------------------------------------------- */

/* list_shaders.h's GLSL 3.30 dialect (extern, Image, Texel) with the
 * per-draw built-ins in one explicit std140 block, laid out as
 * clove_gfx_builtins. textureRect is a vec4 here (offset in xy, scale in zw);
 * the GL wrapper keeps its mat2. GLSL 3.30 accepts all of it, so a game's
 * shader is read by the same rules on GL and on Metal. */
#define LOVE_BUILTINS                                                                              \
    "layout(std140) uniform " SHADERXC_BUILTIN_BLOCK " {\n"                                        \
    "    mat4 projection;\n"                                                                       \
    "    mat4 view;\n"                                                                             \
    "    mat4 model;\n"                                                                            \
    "    vec4 textureRect;\n"                                                                      \
    "    vec2 size;\n"                                                                             \
    "    vec4 color;\n"                                                                            \
    "};\n"

/* The 2D z, CLOVE_GFX_2D_Z: the middle of the projection's depth range (near
 * 0.1, far 100), not its near plane (docs/GRAPHICS_BACKEND.md 5.3). */
#define LOVE_2D_Z "50.05"

static char const LOVE_VERTEX_HEADER[] =
    "#version 330 core\n"
    "#define extern uniform\n" LOVE_BUILTINS "layout(location = 0) in vec2 vPos;\n"
    "layout(location = 1) in vec2 vUV;\n"
    "layout(location = 2) in vec4 vColor;\n"
    "out vec2 fUV;\n"
    "out vec4 fColor;\n";

/* As on GL, position() is compiled but not called (a quirk kept for parity). */
static char const LOVE_VERTEX_FOOTER[] =
    "void main() {\n"
    "  gl_Position = projection * view * model * vec4(vPos * size, " LOVE_2D_Z ", 1.0);\n"
    "  fUV = textureRect.xy + vUV * textureRect.zw;\n"
    "  fColor = vColor;\n"
    "}\n";

static char const LOVE_FRAGMENT_HEADER[] =
    "#version 330 core\n"
    "#define extern uniform\n"
    "#define Image sampler2D\n"
    "#define Texel(s, c) texture((s), (c))\n" LOVE_BUILTINS "in vec2 fUV;\n"
    "in vec4 fColor;\n"
    "uniform Image tex;\n"
    "out vec4 FragColor;\n";

/* screen_coords is always (0, 0), as on GL (a quirk kept for parity). */
static char const LOVE_FRAGMENT_FOOTER[] = "void main() {\n"
                                           "  FragColor = effect(color * fColor, tex, fUV, "
                                           "vec2(0.0, 0.0));\n"
                                           "}\n";

static char const LOVE_DEFAULT_POSITION[] =
    "vec4 position(mat4 transform_projection, vec4 vertex_position) {\n"
    "  return transform_projection * vertex_position;\n"
    "}\n";

static char const LOVE_DEFAULT_EFFECT[] =
    "vec4 effect( vec4 color, Image tex, vec2 texture_coords, vec2 screen_coords ) {\n"
    "  return Texel(tex, texture_coords) * color;\n"
    "}\n";

/* ---- constants ----------------------------------------------------------- */

/* The LOVE-style main sampler. */
static char const DEFAULT_SAMPLER[] = "tex";

/* The game's loose uniforms, both stages: one block of this name and binding,
 * which glslang merges across the linked stages. */
static char const USER_BLOCK[] = "CloveUser";
enum { USER_SET = 0, USER_BINDING = 0 };

/* MSL 2.1: macOS 10.15 and iOS 13, the oldest Metal CLove supports. */
enum { DEFAULT_MSL_MAJOR = 2, DEFAULT_MSL_MINOR = 1 };

/* The GLSL version a source without a #version line is read as. */
enum { DEFAULT_GLSL_VERSION = 330 };

/* ": " and the terminating zero around a stage's log in the warnings. */
enum { WARNING_GLUE = 3 };

/* glslang drops `uniform float k = 1.0;`'s initializer under the Vulkan rules
 * and only warns. On OpenGL k starts at 1.0, so a shader would behave
 * differently: the translation is refused instead, naming the uniform. */
static char const DROPPED_INITIALIZER[] = "Ignoring initializer for uniform";

/* Everything one translation carries between its steps. */
typedef struct {
    shaderxc_Options const *options;
    shaderxc_Result *out;
    shaderxc_Status status;
    char *err;
    size_t errlen;
} shaderxc_Job;

bool shaderxc_init(void) { return glslang_initialize_process() != 0; }

void shaderxc_shutdown(void) { glslang_finalize_process(); }

static char const *stageName(shaderxc_Stage stage) {
    return stage == SHADERXC_VERTEX ? "vertex" : "fragment";
}

static bool shaderxc_fail(shaderxc_Job *job, shaderxc_Status status, char const *message) {
    if (job->status == SHADERXC_OK) {
        job->status = status;
        snprintf(job->err, job->errlen, "%s", message);
    }
    return false;
}

static char *concat3(char const *a, char const *b, char const *c) {
    size_t la = strlen(a);
    size_t lb = strlen(b);
    size_t lc = strlen(c);
    char *s = malloc(la + lb + lc + 1);
    if (s) {
        memcpy(s, a, la);
        memcpy(s + la, b, lb);
        memcpy(s + la + lb, c, lc + 1);
    }
    return s;
}

char *shaderxc_wrapLove(shaderxc_Stage stage, char const *body) {
    if (stage == SHADERXC_VERTEX) {
        return concat3(LOVE_VERTEX_HEADER, body ? body : LOVE_DEFAULT_POSITION, LOVE_VERTEX_FOOTER);
    }
    return concat3(LOVE_FRAGMENT_HEADER, body ? body : LOVE_DEFAULT_EFFECT, LOVE_FRAGMENT_FOOTER);
}

/* ---- GLSL to SPIR-V ------------------------------------------------------ */

static glslang_input_t shaderxc_input(glslang_stage_t stage, char const *code) {
    glslang_input_t in;
    memset(&in, 0, sizeof in);
    in.language = GLSLANG_SOURCE_GLSL;
    in.stage = stage;
    in.client = GLSLANG_CLIENT_VULKAN;
    in.client_version = GLSLANG_TARGET_VULKAN_1_0;
    in.target_language = GLSLANG_TARGET_SPV;
    in.target_language_version = GLSLANG_TARGET_SPV_1_0;
    in.code = code;
    in.default_version = DEFAULT_GLSL_VERSION;
    in.default_profile = GLSLANG_CORE_PROFILE;
    in.messages = GLSLANG_MSG_DEFAULT_BIT;
    in.resource = glslang_default_resource();
    return in;
}

/* Appends a stage's warnings to out->warnings. */
static void shaderxc_keepWarnings(shaderxc_Result *out, shaderxc_Stage stage, char const *log) {
    if (!log || !*log) {
        return;
    }
    size_t old = out->warnings ? strlen(out->warnings) : 0;
    size_t add = strlen(stageName(stage)) + strlen(log) + WARNING_GLUE;
    char *joined = realloc(out->warnings, old + add);
    if (!joined) {
        return;
    }
    snprintf(joined + old, add, "%s: %s", stageName(stage), log);
    out->warnings = joined;
}

/* Checks a parsed stage's log: an error, a dropped initializer, or warnings. */
static bool shaderxc_parsed(shaderxc_Job *job, shaderxc_Stage stage, bool ok, char const *log) {
    char message[SHADERXC_NAME_LEN * SHADERXC_NAME_LEN];
    shaderxc_Status error =
        stage == SHADERXC_VERTEX ? SHADERXC_VERTEX_ERROR : SHADERXC_FRAGMENT_ERROR;
    if (!ok) {
        snprintf(message, sizeof message, "%s shader: %s", stageName(stage), log);
        return shaderxc_fail(job, error, message);
    }
    if (strstr(log, DROPPED_INITIALIZER)) {
        snprintf(message, sizeof message,
                 "%s shader: a uniform with an initializer is not supported here: %s",
                 stageName(stage), log);
        return shaderxc_fail(job, SHADERXC_UNSUPPORTED, message);
    }
    shaderxc_keepWarnings(job->out, stage, log);
    return true;
}

static glslang_shader_t *shaderxc_parse(shaderxc_Job *job, shaderxc_Stage stage, char const *code) {
    glslang_stage_t gs = stage == SHADERXC_VERTEX ? GLSLANG_STAGE_VERTEX : GLSLANG_STAGE_FRAGMENT;
    glslang_input_t in = shaderxc_input(gs, code);
    glslang_shader_t *shader = glslang_shader_create(&in);
    glslang_shader_set_options(shader, GLSLANG_SHADER_AUTO_MAP_BINDINGS |
                                           GLSLANG_SHADER_AUTO_MAP_LOCATIONS |
                                           GLSLANG_SHADER_VULKAN_RULES_RELAXED);
    glslang_shader_set_default_uniform_block_set_and_binding(shader, USER_SET, USER_BINDING);
    glslang_shader_set_default_uniform_block_name(shader, USER_BLOCK);
    bool ok = glslang_shader_preprocess(shader, &in) && glslang_shader_parse(shader, &in);
    if (!shaderxc_parsed(job, stage, ok, glslang_shader_get_info_log(shader))) {
        glslang_shader_delete(shader);
        return NULL;
    }
    return shader;
}

static void shaderxc_copySpirv(glslang_program_t *program, shaderxc_Result *out,
                               shaderxc_Stage stage) {
    glslang_program_SPIRV_generate(program, stage == SHADERXC_VERTEX ? GLSLANG_STAGE_VERTEX
                                                                     : GLSLANG_STAGE_FRAGMENT);
    out->spirvWords[stage] = glslang_program_SPIRV_get_size(program);
    out->spirv[stage] = malloc(out->spirvWords[stage] * sizeof(uint32_t));
    if (out->spirv[stage]) {
        glslang_program_SPIRV_get(program, out->spirv[stage]);
    }
}

static bool shaderxc_link(shaderxc_Job *job, glslang_program_t *program) {
    /* Cross-stage checks: a fragment input no vertex output feeds is a link
     * error, as GLSL 3.30 makes it on GL. Metal would only refuse the pipeline
     * later, and older Metal compilers (macOS 15) not even then. */
    int messages = GLSLANG_MSG_SPV_RULES_BIT | GLSLANG_MSG_VULKAN_RULES_BIT |
                   GLSLANG_MSG_VALIDATE_CROSS_STAGE_IO_BIT;
    char message[SHADERXC_NAME_LEN * SHADERXC_NAME_LEN];
    if (glslang_program_link(program, messages) && glslang_program_map_io(program)) {
        return true;
    }
    snprintf(message, sizeof message, "link: %s", glslang_program_get_info_log(program));
    return shaderxc_fail(job, SHADERXC_LINK_ERROR, message);
}

/* Both stages are linked together: the varyings get matching locations and
 * the two stages' user blocks become one. */
static bool shaderxc_toSpirv(shaderxc_Job *job, char const *const code[SHADERXC_STAGES]) {
    glslang_shader_t *shaders[SHADERXC_STAGES] = {NULL, NULL};
    glslang_program_t *program = glslang_program_create();
    bool ok = true;
    for (int s = 0; s < SHADERXC_STAGES && ok; s++) {
        shaders[s] = shaderxc_parse(job, (shaderxc_Stage)s, code[s]);
        ok = shaders[s] != NULL;
        if (ok) {
            glslang_program_add_shader(program, shaders[s]);
        }
    }
    ok = ok && shaderxc_link(job, program);
    for (int s = 0; s < SHADERXC_STAGES && ok; s++) {
        shaderxc_copySpirv(program, job->out, (shaderxc_Stage)s);
        ok = job->out->spirv[s] != NULL;
    }
    glslang_program_delete(program);
    for (int s = 0; s < SHADERXC_STAGES; s++) {
        if (shaders[s]) {
            glslang_shader_delete(shaders[s]);
        }
    }
    return ok;
}

/* ---- SPIR-V to MSL: one SPIRV-Cross compiler per stage ------------------- */

typedef struct {
    spvc_context context;
    spvc_compiler compiler;
    spvc_resources resources;
} shaderxc_Cross;

static bool shaderxc_crossError(shaderxc_Job *job, shaderxc_Stage stage, spvc_context context) {
    char message[SHADERXC_NAME_LEN * SHADERXC_NAME_LEN];
    snprintf(message, sizeof message, "%s shader: SPIRV-Cross: %s", stageName(stage),
             context ? spvc_context_get_last_error_string(context) : "out of memory");
    return shaderxc_fail(job, SHADERXC_LINK_ERROR, message);
}

static bool shaderxc_openCross(shaderxc_Job *job, shaderxc_Stage stage, shaderxc_Cross *x) {
    spvc_parsed_ir ir = NULL;
    shaderxc_Result const *out = job->out;
    bool ok = spvc_context_create(&x->context) == SPVC_SUCCESS;
    ok = ok && spvc_context_parse_spirv(x->context, out->spirv[stage], out->spirvWords[stage],
                                        &ir) == SPVC_SUCCESS;
    ok = ok && spvc_context_create_compiler(x->context, SPVC_BACKEND_MSL, ir,
                                            SPVC_CAPTURE_MODE_TAKE_OWNERSHIP,
                                            &x->compiler) == SPVC_SUCCESS;
    ok = ok && spvc_compiler_create_shader_resources(x->compiler, &x->resources) == SPVC_SUCCESS;
    return ok || shaderxc_crossError(job, stage, x->context);
}

static void shaderxc_closeCross(shaderxc_Cross *x) {
    if (x->context) {
        spvc_context_destroy(x->context);
    }
}

static SpvExecutionModel shaderxc_model(shaderxc_Stage stage) {
    return stage == SHADERXC_VERTEX ? SpvExecutionModelVertex : SpvExecutionModelFragment;
}

/* ---- reflection: the two blocks ------------------------------------------ */

static shaderxc_BaseType shaderxc_baseType(spvc_basetype type) {
    switch (type) {
    case SPVC_BASETYPE_INT32:
        return SHADERXC_INT;
    case SPVC_BASETYPE_UINT32:
        return SHADERXC_UINT;
    case SPVC_BASETYPE_BOOLEAN:
        return SHADERXC_BOOL;
    default:
        return SHADERXC_FLOAT;
    }
}

static void shaderxc_strides(spvc_compiler c, spvc_type block, unsigned i, shaderxc_Uniform *u) {
    unsigned stride = 0;
    if (u->arraySize > 0 &&
        spvc_compiler_type_struct_member_array_stride(c, block, i, &stride) == SPVC_SUCCESS) {
        u->arrayStride = (int)stride;
    }
    if (u->columns > 1 &&
        spvc_compiler_type_struct_member_matrix_stride(c, block, i, &stride) == SPVC_SUCCESS) {
        u->matrixStride = (int)stride;
    }
}

static void shaderxc_member(spvc_compiler c, spvc_type_id blockType, unsigned i, bool builtin,
                            shaderxc_Uniform *u) {
    spvc_type block = spvc_compiler_get_type_handle(c, blockType);
    spvc_type member = spvc_compiler_get_type_handle(c, spvc_type_get_member_type(block, i));
    unsigned offset = 0;
    size_t size = 0;
    memset(u, 0, sizeof *u);
    snprintf(u->name, sizeof u->name, "%s", spvc_compiler_get_member_name(c, blockType, i));
    u->builtin = builtin;
    spvc_compiler_type_struct_member_offset(c, block, i, &offset);
    spvc_compiler_get_declared_struct_member_size(c, block, i, &size);
    u->offset = (int)offset;
    u->size = (int)size;
    u->baseType = shaderxc_baseType(spvc_type_get_basetype(member));
    u->components = (int)spvc_type_get_vector_size(member);
    u->columns = (int)spvc_type_get_columns(member);
    if (spvc_type_get_num_array_dimensions(member) > 0) {
        u->arraySize = (int)spvc_type_get_array_dimension(member, 0);
    }
    shaderxc_strides(c, block, i, u);
}

/* Adds a block's members once. Both stages see the same merged block, so a
 * member the other stage added must sit at the same offset. */
static bool shaderxc_addMembers(shaderxc_Job *job, spvc_compiler c,
                                spvc_reflected_resource const *r, bool builtin) {
    char message[SHADERXC_NAME_LEN * 2];
    spvc_type block = spvc_compiler_get_type_handle(c, r->base_type_id);
    unsigned count = spvc_type_get_num_member_types(block);
    shaderxc_Result *out = job->out;
    for (unsigned i = 0; i < count; i++) {
        shaderxc_Uniform u;
        shaderxc_member(c, r->base_type_id, i, builtin, &u);
        shaderxc_Uniform const *seen = shaderxc_findUniform(out, u.name);
        if (seen && (seen->offset != u.offset || seen->builtin != u.builtin)) {
            snprintf(message, sizeof message, "the two stages disagree on uniform %s", u.name);
            return shaderxc_fail(job, SHADERXC_LINK_ERROR, message);
        }
        if (seen) {
            continue;
        }
        if (out->uniformCount == SHADERXC_MAX_UNIFORMS) {
            return shaderxc_fail(job, SHADERXC_UNSUPPORTED, "more than 64 uniforms");
        }
        out->uniforms[out->uniformCount++] = u;
    }
    return true;
}

static void shaderxc_bindBuffer(spvc_compiler c, shaderxc_Stage stage,
                                spvc_reflected_resource const *r, int mslBuffer) {
    spvc_msl_resource_binding_2 b;
    spvc_msl_resource_binding_init_2(&b);
    b.stage = shaderxc_model(stage);
    b.desc_set = spvc_compiler_get_decoration(c, r->id, SpvDecorationDescriptorSet);
    b.binding = spvc_compiler_get_decoration(c, r->id, SpvDecorationBinding);
    b.count = 1;
    b.msl_buffer = (unsigned)mslBuffer;
    spvc_compiler_msl_add_resource_binding_2(c, &b);
}

/* CloveBuiltins or the user block; any other named block is refused. */
static bool shaderxc_reflectBlock(shaderxc_Job *job, spvc_compiler c, shaderxc_Stage stage,
                                  spvc_reflected_resource const *r) {
    char message[SHADERXC_NAME_LEN * 2];
    char const *name = spvc_compiler_get_name(c, r->base_type_id);
    bool builtin = strcmp(name, SHADERXC_BUILTIN_BLOCK) == 0;
    if (!builtin && strcmp(name, USER_BLOCK) != 0) {
        snprintf(message, sizeof message,
                 "uniform block %s is not supported here; declare its members as uniforms", name);
        return shaderxc_fail(job, SHADERXC_UNSUPPORTED, message);
    }
    size_t size = 0;
    spvc_compiler_get_declared_struct_size(c, spvc_compiler_get_type_handle(c, r->base_type_id),
                                           &size);
    int *blockSize = builtin ? &job->out->builtinBlockSize : &job->out->userBlockSize;
    if (*blockSize != 0 && *blockSize != (int)size) {
        return shaderxc_fail(job, SHADERXC_LINK_ERROR, "the two stages disagree on a block");
    }
    *blockSize = (int)size;
    shaderxc_bindBuffer(c, stage, r,
                        builtin ? job->options->builtinBuffer : job->options->userBuffer);
    return shaderxc_addMembers(job, c, r, builtin);
}

static bool shaderxc_reflectBlocks(shaderxc_Job *job, shaderxc_Cross *x, shaderxc_Stage stage) {
    spvc_reflected_resource const *list = NULL;
    size_t count = 0;
    spvc_resources_get_resource_list_for_type(x->resources, SPVC_RESOURCE_TYPE_UNIFORM_BUFFER,
                                              &list, &count);
    for (size_t i = 0; i < count; i++) {
        if (!shaderxc_reflectBlock(job, x->compiler, stage, &list[i])) {
            return false;
        }
    }
    return true;
}

/* ---- reflection: samplers, one slot each across both stages -------------- */

static int shaderxc_compareTextures(void const *a, void const *b) {
    return strcmp(((shaderxc_Texture const *)a)->name, ((shaderxc_Texture const *)b)->name);
}

static void shaderxc_addTextures(shaderxc_Result *out, shaderxc_Cross *x) {
    spvc_reflected_resource const *list = NULL;
    size_t count = 0;
    spvc_resources_get_resource_list_for_type(x->resources, SPVC_RESOURCE_TYPE_SAMPLED_IMAGE, &list,
                                              &count);
    for (size_t i = 0; i < count && out->textureCount < SHADERXC_MAX_TEXTURES; i++) {
        if (shaderxc_findTexture(out, list[i].name)) {
            continue;
        }
        shaderxc_Texture *t = &out->textures[out->textureCount++];
        memset(t, 0, sizeof *t);
        snprintf(t->name, sizeof t->name, "%s", list[i].name);
        t->set = spvc_compiler_get_decoration(x->compiler, list[i].id, SpvDecorationDescriptorSet);
        t->binding = spvc_compiler_get_decoration(x->compiler, list[i].id, SpvDecorationBinding);
    }
}

/* The main sampler is slot 0, the others follow by name. */
static void shaderxc_assignSlots(shaderxc_Result *out, shaderxc_Options const *options) {
    char const *mainName = options->mainSampler ? options->mainSampler : DEFAULT_SAMPLER;
    int first = 0;
    for (int i = 0; i < out->textureCount; i++) {
        if (strcmp(out->textures[i].name, mainName) == 0) {
            shaderxc_Texture t = out->textures[0];
            out->textures[0] = out->textures[i];
            out->textures[i] = t;
            first = 1;
            break;
        }
    }
    qsort(out->textures + first, (size_t)(out->textureCount - first), sizeof(shaderxc_Texture),
          shaderxc_compareTextures);
    for (int i = 0; i < out->textureCount; i++) {
        out->textures[i].slot = first ? i : i + 1; /* no main sampler: slot 0 stays free */
        out->textures[i].mslTexture = options->textureBase + out->textures[i].slot;
        out->textures[i].mslSampler = out->textures[i].mslTexture;
    }
}

static void shaderxc_bindTextures(shaderxc_Result const *out, shaderxc_Cross *x,
                                  shaderxc_Stage stage) {
    spvc_reflected_resource const *list = NULL;
    size_t count = 0;
    spvc_resources_get_resource_list_for_type(x->resources, SPVC_RESOURCE_TYPE_SAMPLED_IMAGE, &list,
                                              &count);
    for (size_t i = 0; i < count; i++) {
        shaderxc_Texture const *t = shaderxc_findTexture(out, list[i].name);
        if (!t) {
            continue;
        }
        spvc_msl_resource_binding_2 b;
        spvc_msl_resource_binding_init_2(&b);
        b.stage = shaderxc_model(stage);
        b.desc_set =
            spvc_compiler_get_decoration(x->compiler, list[i].id, SpvDecorationDescriptorSet);
        b.binding = spvc_compiler_get_decoration(x->compiler, list[i].id, SpvDecorationBinding);
        b.count = 1;
        b.msl_texture = (unsigned)t->mslTexture;
        b.msl_sampler = (unsigned)t->mslSampler;
        spvc_compiler_msl_add_resource_binding_2(x->compiler, &b);
    }
}

/* Whether the fragment stage reads gl_FragCoord (see usesFragCoord). */
static bool shaderxc_readsFragCoord(spvc_resources res) {
    spvc_reflected_builtin_resource const *list = NULL;
    size_t count = 0;
    spvc_resources_get_builtin_resource_list_for_type(res, SPVC_BUILTIN_RESOURCE_TYPE_STAGE_INPUT,
                                                      &list, &count);
    for (size_t i = 0; i < count; i++) {
        if (list[i].builtin == SpvBuiltInFragCoord) {
            return true;
        }
    }
    return false;
}

/* ---- MSL ----------------------------------------------------------------- */

static void shaderxc_mslOptions(spvc_compiler c, shaderxc_Stage stage, shaderxc_Options const *o) {
    spvc_compiler_options opts = NULL;
    spvc_compiler_create_compiler_options(c, &opts);
    int major = o->mslMajor ? o->mslMajor : DEFAULT_MSL_MAJOR;
    int minor = o->mslMajor ? o->mslMinor : DEFAULT_MSL_MINOR;
    spvc_compiler_options_set_uint(opts, SPVC_COMPILER_OPTION_MSL_VERSION,
                                   SPVC_MAKE_MSL_VERSION(major, minor, 0));
    spvc_compiler_options_set_uint(opts, SPVC_COMPILER_OPTION_MSL_PLATFORM,
                                   o->platform == SHADERXC_MSL_IOS ? SPVC_MSL_PLATFORM_IOS
                                                                   : SPVC_MSL_PLATFORM_MACOS);
    spvc_compiler_options_set_bool(opts, SPVC_COMPILER_OPTION_FIXUP_DEPTH_CONVENTION,
                                   o->fixupClipSpace);
    spvc_compiler_options_set_bool(opts, SPVC_COMPILER_OPTION_FLIP_VERTEX_Y, o->flipVertexY);
    if (o->pointSize && stage == SHADERXC_VERTEX) {
        spvc_compiler_options_set_bool(opts, SPVC_COMPILER_OPTION_MSL_ENABLE_POINT_SIZE_BUILTIN,
                                       SPVC_TRUE);
        spvc_compiler_options_set_bool(opts, SPVC_COMPILER_OPTION_MSL_ENABLE_POINT_SIZE_DEFAULT,
                                       SPVC_TRUE);
    }
    spvc_compiler_install_compiler_options(c, opts);
}

static bool shaderxc_emit(shaderxc_Job *job, shaderxc_Cross *x, shaderxc_Stage stage) {
    char const *source = NULL;
    shaderxc_bindTextures(job->out, x, stage);
    shaderxc_mslOptions(x->compiler, stage, job->options);
    if (spvc_compiler_compile(x->compiler, &source) != SPVC_SUCCESS) {
        return shaderxc_crossError(job, stage, x->context);
    }
    job->out->msl[stage] = strdup(source);
    snprintf(
        job->out->entry[stage], SHADERXC_ENTRY_LEN, "%s",
        spvc_compiler_get_cleansed_entry_point_name(x->compiler, "main", shaderxc_model(stage)));
    return job->out->msl[stage] != NULL || shaderxc_crossError(job, stage, NULL);
}

static int shaderxc_compareUniforms(void const *a, void const *b) {
    return strcmp(((shaderxc_Uniform const *)a)->name, ((shaderxc_Uniform const *)b)->name);
}

static bool shaderxc_cross(shaderxc_Job *job, shaderxc_Cross x[SHADERXC_STAGES]) {
    bool ok = true;
    for (int s = 0; s < SHADERXC_STAGES && ok; s++) {
        ok = shaderxc_openCross(job, (shaderxc_Stage)s, &x[s]) &&
             shaderxc_reflectBlocks(job, &x[s], (shaderxc_Stage)s);
    }
    for (int s = 0; s < SHADERXC_STAGES && ok; s++) {
        shaderxc_addTextures(job->out, &x[s]);
    }
    if (ok) {
        shaderxc_assignSlots(job->out, job->options);
    }
    for (int s = 0; s < SHADERXC_STAGES && ok; s++) {
        ok = shaderxc_emit(job, &x[s], (shaderxc_Stage)s);
    }
    if (ok) {
        job->out->usesFragCoord = shaderxc_readsFragCoord(x[SHADERXC_FRAGMENT].resources);
        qsort(job->out->uniforms, (size_t)job->out->uniformCount, sizeof(shaderxc_Uniform),
              shaderxc_compareUniforms);
    }
    return ok;
}

/* ---- the entry points ---------------------------------------------------- */

shaderxc_Status shaderxc_translate(char const *vertex, char const *fragment,
                                   shaderxc_Options const *options, shaderxc_Result *out, char *err,
                                   size_t errlen) {
    shaderxc_Job job = {options, out, SHADERXC_OK, err, errlen};
    shaderxc_Cross x[SHADERXC_STAGES];
    char const *code[SHADERXC_STAGES] = {vertex, fragment};
    memset(out, 0, sizeof *out);
    memset(x, 0, sizeof x);
    if (errlen > 0) {
        err[0] = '\0';
    }
    bool ok = shaderxc_toSpirv(&job, code) && shaderxc_cross(&job, x);
    for (int s = 0; s < SHADERXC_STAGES; s++) {
        shaderxc_closeCross(&x[s]);
    }
    if (!ok) {
        shaderxc_fail(&job, SHADERXC_LINK_ERROR, "the shader could not be translated");
        shaderxc_free(out);
    }
    return job.status;
}

shaderxc_Status shaderxc_translateLove(char const *vertexBody, char const *fragmentBody,
                                       shaderxc_Options const *options, shaderxc_Result *out,
                                       char *err, size_t errlen) {
    char *vertex = shaderxc_wrapLove(SHADERXC_VERTEX, vertexBody);
    char *fragment = shaderxc_wrapLove(SHADERXC_FRAGMENT, fragmentBody);
    shaderxc_Status status = SHADERXC_LINK_ERROR;
    if (vertex && fragment) {
        status = shaderxc_translate(vertex, fragment, options, out, err, errlen);
    } else {
        memset(out, 0, sizeof *out);
        snprintf(err, errlen, "out of memory");
    }
    free(vertex);
    free(fragment);
    return status;
}

void shaderxc_free(shaderxc_Result *result) {
    for (int s = 0; s < SHADERXC_STAGES; s++) {
        free(result->msl[s]);
        free(result->spirv[s]);
    }
    free(result->warnings);
    memset(result, 0, sizeof *result);
}

shaderxc_Uniform const *shaderxc_findUniform(shaderxc_Result const *result, char const *name) {
    for (int i = 0; i < result->uniformCount; i++) {
        if (strcmp(result->uniforms[i].name, name) == 0) {
            return &result->uniforms[i];
        }
    }
    return NULL;
}

shaderxc_Texture const *shaderxc_findTexture(shaderxc_Result const *result, char const *name) {
    for (int i = 0; i < result->textureCount; i++) {
        if (strcmp(result->textures[i].name, name) == 0) {
            return &result->textures[i];
        }
    }
    return NULL;
}

/* ---- love.shader.send values into a block -------------------------------- */

static void shaderxc_put(uint8_t *dst, shaderxc_BaseType type, float value) {
    if (type == SHADERXC_FLOAT) {
        memcpy(dst, &value, sizeof value);
        return;
    }
    int32_t i = type == SHADERXC_BOOL ? (value != 0.0f) : (int32_t)value;
    memcpy(dst, &i, sizeof i);
}

void shaderxc_pack(shaderxc_Uniform const *u, uint8_t *block, float const *values, int count) {
    int columns = u->columns > 0 ? u->columns : 1;
    int perElement = u->components * columns;
    int elements = u->arraySize > 0 ? u->arraySize : 1;
    int columnStride = u->matrixStride > 0 ? u->matrixStride : u->components * (int)sizeof(float);
    int elementStride = u->arrayStride > 0 ? u->arrayStride : columnStride * columns;
    for (int k = 0; k < count && k < perElement * elements; k++) {
        int element = k / perElement;
        int column = (k % perElement) / u->components;
        int row = k % u->components;
        int at = u->offset + element * elementStride + column * columnStride;
        shaderxc_put(block + at + row * (int)sizeof(float), u->baseType, values[k]);
    }
}
