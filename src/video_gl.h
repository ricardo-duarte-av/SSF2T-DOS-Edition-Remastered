/*
 * Linux video output: OpenGL 3.3 (through SDL3). Same job and same shader as video_d3d.h on Windows:
 * palette -> colour, scaling, filters (sharp, smooth, scanlines, CRT with curvature, phosphor mask, glow,
 * vignette), artwork / bezel, and the F1 menu layer (g_ovl, 640x400 RGBA) on top.
 * Included by frontend_sdl.c.
 */
#include <SDL3/SDL_opengl.h>

#define OVL_W 640
#define OVL_H 400
static uint32_t g_ovl[OVL_W * OVL_H];        /* menu layer, RGBA */
static volatile LONG g_ovl_dirty;
static int g_gl_ok;
static int g_bb_w = 1, g_bb_h = 1;
/* artwork / bezel (artwork_gl.h) */
static GLuint g_t_art;
static int g_art_w, g_art_h, g_art_alpha;    /* g_art_alpha: the image has transparent parts (bezel with a "window") */

static int g_game_size = 100;   /* size of the game picture in %, to match a bezel's window */
static int g_art_fit;           /* 0 = fill (crop), 1 = fit (black bars) */
/* rectangle of the game picture in the window, for the scaling mode */
static void view_rect(int ww, int wh, int mode, int *x, int *y, int *w, int *h)
{
    int vw, vh;
    if (mode == 2) { vw = ww * g_game_size / 100; vh = wh * g_game_size / 100; *w = vw; *h = vh; *x = (ww - vw) / 2; *y = (wh - vh) / 2; return; }
    double ar = 4.0 / 3.0;
    if (mode == 1) {                         /* integer multiples: 320k x 240k */
        int k = 1; while (320 * (k + 1) <= ww && 240 * (k + 1) <= wh) k++;
        vw = 320 * k; vh = 240 * k;
        if (vw > ww || vh > wh) { vw = ww; vh = wh; }
    } else {                                                                 /* 4:3 */
        if ((double)ww / wh > ar) { vh = wh; vw = (int)(wh * ar + 0.5); } else { vw = ww; vh = (int)(ww / ar + 0.5); }
    }
    vw = vw * g_game_size / 100; vh = vh * g_game_size / 100;
    *w = vw; *h = vh; *x = (ww - vw) / 2; *y = (wh - vh) / 2;
}

struct VIDCFG { int scale, filter, scan, curve, mask, vignette, bloom; };
static struct VIDCFG g_vid = { 0, 0, 60, 30, 1, 1, 1 };

/* ------------------------------------------------------------------ GL entry points (core profile) */
/* OpenGL 1.1 functions have no pointer types in the headers; everything is loaded through SDL (no libGL link) */
typedef void (APIENTRY *PFNGLGENTEXTURESPROC)(GLsizei, GLuint *);
typedef void (APIENTRY *PFNGLBINDTEXTUREPROC)(GLenum, GLuint);
typedef void (APIENTRY *PFNGLTEXIMAGE2DPROC)(GLenum, GLint, GLint, GLsizei, GLsizei, GLint, GLenum, GLenum, const void *);
typedef void (APIENTRY *PFNGLTEXSUBIMAGE2DPROC)(GLenum, GLint, GLint, GLint, GLsizei, GLsizei, GLenum, GLenum, const void *);
typedef void (APIENTRY *PFNGLTEXPARAMETERIPROC)(GLenum, GLenum, GLint);
typedef void (APIENTRY *PFNGLPIXELSTOREIPROC)(GLenum, GLint);
typedef void (APIENTRY *PFNGLVIEWPORTPROC)(GLint, GLint, GLsizei, GLsizei);
typedef void (APIENTRY *PFNGLCLEARCOLORPROC)(GLfloat, GLfloat, GLfloat, GLfloat);
typedef void (APIENTRY *PFNGLCLEARPROC)(GLbitfield);
typedef void (APIENTRY *PFNGLDRAWARRAYSPROC)(GLenum, GLint, GLsizei);
typedef void (APIENTRY *PFNGLREADPIXELSPROC)(GLint, GLint, GLsizei, GLsizei, GLenum, GLenum, void *);
typedef void (APIENTRY *PFNGLDELETETEXTURESPROC)(GLsizei, const GLuint *);
typedef const GLubyte *(APIENTRY *PFNGLGETSTRINGPROC)(GLenum);
#define GLFUNCS \
    X(PFNGLCREATESHADERPROC, glCreateShader) X(PFNGLSHADERSOURCEPROC, glShaderSource) X(PFNGLCOMPILESHADERPROC, glCompileShader) \
    X(PFNGLGETSHADERIVPROC, glGetShaderiv) X(PFNGLGETSHADERINFOLOGPROC, glGetShaderInfoLog) X(PFNGLCREATEPROGRAMPROC, glCreateProgram) \
    X(PFNGLATTACHSHADERPROC, glAttachShader) X(PFNGLLINKPROGRAMPROC, glLinkProgram) X(PFNGLGETPROGRAMIVPROC, glGetProgramiv) \
    X(PFNGLGETPROGRAMINFOLOGPROC, glGetProgramInfoLog) X(PFNGLUSEPROGRAMPROC, glUseProgram) X(PFNGLGETUNIFORMLOCATIONPROC, glGetUniformLocation) \
    X(PFNGLUNIFORM1IPROC, glUniform1i) X(PFNGLUNIFORM1FPROC, glUniform1f) X(PFNGLUNIFORM2FPROC, glUniform2f) \
    X(PFNGLGENVERTEXARRAYSPROC, glGenVertexArrays) X(PFNGLBINDVERTEXARRAYPROC, glBindVertexArray) X(PFNGLACTIVETEXTUREPROC, pglActiveTexture) \
    X(PFNGLGENTEXTURESPROC, pglGenTextures) X(PFNGLBINDTEXTUREPROC, pglBindTexture) X(PFNGLTEXIMAGE2DPROC, pglTexImage2D) \
    X(PFNGLTEXSUBIMAGE2DPROC, pglTexSubImage2D) X(PFNGLTEXPARAMETERIPROC, pglTexParameteri) X(PFNGLPIXELSTOREIPROC, pglPixelStorei) \
    X(PFNGLVIEWPORTPROC, pglViewport) X(PFNGLCLEARCOLORPROC, pglClearColor) X(PFNGLCLEARPROC, pglClear) X(PFNGLDRAWARRAYSPROC, pglDrawArrays) \
    X(PFNGLREADPIXELSPROC, pglReadPixels) X(PFNGLDELETETEXTURESPROC, pglDeleteTextures) X(PFNGLGETSTRINGPROC, pglGetString)
#define X(t, n) static t n;
GLFUNCS
#undef X

static const char g_vs_src[] =
"#version 330 core\n"
"void main() { vec2 uv = vec2((gl_VertexID << 1) & 2, gl_VertexID & 2); gl_Position = vec4(uv * 2.0 - 1.0, 0.0, 1.0); }\n";

static const char g_fs_src[] =
"#version 330 core\n"
"uniform sampler2D tIdx, tPal, tOvl, tArt, tSide;\n"
"uniform vec2 outSize, viewPos, viewSize, artPos, artSize;\n"
"uniform float filt, scan, curve, mask, vign, ovlOn, bloom, artOn, artAlpha, sideOn;\n"
"out vec4 frag;\n"
"vec3 px(ivec2 p) { p = clamp(p, ivec2(0, 0), ivec2(319, 199)); float i = texelFetch(tIdx, p, 0).r;\n"
"  return texelFetch(tPal, ivec2(int(i * 255.0 + 0.5), 0), 0).rgb; }\n"
/* sampling: sharp = nearest; smooth = "sharp bilinear" (soft edge about one output pixel wide) */
"vec3 sampleSrc(vec2 uv, float soft) {\n"
"  vec2 sp = uv * vec2(320.0, 200.0) - 0.5; vec2 f = fract(sp); ivec2 i = ivec2(floor(sp));\n"
"  if (soft < 0.5) return px(ivec2(floor(uv * vec2(320.0, 200.0))));\n"
"  vec2 scale = viewSize / vec2(320.0, 200.0); f = clamp((f - 0.5) * scale + 0.5, 0.0, 1.0);\n"
"  vec3 a = mix(px(i), px(i + ivec2(1, 0)), f.x), b = mix(px(i + ivec2(0, 1)), px(i + ivec2(1, 1)), f.x);\n"
"  return mix(a, b, f.y); }\n"
"vec2 warp(vec2 uv, float k) { vec2 c = uv * 2.0 - 1.0; c *= 1.0 + k * vec2(c.y * c.y * 0.25, c.x * c.x * 0.35); return c * 0.5 + 0.5; }\n"
"bool in01(vec2 v) { return all(greaterThanEqual(v, vec2(0.0))) && all(lessThanEqual(v, vec2(1.0))); }\n"
"void main() {\n"
"  vec2 pos = vec2(gl_FragCoord.x, outSize.y - gl_FragCoord.y);\n"      /* top-left origin, like SV_Position */
"  vec2 uv0 = (pos - viewPos) / viewSize; vec2 uv = uv0;\n"
"  vec3 col = vec3(0.0);\n"
"  vec4 art = vec4(0.0); if (artOn > 0.0) { vec2 ua = (pos - artPos) / artSize; if (in01(ua)) art = texture(tArt, ua); }\n"
"  bool inside = in01(uv0);\n"
"  bool crt = filt > 2.5;\n"
"  if (crt) uv = warp(uv0, curve);\n"
"  if (in01(uv)) {\n"
"    col = sampleSrc(uv, filt > 0.5 ? 1.0 : 0.0);\n"
"    if (filt > 1.5) {\n"
"      float y = fract(uv.y * 200.0); float t = (y - 0.5) * 2.2;\n"
"      float beam = crt ? exp(-t * t * 2.5) : (y < 0.5 ? 1.0 : 0.0);\n"
"      float lum = dot(col, vec3(0.3, 0.59, 0.11));\n"
"      float w = mix(1.0, beam, scan * (crt ? (1.0 - 0.35 * lum) : 1.0));\n"
"      col *= crt ? w * (1.0 + 0.30 * scan) : w;\n"
"    }\n"
"    if (crt) {\n"
"      if (mask > 0.0) { int m = int(pos.x) % 3; vec3 mk = m == 0 ? vec3(1.0, 0.7, 0.7) : m == 1 ? vec3(0.7, 1.0, 0.7) : vec3(0.7, 0.7, 1.0);\n"
"        col *= mix(vec3(1.0), mk * 1.18, mask); }\n"
"      if (bloom > 0.0) { vec2 d = 1.0 / vec2(320.0, 200.0);\n"
"        vec3 g = sampleSrc(uv + vec2(d.x, 0.0), 1.0) + sampleSrc(uv - vec2(d.x, 0.0), 1.0) + sampleSrc(uv + vec2(0.0, d.y), 1.0) + sampleSrc(uv - vec2(0.0, d.y), 1.0);\n"
"        col += g * 0.25 * bloom * 0.18; }\n"
"      vec2 v = uv * (1.0 - uv); float vg = pow(clamp(v.x * v.y * 18.0, 0.0, 1.0), vign);\n"
"      float k = 0.004 * (1.0 + curve * 4.0);\n"
"      vec2 e = smoothstep(vec2(0.0), vec2(k), uv) * smoothstep(vec2(0.0), vec2(k), 1.0 - uv);\n"
"      col *= vg * e.x * e.y;\n"
"    }\n"
"  }\n"
"  if (artOn > 0.0) { if (!inside) col = art.rgb * art.a; else if (artAlpha > 0.0) col = mix(col, art.rgb, art.a); }\n"
"  if (sideOn > 0.0 && !inside) { vec4 s = texelFetch(tSide, ivec2(pos), 0); col = mix(col, s.rgb, s.a); }\n"
"  if (ovlOn > 0.0 && inside) { vec4 o = texture(tOvl, uv0); col = mix(col, o.rgb, o.a); }\n"
"  frag = vec4(col, 1.0);\n"
"}\n";

static GLuint g_prog, g_vao, g_t_idx, g_t_pal, g_t_ovl, g_t_none;
static GLint u_outSize, u_viewPos, u_viewSize, u_artPos, u_artSize, u_filt, u_scan, u_curve, u_mask, u_vign, u_ovlOn, u_bloom, u_artOn, u_artAlpha, u_sideOn;
/* move list panels (panels_gl.h): a window-sized RGBA layer over the sides */
static void panels_update(int vx, int vy, int vw, int vh);
static int g_side_on;
static GLuint g_t_side;

static GLuint gl_shader(GLenum type, const char *src)
{
    GLuint s = glCreateShader(type); glShaderSource(s, 1, &src, NULL); glCompileShader(s);
    GLint ok = 0; glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) { char log[2048]; glGetShaderInfoLog(s, sizeof log, NULL, log); lg("video: shader error: %s", log); return 0; }
    return s;
}
static GLuint gl_tex(int w, int h, GLint ifmt, GLenum fmt, int linear)
{
    GLuint t; pglGenTextures(1, &t); pglBindTexture(GL_TEXTURE_2D, t);
    pglTexImage2D(GL_TEXTURE_2D, 0, ifmt, w, h, 0, fmt, GL_UNSIGNED_BYTE, NULL);
    pglTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, linear ? GL_LINEAR : GL_NEAREST);
    pglTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, linear ? GL_LINEAR : GL_NEAREST);
    pglTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    pglTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    return t;
}

static int gl_init(void)
{
#define X(t, n) n = (t)SDL_GL_GetProcAddress(#n[0] == 'p' && #n[1] == 'g' ? #n + 1 : #n); if (!n) { lg("video: OpenGL function %s missing", #n); return 0; }
    GLFUNCS
#undef X
    lg("video: OpenGL %s (%s)", (const char *)pglGetString(GL_VERSION), (const char *)pglGetString(GL_RENDERER));
    GLuint vs = gl_shader(GL_VERTEX_SHADER, g_vs_src), fs = gl_shader(GL_FRAGMENT_SHADER, g_fs_src);
    if (!vs || !fs) return 0;
    g_prog = glCreateProgram(); glAttachShader(g_prog, vs); glAttachShader(g_prog, fs); glLinkProgram(g_prog);
    GLint ok = 0; glGetProgramiv(g_prog, GL_LINK_STATUS, &ok);
    if (!ok) { char log[2048]; glGetProgramInfoLog(g_prog, sizeof log, NULL, log); lg("video: link error: %s", log); return 0; }
    glUseProgram(g_prog);
#define U(n) u_##n = glGetUniformLocation(g_prog, #n)
    U(outSize); U(viewPos); U(viewSize); U(artPos); U(artSize); U(filt); U(scan); U(curve); U(mask); U(vign); U(ovlOn); U(bloom); U(artOn); U(artAlpha); U(sideOn);
#undef U
    glUniform1i(glGetUniformLocation(g_prog, "tIdx"), 0); glUniform1i(glGetUniformLocation(g_prog, "tPal"), 1);
    glUniform1i(glGetUniformLocation(g_prog, "tOvl"), 2); glUniform1i(glGetUniformLocation(g_prog, "tArt"), 3);
    glUniform1i(glGetUniformLocation(g_prog, "tSide"), 4);
    glGenVertexArrays(1, &g_vao); glBindVertexArray(g_vao);
    pglPixelStorei(GL_UNPACK_ALIGNMENT, 1); pglPixelStorei(GL_PACK_ALIGNMENT, 1);
    g_t_idx = gl_tex(320, 200, GL_R8, GL_RED, 0);
    g_t_pal = gl_tex(256, 1, GL_RGBA8, GL_RGBA, 0);
    g_t_ovl = gl_tex(OVL_W, OVL_H, GL_RGBA8, GL_RGBA, 1);
    g_t_none = gl_tex(1, 1, GL_RGBA8, GL_RGBA, 1);
    lg("video: OpenGL active");
    return 1;
}

static volatile int g_capture_req;
static char g_capture_path[MAX_PATH];
/* the final picture (with filters) as a 24-bit BMP; called after drawing, before the swap */
static void gl_capture(const char *path)
{
    int w = g_bb_w, h = g_bb_h, rb = w * 3, pad = (4 - rb % 4) % 4;
    uint8_t *px = malloc((size_t)w * h * 3); if (!px) return;
    pglReadPixels(0, 0, w, h, GL_RGB, GL_UNSIGNED_BYTE, px);
    FILE *f = fopen(path, "wb");
    if (f) {
        BITMAPFILEHEADER fh = {0}; BITMAPINFOHEADER ih = {0};
        fh.bfType = 0x4d42; fh.bfOffBits = sizeof fh + sizeof ih; fh.bfSize = fh.bfOffBits + (rb + pad) * h;
        ih.biSize = sizeof ih; ih.biWidth = w; ih.biHeight = h; ih.biPlanes = 1; ih.biBitCount = 24;   /* bottom-up, like GL */
        fwrite(&fh, sizeof fh, 1, f); fwrite(&ih, sizeof ih, 1, f);
        uint8_t *row = calloc(1, rb + pad);
        for (int y = 0; y < h; y++) {
            const uint8_t *s = px + (size_t)y * rb;
            for (int x = 0; x < w; x++) { row[x * 3] = s[x * 3 + 2]; row[x * 3 + 1] = s[x * 3 + 1]; row[x * 3 + 2] = s[x * 3]; }
            fwrite(row, 1, rb + pad, f);
        }
        free(row); fclose(f);
    }
    free(px);
}

static void gl_present(SDL_Window *win, const uint8_t *vga, const uint8_t *pal6, int ovl_on)
{
    SDL_GetWindowSizeInPixels(win, &g_bb_w, &g_bb_h);
    if (g_bb_w < 1) g_bb_w = 1;
    if (g_bb_h < 1) g_bb_h = 1;
    uint8_t pal[256 * 4];
    for (int i = 0; i < 256; i++) {
        pal[i * 4 + 0] = (pal6[i * 3 + 0] & 63) * 255 / 63; pal[i * 4 + 1] = (pal6[i * 3 + 1] & 63) * 255 / 63;
        pal[i * 4 + 2] = (pal6[i * 3 + 2] & 63) * 255 / 63; pal[i * 4 + 3] = 255;
    }
    pglActiveTexture(GL_TEXTURE0); pglBindTexture(GL_TEXTURE_2D, g_t_idx);
    pglTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 320, 200, GL_RED, GL_UNSIGNED_BYTE, vga);
    pglActiveTexture(GL_TEXTURE1); pglBindTexture(GL_TEXTURE_2D, g_t_pal);
    pglTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 256, 1, GL_RGBA, GL_UNSIGNED_BYTE, pal);
    pglActiveTexture(GL_TEXTURE2); pglBindTexture(GL_TEXTURE_2D, g_t_ovl);
    if (ovl_on && InterlockedExchange(&g_ovl_dirty, 0)) pglTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, OVL_W, OVL_H, GL_RGBA, GL_UNSIGNED_BYTE, g_ovl);
    pglActiveTexture(GL_TEXTURE3); pglBindTexture(GL_TEXTURE_2D, g_t_art ? g_t_art : g_t_none);
    int vx, vy, vw, vh; view_rect(g_bb_w, g_bb_h, g_vid.scale, &vx, &vy, &vw, &vh);
    panels_update(vx, vy, vw, vh);
    pglActiveTexture(GL_TEXTURE4); pglBindTexture(GL_TEXTURE_2D, g_side_on && g_t_side ? g_t_side : g_t_none);
    glUniform1f(u_sideOn, g_side_on && g_t_side ? 1.0f : 0.0f);
    glUniform2f(u_outSize, (float)g_bb_w, (float)g_bb_h); glUniform2f(u_viewPos, (float)vx, (float)vy); glUniform2f(u_viewSize, (float)vw, (float)vh);
    glUniform1f(u_filt, (float)g_vid.filter); glUniform1f(u_scan, g_vid.scan / 100.0f); glUniform1f(u_curve, g_vid.curve / 100.0f * 0.6f);
    glUniform1f(u_mask, g_vid.mask ? 0.35f : 0.0f); glUniform1f(u_vign, g_vid.vignette ? 0.35f : 0.0f); glUniform1f(u_ovlOn, ovl_on ? 1.0f : 0.0f);
    glUniform1f(u_bloom, g_vid.bloom ? 1.0f : 0.0f);
    float art_on = 0, art_x = 0, art_y = 0, art_w = 1, art_h = 1;
    if (g_t_art && g_art_w > 0) {
        double sx = (double)g_bb_w / g_art_w, sy = (double)g_bb_h / g_art_h;
        double k = g_art_fit ? (sx < sy ? sx : sy) : (sx > sy ? sx : sy);
        art_w = (float)(g_art_w * k); art_h = (float)(g_art_h * k);
        art_x = (g_bb_w - art_w) / 2; art_y = (g_bb_h - art_h) / 2; art_on = 1;
    }
    glUniform1f(u_artOn, art_on); glUniform1f(u_artAlpha, g_art_alpha ? 1.0f : 0.0f);
    glUniform2f(u_artPos, art_x, art_y); glUniform2f(u_artSize, art_w, art_h);
    pglViewport(0, 0, g_bb_w, g_bb_h);
    pglDrawArrays(GL_TRIANGLES, 0, 3);
    if (g_capture_req) { g_capture_req = 0; gl_capture(g_capture_path); }
    SDL_GL_SwapWindow(win);
}
