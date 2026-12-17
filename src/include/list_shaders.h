#pragma once
#define DEFAULT_SAMPLER "tex"

/* GLSL 3.30 core on desktop GL 3.3, GLSL ES 3.00 on OpenGL ES 3.0 (iOS). The
 * two languages are the same for everything these headers use -- in/out,
 * layout(location), texture() -- except that ES wants the version string it
 * knows and a default float precision in the fragment stage. highp is
 * guaranteed in ES 3.0 fragment shaders, so a desktop shader keeps its
 * precision. */
#ifdef CLOVE_ES
#define CLOVE_GLSL_VERTEX_PREAMBLE "#version 300 es\nprecision highp float;\n"
#define CLOVE_GLSL_FRAGMENT_PREAMBLE "#version 300 es\nprecision highp float;\nprecision highp int;\n"
/* GL_POINTS: desktop GL takes the size from glPointSize (1), OpenGL ES only
 * from the vertex shader -- without it a point's size is undefined and may
 * draw nothing. */
#define CLOVE_GLSL_POINT_SIZE "  gl_PointSize = 1.0;\n"
#else
#define CLOVE_GLSL_VERTEX_PREAMBLE "#version 330 core\n"
#define CLOVE_GLSL_FRAGMENT_PREAMBLE "#version 330 core\n"
#define CLOVE_GLSL_POINT_SIZE ""
#endif

static GLchar const defaultVertexSource[] =
        "vec4 position(mat4 transform_projection, vec4 vertex_position) {\n"
        "  return transform_projection * vertex_position;\n"
        "}\n";

static GLchar const vertexHeader[] =
        CLOVE_GLSL_VERTEX_PREAMBLE
        /* LOVE declares a shader uniform with `extern`, which GLSL reserves.
         * Mapping it here is what lets a LOVE shader compile unchanged; a
         * shader that already says `uniform` is unaffected. */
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

static GLchar const vertexFooter[] =
        "void main() {\n"
        "gl_Position = projection * view * model * vec4(vPos * size, 0.1, 1.0);\n"
        /* textureRect is the quad's viewport: column 0 is the offset, column 1
         * the scale, both normalised. It was being uploaded but never applied,
         * so a quad shrank the rectangle it drew into without ever cropping the
         * texture - the whole image was squeezed into it. The default quad is
         * (0,0,1,1), which leaves the coordinates untouched. */
        "  fUV = textureRect[0] + vUV * textureRect[1];\n"
        "  fColor = vColor;\n"
        CLOVE_GLSL_POINT_SIZE
        "}\n";

static GLchar const defaultFragmentSource[] =
        "vec4 effect( vec4 color, Image tex, vec2 texture_coords, vec2 screen_coords ) {\n"
        "  return Texel(tex, texture_coords) * color;\n"
        "}\n";

static GLchar const fragmentHeader[] =
        CLOVE_GLSL_FRAGMENT_PREAMBLE
        "#define extern uniform\n"
        "#define Image sampler2D\n"
        "#define Texel(s, c) texture((s), (c))\n"
        "in vec2 fUV;\n"
        "in vec4 fColor;\n"
        "uniform Image " DEFAULT_SAMPLER ";\n"
        "uniform vec4 color;\n"
        "out vec4 FragColor;\n";

static GLchar const fragmentFooter[] =
        "void main() {\n"
        "  FragColor = effect(color * fColor, " DEFAULT_SAMPLER ", fUV,vec2(0.0, 0.0));\n"
        "}\n";

