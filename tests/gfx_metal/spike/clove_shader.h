/* CLove's shader wrapper, copied verbatim from CLove master 38b64791
 * src/include/list_shaders.h, plus CLove's three built-in effect bodies and
 * real user shaders from CLove's examples and Idolbreakers. */
#pragma once

#define CLOVE_DEFAULT_SAMPLER "tex"

static const char clove_vertex_body[] =
    "vec4 position(mat4 transform_projection, vec4 vertex_position) {\n"
    "  return transform_projection * vertex_position;\n"
    "}\n";

static const char clove_vertex_header[] = "#version 330 core\n"
                                          "#define extern uniform\n"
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

static const char clove_vertex_footer[] =
    "void main() {\n"
    "gl_Position = projection * view * model * vec4(vPos * size, 0.1, 1.0);\n"
    "  fUV = textureRect[0] + vUV * textureRect[1];\n"
    "  fColor = vColor;\n"
    "}\n";

static const char clove_fragment_header[] = "#version 330 core\n"
                                            "#define extern uniform\n"
                                            "#define Image sampler2D\n"
                                            "#define Texel(s, c) texture((s), (c))\n"
                                            "in vec2 fUV;\n"
                                            "in vec4 fColor;\n"
                                            "uniform Image " CLOVE_DEFAULT_SAMPLER ";\n"
                                            "uniform vec4 color;\n"
                                            "out vec4 FragColor;\n";

static const char clove_fragment_footer[] =
    "void main() {\n"
    "  FragColor = effect(color * fColor, " CLOVE_DEFAULT_SAMPLER ", fUV,vec2(0.0, 0.0));\n"
    "}\n";

/* list_shaders.h defaultFragmentSource */
static const char clove_effect_default[] =
    "vec4 effect( vec4 color, Image tex, vec2 texture_coords, vec2 screen_coords ) {\n"
    "  return Texel(tex, texture_coords) * color;\n"
    "}\n";

/* geometry.c plainColorShader (note the parameter named `texture`) */
static const char clove_effect_plain[] =
    "vec4 effect(vec4 color, Image texture, vec2 texture_coords, vec2 screen_cords ) {\n"
    "  return color;\n"
    "}\n";

/* opt/examples/fh/shaders/effects.fh effect_mix: two textures, extern Image + float */
static const char user_effect_mix[] =
    "extern Image other;"
    "extern float amount;"
    "vec4 effect(vec4 color, Image tex, vec2 uv, vec2 screen) {"
    "  return mix(Texel(tex, uv), Texel(other, uv), amount) * color;"
    "}";

/* opt/examples/fh/shaders/effects.fh effect_wave: an extern float per frame */
static const char user_effect_wave[] =
    "extern float time;"
    "vec4 effect(vec4 color, Image tex, vec2 uv, vec2 screen) {"
    "  vec2 p = uv + vec2(sin(uv.y * 20.0 + time * 4.0) * 0.03, 0.0);"
    "  return Texel(tex, p) * color;"
    "}";

/* Idolbreakers packages/orbitkit/layer.fh orbit_layer_shader: the hit flash
 * rides in vertex red above 1.0, so vertex colours must stay float. */
static const char user_effect_flash[] =
    "vec4 effect(vec4 c, Image tex, vec2 uv, vec2 screen_coords) {\n"
    "  vec4 p = Texel(tex, uv);\n"
    "  float n = floor(c.r * 0.5 + 0.25);\n"
    "  c.r = c.r - 2.0 * n;\n"
    "  return vec4(mix(p.rgb * c.rgb, vec3(1.0), n / 255.0), p.a * c.a);\n"
    "}\n";

/* Idolbreakers src/view/light.fh light_circle_shader, text built at run time
 * (the falloff number is spliced in by the game). */
static const char user_effect_light_fmt[] =
    "vec4 effect(vec4 c, Image tex, vec2 uv, vec2 screen_coords) {\n"
    "  float d = length(uv - vec2(0.5)) * 2.0;\n"
    "  float q = clamp((1.0 - d) * %s, 0.0, 1.0);\n"
    "  return vec4(1.0, 1.0, 1.0, q);\n"
    "}\n";
