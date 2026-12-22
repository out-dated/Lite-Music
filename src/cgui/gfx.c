#include "gfx.h"

#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#ifdef _WIN32
#define GLAD_GL_IMPLEMENTATION
#endif
#include "gl3.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct SVert {
    float x, y;
    float lx, ly;
    float hw, hh;
    float r0, r1, r2, r3;
    float cr, cg, cb, ca;
    float br, bg, bb, ba;
    float bw, soft;
} SVert;

typedef struct IVert {
    float x, y;
    float u, v;
    float lx, ly;
    float hw, hh;
    float rad;
    float mask;
    float cr, cg, cb, ca;
} IVert;

typedef struct Clip {
    int x, y, w, h;
} Clip;

struct Gfx {
    int w, h, fbw, fbh;
    float scale;

    GLuint shape_prog, image_prog, bg_prog, blur_prog;
    GLuint shape_vao, image_vao, vbo;
    GLuint fs_vao, fs_vbo;

    GLuint fbo, tex_a, tex_b;
    int bw, bh;

    GLuint cur_tex;
    unsigned int white;

    int u_shape_res;
    int u_image_res, u_image_tex;
    int u_bg_res, u_bg_cover, u_bg_has, u_bg_top, u_bg_bottom, u_bg_mix,
        u_bg_aspect, u_bg_time, u_bg_mode, u_bg_dim;
    int u_blur_tex, u_blur_dir;

    SVert *sv;
    int sv_count, sv_cap;
    IVert *iv;
    int iv_count, iv_cap;

    Clip clips[32];
    int clip_depth;

    /* Cached full-screen backdrop. It is rebuilt only when the song, theme
     * colors or window size change, not on every frame. */
    bool backdrop_valid;
    unsigned int bd_cover;
    float bd_aspect, bd_mix;
    float bd_top[3], bd_bottom[3];

    /* User background photo. It replaces the cover wash when tex is set. */
    unsigned int bg_user_tex;
    float bg_user_aspect, bg_user_blur, bg_user_dim;
    unsigned int bd_user_tex;
    float bd_user_aspect, bd_user_blur, bd_user_dim;

    bool in_frame;
};

static const char *SHAPE_VS =
    "#version 150\n"
    "in vec2 a_pos;\n"
    "in vec2 a_local;\n"
    "in vec2 a_half;\n"
    "in vec4 a_radii;\n"
    "in vec4 a_color;\n"
    "in vec4 a_border;\n"
    "in vec2 a_params;\n"
    "uniform vec2 u_res;\n"
    "out vec2 v_local; out vec2 v_half; out vec4 v_radii;\n"
    "out vec4 v_color; out vec4 v_border; out vec2 v_params;\n"
    "void main() {\n"
    "  vec2 p = a_pos / u_res * 2.0 - 1.0;\n"
    "  p.y = -p.y;\n"
    "  gl_Position = vec4(p, 0.0, 1.0);\n"
    "  v_local = a_local; v_half = a_half; v_radii = a_radii;\n"
    "  v_color = a_color; v_border = a_border; v_params = a_params;\n"
    "}\n";

static const char *SHAPE_FS =
    "#version 150\n"
    "in vec2 v_local; in vec2 v_half; in vec4 v_radii;\n"
    "in vec4 v_color; in vec4 v_border; in vec2 v_params;\n"
    "out vec4 frag;\n"
    "float sd_round(vec2 p, vec2 b, vec4 r) {\n"
    "  float rad = p.x < 0.0 ? (p.y < 0.0 ? r.x : r.w)\n"
    "                        : (p.y < 0.0 ? r.y : r.z);\n"
    "  vec2 q = abs(p) - b + rad;\n"
    "  return min(max(q.x, q.y), 0.0) + length(max(q, 0.0)) - rad;\n"
    "}\n"
    "void main() {\n"
    "  float d = sd_round(v_local, v_half, v_radii);\n"
    "  float aa = max(fwidth(d) * 0.9, 0.001);\n"
    "  float bw = v_params.x;\n"
    "  float soft = v_params.y;\n"
    "  if (soft > 0.0) {\n"
    "    float a = 1.0 - smoothstep(-soft, soft + aa, d);\n"
    "    frag = vec4(v_color.rgb, v_color.a * a);\n"
    "    return;\n"
    "  }\n"
    "  float outer = 1.0 - smoothstep(-aa, aa, d);\n"
    "  float inner = 1.0 - smoothstep(-aa, aa, d + bw);\n"
    "  vec4 fill = v_color;\n"
    "  if (bw > 0.0) {\n"
    "    fill = mix(v_border, v_color, inner / max(outer, 0.0001));\n"
    "  }\n"
    "  frag = vec4(fill.rgb, fill.a * outer);\n"
    "}\n";

static const char *IMAGE_VS =
    "#version 150\n"
    "in vec2 a_pos;\n"
    "in vec2 a_uv;\n"
    "in vec2 a_local;\n"
    "in vec2 a_half;\n"
    "in float a_radius;\n"
    "in float a_mask;\n"
    "in vec4 a_color;\n"
    "uniform vec2 u_res;\n"
    "out vec2 v_uv; out vec2 v_local; out vec2 v_half;\n"
    "out float v_radius; out float v_mask; out vec4 v_color;\n"
    "void main() {\n"
    "  vec2 p = a_pos / u_res * 2.0 - 1.0;\n"
    "  p.y = -p.y;\n"
    "  gl_Position = vec4(p, 0.0, 1.0);\n"
    "  v_uv = a_uv; v_local = a_local; v_half = a_half;\n"
    "  v_radius = a_radius; v_mask = a_mask; v_color = a_color;\n"
    "}\n";

static const char *IMAGE_FS =
    "#version 150\n"
    "in vec2 v_uv; in vec2 v_local; in vec2 v_half;\n"
    "in float v_radius; in float v_mask; in vec4 v_color;\n"
    "uniform sampler2D u_tex;\n"
    "out vec4 frag;\n"
    "void main() {\n"
    "  vec4 t = texture(u_tex, v_uv);\n"
    "  vec4 c = t * v_color;\n"
    "  if (v_mask > 0.5) {\n"
    "    float rad = v_radius;\n"
    "    vec2 q = abs(v_local) - v_half + rad;\n"
    "    float d = min(max(q.x, q.y), 0.0) + length(max(q, 0.0)) - rad;\n"
    "    float aa = max(fwidth(d) * 0.9, 0.001);\n"
    "    c.a *= 1.0 - smoothstep(-aa, aa, d);\n"
    "  }\n"
    "  frag = c;\n"
    "}\n";

static const char *BG_VS =
    "#version 150\n"
    "in vec2 a_pos;\n"
    "out vec2 v_uv;\n"
    "void main() {\n"
    "  gl_Position = vec4(a_pos, 0.0, 1.0);\n"
    "  v_uv = a_pos * 0.5 + 0.5;\n"
    "}\n";

static const char *BG_FS =
    "#version 150\n"
    "in vec2 v_uv;\n"
    "out vec4 frag;\n"
    "uniform vec2 u_res;\n"
    "uniform sampler2D u_cover;\n"
    "uniform float u_has, u_mix, u_aspect, u_time, u_mode, u_dim;\n"
    "uniform vec3 u_top, u_bottom;\n"
    "float hash(vec2 p) {\n"
    "  return fract(sin(dot(p, vec2(12.9898, 78.233))) * 43758.5453);\n"
    "}\n"
    "void main() {\n"
    "  float sa = u_res.x / max(u_res.y, 1.0);\n"
    "  vec3 base = mix(u_bottom, u_top, smoothstep(0.0, 1.0, v_uv.y));\n"
    "  vec3 outc = base;\n"
    "  if (u_mode > 0.5) {\n"
    "    float ia = u_aspect / max(sa, 0.0001);\n"
    "    vec2 tc = v_uv;\n"
    "    if (ia > 1.0) {\n"
    "      tc.x = (tc.x - 0.5) / ia + 0.5;\n"
    "    } else {\n"
    "      tc.y = (tc.y - 0.5) * ia + 0.5;\n"
    "    }\n"
    "    tc.y = 1.0 - tc.y;\n"
    "    vec3 art = texture(u_cover, clamp(tc, 0.002, 0.998)).rgb;\n"
    "    outc = art * (1.0 - clamp(u_dim, 0.0, 0.9));\n"
    "    float lightbase = smoothstep(0.55, 0.85, dot(base, vec3(0.3333)));\n"
    "    outc = mix(outc, base, 0.34 * lightbase);\n"
    "    float vv = length((v_uv - 0.5) * vec2(1.14, 1.0));\n"
    "    outc *= 1.0 - 0.34 * (1.0 - lightbase) * smoothstep(0.34, 1.0, vv);\n"
    "  } else if (u_has > 0.5) {\n"
    "    vec2 rel = v_uv - vec2(0.52, 0.46);\n"
    "    float ca = u_aspect / max(sa, 0.0001);\n"
    "    if (ca < 1.0) {\n"
    "      rel.x *= ca;\n"
    "    } else {\n"
    "      rel.y /= ca;\n"
    "    }\n"
    "    vec2 tc = rel + 0.5;\n"
    "    tc.y = 1.0 - tc.y;\n"
    "    vec3 art = texture(u_cover, clamp(tc, 0.002, 0.998)).rgb;\n"
    "    float luma = dot(art, vec3(0.2126, 0.7152, 0.0722));\n"
    "    art = mix(vec3(luma), art, 0.72) * 0.52;\n"
    "    outc = mix(base, art, u_mix);\n"
    "  }\n"
    "  if (u_mode < 0.5) {\n"
    "    float v = length((v_uv - 0.5) * vec2(1.18, 1.0));\n"
    "    outc *= 1.0 - 0.66 * smoothstep(0.24, 0.94, v);\n"
    "  }\n"
    "  frag = vec4(outc, 1.0);\n"
    "}\n";

static const char *BLUR_FS =
    "#version 150\n"
    "in vec2 v_uv;\n"
    "out vec4 frag;\n"
    "uniform sampler2D u_tex;\n"
    "uniform vec2 u_dir;\n"
    "void main() {\n"
    "  vec4 sum = vec4(0.0);\n"
    "  sum += texture(u_tex, v_uv - u_dir * 4.0) * 0.051;\n"
    "  sum += texture(u_tex, v_uv - u_dir * 3.0) * 0.0918;\n"
    "  sum += texture(u_tex, v_uv - u_dir * 2.0) * 0.1225;\n"
    "  sum += texture(u_tex, v_uv - u_dir * 1.0) * 0.1503;\n"
    "  sum += texture(u_tex, v_uv) * 0.1690;\n"
    "  sum += texture(u_tex, v_uv + u_dir * 1.0) * 0.1503;\n"
    "  sum += texture(u_tex, v_uv + u_dir * 2.0) * 0.1225;\n"
    "  sum += texture(u_tex, v_uv + u_dir * 3.0) * 0.0918;\n"
    "  sum += texture(u_tex, v_uv + u_dir * 4.0) * 0.051;\n"
    "  frag = sum;\n"
    "}\n";

static GLuint compile(GLenum type, const char *src, char *err, size_t n)
{
    GLuint sh = glCreateShader(type);
    GLint ok = 0;
    glShaderSource(sh, 1, &src, NULL);
    glCompileShader(sh);
    glGetShaderiv(sh, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[2048];
        glGetShaderInfoLog(sh, sizeof(log), NULL, log);
        if (err != NULL) {
            (void)snprintf(err, n, "shader: %s", log);
        }
        glDeleteShader(sh);
        return 0;
    }
    return sh;
}

static GLuint program(const char *vs, const char *fs, const char *attrs[],
                      int attr_count, char *err, size_t n)
{
    GLuint v = compile(GL_VERTEX_SHADER, vs, err, n);
    GLuint f = compile(GL_FRAGMENT_SHADER, fs, err, n);
    GLuint p;
    int i;

    if (v == 0 || f == 0) {
        if (v != 0) {
            glDeleteShader(v);
        }
        if (f != 0) {
            glDeleteShader(f);
        }
        return 0;
    }
    p = glCreateProgram();
    glAttachShader(p, v);
    glAttachShader(p, f);
    for (i = 0; i < attr_count; i++) {
        glBindAttribLocation(p, (GLuint)i, attrs[i]);
    }
    glLinkProgram(p);
    {
        GLint ok = 0;
        glGetProgramiv(p, GL_LINK_STATUS, &ok);
        if (!ok) {
            char log[2048];
            glGetProgramInfoLog(p, sizeof(log), NULL, log);
            if (err != NULL) {
                (void)snprintf(err, n, "link: %s", log);
            }
            glDeleteProgram(p);
            p = 0;
        }
    }
    glDeleteShader(v);
    glDeleteShader(f);
    return p;
}

static void make_target(Gfx *g)
{
    glGenFramebuffers(1, &g->fbo);
    glGenTextures(1, &g->tex_a);
    glGenTextures(1, &g->tex_b);
    glBindFramebuffer(GL_FRAMEBUFFER, g->fbo);
    glBindTexture(GL_TEXTURE_2D, g->tex_a);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, g->bw, g->bh, 0, GL_RGBA,
                 GL_UNSIGNED_BYTE, NULL);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glBindTexture(GL_TEXTURE_2D, g->tex_b);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, g->bw, g->bh, 0, GL_RGBA,
                 GL_UNSIGNED_BYTE, NULL);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0,
                           GL_TEXTURE_2D, g->tex_a, 0);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

bool gfx_init(Gfx *g, char *err, size_t err_size)
{
    static const char *shape_attrs[] = {"a_pos", "a_local", "a_half",
                                        "a_radii", "a_color", "a_border",
                                        "a_params"};
    static const char *image_attrs[] = {"a_pos",  "a_uv",   "a_local",
                                        "a_half", "a_radius", "a_mask",
                                        "a_color"};
    GLuint tex;
    unsigned char px[4] = {255, 255, 255, 255};

    memset(g, 0, sizeof(*g));
#ifdef _WIN32
    if (gladLoadGL((GLADloadfunc)glfwGetProcAddress) == 0) {
        (void)snprintf(err, err_size, "OpenGL 3.2 is not available");
        return false;
    }
#endif
    g->shape_prog = program(SHAPE_VS, SHAPE_FS, shape_attrs, 7, err,
                            err_size);
    if (g->shape_prog == 0) {
        return false;
    }
    g->image_prog = program(IMAGE_VS, IMAGE_FS, image_attrs, 7, err,
                            err_size);
    if (g->image_prog == 0) {
        return false;
    }
    g->bg_prog = program(BG_VS, BG_FS, (const char *[]){"a_pos"}, 1, err,
                         err_size);
    if (g->bg_prog == 0) {
        return false;
    }
    g->blur_prog = program(BG_VS, BLUR_FS, (const char *[]){"a_pos"}, 1, err,
                           err_size);
    if (g->blur_prog == 0) {
        return false;
    }

    glGenVertexArrays(1, &g->shape_vao);
    glGenVertexArrays(1, &g->image_vao);
    glGenBuffers(1, &g->vbo);

    glBindVertexArray(g->shape_vao);
    glBindBuffer(GL_ARRAY_BUFFER, g->vbo);
    {
        GLsizei stride = (GLsizei)sizeof(SVert);
        int i;
        for (i = 0; i < 7; i++) {
            int comps = (i == 3 || i == 4 || i == 5) ? 4 : 2;
            glEnableVertexAttribArray((GLuint)i);
            glVertexAttribPointer(
                (GLuint)i, comps, GL_FLOAT, GL_FALSE, stride,
                (const void *)(uintptr_t)(i == 0 ? 0
                                              : i == 1 ? 2 * sizeof(float)
                                              : i == 2 ? 4 * sizeof(float)
                                              : i == 3 ? 6 * sizeof(float)
                                              : i == 4 ? 10 * sizeof(float)
                                              : i == 5 ? 14 * sizeof(float)
                                                       : 18 * sizeof(float)));
        }
    }

    glBindVertexArray(g->image_vao);
    {
        GLsizei stride = (GLsizei)sizeof(IVert);
        int i;
        for (i = 0; i < 7; i++) {
            int comps = (i == 6) ? 4 : 1;
            if (i == 0 || i == 1 || i == 2 || i == 3) {
                comps = 2;
            }
            if (i == 2 || i == 3) {
                comps = 2;
            }
            glEnableVertexAttribArray((GLuint)i);
            glVertexAttribPointer(
                (GLuint)i, comps, GL_FLOAT, GL_FALSE, stride,
                (const void *)(uintptr_t)(i == 0 ? 0
                                              : i == 1 ? 2 * sizeof(float)
                                              : i == 2 ? 4 * sizeof(float)
                                              : i == 3 ? 6 * sizeof(float)
                                              : i == 4 ? 8 * sizeof(float)
                                              : i == 5 ? 9 * sizeof(float)
                                                       : 10 * sizeof(float)));
        }
    }

    glBindVertexArray(0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);

    glGenVertexArrays(1, &g->fs_vao);
    glGenBuffers(1, &g->fs_vbo);
    {
        static const float quad[] = {
            -1.0f, -1.0f, 1.0f, -1.0f, -1.0f, 1.0f,
             1.0f, -1.0f, 1.0f,  1.0f, -1.0f, 1.0f,
        };
        glBindVertexArray(g->fs_vao);
        glBindBuffer(GL_ARRAY_BUFFER, g->fs_vbo);
        glBufferData(GL_ARRAY_BUFFER, sizeof(quad), quad, GL_STATIC_DRAW);
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 0, (void *)0);
        glBindVertexArray(0);
    }

    g->sv_cap = 4096;
    g->iv_cap = 4096;
    g->sv = malloc(sizeof(SVert) * (size_t)g->sv_cap);
    g->iv = malloc(sizeof(IVert) * (size_t)g->iv_cap);
    if (g->sv == NULL || g->iv == NULL) {
        (void)snprintf(err, err_size, "out of memory");
        return false;
    }

    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 1, 1, 0, GL_RGBA,
                 GL_UNSIGNED_BYTE, px);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    g->white = (unsigned int)tex;

    g->u_shape_res = glGetUniformLocation(g->shape_prog, "u_res");
    g->u_image_res = glGetUniformLocation(g->image_prog, "u_res");
    g->u_image_tex = glGetUniformLocation(g->image_prog, "u_tex");
    g->u_bg_res = glGetUniformLocation(g->bg_prog, "u_res");
    g->u_bg_cover = glGetUniformLocation(g->bg_prog, "u_cover");
    g->u_bg_has = glGetUniformLocation(g->bg_prog, "u_has");
    g->u_bg_top = glGetUniformLocation(g->bg_prog, "u_top");
    g->u_bg_bottom = glGetUniformLocation(g->bg_prog, "u_bottom");
    g->u_bg_mix = glGetUniformLocation(g->bg_prog, "u_mix");
    g->u_bg_aspect = glGetUniformLocation(g->bg_prog, "u_aspect");
    g->u_bg_time = glGetUniformLocation(g->bg_prog, "u_time");
    g->u_bg_mode = glGetUniformLocation(g->bg_prog, "u_mode");
    g->u_bg_dim = glGetUniformLocation(g->bg_prog, "u_dim");
    g->u_blur_tex = glGetUniformLocation(g->blur_prog, "u_tex");
    g->u_blur_dir = glGetUniformLocation(g->blur_prog, "u_dir");

    g->cur_tex = 0;
    return true;
}

void gfx_shutdown(Gfx *g)
{
    if (g->fbo != 0) {
        glDeleteFramebuffers(1, &g->fbo);
        glDeleteTextures(1, &g->tex_a);
        glDeleteTextures(1, &g->tex_b);
    }
    if (g->shape_prog != 0) {
        glDeleteProgram(g->shape_prog);
        glDeleteProgram(g->image_prog);
        glDeleteProgram(g->bg_prog);
        glDeleteProgram(g->blur_prog);
        glDeleteVertexArrays(1, &g->shape_vao);
        glDeleteVertexArrays(1, &g->image_vao);
        glDeleteVertexArrays(1, &g->fs_vao);
        glDeleteBuffers(1, &g->vbo);
        glDeleteBuffers(1, &g->fs_vbo);
    }
    free(g->sv);
    free(g->iv);
    memset(g, 0, sizeof(*g));
}

Gfx *gfx_create(char *err, size_t err_size)
{
    Gfx *g = calloc(1, sizeof(*g));
    if (g == NULL) {
        (void)snprintf(err, err_size, "out of memory");
        return NULL;
    }
    if (!gfx_init(g, err, err_size)) {
        free(g);
        return NULL;
    }
    return g;
}

void gfx_destroy(Gfx *g)
{
    if (g == NULL) {
        return;
    }
    gfx_shutdown(g);
    free(g);
}

void gfx_begin(Gfx *g, int width, int height, float scale)
{
    g->w = width;
    g->h = height;
    g->scale = scale > 0.0f ? scale : 1.0f;
    g->fbw = (int)((float)width * g->scale + 0.5f);
    g->fbh = (int)((float)height * g->scale + 0.5f);
    if (g->fbw < 1) {
        g->fbw = 1;
    }
    if (g->fbh < 1) {
        g->fbh = 1;
    }

    g->sv_count = 0;
    g->iv_count = 0;
    g->clip_depth = 0;
    g->clips[0].x = 0;
    g->clips[0].y = 0;
    g->clips[0].w = g->fbw;
    g->clips[0].h = g->fbh;
    g->clip_depth = 1;

    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, g->fbw, g->fbh);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glEnable(GL_SCISSOR_TEST);
    glScissor(0, 0, g->fbw, g->fbh);

    {
        int want_bw;
        int want_bh;

        /* A photo background needs full resolution so blur 0 stays sharp.
         * A blurred photo runs at half length: the blur hides the smaller
         * pixels and the blur passes touch 4x fewer pixels, so theme blends
         * and slider drags stay smooth. The generated cover wash stays at
         * one third for speed. */
        if (g->bg_user_tex != 0) {
            if (g->bg_user_blur > 0.001f) {
                want_bw = (g->fbw + 1) / 2;
                want_bh = (g->fbh + 1) / 2;
            } else {
                want_bw = g->fbw;
                want_bh = g->fbh;
            }
        } else {
            want_bw = width / 3;
            want_bh = height / 3;
        }
        if (want_bw < 1) {
            want_bw = 1;
        }
        if (want_bh < 1) {
            want_bh = 1;
        }
        if (g->tex_a == 0 || g->bw != want_bw || g->bh != want_bh) {
            if (g->fbo != 0) {
                glDeleteFramebuffers(1, &g->fbo);
                glDeleteTextures(1, &g->tex_a);
                glDeleteTextures(1, &g->tex_b);
            }
            g->bw = want_bw;
            g->bh = want_bh;
            make_target(g);
            g->backdrop_valid = false;
        }
    }
    g->in_frame = true;
}

void gfx_clear(Gfx *g, Col c)
{
    glClearColor(c.r, c.g, c.b, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);
}

static void grow_s(Gfx *g, int need)
{
    int cap;
    SVert *grown;

    if (g->sv_count + need <= g->sv_cap) {
        return;
    }
    cap = g->sv_cap;
    while (g->sv_count + need > cap) {
        cap *= 2;
    }
    grown = realloc(g->sv, sizeof(SVert) * (size_t)cap);
    if (grown != NULL) {
        g->sv = grown;
        g->sv_cap = cap;
    }
}

static void grow_i(Gfx *g, int need)
{
    int cap;
    IVert *grown;

    if (g->iv_count + need <= g->iv_cap) {
        return;
    }
    cap = g->iv_cap;
    while (g->iv_count + need > cap) {
        cap *= 2;
    }
    grown = realloc(g->iv, sizeof(IVert) * (size_t)cap);
    if (grown != NULL) {
        g->iv = grown;
        g->iv_cap = cap;
    }
}

static void flush_shapes(Gfx *g)
{
    if (g->sv_count == 0) {
        return;
    }
    glUseProgram(g->shape_prog);
    glUniform2f(g->u_shape_res, (float)g->w, (float)g->h);
    glBindVertexArray(g->shape_vao);
    glBindBuffer(GL_ARRAY_BUFFER, g->vbo);
    glBufferData(GL_ARRAY_BUFFER,
                 (GLsizeiptr)(sizeof(SVert) * (size_t)g->sv_count), g->sv,
                 GL_STREAM_DRAW);
    glDrawArrays(GL_TRIANGLES, 0, g->sv_count);
    g->sv_count = 0;
}

static void flush_images(Gfx *g)
{
    if (g->iv_count == 0) {
        return;
    }
    flush_shapes(g);
    glUseProgram(g->image_prog);
    glUniform2f(g->u_image_res, (float)g->w, (float)g->h);
    glUniform1i(g->u_image_tex, 0);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, g->cur_tex);
    glBindVertexArray(g->image_vao);
    glBindBuffer(GL_ARRAY_BUFFER, g->vbo);
    glBufferData(GL_ARRAY_BUFFER,
                 (GLsizeiptr)(sizeof(IVert) * (size_t)g->iv_count), g->iv,
                 GL_STREAM_DRAW);
    glDrawArrays(GL_TRIANGLES, 0, g->iv_count);
    g->iv_count = 0;
}

void gfx_flush(Gfx *g)
{
    flush_images(g);
    g->cur_tex = 0;
}

void gfx_end(Gfx *g)
{
    gfx_flush(g);
    glBindVertexArray(0);
    g->in_frame = false;
}

static void push_quad(Gfx *g, LRect r, float tl, float tr, float br, float bl,
                      Col c, Col border, float bw, float soft)
{
    float cx = r.x + r.w * 0.5f;
    float cy = r.y + r.h * 0.5f;
    float hw = r.w * 0.5f;
    float hh = r.h * 0.5f;
    SVert *v;
    int i;
    static const float px[6] = {0, 1, 0, 1, 1, 0};
    static const float py[6] = {0, 0, 1, 0, 1, 1};

    grow_s(g, 6);
    if (g->sv_count + 6 > g->sv_cap) {
        return;
    }
    v = &g->sv[g->sv_count];
    for (i = 0; i < 6; i++) {
        v[i].x = r.x + r.w * px[i];
        v[i].y = r.y + r.h * py[i];
        v[i].lx = v[i].x - cx;
        v[i].ly = v[i].y - cy;
        v[i].hw = hw;
        v[i].hh = hh;
        v[i].r0 = tl;
        v[i].r1 = tr;
        v[i].r2 = br;
        v[i].r3 = bl;
        v[i].cr = c.r;
        v[i].cg = c.g;
        v[i].cb = c.b;
        v[i].ca = c.a;
        v[i].br = border.r;
        v[i].bg = border.g;
        v[i].bb = border.b;
        v[i].ba = border.a;
        v[i].bw = bw;
        v[i].soft = soft;
    }
    g->sv_count += 6;
}

void gfx_rect4(Gfx *g, LRect r, float tl, float tr, float br, float bl, Col c)
{
    push_quad(g, r, tl, tr, br, bl, c, c, 0.0f, 0.0f);
}

void gfx_rect(Gfx *g, LRect r, float radius, Col c)
{
    float rad = minf(radius, minf(r.w, r.h) * 0.5f);
    push_quad(g, r, rad, rad, rad, rad, c, c, 0.0f, 0.0f);
}

void gfx_border(Gfx *g, LRect r, float radius, float width, Col c)
{
    float rad = minf(radius, minf(r.w, r.h) * 0.5f);
    Col clear = c;
    clear.a = 0.0f;
    push_quad(g, r, rad, rad, rad, rad, clear, c, width, 0.0f);
}

void gfx_shadow(Gfx *g, LRect r, float radius, float softness, float dy, Col c)
{
    float rad = minf(radius, minf(r.w, r.h) * 0.5f);
    LRect s = r;
    s.y += dy;
    s.x -= softness;
    s.y -= softness;
    s.w += softness * 2.0f;
    s.h += softness * 2.0f;
    push_quad(g, s, rad + softness, rad + softness, rad + softness,
              rad + softness, c, c, 0.0f, softness);
}

static void apply_clip(Gfx *g)
{
    Clip *c = &g->clips[g->clip_depth - 1];
    glScissor(c->x, c->y, c->w, c->h);
}

void gfx_push_clip(Gfx *g, LRect r)
{
    int x0, y0, x1, y1;
    Clip *prev;
    Clip *next;

    gfx_flush(g);
    prev = &g->clips[g->clip_depth - 1];
    if (g->clip_depth >= (int)(sizeof(g->clips) / sizeof(g->clips[0]))) {
        return;
    }
    x0 = (int)floorf(r.x * g->scale);
    y0 = (int)floorf((float)g->h * g->scale - (r.y + r.h) * g->scale);
    x1 = (int)ceilf((r.x + r.w) * g->scale);
    y1 = (int)ceilf((float)g->h * g->scale - r.y * g->scale);

    next = &g->clips[g->clip_depth];
    next->x = x0 > prev->x ? x0 : prev->x;
    next->y = y0 > prev->y ? y0 : prev->y;
    next->w = (x1 < prev->x + prev->w ? x1 : prev->x + prev->w) - next->x;
    next->h = (y1 < prev->y + prev->h ? y1 : prev->y + prev->h) - next->y;
    if (next->w < 0) {
        next->w = 0;
    }
    if (next->h < 0) {
        next->h = 0;
    }
    g->clip_depth++;
    apply_clip(g);
}

void gfx_pop_clip(Gfx *g)
{
    if (g->clip_depth <= 1) {
        return;
    }
    gfx_flush(g);
    g->clip_depth--;
    apply_clip(g);
}

void gfx_image_uv(Gfx *g, unsigned int tex, LRect r, float radius, bool mask,
                  V2 uv0, V2 uv1, Col tint)
{
    static const float px[6] = {0, 1, 0, 1, 1, 0};
    static const float py[6] = {0, 0, 1, 0, 1, 1};
    float cx = r.x + r.w * 0.5f;
    float cy = r.y + r.h * 0.5f;
    IVert *v;
    int i;

    if (tex == 0) {
        tex = g->white;
    }
    if (tex != g->cur_tex) {
        flush_images(g);
        g->cur_tex = tex;
    }
    grow_i(g, 6);
    if (g->iv_count + 6 > g->iv_cap) {
        return;
    }
    v = &g->iv[g->iv_count];
    for (i = 0; i < 6; i++) {
        float fx = px[i];
        float fy = py[i];
        v[i].x = r.x + r.w * fx;
        v[i].y = r.y + r.h * fy;
        v[i].u = uv0.x + (uv1.x - uv0.x) * fx;
        v[i].v = uv0.y + (uv1.y - uv0.y) * fy;
        v[i].lx = v[i].x - cx;
        v[i].ly = v[i].y - cy;
        v[i].hw = r.w * 0.5f;
        v[i].hh = r.h * 0.5f;
        v[i].rad = minf(radius, minf(r.w, r.h) * 0.5f);
        v[i].mask = mask ? 1.0f : 0.0f;
        v[i].cr = tint.r;
        v[i].cg = tint.g;
        v[i].cb = tint.b;
        v[i].ca = tint.a;
    }
    g->iv_count += 6;
}

void gfx_image(Gfx *g, unsigned int tex, LRect r, float radius, bool mask,
               Col tint)
{
    gfx_image_uv(g, tex, r, radius, mask, v2(0.0f, 0.0f), v2(1.0f, 1.0f),
                 tint);
}

void gfx_set_background(Gfx *g, unsigned int tex, float aspect, float blur,
                        float dim)
{
    g->bg_user_tex = tex;
    g->bg_user_aspect = aspect > 0.0f ? aspect : 1.0f;
    g->bg_user_blur = clampf(blur, 0.0f, 1.0f);
    g->bg_user_dim = clampf(dim, 0.0f, 0.9f);
}

bool gfx_has_background(const Gfx *g)
{
    return g->bg_user_tex != 0;
}

void gfx_backdrop(Gfx *g, unsigned int cover, float cover_aspect, Col top,
                  Col bottom, float cover_mix, float time)
{
    int i;
    int passes;
    float radius;
    bool custom = g->bg_user_tex != 0;

    if (g->backdrop_valid && g->bd_cover == cover &&
        g->bd_aspect == cover_aspect && g->bd_mix == cover_mix &&
        g->bd_top[0] == top.r && g->bd_top[1] == top.g &&
        g->bd_top[2] == top.b && g->bd_bottom[0] == bottom.r &&
        g->bd_bottom[1] == bottom.g && g->bd_bottom[2] == bottom.b &&
        g->bd_user_tex == g->bg_user_tex &&
        g->bd_user_aspect == g->bg_user_aspect &&
        g->bd_user_blur == g->bg_user_blur &&
        g->bd_user_dim == g->bg_user_dim) {
        return;
    }
    g->backdrop_valid = true;
    g->bd_cover = cover;
    g->bd_aspect = cover_aspect;
    g->bd_mix = cover_mix;
    g->bd_top[0] = top.r;
    g->bd_top[1] = top.g;
    g->bd_top[2] = top.b;
    g->bd_bottom[0] = bottom.r;
    g->bd_bottom[1] = bottom.g;
    g->bd_bottom[2] = bottom.b;
    g->bd_user_tex = g->bg_user_tex;
    g->bd_user_aspect = g->bg_user_aspect;
    g->bd_user_blur = g->bg_user_blur;
    g->bd_user_dim = g->bg_user_dim;

    gfx_flush(g);
    glBindFramebuffer(GL_FRAMEBUFFER, g->fbo);
    glBindTexture(GL_TEXTURE_2D, 0);

    glUseProgram(g->bg_prog);
    glUniform2f(g->u_bg_res, (float)g->bw, (float)g->bh);
    glUniform1i(g->u_bg_cover, 0);
    glUniform1f(g->u_bg_has, custom || cover != 0 ? 1.0f : 0.0f);
    glUniform1f(g->u_bg_mix, clampf(cover_mix, 0.0f, 1.0f));
    glUniform1f(g->u_bg_mode, custom ? 1.0f : 0.0f);
    glUniform1f(g->u_bg_dim, g->bg_user_dim);
    glUniform1f(g->u_bg_aspect,
                custom ? g->bg_user_aspect
                       : (cover_aspect > 0.0f ? cover_aspect : 1.0f));
    glUniform1f(g->u_bg_time, time);
    glUniform3f(g->u_bg_top, top.r, top.g, top.b);
    glUniform3f(g->u_bg_bottom, bottom.r, bottom.g, bottom.b);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D,
                  custom ? g->bg_user_tex : (cover != 0 ? cover : g->white));
    glBindVertexArray(g->fs_vao);
    glViewport(0, 0, g->bw, g->bh);
    glScissor(0, 0, g->bw, g->bh);
    glDrawArrays(GL_TRIANGLES, 0, 6);

    /* Each blur pass spreads the backdrop. At blur 0 the photo is drawn
     * as-is: no blur pass runs, so the image stays sharp. Bigger user blur
     * values use wider steps and more passes, and only run when the look
     * changes. */
    if (custom) {
        float base = 1.0f + g->bg_user_blur * g->bg_user_blur * 17.0f;
        radius = base * 3.0f * ((float)g->bw / (float)g->w);
        passes = g->bg_user_blur > 0.001f
                     ? 1 + (int)(g->bg_user_blur * 2.99f)
                     : 0;
    } else {
        radius = 3.4f;
        passes = 1;
    }
    glUseProgram(g->blur_prog);
    glUniform1i(g->u_blur_tex, 0);
    glBindVertexArray(g->fs_vao);
    for (i = 0; i < passes; i++) {
        glBindFramebuffer(GL_FRAMEBUFFER, g->fbo);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0,
                               GL_TEXTURE_2D, g->tex_b, 0);
        glUniform2f(g->u_blur_dir, radius / (float)g->bw, 0.0f);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, g->tex_a);
        glViewport(0, 0, g->bw, g->bh);
        glScissor(0, 0, g->bw, g->bh);
        glDrawArrays(GL_TRIANGLES, 0, 6);

        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0,
                               GL_TEXTURE_2D, g->tex_a, 0);
        glUniform2f(g->u_blur_dir, 0.0f, radius / (float)g->bh);
        glBindTexture(GL_TEXTURE_2D, g->tex_b);
        glDrawArrays(GL_TRIANGLES, 0, 6);
    }

    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, g->fbw, g->fbh);
    glScissor(0, 0, g->fbw, g->fbh);
    apply_clip(g);
}

void gfx_backdrop_draw(Gfx *g)
{
    /* Draw immediately: batching it with the UI would put it on top. */
    gfx_flush(g);
    gfx_image_uv(g, (unsigned int)g->tex_a,
                 rect(0.0f, 0.0f, (float)g->w, (float)g->h), 0.0f, false,
                 v2(0.0f, 1.0f), v2(1.0f, 0.0f),
                 col_rgba(255.0f, 255.0f, 255.0f, 1.0f));
    gfx_flush(g);
}
