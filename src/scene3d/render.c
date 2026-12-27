// Desktop OpenGL pass for static GLB meshes. Keeps the 2D CLove pipeline independent.
#include "scene.h"
#include "frustum.h"
#include "../include/graphics.h"
#include "../include/filesystem.h"
#include "../include/stb_image.c"
#define CGLTF_IMPLEMENTATION
#include "../3rdparty/cgltf/cgltf.h"
#include <limits.h>
#include <math.h>

// The largest image side a GLB may carry (OpenGL ES 3.0 guarantees 2048; every
// iPhone and Mac takes 4096), and the channels every image is decoded to.
enum { MAX_IMAGE_SIDE = 4096, RGBA_CHANNELS = 4 };

typedef struct {
    float xyz[3], uv[2], rgb[4];
} Vertex;
typedef struct {
    int first, count;
    GLuint texture;
    float tint[4];
} Part;
struct SceneMesh {
    char *name;
    int count;
    Part *parts;
    float radius;
    GLuint vao; // 0 once view_unload() has given the mesh back
};
typedef struct Library {
    char *path;
    struct Library *next;
    GLuint vao, vbo, *textures;
    int ntex, nmodels;
    Part *parts;
    SceneMesh *models;
} Library;

static struct {
    Library *primary;
    // Given back already. Instances still point at their meshes, so the names
    // and counts (some hundred bytes a file) stay until the scene goes.
    Library *unloaded;
    GLuint shader, bound;
    GLint program, buffer, array, active, tex, depthFunc;
    GLboolean depth, mask;
    bool drawing;
    SceneFrustum view;
    GLint basis, eye, clockTime, lens, parent, grain;
    GLint offset, rotation, size, tint, layer, lit, sky, sun, eclipse;
} v;

// GLSL 3.30 core on desktop GL, GLSL ES 3.00 on OpenGL ES 3.0 (iOS): the same
// language here apart from the version line and ES's precision qualifiers.
// Both stages declare `layer` and the floats, so both get highp: a uniform
// the two stages see with different precisions fails to link on ES.
#ifdef CLOVE_ES
#define SCENE_GLSL "#version 300 es\nprecision highp float;\nprecision highp int;\n"
#else
#define SCENE_GLSL "#version 330 core\n"
#endif

// Layers: 0 world, 1 sky, 2 moving water, 3 view model, 4 painted sky.
static const char *vs = SCENE_GLSL
    "layout(location=0) in vec3 p; layout(location=1) in vec2 uv; layout(location=2) in vec4 rgb;"
    "uniform vec3 eye, offset; uniform mat3 basis; uniform vec2 lens; uniform vec4 rotation;"
    "uniform float size, clockTime; uniform int layer;"
    "out vec2 st; out vec4 paint; out float mist; out vec3 ray;"
    "void main(){"
    " vec3 a=p*size; vec3 b=rotation.xyz;"
    " vec3 world=offset+a+2.*cross(b,cross(b,a)+rotation.w*a);"
    " vec3 q=layer==3 ? vec3(world.xy,-world.z) : basis*(world-eye);"
    " gl_Position=vec4(q.xy*lens,q.z*1.0004-0.080016,q.z);"
    " if(layer==4) gl_Position.z=gl_Position.w;"
    " st=uv; if(layer==2) st+=clockTime*vec2(.014,.028);"
    " ray=world-eye;"
    " paint=rgb; mist=layer==1 ? 0. : smoothstep(18.,115.,layer==4 ? 50. : length(q))*.87;"
    "}";
static const char *fs = SCENE_GLSL
    "in vec2 st; in vec4 paint; in float mist; uniform sampler2D atlas; uniform vec4 tint;"
    "uniform bool lit; uniform int layer; uniform vec3 sky[4]; uniform vec4 sun;"
    "uniform float eclipse, grain; uniform vec4 parent; in vec3 ray; out vec4 color;"
    // A banded planet behind the painted storm. The cloud texture masks
    // the limb and the same sun direction lights the water and horizon.
    "vec3 seaFog(vec3 d){"
    " float litSide=smoothstep(.22,1.,dot(sun.xyz,d));"
    " return mix(sky[0],sky[1],(.54+.36*litSide)*(1.-eclipse*.36));"
    "}"
    "vec3 twilightSky(vec3 cloud) {"
    " vec3 d=normalize(ray);"
    " float pale=dot(cloud,vec3(.24,.62,.14));"
    " float low=1.-smoothstep(.0,.47,d.y);"
    " float facing=smoothstep(.22,1.,dot(sun.xyz,d));"
    " float warm=low*(.38+.62*facing)*(1.-eclipse);"
    " vec3 cold=mix(.56*sky[0],vec3(.36,.43,.58),pale)*(1.-eclipse*.58);"
    " vec3 sunset=mix(sky[1]*.19,sky[1]*1.18,smoothstep(.17,.73,pale));"
    " vec3 c=mix(cold,sunset,warm*(.44+.56*smoothstep(.16,.47,pale)));"
    " c+=vec3(.22,.22,.11)*warm*smoothstep(.58,.94,cloud.r);"
    " float dist=length(d-parent.xyz)/(2.*sin(.5*parent.w));"
    " if(dist<1.){"
    "   float depth=sqrt(max(0.,1.-dist*dist));"
    "   float lat=(d.y-.29*d.x)/parent.w+.095*depth;"
    "   float bands=.046*sin(lat*43.)+.021*sin(lat*108.+sin(lat*53.));"
    "   float day=smoothstep(.03,.44,dot(d-parent.xyz,sun.xyz)*1.8-depth*.25+.16);"
    "   vec3 planet=mix(.62*sky[0],sky[1],day*.86)*(1.+bands);"
    "   planet+=sky[2]*pow(1.-depth,3.)*(.13+.59*day);"
    "   float gaps=smoothstep(.12,.38,pale)*(1.-smoothstep(.43,.75,pale));"
    "   float limb=(1.-smoothstep(.992,1.,dist))*smoothstep(.04,.19,d.y);"
    "   c=mix(c,planet,limb*(.28+.47*gaps)*(1.-eclipse*.56));"
    " }"
    " return mix(seaFog(d),c,smoothstep(-.044,.089,d.y));"
    "}"
    // A fixed screen-space dither avoids temporal shimmer. UI is a later pass.
    "float textureGrain(vec3 c){"
    " float mid=smoothstep(.025,.16,c.g)*(1.-smoothstep(.4,.8,c.g));"
    " vec3 p=fract(gl_FragCoord.xyx*.1031);"
    " p+=dot(p,p.yzx+33.33);"
    " return (fract((p.x+p.y)*p.z)-.5)*grain*mid;"
    "}"
    "vec3 skyColor(){"
    " vec3 d=normalize(ray);"
    " vec3 base=mix(sky[1],sky[0],smoothstep(0.,.36,d.y));"
    " float r=distance(d,sun.xyz);"
    " if(r>=sun.w) return base;"
    " vec3 right=normalize(vec3(-sun.z,0.,sun.x));"
    " float cover=distance(d,sun.xyz+right*sun.w*2.*(1.-eclipse));"
    " if(cover<sun.w*.91) return mix(sky[0],sky[3],.22);"
    " return mix(sky[2],vec3(1.),.38);"
    "}"
    "void main(){"
    " if(lit && layer==1){ color=vec4(skyColor(),1.); return; }"
    " vec4 c=texture(atlas,st)*paint*tint; if(c.a<.08) discard;"
    " vec3 cloud=c.rgb;"
    " vec3 haze=vec3(.69,.84,.93);"
    " if(lit){"
    "   float exposure=smoothstep(.15,.93,paint.g);"
    "   vec3 shade=mix(sky[3],sky[2],.27+.73*exposure);"
    "   c.rgb=c.rgb*shade + sky[3]*(.13-.09*exposure);"
    "   haze=sky[1];"
    "   if(layer==4) c.rgb=mix(c.rgb,sky[0],eclipse*.54);"
    " }"
    " vec3 rgb=mix(c.rgb,haze,mist);"
    " if(lit && parent.w>0.){"
    "   if(layer==4) rgb=twilightSky(cloud);"
    "   else {"
    "     rgb=rgb*vec3(1.09,1.05,1.13)-vec3(.024,.014,.006);"
    "     rgb+=vec3(.08,.013,-.012)*smoothstep(.27,.75,c.r)*(1.-eclipse);"
    "   }"
    "   if(layer==2) rgb=mix(rgb,seaFog(normalize(ray)),smoothstep(.42,.84,mist));"
    "   rgb+=textureGrain(rgb);"
    " }"
    " color=vec4(rgb,c.a);}";

static GLuint compile(GLenum type, const char *source) {
    GLuint id = glCreateShader(type);
    glShaderSource(id, 1, &source, NULL);
    glCompileShader(id);
    GLint ok;
    glGetShaderiv(id, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[1024];
        glGetShaderInfoLog(id, sizeof log, NULL, log);
        fprintf(stderr, "CLove 3D: %s\n", log);
        glDeleteShader(id);
        return 0;
    }
    return id;
}

#define U(name) glGetUniformLocation(v.shader, #name)
static bool setup(void) {
    GLuint a = compile(GL_VERTEX_SHADER, vs), b = compile(GL_FRAGMENT_SHADER, fs);
    v.shader = glCreateProgram();
    if (a) {
        glAttachShader(v.shader, a);
        glDeleteShader(a);
    }
    if (b) {
        glAttachShader(v.shader, b);
        glDeleteShader(b);
    }
    if (!a || !b) return false;
    glLinkProgram(v.shader);
    GLint ok;
    glGetProgramiv(v.shader, GL_LINK_STATUS, &ok);
    if (!ok) {
        char log[1024];
        glGetProgramInfoLog(v.shader, sizeof log, NULL, log);
        fprintf(stderr, "CLove 3D: %s\n", log);
        return false;
    }
    v.basis = U(basis);
    v.eye = U(eye);
    v.clockTime = U(clockTime);
    v.lens = U(lens);
    v.offset = U(offset);
    v.rotation = U(rotation);
    v.size = U(size);
    v.layer = U(layer);
    v.tint = U(tint);
    v.lit = U(lit);
    v.sky = U(sky);
    v.sun = U(sun);
    v.eclipse = U(eclipse);
    v.parent = U(parent);
    v.grain = U(grain);
    GLint samples = 0;
    glGetIntegerv(GL_SAMPLES, &samples);
    if (SDL_getenv("CLOVE_SCREENSHOT"))
        printf("OpenGL framebuffer samples %d\n", samples);
    return true;
}

static void upload_texture(GLuint id, int w, int h, const unsigned char *pixels) {
    glBindTexture(GL_TEXTURE_2D, id);
    // Every level is asked for before level 0 has its pixels: Apple's driver
    // otherwise makes the texture without them, and to add them later keeps a
    // copy of the picture in the process for as long as the texture lives.
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    int levels = 1;
    for (int side = w > h ? w : h; side > 1; side >>= 1, levels++)
        glTexImage2D(GL_TEXTURE_2D, levels, GL_RGBA8, w >> levels ? w >> levels : 1,
                     h >> levels ? h >> levels : 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
    glGenerateMipmap(GL_TEXTURE_2D);
}

// The pictures and the vertices: nearly all of what a library weighs.
static void library_release(Library *lib) {
    if (lib->textures) glDeleteTextures(lib->ntex, lib->textures);
    free(lib->textures);
    lib->textures = NULL;
    if (lib->vbo) glDeleteBuffers(1, &lib->vbo);
    if (lib->vao) glDeleteVertexArrays(1, &lib->vao);
    lib->vbo = lib->vao = 0;
}

static void library_free(Library *lib) {
    for (int i = 0; i < lib->nmodels; i++)
        SDL_free(lib->models[i].name);
    free(lib->models);
    free(lib->parts);
    library_release(lib);
    SDL_free(lib->path);
    free(lib);
}

// The exporter shares one sampler per image. Keep the existing linear
// defaults for assets that do not explicitly request crisp magnification.
static void apply_pixel_filters(const cgltf_data *data, Library *lib) {
    for (size_t i = 0; i < data->textures_count; ++i) {
        const cgltf_texture *t = &data->textures[i];
        if (!t->image || !t->sampler || t->sampler->mag_filter != cgltf_filter_type_nearest)
            continue;
        glBindTexture(GL_TEXTURE_2D, lib->textures[1 + cgltf_image_index(data, t->image)]);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        if (t->sampler->min_filter == cgltf_filter_type_nearest_mipmap_linear)
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST_MIPMAP_LINEAR);
    }
}

static bool upload(cgltf_data *d, Library *lib) {
    if (!d->meshes_count || d->meshes_count > 1024 || d->images_count > 256) return false;
    size_t n = 0, parts = 0;
    for (size_t m = 0; m < d->meshes_count; m++) {
        cgltf_mesh *mesh = &d->meshes[m];
        if (!mesh->name) return false;
        for (size_t j = 0; j < mesh->primitives_count; j++) {
            cgltf_primitive *p = &mesh->primitives[j];
            const cgltf_accessor *pos = cgltf_find_accessor(p, cgltf_attribute_type_position, 0);
            if (!pos || p->type != cgltf_primitive_type_triangles) return false;
            size_t count = p->indices ? p->indices->count : pos->count;
            if (count % 3 || count > 4000000 - n) return false;
            n += count;
            parts++;
        }
    }
    lib->ntex = (int)d->images_count + 1;
    lib->textures = calloc(lib->ntex, sizeof(GLuint));
    lib->models = calloc(d->meshes_count, sizeof(SceneMesh));
    lib->parts = calloc(parts, sizeof(Part));
    if (!lib->models || !lib->textures || !lib->parts) return false;
    glGenTextures(lib->ntex, lib->textures);
    upload_texture(lib->textures[0], 1, 1, (unsigned char[]){255, 255, 255, 255});
    for (int i = 1; i < lib->ntex; i++) {
        cgltf_buffer_view *bv = d->images[i - 1].buffer_view;
        if (!bv || bv->size > INT_MAX) return false;
        const unsigned char *src = cgltf_buffer_view_data(bv);
        // Checked against INT_MAX above: stb_image takes an int length.
        int w, h, ch, bytes = (int)bv->size;
        if (!src || !stbi_info_from_memory(src, bytes, &w, &h, &ch) || w > MAX_IMAGE_SIDE ||
            h > MAX_IMAGE_SIDE)
            return false;
        unsigned char *pixels = stbi_load_from_memory(src, bytes, &w, &h, &ch, RGBA_CHANNELS);
        if (!pixels) return false;
        upload_texture(lib->textures[i], w, h, pixels);
        stbi_image_free(pixels);
    }
    apply_pixel_filters(d, lib);
    Vertex *vertices = calloc(n, sizeof(Vertex));
    if (!vertices) return false;
    int k = 0, part = 0;
    bool ok = false;
    for (size_t m = 0; m < d->meshes_count; m++) {
        cgltf_mesh *mesh = &d->meshes[m];
        SceneMesh *model = &lib->models[lib->nmodels++];
        model->name = SDL_strdup(mesh->name);
        if (!model->name) goto done;
        model->parts = &lib->parts[part];
        model->count = (int)mesh->primitives_count;
        float radiusSquared = 0;
        for (size_t j = 0; j < mesh->primitives_count; j++) {
            cgltf_primitive *p = &mesh->primitives[j];
            const cgltf_accessor *pos = cgltf_find_accessor(p, cgltf_attribute_type_position, 0);
            const cgltf_accessor *uv = cgltf_find_accessor(p, cgltf_attribute_type_texcoord, 0);
            const cgltf_accessor *color = cgltf_find_accessor(p, cgltf_attribute_type_color, 0);
            Part *out = &lib->parts[part++];
            *out =
                (Part){k, (int)(p->indices ? p->indices->count : pos->count), lib->textures[0], {1, 1, 1, 1}};
            if (p->material && p->material->has_pbr_metallic_roughness) {
                cgltf_pbr_metallic_roughness *mat = &p->material->pbr_metallic_roughness;
                cgltf_texture *t = mat->base_color_texture.texture;
                if (t && t->image) out->texture = lib->textures[1 + cgltf_image_index(d, t->image)];
                memcpy(out->tint, mat->base_color_factor, sizeof out->tint);
            }
            for (int i = 0; i < out->count; i++) {
                size_t idx = p->indices ? cgltf_accessor_read_index(p->indices, i) : (size_t)i;
                Vertex *a = &vertices[k++];
                for (int c = 0; c < 4; c++)
                    a->rgb[c] = 1;
                if (idx >= pos->count || !cgltf_accessor_read_float(pos, idx, a->xyz, 3) ||
                    (uv && !cgltf_accessor_read_float(uv, idx, a->uv, 2)) ||
                    (color && !cgltf_accessor_read_float(color, idx, a->rgb, 4)))
                    goto done;
                b3Vec3 local = {a->xyz[0], a->xyz[1], a->xyz[2]};
                radiusSquared = fmaxf(radiusSquared, b3LengthSquared(local));
            }
        }
        // About the local origin so any rotation leaves the bound unchanged.
        model->radius = sqrtf(radiusSquared);
    }
    glGenVertexArrays(1, &lib->vao);
    glBindVertexArray(lib->vao);
    glGenBuffers(1, &lib->vbo);
    glBindBuffer(GL_ARRAY_BUFFER, lib->vbo);
    glBufferData(GL_ARRAY_BUFFER, n * sizeof(Vertex), vertices, GL_STATIC_DRAW);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), 0);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void *)offsetof(Vertex, uv));
    glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void *)offsetof(Vertex, rgb));
    for (int i = 0; i < 3; i++)
        glEnableVertexAttribArray(i);
    for (int i = 0; i < lib->nmodels; i++)
        lib->models[i].vao = lib->vao;
    ok = true;
done:
    free(vertices);
    return ok;
}

static Library *library_load(const char *file) {
    Library *lib = calloc(1, sizeof *lib);
    if (!lib) return NULL;
    lib->path = SDL_strdup(file);
    char *bytes = NULL;
    int len = filesystem_read(file, &bytes);
    cgltf_options opt = {.type = cgltf_file_type_glb};
    cgltf_data *d = NULL;
    bool ok = false;
    // No disk or URL resolution. All geometry and images must be in the GLB.
    if (len > 0 && cgltf_parse(&opt, bytes, len, &d) == cgltf_result_success && d->buffers_count == 1 &&
        !d->buffers[0].uri && cgltf_load_buffers(&opt, d, NULL) == cgltf_result_success &&
        cgltf_validate(d) == cgltf_result_success) {
        GLint tex, vao, buffer;
        glGetIntegerv(GL_TEXTURE_BINDING_2D, &tex);
        glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &vao);
        glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &buffer);
        ok = lib->path && upload(d, lib);
        glBindVertexArray(vao);
        glBindBuffer(GL_ARRAY_BUFFER, buffer);
        glBindTexture(GL_TEXTURE_2D, tex);
    }
    cgltf_free(d);
    free(bytes);
    if (!ok) {
        library_free(lib);
        return NULL;
    }
    return lib;
}

bool view_load(const char *file) {
    v.primary = library_load(file);
    if (v.primary && setup()) return true;
    view_free();
    return false;
}

const SceneMesh *view_mesh(const char *file, const char *name) {
    Library *lib = v.primary;
    if (!lib) return NULL;
    if (file) {
        while (lib->next && strcmp(lib->path, file))
            lib = lib->next;
        if (strcmp(lib->path, file)) {
            lib->next = library_load(file);
            lib = lib->next;
            if (!lib) return NULL;
        }
    }
    if (!name) return lib->nmodels == 1 ? lib->models : NULL;
    for (int i = 0; i < lib->nmodels; i++)
        if (!strcmp(lib->models[i].name, name)) return &lib->models[i];
    return NULL;
}

bool view_mesh_live(const SceneMesh *mesh) { return mesh->vao != 0; }

bool view_unload(const char *file) {
    // The primary library is the scene's own: it goes with the scene.
    if (!v.primary || v.drawing) return false;
    for (Library **at = &v.primary->next; *at; at = &(*at)->next) {
        Library *lib = *at;
        if (strcmp(lib->path, file)) continue;
        *at = lib->next;
        library_release(lib);
        for (int i = 0; i < lib->nmodels; i++)
            lib->models[i].vao = 0;
        lib->next = v.unloaded;
        v.unloaded = lib;
        return true;
    }
    return false;
}

void view_begin(b3Vec3 eye, float yaw, float pitch, float time) {
    glGetIntegerv(GL_CURRENT_PROGRAM, &v.program);
    glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &v.buffer);
    glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &v.array);
    glGetIntegerv(GL_ACTIVE_TEXTURE, &v.active);
    glActiveTexture(GL_TEXTURE0);
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &v.tex);
    glGetBooleanv(GL_DEPTH_WRITEMASK, &v.mask);
    glGetIntegerv(GL_DEPTH_FUNC, &v.depthFunc);
    v.depth = glIsEnabled(GL_DEPTH_TEST);
    v.drawing = true;
    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_TRUE);
    glDepthFunc(GL_LEQUAL);
    glClear(GL_DEPTH_BUFFER_BIT);
    glUseProgram(v.shader);
    v.bound = v.primary->vao;
    glBindVertexArray(v.bound);
    float c = cosf(yaw), s = sinf(yaw), u = cosf(pitch), t = sinf(pitch);
    float basis[] = {c, -s * t, s * u, 0, u, t, s, c * t, -c * u};
    glUniformMatrix3fv(v.basis, 1, GL_FALSE, basis);
    glUniform3f(v.eye, eye.x, eye.y, eye.z);
    glUniform1i(v.lit, GL_FALSE);
    glUniform1f(v.clockTime, time);
    const float lensY = 1.6f;
    float lensX = lensY * graphics_getHeight() / fmaxf(1, graphics_getWidth());
    glUniform2f(v.lens, lensX, lensY);
    v.view = scene_frustum(eye, (b3Vec3){c, 0, s}, (b3Vec3){-s * t, u, c * t},
                           (b3Vec3){s * u, t, -c * u}, lensX, lensY);
}

void view_lighting(const SceneLighting *light) {
    glUniform1i(v.lit, GL_TRUE);
    glUniform3fv(v.sky, SKY_COUNT, &light->color[0][0]);
    glUniform4f(v.sun, light->sun.x, light->sun.y, light->sun.z, light->radius);
    glUniform1f(v.eclipse, light->eclipse);
    glUniform4f(v.parent, light->parent.x, light->parent.y, light->parent.z, light->parentRadius);
    glUniform1f(v.grain, light->grain);
}

bool view_draw(const char *name, b3Vec3 pos, b3Quat q, float scale, int layer) {
    return view_draw_mesh(view_mesh(NULL, name), pos, q, scale, layer);
}

bool view_draw_mesh(const SceneMesh *m, b3Vec3 pos, b3Quat q, float scale, int layer) {
    if (!m || !m->vao || !v.drawing)
        return false;
    if (layer == LAYER_WORLD && scene_outside(&v.view, pos, m->radius * scale))
        return true;
    if (v.bound != m->vao) {
        v.bound = m->vao;
        glBindVertexArray(v.bound);
    }
    if (layer == LAYER_TOOL)
        glClear(GL_DEPTH_BUFFER_BIT);
    glUniform1i(v.layer, layer);
    glUniform1f(v.size, scale);
    glUniform3f(v.offset, pos.x, pos.y, pos.z);
    glUniform4f(v.rotation, q.v.x, q.v.y, q.v.z, q.s);
    for (int j = 0; j < m->count; j++) {
        Part *p = &m->parts[j];
        glUniform4fv(v.tint, 1, p->tint);
        glBindTexture(GL_TEXTURE_2D, p->texture);
        glDrawArrays(GL_TRIANGLES, p->first, p->count);
    }
    return true;
}

void view_end(void) {
    if (!v.drawing)
        return;
    if (!v.depth)
        glDisable(GL_DEPTH_TEST);
    glDepthMask(v.mask);
    glDepthFunc(v.depthFunc);
    glBindTexture(GL_TEXTURE_2D, v.tex);
    glActiveTexture(v.active);
    glBindVertexArray(v.array);
    glBindBuffer(GL_ARRAY_BUFFER, v.buffer);
    glUseProgram(v.program);
    v.drawing = false;
}

void view_free(void) {
    view_end();
    Library *lists[] = {v.primary, v.unloaded};
    for (int i = 0; i < 2; i++) {
        for (Library *next, *lib = lists[i]; lib; lib = next) {
            next = lib->next;
            library_free(lib);
        }
    }
    if (v.shader) glDeleteProgram(v.shader);
    memset(&v, 0, sizeof v);
}
