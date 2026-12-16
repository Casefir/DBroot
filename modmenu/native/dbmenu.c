/*
 * DBroot Mod Menu - injectable native menu for Gorilla Tag fan games (Unity IL2CPP, arm64).
 *
 * Loaded with dlopen() by dbinject. Hooks eglSwapBuffers via GOT patching, draws an
 * OpenGL ES 2 menu, reads controller state written by dbinput, and applies generic
 * Unity mods through the exported IL2CPP native API.
 *
 * Freestanding build: no NDK needed. Undefined symbols come from bionic / libGLESv2.
 */
#include "font_atlas.h"

typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;
typedef unsigned long long u64;
typedef signed int s32;
typedef signed long long s64;
typedef unsigned long size_t;
typedef long ssize_t;
typedef unsigned char GLboolean;
typedef unsigned int GLenum;
typedef unsigned int GLuint;
typedef int GLint;
typedef int GLsizei;
typedef unsigned int GLbitfield;
typedef float GLfloat;
typedef char GLchar;

/* ---- bionic / libc ---- */
extern void *dlopen(const char *, int);
extern void *dlsym(void *, const char *);
extern int open(const char *, int, ...);
extern ssize_t read(int, void *, size_t);
extern ssize_t write(int, const void *, size_t);
extern int close(int);
extern int mprotect(void *, size_t, int);
struct dl_phdr_info_min;
extern int dl_iterate_phdr(int (*cb)(struct dl_phdr_info_min *info, size_t size, void *data), void *data);

#define RTLD_LAZY 1
#define RTLD_NOW 2
#define RTLD_NOLOAD 4
#define RTLD_NEXT ((void *)-1L)
#define O_RDONLY 0
#define O_WRONLY 1
#define O_TRUNC 01000
#define PROT_READ 1
#define PROT_WRITE 2
#define PROT_EXEC 4

void *memset(void *dst, int c, size_t n)
{
    u8 *d = (u8 *)dst;
    while (n--)
        *d++ = (u8)c;
    return dst;
}

void *memcpy(void *dst, const void *src, size_t n)
{
    u8 *d = (u8 *)dst;
    const u8 *s = (const u8 *)src;
    while (n--)
        *d++ = *s++;
    return dst;
}

static size_t slen(const char *s)
{
    size_t n = 0;
    while (s[n])
        n++;
    return n;
}

static int scmp(const char *a, const char *b)
{
    while (*a && *a == *b) {
        a++;
        b++;
    }
    return (u8)*a - (u8)*b;
}

static int sncmp(const char *a, const char *b, size_t n)
{
    while (n-- && *a && *a == *b) {
        a++;
        b++;
    }
    return n == (size_t)-1 ? 0 : (u8)*a - (u8)*b;
}

static int contains(const char *hay, const char *needle)
{
    size_t nl = slen(needle);
    if (!nl)
        return 1;
    for (; *hay; hay++) {
        if (sncmp(hay, needle, nl) == 0)
            return 1;
    }
    return 0;
}

static int slen_safe(const char *s, int cap)
{
    int n = 0;
    while (n < cap && s[n])
        n++;
    return n;
}

/* ---- paths / config ---- */
static char g_cfg_path[256];
static char g_input_path[256];

struct input_state {
    int x;
    int y;
    int a;
    int b;
};

struct cfg_state {
    int speed_on;
    float speed;
    int grav_on;
    float grav;
    int freeze;
    int fps;
    int tag;
    int arms;
    float arm_len;
    int cam_on;
    float cam_x;
    float cam_y;
    float cam_z;
    float cam_fov;
};

static struct cfg_state g_cfg;
static struct cfg_state g_last_cfg;
static int g_cfg_loaded;

static void init_paths(void)
{
    char cmd[256];
    int fd = open("/proc/self/cmdline", O_RDONLY);
    int n = 0;
    if (fd >= 0) {
        n = (int)read(fd, cmd, sizeof(cmd) - 1);
        close(fd);
    }
    if (n <= 0) {
        cmd[0] = 0;
        n = 0;
    } else {
        cmd[n] = 0;
        /* first NUL terminates process name */
        for (int i = 0; i < n; i++) {
            if (cmd[i] == 0)
                break;
        }
    }
    const char *pkg = cmd[0] ? cmd : "unknown";
    const char *prefix = "/data/user/0/";
    const char *suffix_cfg = "/files/dbroot_modmenu.cfg";
    const char *suffix_in = "/files/dbroot_modmenu_input";
    int p = 0;
    const char *parts[3] = {prefix, pkg, suffix_cfg};
    for (int part = 0; part < 3; part++) {
        const char *s = parts[part];
        while (*s && p < 250)
            g_cfg_path[p++] = *s++;
    }
    g_cfg_path[p] = 0;
    p = 0;
    parts[2] = suffix_in;
    for (int part = 0; part < 3; part++) {
        const char *s = parts[part];
        while (*s && p < 250)
            g_input_path[p++] = *s++;
    }
    g_input_path[p] = 0;
}

static const char *line_value(const char *buf, const char *key)
{
    size_t kl = slen(key);
    const char *line = buf;
    while (*line) {
        const char *end = line;
        while (*end && *end != '\n' && *end != '\r')
            end++;
        if ((size_t)(end - line) > kl && sncmp(line, key, kl) == 0 && line[kl] == '=')
            return line + kl + 1;
        if (!*end)
            break;
        line = end + 1;
    }
    return 0;
}

static int parse_int(const char *s, int def)
{
    if (!s)
        return def;
    int sign = 1;
    while (*s == ' ')
        s++;
    if (*s == '-') {
        sign = -1;
        s++;
    } else if (*s == '+') {
        s++;
    }
    int v = 0, any = 0;
    while (*s >= '0' && *s <= '9') {
        v = v * 10 + (*s - '0');
        s++;
        any = 1;
    }
    return any ? v * sign : def;
}

static float parse_float(const char *s, float def)
{
    if (!s)
        return def;
    int sign = 1;
    while (*s == ' ')
        s++;
    if (*s == '-') {
        sign = -1;
        s++;
    } else if (*s == '+') {
        s++;
    }
    int ip = 0, any = 0;
    while (*s >= '0' && *s <= '9') {
        ip = ip * 10 + (*s - '0');
        s++;
        any = 1;
    }
    float frac = 0.0f;
    if (*s == '.') {
        s++;
        float mul = 0.1f;
        while (*s >= '0' && *s <= '9') {
            frac += (float)(*s - '0') * mul;
            mul *= 0.1f;
            s++;
            any = 1;
        }
    }
    return any ? (float)sign * ((float)ip + frac) : def;
}

static void load_cfg(void)
{
    char buf[1024];
    int fd = open(g_cfg_path, O_RDONLY);
    int n = 0;
    if (fd >= 0) {
        n = (int)read(fd, buf, sizeof(buf) - 1);
        close(fd);
    }
    if (n < 0)
        n = 0;
    buf[n] = 0;
    g_cfg.speed_on = parse_int(line_value(buf, "speed_on"), 0);
    g_cfg.speed = parse_float(line_value(buf, "speed"), 2.0f);
    g_cfg.grav_on = parse_int(line_value(buf, "grav_on"), 0);
    g_cfg.grav = parse_float(line_value(buf, "grav"), 0.5f);
    g_cfg.freeze = parse_int(line_value(buf, "freeze"), 0);
    g_cfg.fps = parse_int(line_value(buf, "fps"), 0);
    g_cfg.tag = parse_int(line_value(buf, "tag"), 0);
    g_cfg.arms = parse_int(line_value(buf, "arms"), 0);
    g_cfg.arm_len = parse_float(line_value(buf, "arm_len"), 2.0f);
    g_cfg.cam_on = parse_int(line_value(buf, "cam_on"), 0);
    g_cfg.cam_x = parse_float(line_value(buf, "cam_x"), 0.0f);
    g_cfg.cam_y = parse_float(line_value(buf, "cam_y"), 0.0f);
    g_cfg.cam_z = parse_float(line_value(buf, "cam_z"), 0.0f);
    g_cfg.cam_fov = parse_float(line_value(buf, "cam_fov"), 90.0f);
    if (g_cfg.speed < 1.0f)
        g_cfg.speed = 1.0f;
    if (g_cfg.speed > 5.0f)
        g_cfg.speed = 5.0f;
    if (g_cfg.grav < 0.0f)
        g_cfg.grav = 0.0f;
    if (g_cfg.grav > 1.0f)
        g_cfg.grav = 1.0f;
    if (g_cfg.arm_len < 1.0f)
        g_cfg.arm_len = 1.0f;
    if (g_cfg.arm_len > 5.0f)
        g_cfg.arm_len = 5.0f;
    if (g_cfg.cam_x < -5.0f) g_cfg.cam_x = -5.0f;
    if (g_cfg.cam_x > 5.0f) g_cfg.cam_x = 5.0f;
    if (g_cfg.cam_y < -5.0f) g_cfg.cam_y = -5.0f;
    if (g_cfg.cam_y > 5.0f) g_cfg.cam_y = 5.0f;
    if (g_cfg.cam_z < -5.0f) g_cfg.cam_z = -5.0f;
    if (g_cfg.cam_z > 5.0f) g_cfg.cam_z = 5.0f;
    if (g_cfg.cam_fov < 30.0f) g_cfg.cam_fov = 30.0f;
    if (g_cfg.cam_fov > 130.0f) g_cfg.cam_fov = 130.0f;
    if (!g_cfg_loaded) {
        g_last_cfg = g_cfg;
        g_cfg_loaded = 1;
    }
}

static void put_str(char *b, int *n, int cap, const char *s)
{
    while (*s && *n < cap - 1)
        b[(*n)++] = *s++;
    b[*n] = 0;
}

static void put_int(char *b, int *n, int cap, int v)
{
    char tmp[16];
    int t = 0;
    if (v == 0) {
        put_str(b, n, cap, "0");
        return;
    }
    if (v < 0) {
        put_str(b, n, cap, "-");
        v = -v;
    }
    while (v > 0 && t < 15) {
        tmp[t++] = (char)('0' + v % 10);
        v /= 10;
    }
    while (t > 0)
        put_str(b, n, cap, (char[]){tmp[--t], 0});
}

static void put_f1(char *b, int *n, int cap, float v)
{
    int iv = (int)v;
    int fr = (int)((v - (float)iv) * 10.0f + 0.5f);
    if (fr >= 10) {
        iv++;
        fr = 0;
    }
    put_int(b, n, cap, iv);
    put_str(b, n, cap, ".");
    put_int(b, n, cap, fr);
}

static void put_f2(char *b, int *n, int cap, float v)
{
    if (v < 0.0f) {
        put_str(b, n, cap, "-");
        v = -v;
    }
    int iv = (int)v;
    int fr = (int)((v - (float)iv) * 100.0f + 0.5f);
    if (fr >= 100) {
        iv++;
        fr = 0;
    }
    put_int(b, n, cap, iv);
    put_str(b, n, cap, ".");
    if (fr < 10)
        put_str(b, n, cap, "0");
    put_int(b, n, cap, fr);
}

static void save_cfg(void)
{
    char buf[768];
    int n = 0;
    put_str(buf, &n, sizeof(buf), "speed_on=");
    put_int(buf, &n, sizeof(buf), g_cfg.speed_on);
    put_str(buf, &n, sizeof(buf), "\nspeed=");
    put_f1(buf, &n, sizeof(buf), g_cfg.speed);
    put_str(buf, &n, sizeof(buf), "\ngrav_on=");
    put_int(buf, &n, sizeof(buf), g_cfg.grav_on);
    put_str(buf, &n, sizeof(buf), "\ngrav=");
    put_f1(buf, &n, sizeof(buf), g_cfg.grav);
    put_str(buf, &n, sizeof(buf), "\nfreeze=");
    put_int(buf, &n, sizeof(buf), g_cfg.freeze);
    put_str(buf, &n, sizeof(buf), "\nfps=");
    put_int(buf, &n, sizeof(buf), g_cfg.fps);
    put_str(buf, &n, sizeof(buf), "\ntag=");
    put_int(buf, &n, sizeof(buf), g_cfg.tag);
    put_str(buf, &n, sizeof(buf), "\narms=");
    put_int(buf, &n, sizeof(buf), g_cfg.arms);
    put_str(buf, &n, sizeof(buf), "\narm_len=");
    put_f2(buf, &n, sizeof(buf), g_cfg.arm_len);
    put_str(buf, &n, sizeof(buf), "\ncam_on=");
    put_int(buf, &n, sizeof(buf), g_cfg.cam_on);
    put_str(buf, &n, sizeof(buf), "\ncam_x=");
    put_f2(buf, &n, sizeof(buf), g_cfg.cam_x);
    put_str(buf, &n, sizeof(buf), "\ncam_y=");
    put_f2(buf, &n, sizeof(buf), g_cfg.cam_y);
    put_str(buf, &n, sizeof(buf), "\ncam_z=");
    put_f2(buf, &n, sizeof(buf), g_cfg.cam_z);
    put_str(buf, &n, sizeof(buf), "\ncam_fov=");
    put_f2(buf, &n, sizeof(buf), g_cfg.cam_fov);
    put_str(buf, &n, sizeof(buf), "\n");
    int fd = open(g_cfg_path, O_WRONLY | O_TRUNC);
    if (fd >= 0) {
        write(fd, buf, (size_t)n);
        close(fd);
    }
}

/* ---- GLES2 ---- */
typedef void (*PFN_glGetIntegerv)(GLenum, GLint *);
typedef void (*PFN_glGetBooleanv)(GLenum, GLboolean *);
typedef void (*PFN_glEnable)(GLenum);
typedef void (*PFN_glDisable)(GLenum);
typedef GLboolean (*PFN_glIsEnabled)(GLenum);
typedef void (*PFN_glBlendFunc)(GLenum, GLenum);
typedef void (*PFN_glPixelStorei)(GLenum, GLint);
typedef GLuint (*PFN_glCreateShader)(GLenum);
typedef void (*PFN_glShaderSource)(GLuint, GLsizei, const GLchar *const *, const GLint *);
typedef void (*PFN_glCompileShader)(GLuint);
typedef void (*PFN_glGetShaderiv)(GLuint, GLenum, GLint *);
typedef GLuint (*PFN_glCreateProgram)(void);
typedef void (*PFN_glAttachShader)(GLuint, GLuint);
typedef void (*PFN_glLinkProgram)(GLuint);
typedef void (*PFN_glGetProgramiv)(GLuint, GLenum, GLint *);
typedef void (*PFN_glUseProgram)(GLuint);
typedef GLint (*PFN_glGetUniformLocation)(GLuint, const GLchar *);
typedef void (*PFN_glUniform2f)(GLint, GLfloat, GLfloat);
typedef void (*PFN_glUniform1i)(GLint, GLint);
typedef void (*PFN_glUniform1f)(GLint, GLfloat);
typedef void (*PFN_glGenTextures)(GLsizei, GLuint *);
typedef void (*PFN_glBindTexture)(GLenum, GLuint);
typedef void (*PFN_glTexParameteri)(GLenum, GLenum, GLint);
typedef void (*PFN_glTexImage2D)(GLenum, GLint, GLint, GLsizei, GLsizei, GLint, GLenum, GLenum, const void *);
typedef void (*PFN_glActiveTexture)(GLenum);
typedef void (*PFN_glVertexAttribPointer)(GLuint, GLint, GLenum, GLboolean, GLsizei, const void *);
typedef void (*PFN_glEnableVertexAttribArray)(GLuint);
typedef void (*PFN_glDisableVertexAttribArray)(GLuint);
typedef void (*PFN_glDrawArrays)(GLenum, GLint, GLsizei);
typedef void (*PFN_glBindBuffer)(GLenum, GLuint);

static PFN_glGetIntegerv p_glGetIntegerv;
static PFN_glGetBooleanv p_glGetBooleanv;
static PFN_glEnable p_glEnable;
static PFN_glDisable p_glDisable;
static PFN_glIsEnabled p_glIsEnabled;
static PFN_glBlendFunc p_glBlendFunc;
static PFN_glPixelStorei p_glPixelStorei;
static PFN_glCreateShader p_glCreateShader;
static PFN_glShaderSource p_glShaderSource;
static PFN_glCompileShader p_glCompileShader;
static PFN_glGetShaderiv p_glGetShaderiv;
static PFN_glCreateProgram p_glCreateProgram;
static PFN_glAttachShader p_glAttachShader;
static PFN_glLinkProgram p_glLinkProgram;
static PFN_glGetProgramiv p_glGetProgramiv;
static PFN_glUseProgram p_glUseProgram;
static PFN_glGetUniformLocation p_glGetUniformLocation;
static PFN_glUniform2f p_glUniform2f;
static PFN_glUniform1i p_glUniform1i;
static PFN_glUniform1f p_glUniform1f;
static PFN_glGenTextures p_glGenTextures;
static PFN_glBindTexture p_glBindTexture;
static PFN_glTexParameteri p_glTexParameteri;
static PFN_glTexImage2D p_glTexImage2D;
static PFN_glActiveTexture p_glActiveTexture;
static PFN_glVertexAttribPointer p_glVertexAttribPointer;
static PFN_glEnableVertexAttribArray p_glEnableVertexAttribArray;
static PFN_glDisableVertexAttribArray p_glDisableVertexAttribArray;
static PFN_glDrawArrays p_glDrawArrays;
static PFN_glBindBuffer p_glBindBuffer;

#define GL_FALSE 0
#define GL_TRUE 1
#define GL_BLEND 0x0BE2
#define GL_DEPTH_TEST 0x0B71
#define GL_CULL_FACE 0x0B44
#define GL_SCISSOR_TEST 0x0C11
#define GL_STENCIL_TEST 0x0B90
#define GL_DITHER 0x0BD0
#define GL_POLYGON_OFFSET_FILL 0x8037
#define GL_TRIANGLES 0x0004
#define GL_SRC_ALPHA 0x0302
#define GL_ONE_MINUS_SRC_ALPHA 0x0303
#define GL_VERTEX_SHADER 0x8B31
#define GL_FRAGMENT_SHADER 0x8B30
#define GL_COMPILE_STATUS 0x8B81
#define GL_LINK_STATUS 0x8B82
#define GL_ARRAY_BUFFER 0x8892
#define GL_ARRAY_BUFFER_BINDING 0x8894
#define GL_CURRENT_PROGRAM 0x8B8D
#define GL_TEXTURE0 0x84C0
#define GL_ACTIVE_TEXTURE 0x84E0
#define GL_TEXTURE_2D 0x0DE1
#define GL_TEXTURE_BINDING_2D 0x8069
#define GL_TEXTURE_MIN_FILTER 0x2801
#define GL_TEXTURE_MAG_FILTER 0x2800
#define GL_TEXTURE_WRAP_S 0x2802
#define GL_TEXTURE_WRAP_T 0x2803
#define GL_LINEAR 0x2601
#define GL_CLAMP_TO_EDGE 0x812F
#define GL_ALPHA 0x1906
#define GL_UNSIGNED_BYTE 0x1401
#define GL_FLOAT 0x1406
#define GL_VIEWPORT 0x0BA2
#define GL_UNPACK_ALIGNMENT 0x0CF5

struct vtx {
    float x, y, u, v, r, g, b, a;
};

#define MAX_VTX 4096
static struct vtx g_solid[MAX_VTX];
static int g_nsolid;
static struct vtx g_text[MAX_VTX];
static int g_ntext;

static GLuint g_prog, g_tex;
static GLint g_u_res, g_u_use_tex, g_u_tex;
static int g_gl_ok, g_gl_tried;
static int g_menu_open = 1;
static int g_sel;
static int g_prev_a, g_prev_b;
static int g_nav_cool;
static int g_frame;
static int g_il2cpp_ok, g_il2cpp_checked;

static const char *VS_SRC =
    "attribute vec2 aPos;\n"
    "attribute vec2 aUV;\n"
    "attribute vec4 aColor;\n"
    "varying vec2 vUV;\n"
    "varying vec4 vColor;\n"
    "uniform vec2 uRes;\n"
    "void main(){\n"
    "  vec2 n = vec2(aPos.x / uRes.x * 2.0 - 1.0, 1.0 - aPos.y / uRes.y * 2.0);\n"
    "  gl_Position = vec4(n, 0.0, 1.0);\n"
    "  vUV = aUV;\n"
    "  vColor = aColor;\n"
    "}\n";

static const char *FS_SRC =
    "precision mediump float;\n"
    "varying vec2 vUV;\n"
    "varying vec4 vColor;\n"
    "uniform sampler2D uTex;\n"
    "uniform float uUseTex;\n"
    "void main(){\n"
    "  vec4 t = texture2D(uTex, vUV);\n"
    "  float a = mix(1.0, t.a, uUseTex);\n"
    "  gl_FragColor = vec4(vColor.rgb, vColor.a * a);\n"
    "}\n";

#define LOAD_GL(name) p_##name = (PFN_##name)dlsym(gl, #name); if (!p_##name) { g_gl_ok = 0; return; }

static void load_gl(void)
{
    void *gl = dlopen("libGLESv2.so", RTLD_LAZY);
    if (!gl)
        return;
    LOAD_GL(glGetIntegerv)
    LOAD_GL(glGetBooleanv)
    LOAD_GL(glEnable)
    LOAD_GL(glDisable)
    LOAD_GL(glIsEnabled)
    LOAD_GL(glBlendFunc)
    LOAD_GL(glPixelStorei)
    LOAD_GL(glCreateShader)
    LOAD_GL(glShaderSource)
    LOAD_GL(glCompileShader)
    LOAD_GL(glGetShaderiv)
    LOAD_GL(glCreateProgram)
    LOAD_GL(glAttachShader)
    LOAD_GL(glLinkProgram)
    LOAD_GL(glGetProgramiv)
    LOAD_GL(glUseProgram)
    LOAD_GL(glGetUniformLocation)
    LOAD_GL(glUniform2f)
    LOAD_GL(glUniform1i)
    LOAD_GL(glUniform1f)
    LOAD_GL(glGenTextures)
    LOAD_GL(glBindTexture)
    LOAD_GL(glTexParameteri)
    LOAD_GL(glTexImage2D)
    LOAD_GL(glActiveTexture)
    LOAD_GL(glVertexAttribPointer)
    LOAD_GL(glEnableVertexAttribArray)
    LOAD_GL(glDisableVertexAttribArray)
    LOAD_GL(glDrawArrays)
    LOAD_GL(glBindBuffer)
}

static void init_gl(void)
{
    if (g_gl_tried)
        return;
    g_gl_tried = 1;
    g_gl_ok = 1;
    load_gl();
    if (!g_gl_ok)
        return;

    GLuint vs = p_glCreateShader(GL_VERTEX_SHADER);
    p_glShaderSource(vs, 1, &VS_SRC, 0);
    p_glCompileShader(vs);
    GLint ok = 0;
    p_glGetShaderiv(vs, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        g_gl_ok = 0;
        return;
    }
    GLuint fs = p_glCreateShader(GL_FRAGMENT_SHADER);
    p_glShaderSource(fs, 1, &FS_SRC, 0);
    p_glCompileShader(fs);
    p_glGetShaderiv(fs, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        g_gl_ok = 0;
        return;
    }
    g_prog = p_glCreateProgram();
    p_glAttachShader(g_prog, vs);
    p_glAttachShader(g_prog, fs);
    p_glLinkProgram(g_prog);
    p_glGetProgramiv(g_prog, GL_LINK_STATUS, &ok);
    if (!ok) {
        g_gl_ok = 0;
        return;
    }
    g_u_res = p_glGetUniformLocation(g_prog, "uRes");
    g_u_use_tex = p_glGetUniformLocation(g_prog, "uUseTex");
    g_u_tex = p_glGetUniformLocation(g_prog, "uTex");

    p_glGenTextures(1, &g_tex);
    p_glBindTexture(GL_TEXTURE_2D, g_tex);
    p_glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    p_glTexImage2D(GL_TEXTURE_2D, 0, GL_ALPHA, FONT_ATLAS_W, FONT_ATLAS_H, 0, GL_ALPHA, GL_UNSIGNED_BYTE, g_font_atlas);
    p_glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    p_glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    p_glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    p_glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
}

static void push_vertex(struct vtx *arr, int *n, float x, float y, float u, float v, float *c)
{
    if (*n >= MAX_VTX)
        return;
    struct vtx *p = &arr[(*n)++];
    p->x = x;
    p->y = y;
    p->u = u;
    p->v = v;
    p->r = c[0];
    p->g = c[1];
    p->b = c[2];
    p->a = c[3];
}

/* Separate quad helpers for solid / textured batches. */
static void solid_quad(float x, float y, float w, float h, float r, float g, float b, float a)
{
    float c[4] = {r, g, b, a};
    int *n = &g_nsolid;
    push_vertex(g_solid, n, x, y, 0, 0, c);
    push_vertex(g_solid, n, x + w, y, 0, 0, c);
    push_vertex(g_solid, n, x + w, y + h, 0, 0, c);
    push_vertex(g_solid, n, x, y, 0, 0, c);
    push_vertex(g_solid, n, x + w, y + h, 0, 0, c);
    push_vertex(g_solid, n, x, y + h, 0, 0, c);
}

static void text_quad(float x, float y, float w, float h, float u0, float v0, float u1, float v1, float r, float g, float b, float a)
{
    float c[4] = {r, g, b, a};
    int *n = &g_ntext;
    push_vertex(g_text, n, x, y, u0, v0, c);
    push_vertex(g_text, n, x + w, y, u1, v0, c);
    push_vertex(g_text, n, x + w, y + h, u1, v1, c);
    push_vertex(g_text, n, x, y, u0, v0, c);
    push_vertex(g_text, n, x + w, y + h, u1, v1, c);
    push_vertex(g_text, n, x, y + h, u0, v1, c);
}

/* 16x16 glyph cells, 16 columns. */
static void draw_text(float x, float y, float scale, const char *s, float r, float g, float b, float a)
{
    float adv = 10.5f * scale;
    float gw = 16.0f * scale;
    float gh = 16.0f * scale;
    float tw = 1.0f / 256.0f;
    float th = 1.0f / 96.0f;
    for (; *s; s++) {
        unsigned char ch = (unsigned char)*s;
        if (ch < 32 || ch > 126)
            ch = '?';
        int idx = ch - 32;
        float cx = (float)((idx % 16) * 16);
        float cy = (float)((idx / 16) * 16);
        text_quad(x, y, gw, gh, cx * tw, cy * th, (cx + 16.0f) * tw, (cy + 16.0f) * th, r, g, b, a);
        x += adv;
    }
}

static float text_width(float scale, const char *s)
{
    return (float)slen(s) * 10.5f * scale;
}

static void flush_batch(struct vtx *arr, int count, int use_tex)
{
    if (count <= 0)
        return;
    p_glUniform1f(g_u_use_tex, use_tex ? 1.0f : 0.0f);
    if (use_tex) {
        p_glActiveTexture(GL_TEXTURE0);
        p_glBindTexture(GL_TEXTURE_2D, g_tex);
    }
    p_glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, sizeof(struct vtx), &arr[0].x);
    p_glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, sizeof(struct vtx), &arr[0].u);
    p_glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, sizeof(struct vtx), &arr[0].r);
    p_glDrawArrays(GL_TRIANGLES, 0, count);
}

static void format_row_value(int row, char *out)
{
    int n = 0;
    out[0] = 0;
    if (row == 0) {
        if (g_cfg.speed_on) {
            put_str(out, &n, 32, "ON  ");
            put_f1(out, &n, 32, g_cfg.speed);
            put_str(out, &n, 32, "x");
        } else {
            put_str(out, &n, 32, "OFF");
        }
    } else if (row == 1) {
        if (g_cfg.grav_on) {
            put_str(out, &n, 32, "ON  ");
            put_f1(out, &n, 32, g_cfg.grav);
            put_str(out, &n, 32, "x");
        } else {
            put_str(out, &n, 32, "OFF");
        }
    } else if (row == 2) {
        put_str(out, &n, 32, g_cfg.freeze ? "ON" : "OFF");
    } else if (row == 3) {
        put_str(out, &n, 32, g_cfg.fps ? "ON" : "OFF");
    } else if (row == 4) {
        put_str(out, &n, 32, g_cfg.tag ? "ON" : "OFF");
    } else if (row == 5) {
        if (g_cfg.arms) {
            put_str(out, &n, 32, "ON  ");
            put_f1(out, &n, 32, g_cfg.arm_len);
            put_str(out, &n, 32, "x");
        } else {
            put_str(out, &n, 32, "OFF");
        }
    } else {
        if (g_cfg.cam_on) {
            put_str(out, &n, 32, "ON  FOV ");
            put_int(out, &n, 32, (int)(g_cfg.cam_fov + 0.5f));
        } else {
            put_str(out, &n, 32, "OFF");
        }
    }
}

static void render_menu(int vw, int vh)
{
    if (!g_gl_ok)
        return;
    g_nsolid = 0;
    g_ntext = 0;

    float base = (float)(vw < vh ? vw : vh);
    float s = base / 720.0f;
    float pw = 620.0f * s;
    float ph = 598.0f * s;
    float px = ((float)vw - pw) * 0.5f;
    float py = ((float)vh - ph) * 0.5f;
    float titleH = 68.0f * s;
    float rowH = 60.0f * s;
    float pad = 22.0f * s;

    /* backdrop */
    solid_quad(px - 3 * s, py - 3 * s, pw + 6 * s, ph + 6 * s, 0.05f, 0.82f, 1.0f, 0.95f);
    solid_quad(px, py, pw, ph, 0.055f, 0.047f, 0.09f, 0.90f);
    solid_quad(px, py, pw, titleH, 0.43f, 0.16f, 0.92f, 0.96f);

    float ts = 1.45f * s;
    draw_text(px + pad, py + 20.0f * s, ts, "DBROOT MOD MENU", 1.0f, 1.0f, 1.0f, 1.0f);
    float ts2 = 0.92f * s;
    draw_text(px + pw - pad - text_width(ts2, "GORILLA TAG FAN GAMES"), py + 27.0f * s, ts2,
              "GORILLA TAG FAN GAMES", 0.85f, 0.95f, 1.0f, 0.9f);

    const char *labels[7] = {
        "Speed Boost", "Low Gravity", "Freeze Time", "FPS Unlock", "Tag All (best effort)",
        "Long Arms", "Camera Mod"
    };
    float rowY = py + titleH + 18.0f * s;
    float fs = 1.12f * s;
    for (int i = 0; i < 7; i++) {
        if (i == g_sel) {
            solid_quad(px + 12.0f * s, rowY, pw - 24.0f * s, rowH - 8.0f * s,
                       0.26f, 0.16f, 0.52f, 0.92f);
            solid_quad(px + 12.0f * s, rowY, 5.0f * s, rowH - 8.0f * s,
                       0.10f, 0.78f, 1.0f, 1.0f);
        } else {
            solid_quad(px + 12.0f * s, rowY, pw - 24.0f * s, rowH - 8.0f * s,
                       0.12f, 0.11f, 0.20f, 0.82f);
        }
        draw_text(px + 32.0f * s, rowY + 16.0f * s, fs, labels[i], 0.95f, 0.95f, 1.0f, 1.0f);
        char val[32];
        format_row_value(i, val);
        float vw_t = text_width(fs, val);
        if (i >= 0 && i < 7) {
            /* value colour: cyan when on, grey when off */
            int on = (i == 0) ? g_cfg.speed_on : (i == 1) ? g_cfg.grav_on :
                     (i == 2) ? g_cfg.freeze : (i == 3) ? g_cfg.fps :
                     (i == 4) ? g_cfg.tag : (i == 5) ? g_cfg.arms : g_cfg.cam_on;
            if (on)
                draw_text(px + pw - 32.0f * s - vw_t, rowY + 16.0f * s, fs, val, 0.10f, 0.82f, 1.0f, 1.0f);
            else
                draw_text(px + pw - 32.0f * s - vw_t, rowY + 16.0f * s, fs, val, 0.65f, 0.65f, 0.72f, 1.0f);
        }
        rowY += rowH;
    }

    float footerY = py + ph - 58.0f * s;
    solid_quad(px + 12.0f * s, footerY - 8.0f * s, pw - 24.0f * s, 1.0f * s, 0.3f, 0.3f, 0.5f, 0.8f);
    float fts = 0.86f * s;
    draw_text(px + 22.0f * s, footerY, fts, "STICK: MOVE / ADJUST   A: TOGGLE   B: HIDE",
              0.82f, 0.86f, 1.0f, 0.95f);
    draw_text(px + 22.0f * s, footerY + 22.0f * s, fts,
              g_il2cpp_ok ? "IL2CPP: CONNECTED" : "IL2CPP: NOT FOUND", 0.62f, 0.72f, 0.95f, 0.95f);
    draw_text(px + 22.0f * s, footerY + 42.0f * s, 0.8f * s,
              "SITE: casefir.github.io/DBroot", 1.0f, 0.42f, 0.11f, 0.95f);

    /* save / set GL state */
    GLboolean hadBlend = p_glIsEnabled(GL_BLEND);
    GLboolean hadDepth = p_glIsEnabled(GL_DEPTH_TEST);
    GLboolean hadCull = p_glIsEnabled(GL_CULL_FACE);
    GLboolean hadScissor = p_glIsEnabled(GL_SCISSOR_TEST);
    GLboolean hadStencil = p_glIsEnabled(GL_STENCIL_TEST);
    GLboolean hadDither = p_glIsEnabled(GL_DITHER);
    GLboolean hadOffset = p_glIsEnabled(GL_POLYGON_OFFSET_FILL);
    GLint prevProg = 0, prevBuf = 0, prevTex = 0, prevActive = 0;
    p_glGetIntegerv(GL_CURRENT_PROGRAM, &prevProg);
    p_glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &prevBuf);
    p_glGetIntegerv(GL_TEXTURE_BINDING_2D, &prevTex);
    p_glGetIntegerv(GL_ACTIVE_TEXTURE, &prevActive);

    p_glDisable(GL_DEPTH_TEST);
    p_glDisable(GL_CULL_FACE);
    p_glDisable(GL_SCISSOR_TEST);
    p_glDisable(GL_STENCIL_TEST);
    p_glDisable(GL_DITHER);
    p_glDisable(GL_POLYGON_OFFSET_FILL);
    p_glEnable(GL_BLEND);
    p_glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    p_glBindBuffer(GL_ARRAY_BUFFER, 0);
    p_glUseProgram(g_prog);
    p_glUniform2f(g_u_res, (float)vw, (float)vh);
    p_glUniform1i(g_u_tex, 0);
    p_glEnableVertexAttribArray(0);
    p_glEnableVertexAttribArray(1);
    p_glEnableVertexAttribArray(2);

    flush_batch(g_solid, g_nsolid, 0);
    flush_batch(g_text, g_ntext, 1);

    p_glDisableVertexAttribArray(0);
    p_glDisableVertexAttribArray(1);
    p_glDisableVertexAttribArray(2);
    p_glUseProgram((GLuint)prevProg);
    p_glBindBuffer(GL_ARRAY_BUFFER, (GLuint)prevBuf);
    p_glActiveTexture((GLenum)prevActive);
    p_glBindTexture(GL_TEXTURE_2D, (GLuint)prevTex);
    p_glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    if (!hadBlend) p_glDisable(GL_BLEND); else p_glEnable(GL_BLEND);
    if (hadDepth) p_glEnable(GL_DEPTH_TEST); else p_glDisable(GL_DEPTH_TEST);
    if (hadCull) p_glEnable(GL_CULL_FACE); else p_glDisable(GL_CULL_FACE);
    if (hadScissor) p_glEnable(GL_SCISSOR_TEST); else p_glDisable(GL_SCISSOR_TEST);
    if (hadStencil) p_glEnable(GL_STENCIL_TEST); else p_glDisable(GL_STENCIL_TEST);
    if (hadDither) p_glEnable(GL_DITHER); else p_glDisable(GL_DITHER);
    if (hadOffset) p_glEnable(GL_POLYGON_OFFSET_FILL); else p_glDisable(GL_POLYGON_OFFSET_FILL);
}

/* ---- IL2CPP ---- */
typedef void *(*f_domain_get)(void);
typedef void **(*f_domain_get_assemblies)(void *, size_t *);
typedef void *(*f_assembly_get_image)(void *);
typedef void *(*f_class_from_name)(void *, const char *, const char *);
typedef void *(*f_class_get_method_from_name)(void *, const char *, int);
typedef void *(*f_runtime_invoke)(void *, void *, void **, void **);
typedef size_t (*f_image_get_class_count)(void *);
typedef void *(*f_image_get_class)(void *, size_t);
typedef const char *(*f_class_get_name)(void *);
typedef const char *(*f_class_get_namespace)(void *);
typedef u32 (*f_method_get_flags)(void *, u32 *);
typedef void *(*f_class_get_field_from_name)(void *, const char *);
typedef void (*f_field_static_get_value)(void *, void *);
typedef void *(*f_string_new)(const char *);

static f_domain_get p_domain_get;
static f_domain_get_assemblies p_domain_get_assemblies;
static f_assembly_get_image p_assembly_get_image;
static f_class_from_name p_class_from_name;
static f_class_get_method_from_name p_class_get_method_from_name;
static f_runtime_invoke p_runtime_invoke;
static f_image_get_class_count p_image_get_class_count;
static f_image_get_class p_image_get_class;
static f_class_get_name p_class_get_name;
static f_method_get_flags p_method_get_flags;
static f_class_get_field_from_name p_class_get_field_from_name;
static f_field_static_get_value p_field_static_get_value;
static f_string_new p_string_new;

static void *g_m_time_scale, *g_m_gravity, *g_m_target_fps, *g_m_vsync;
static void *g_m_cam_get_main, *g_m_cam_set_fov, *g_m_cam_get_fov;
static void *g_m_cam_transform;
static void *g_m_tr_get_pos, *g_m_tr_set_pos, *g_m_tr_get_lscale, *g_m_tr_set_lscale;
static void *g_m_tr_child_count, *g_m_tr_get_child, *g_m_obj_get_name, *g_m_go_find, *g_m_go_transform;
static int g_il2cpp_period;

static void try_load_il2cpp(void)
{
    if (g_il2cpp_checked) {
        if (!g_il2cpp_ok && (g_frame % 300) != 0)
            return;
        if (g_il2cpp_ok)
            return;
    }
    g_il2cpp_checked = 1;
    void *h = dlopen("libil2cpp.so", RTLD_LAZY | RTLD_NOLOAD);
    if (!h)
        h = dlopen("libil2cpp.so", RTLD_LAZY);
    if (!h)
        return;
    p_domain_get = (f_domain_get)dlsym(h, "il2cpp_domain_get");
    p_domain_get_assemblies = (f_domain_get_assemblies)dlsym(h, "il2cpp_domain_get_assemblies");
    p_assembly_get_image = (f_assembly_get_image)dlsym(h, "il2cpp_assembly_get_image");
    p_class_from_name = (f_class_from_name)dlsym(h, "il2cpp_class_from_name");
    p_class_get_method_from_name = (f_class_get_method_from_name)dlsym(h, "il2cpp_class_get_method_from_name");
    p_runtime_invoke = (f_runtime_invoke)dlsym(h, "il2cpp_runtime_invoke");
    p_image_get_class_count = (f_image_get_class_count)dlsym(h, "il2cpp_image_get_class_count");
    p_image_get_class = (f_image_get_class)dlsym(h, "il2cpp_image_get_class");
    p_class_get_name = (f_class_get_name)dlsym(h, "il2cpp_class_get_name");
    p_method_get_flags = (f_method_get_flags)dlsym(h, "il2cpp_method_get_flags");
    p_class_get_field_from_name = (f_class_get_field_from_name)dlsym(h, "il2cpp_class_get_field_from_name");
    p_field_static_get_value = (f_field_static_get_value)dlsym(h, "il2cpp_field_static_get_value");
    p_string_new = (f_string_new)dlsym(h, "il2cpp_string_new");
    if (!p_domain_get || !p_domain_get_assemblies || !p_assembly_get_image ||
        !p_class_from_name || !p_class_get_method_from_name || !p_runtime_invoke)
        return;
    g_il2cpp_ok = 1;
}

struct v3 {
    float x, y, z;
};

/* IL2CPP runtime_invoke can return value types unboxed (pointer to data) or as a
 * boxed Il2CppObject* depending on version. Detect a boxed object by its klass pointer. */
static int ret_is_boxed(void *ret)
{
    if (!ret)
        return 0;
    u64 first = *(u64 *)ret;
    return (first >> 40) != 0;
}

static int ret_to_int(void *ret, int def)
{
    if (!ret)
        return def;
    if (ret_is_boxed(ret))
        return *(int *)((u8 *)ret + 16);
    return *(int *)ret;
}

static int ret_to_v3(void *ret, struct v3 *out)
{
    if (!ret || !out)
        return 0;
    float *f = ret_is_boxed(ret) ? (float *)((u8 *)ret + 16) : (float *)ret;
    out->x = f[0];
    out->y = f[1];
    out->z = f[2];
    return 1;
}

static void *invoke0(void *method, void *obj)
{
    if (!method || !g_il2cpp_ok)
        return 0;
    void *exc = 0;
    return p_runtime_invoke(method, obj, 0, &exc);
}

static void *invoke_str(void *method, const char *s)
{
    if (!method || !g_il2cpp_ok || !p_string_new)
        return 0;
    void *str = p_string_new(s);
    if (!str)
        return 0;
    void *params[1] = { str };
    void *exc = 0;
    return p_runtime_invoke(method, 0, params, &exc);
}

static void invoke_v3(void *method, void *obj, float x, float y, float z)
{
    if (!method || !g_il2cpp_ok)
        return;
    struct v3 v;
    v.x = x;
    v.y = y;
    v.z = z;
    void *params[1] = { &v };
    void *exc = 0;
    p_runtime_invoke(method, obj, params, &exc);
}

static void invoke_f1_on(void *method, void *obj, float v)
{
    if (!method || !g_il2cpp_ok)
        return;
    float arg = v;
    void *params[1] = { &arg };
    void *exc = 0;
    p_runtime_invoke(method, obj, params, &exc);
}

static void *find_method_in_images(const char *ns, const char *cls, const char *method, int argc)
{
    if (!g_il2cpp_ok)
        return 0;
    void *domain = p_domain_get();
    if (!domain)
        return 0;
    size_t count = 0;
    void **assemblies = p_domain_get_assemblies(domain, &count);
    if (!assemblies)
        return 0;
    for (size_t i = 0; i < count; i++) {
        void *img = p_assembly_get_image(assemblies[i]);
        if (!img)
            continue;
        void *klass = p_class_from_name(img, ns, cls);
        if (!klass)
            continue;
        void *m = p_class_get_method_from_name(klass, method, argc);
        if (m)
            return m;
    }
    return 0;
}

static void invoke_f1(void *method, float v)
{
    if (!method || !g_il2cpp_ok)
        return;
    float arg = v;
    void *params[1] = {&arg};
    void *exc = 0;
    p_runtime_invoke(method, 0, params, &exc);
}

static void invoke_i1(void *method, int v)
{
    if (!method || !g_il2cpp_ok)
        return;
    int arg = v;
    void *params[1] = {&arg};
    void *exc = 0;
    p_runtime_invoke(method, 0, params, &exc);
}

static void invoke_gravity(float y)
{
    if (!g_m_gravity || !g_il2cpp_ok)
        return;
    struct v3 g;
    g.x = 0.0f;
    g.y = y;
    g.z = 0.0f;
    void *params[1] = {&g};
    void *exc = 0;
    p_runtime_invoke(g_m_gravity, 0, params, &exc);
}

static int g_tag_targets_tried;

static void try_tag_all(void)
{
    if (!g_il2cpp_ok || !p_image_get_class_count || !p_image_get_class || !p_class_get_name ||
        !p_method_get_flags)
        return;
    void *domain = p_domain_get();
    if (!domain)
        return;
    size_t acount = 0;
    void **assemblies = p_domain_get_assemblies(domain, &acount);
    if (!assemblies)
        return;
    const char *mnames[4] = {"TagAll", "TagAllPlayers", "TagAllGorillas", "TagEveryone"};
    for (size_t i = 0; i < acount && !g_tag_targets_tried; i++) {
        void *img = p_assembly_get_image(assemblies[i]);
        if (!img)
            continue;
        size_t cc = p_image_get_class_count(img);
        for (size_t c = 0; c < cc && !g_tag_targets_tried; c++) {
            void *klass = p_image_get_class(img, c);
            if (!klass)
                continue;
            const char *cname = p_class_get_name(klass);
            if (!cname || (!contains(cname, "Tagger") && !contains(cname, "GameManager") &&
                           !contains(cname, "TagManager")))
                continue;
            for (int m = 0; m < 4; m++) {
                void *method = p_class_get_method_from_name(klass, mnames[m], 0);
                if (!method)
                    continue;
                u32 iflags = 0;
                u32 flags = p_method_get_flags(method, &iflags);
                void *obj = 0;
                if ((flags & 0x0010) == 0) {
                    /* instance method: try a static Instance / instance field */
                    if (!p_class_get_field_from_name || !p_field_static_get_value)
                        continue;
                    void *field = p_class_get_field_from_name(klass, "Instance");
                    if (!field)
                        field = p_class_get_field_from_name(klass, "instance");
                    if (!field)
                        continue;
                    p_field_static_get_value(field, &obj);
                    if (!obj)
                        continue;
                }
                void *exc = 0;
                p_runtime_invoke(method, obj, 0, &exc);
                g_tag_targets_tried = 1;
                break;
            }
        }
    }
}

/* ---- Long Arms ---- */
struct il2cpp_str {
    void *klass;
    void *monitor;
    s32 length;
    u16 chars[1];
};

static int str_has_lower(void *str, const char *needle)
{
    if (!str)
        return 0;
    struct il2cpp_str *s = (struct il2cpp_str *)str;
    int len = s->length;
    if (len <= 0 || len > 512)
        return 0;
    int nl = (int)slen(needle);
    if (nl == 0 || nl > len)
        return 0;
    for (int i = 0; i + nl <= len; i++) {
        int ok = 1;
        for (int j = 0; j < nl; j++) {
            u16 c = s->chars[i + j];
            if (c >= 'A' && c <= 'Z')
                c = (u16)(c + 32);
            if (c != (u16)needle[j]) {
                ok = 0;
                break;
            }
        }
        if (ok)
            return 1;
    }
    return 0;
}

struct arm_entry {
    void *tr;
    float bx, by, bz;
};
static struct arm_entry g_arm_cache[64];
static int g_arm_cache_n;
static void *g_arm_found[48];
static int g_arm_found_kind[48];
static int g_arm_found_n;
static int g_arm_found_has_arm;
static int g_arms_was_on;

static int arm_find_cache(void *tr)
{
    for (int i = 0; i < g_arm_cache_n; i++)
        if (g_arm_cache[i].tr == tr)
            return i;
    return -1;
}

static void arm_collect(void *tr, int depth)
{
    if (!tr || depth > 6 || g_arm_found_n >= 48)
        return;
    void *name_obj = invoke0(g_m_obj_get_name, tr);
    if (name_obj) {
        int is_arm = str_has_lower(name_obj, "arm") || str_has_lower(name_obj, "forearm");
        int is_hand = str_has_lower(name_obj, "hand");
        if (is_arm || is_hand) {
            g_arm_found[g_arm_found_n] = tr;
            g_arm_found_kind[g_arm_found_n] = is_arm ? 1 : 2;
            g_arm_found_n++;
            if (is_arm)
                g_arm_found_has_arm = 1;
        }
    }
    int cc = ret_to_int(invoke0(g_m_tr_child_count, tr), 0);
    if (cc > 128)
        cc = 128;
    for (int i = 0; i < cc && g_arm_found_n < 48; i++) {
        int arg = i;
        void *params[1] = { &arg };
        void *exc = 0;
        void *child = p_runtime_invoke(g_m_tr_get_child, tr, params, &exc);
        if (child)
            arm_collect(child, depth + 1);
    }
}

static void apply_long_arms(int enabled, float len)
{
    if (!g_il2cpp_ok || !g_m_go_find || !g_m_go_transform || !g_m_tr_get_lscale ||
        !g_m_tr_set_lscale || !g_m_tr_child_count || !g_m_tr_get_child ||
        !g_m_obj_get_name || !p_string_new)
        return;
    if (!enabled && !g_arms_was_on)
        return;
    const char *roots[9] = {
        "Player", "LocalPlayer", "Local Player", "GorillaPlayer", "VRRig",
        "LocalVRRig", "Player Rig", "PlayerRig", "Gorilla"
    };
    void *found_roots[9];
    int nr = 0;
    g_arm_found_n = 0;
    g_arm_found_has_arm = 0;
    for (int i = 0; i < 9; i++) {
        void *go = invoke_str(g_m_go_find, roots[i]);
        if (!go)
            continue;
        void *tr = invoke0(g_m_go_transform, go);
        if (!tr)
            continue;
        int dup = 0;
        for (int j = 0; j < nr; j++)
            if (found_roots[j] == tr)
                dup = 1;
        if (dup)
            continue;
        found_roots[nr++] = tr;
        arm_collect(tr, 0);
    }
    for (int i = 0; i < g_arm_found_n; i++) {
        if (g_arm_found_kind[i] == 2 && g_arm_found_has_arm)
            continue;
        void *tr = g_arm_found[i];
        int idx = arm_find_cache(tr);
        if (idx < 0) {
            struct v3 base;
            if (!ret_to_v3(invoke0(g_m_tr_get_lscale, tr), &base))
                continue;
            if (g_arm_cache_n >= 64)
                continue;
            idx = g_arm_cache_n++;
            g_arm_cache[idx].tr = tr;
            g_arm_cache[idx].bx = base.x;
            g_arm_cache[idx].by = base.y;
            g_arm_cache[idx].bz = base.z;
        }
        float f = enabled ? len : 1.0f;
        invoke_v3(g_m_tr_set_lscale, tr, g_arm_cache[idx].bx * f,
                  g_arm_cache[idx].by * f, g_arm_cache[idx].bz * f);
    }
    g_arms_was_on = enabled;
}

/* ---- Camera Mod ---- */
static void *g_cam_tr;
static struct v3 g_cam_base_pos;
static float g_cam_base_fov;
static int g_cam_cached;
static int g_cam_was_on;

static void camera_restore(void *tr, float x, float y, float z, float fov)
{
    if (tr)
        invoke_v3(g_m_tr_set_pos, tr, x, y, z);
}

static void apply_camera(int enabled)
{
    if (!g_il2cpp_ok || !g_m_cam_get_main || !g_m_cam_set_fov || !g_m_cam_transform ||
        !g_m_tr_get_pos || !g_m_tr_set_pos)
        return;
    if (!enabled && !g_cam_was_on)
        return;
    void *cam = invoke0(g_m_cam_get_main, 0);
    if (!cam)
        return;
    void *tr = invoke0(g_m_cam_transform, cam);
    if (!tr)
        return;
    if (enabled) {
        if (!g_cam_cached || g_cam_tr != tr) {
            struct v3 base;
            if (ret_to_v3(invoke0(g_m_tr_get_pos, tr), &base)) {
                g_cam_base_pos = base;
                void *fret = g_m_cam_get_fov ? invoke0(g_m_cam_get_fov, cam) : 0;
                if (fret) {
                    float *fp = ret_is_boxed(fret) ? (float *)((u8 *)fret + 16) : (float *)fret;
                    g_cam_base_fov = *fp;
                } else {
                    g_cam_base_fov = 90.0f;
                }
                g_cam_tr = tr;
                g_cam_cached = 1;
            }
        }
        if (g_cam_cached && g_cam_tr == tr) {
            invoke_v3(g_m_tr_set_pos, tr,
                      g_cam_base_pos.x + g_cfg.cam_x,
                      g_cam_base_pos.y + g_cfg.cam_y,
                      g_cam_base_pos.z + g_cfg.cam_z);
            invoke_f1_on(g_m_cam_set_fov, cam, g_cfg.cam_fov);
        }
    } else if (g_cam_cached && g_cam_tr == tr) {
        camera_restore(tr, g_cam_base_pos.x, g_cam_base_pos.y, g_cam_base_pos.z, g_cam_base_fov);
        invoke_f1_on(g_m_cam_set_fov, cam, g_cam_base_fov);
        g_cam_cached = 0;
        g_cam_tr = 0;
    }
    g_cam_was_on = enabled;
}

static void apply_mods(void)
{
    if (!g_il2cpp_ok)
        return;
    if (!g_m_time_scale) {
        g_m_time_scale = find_method_in_images("UnityEngine", "Time", "set_timeScale", 1);
        g_m_gravity = find_method_in_images("UnityEngine", "Physics", "set_gravity", 1);
        g_m_target_fps = find_method_in_images("UnityEngine", "Application", "set_targetFrameRate", 1);
        g_m_vsync = find_method_in_images("UnityEngine", "QualitySettings", "set_vSyncCount", 1);
        g_m_cam_get_main = find_method_in_images("UnityEngine", "Camera", "get_main", 0);
        g_m_cam_set_fov = find_method_in_images("UnityEngine", "Camera", "set_fieldOfView", 1);
        g_m_cam_get_fov = find_method_in_images("UnityEngine", "Camera", "get_fieldOfView", 0);
        g_m_cam_transform = find_method_in_images("UnityEngine", "Component", "get_transform", 0);
        g_m_go_transform = find_method_in_images("UnityEngine", "GameObject", "get_transform", 0);
        g_m_tr_get_pos = find_method_in_images("UnityEngine", "Transform", "get_position", 0);
        g_m_tr_set_pos = find_method_in_images("UnityEngine", "Transform", "set_position", 1);
        g_m_tr_get_lscale = find_method_in_images("UnityEngine", "Transform", "get_localScale", 0);
        g_m_tr_set_lscale = find_method_in_images("UnityEngine", "Transform", "set_localScale", 1);
        g_m_tr_child_count = find_method_in_images("UnityEngine", "Transform", "get_childCount", 0);
        g_m_tr_get_child = find_method_in_images("UnityEngine", "Transform", "GetChild", 1);
        g_m_obj_get_name = find_method_in_images("UnityEngine", "Object", "get_name", 0);
        g_m_go_find = find_method_in_images("UnityEngine", "GameObject", "Find", 1);
    }
    int changed = (g_cfg.speed_on != g_last_cfg.speed_on) || (g_cfg.freeze != g_last_cfg.freeze) ||
                  (g_cfg.speed != g_last_cfg.speed) || (g_cfg.grav_on != g_last_cfg.grav_on) ||
                  (g_cfg.grav != g_last_cfg.grav) || (g_cfg.fps != g_last_cfg.fps) ||
                  (g_cfg.tag != g_last_cfg.tag) || (g_cfg.arms != g_last_cfg.arms) ||
                  (g_cfg.arm_len != g_last_cfg.arm_len) || (g_cfg.cam_on != g_last_cfg.cam_on) ||
                  (g_cfg.cam_x != g_last_cfg.cam_x) || (g_cfg.cam_y != g_last_cfg.cam_y) ||
                  (g_cfg.cam_z != g_last_cfg.cam_z) || (g_cfg.cam_fov != g_last_cfg.cam_fov);
    int periodic = (g_frame % 120) == 0;
    if (changed || periodic) {
        float ts = g_cfg.freeze ? 0.0f : (g_cfg.speed_on ? g_cfg.speed : 1.0f);
        invoke_f1(g_m_time_scale, ts);
        if (g_cfg.grav_on)
            invoke_gravity(-9.81f * g_cfg.grav);
        else
            invoke_gravity(-9.81f);
        if (g_cfg.fps) {
            invoke_i1(g_m_vsync, 0);
            invoke_i1(g_m_target_fps, -1);
        } else {
            invoke_i1(g_m_vsync, 1);
            invoke_i1(g_m_target_fps, 60);
        }
        apply_long_arms(g_cfg.arms, g_cfg.arm_len);
        apply_camera(g_cfg.cam_on);
    }
    if (g_cfg.tag && !g_last_cfg.tag) {
        g_tag_targets_tried = 0;
        try_tag_all();
    }
    g_last_cfg = g_cfg;
}

/* ---- input ---- */
static void read_input(void)
{
    struct input_state st;
    int fd = open(g_input_path, O_RDONLY);
    if (fd >= 0) {
        int n = (int)read(fd, &st, sizeof(st));
        close(fd);
        if (n == (int)sizeof(st)) {
            int ax = st.x;
            int ay = st.y;
            int dirx = ax > 650 ? 1 : (ax < -650 ? -1 : 0);
            int diry = ay > 650 ? 1 : (ay < -650 ? -1 : 0);
            if (g_nav_cool > 0)
                g_nav_cool--;
            if (g_nav_cool == 0) {
                if (diry != 0) {
                    g_sel = (g_sel + (diry > 0 ? 1 : 6)) % 7;
                    g_nav_cool = 10;
                } else if (dirx != 0) {
                    if (g_sel == 0) {
                        g_cfg.speed += dirx > 0 ? 0.25f : -0.25f;
                        if (g_cfg.speed < 1.0f) g_cfg.speed = 1.0f;
                        if (g_cfg.speed > 5.0f) g_cfg.speed = 5.0f;
                    } else if (g_sel == 1) {
                        g_cfg.grav += dirx > 0 ? 0.1f : -0.1f;
                        if (g_cfg.grav < 0.0f) g_cfg.grav = 0.0f;
                        if (g_cfg.grav > 1.0f) g_cfg.grav = 1.0f;
                    } else if (g_sel == 2) {
                        g_cfg.freeze = !g_cfg.freeze;
                    } else if (g_sel == 3) {
                        g_cfg.fps = !g_cfg.fps;
                    } else if (g_sel == 4) {
                        g_cfg.tag = !g_cfg.tag;
                    } else if (g_sel == 5) {
                        g_cfg.arm_len += dirx > 0 ? 0.25f : -0.25f;
                        if (g_cfg.arm_len < 1.0f) g_cfg.arm_len = 1.0f;
                        if (g_cfg.arm_len > 5.0f) g_cfg.arm_len = 5.0f;
                    } else {
                        g_cfg.cam_fov += dirx > 0 ? 5.0f : -5.0f;
                        if (g_cfg.cam_fov < 30.0f) g_cfg.cam_fov = 30.0f;
                        if (g_cfg.cam_fov > 130.0f) g_cfg.cam_fov = 130.0f;
                    }
                    g_nav_cool = 10;
                    save_cfg();
                }
            }
            /* Button edges */
            int a_pressed = st.a && !g_prev_a;
            int b_pressed = st.b && !g_prev_b;
            g_prev_a = st.a;
            g_prev_b = st.b;
            if (a_pressed) {
                if (g_sel == 0) g_cfg.speed_on = !g_cfg.speed_on;
                else if (g_sel == 1) g_cfg.grav_on = !g_cfg.grav_on;
                else if (g_sel == 2) g_cfg.freeze = !g_cfg.freeze;
                else if (g_sel == 3) g_cfg.fps = !g_cfg.fps;
                else if (g_sel == 4) g_cfg.tag = !g_cfg.tag;
                else if (g_sel == 5) g_cfg.arms = !g_cfg.arms;
                else g_cfg.cam_on = !g_cfg.cam_on;
                save_cfg();
            }
            if (b_pressed)
                g_menu_open = !g_menu_open;
        }
    }
}

/* ---- eglSwapBuffers hook via GOT patching ---- */
typedef unsigned int EGLBoolean;
typedef void *EGLDisplay;
typedef void *EGLSurface;
typedef EGLBoolean (*PFN_eglSwapBuffers)(EGLDisplay, EGLSurface);

static PFN_eglSwapBuffers g_real_swap;

static EGLBoolean dbroot_swap(EGLDisplay dpy, EGLSurface surf)
{
    if (!g_real_swap) {
        void *egl = dlopen("libEGL.so", RTLD_LAZY);
        if (egl) {
            void *p = dlsym(egl, "eglSwapBuffers");
            if (p && p != (void *)&dbroot_swap)
                g_real_swap = (PFN_eglSwapBuffers)p;
        }
    }
    if (!g_real_swap)
        return 0;

    g_frame++;
    try_load_il2cpp();
    if (g_frame == 1 || (g_frame % 30) == 0)
        load_cfg();
    read_input();

    if (g_menu_open) {
        init_gl();
        if (g_gl_ok) {
            GLint vp[4] = {0, 0, 0, 0};
            p_glGetIntegerv(GL_VIEWPORT, vp);
            if (vp[2] > 0 && vp[3] > 0)
                render_menu(vp[2], vp[3]);
        }
    }
    apply_mods();
    return g_real_swap(dpy, surf);
}

/* ELF64 structs for GOT patching */
struct elf64_phdr {
    u32 p_type;
    u32 p_flags;
    u64 p_offset;
    u64 p_vaddr;
    u64 p_paddr;
    u64 p_filesz;
    u64 p_memsz;
    u64 p_align;
};
struct elf64_dyn {
    s64 d_tag;
    union { u64 d_val; u64 d_ptr; } d_un;
};
struct elf64_rela {
    u64 r_offset;
    u64 r_info;
    s64 r_addend;
};
struct elf64_sym {
    u32 st_name;
    u8 st_info;
    u8 st_other;
    u16 st_shndx;
    u64 st_value;
    u64 st_size;
};
struct dl_phdr_info_min {
    u64 dlpi_addr;
    const char *dlpi_name;
    const struct elf64_phdr *dlpi_phdr;
    u16 dlpi_phnum;
    /* remaining fields not needed */
};

#define PT_DYNAMIC 2
#define DT_NULL 0
#define DT_PLTRELSZ 2
#define DT_STRTAB 5
#define DT_SYMTAB 6
#define DT_RELA 7
#define DT_RELASZ 8
#define DT_RELAENT 9
#define DT_JMPREL 23
#define R_AARCH64_GLOB_DAT 1025
#define R_AARCH64_JUMP_SLOT 1026

static u64 g_hook_addr;

static void patch_rela_table(u64 base, struct elf64_sym *symtab, const char *strtab,
                             struct elf64_rela *rela, u64 bytes)
{
    if (!symtab || !strtab || !rela)
        return;
    u64 count = bytes / sizeof(struct elf64_rela);
    if (count > 200000)
        return;
    for (u64 i = 0; i < count; i++) {
        u64 info = rela[i].r_info;
        u32 type = (u32)(info & 0xffffffffULL);
        u32 symidx = (u32)(info >> 32);
        if (type != R_AARCH64_JUMP_SLOT && type != R_AARCH64_GLOB_DAT)
            continue;
        if (symidx == 0)
            continue;
        const char *name = strtab + symtab[symidx].st_name;
        if (scmp(name, "eglSwapBuffers") != 0)
            continue;
        u64 slot_addr = base + rela[i].r_offset;
        u64 page = slot_addr & ~4095ULL;
        mprotect((void *)page, 4096, PROT_READ | PROT_WRITE);
        *(volatile u64 *)slot_addr = g_hook_addr;
    }
}

static int patch_object(struct dl_phdr_info_min *info, size_t size, void *data)
{
    (void)size;
    (void)data;
    u64 base = info->dlpi_addr;
    const struct elf64_phdr *ph = info->dlpi_phdr;
    const struct elf64_dyn *dyn = 0;
    for (int i = 0; i < info->dlpi_phnum; i++) {
        if (ph[i].p_type == PT_DYNAMIC) {
            dyn = (const struct elf64_dyn *)(base + ph[i].p_vaddr);
            break;
        }
    }
    if (!dyn)
        return 0;
    u64 strtab = 0, symtab = 0, jmprel = 0, pltrelsz = 0, rela = 0, relasz = 0;
    for (; dyn->d_tag != DT_NULL; dyn++) {
        switch (dyn->d_tag) {
        case DT_STRTAB: strtab = dyn->d_un.d_ptr; break;
        case DT_SYMTAB: symtab = dyn->d_un.d_ptr; break;
        case DT_JMPREL: jmprel = dyn->d_un.d_ptr; break;
        case DT_PLTRELSZ: pltrelsz = dyn->d_un.d_val; break;
        case DT_RELA: rela = dyn->d_un.d_ptr; break;
        case DT_RELASZ: relasz = dyn->d_un.d_val; break;
        default: break;
        }
    }
    if (strtab && strtab < base) strtab += base;
    if (symtab && symtab < base) symtab += base;
    if (jmprel && jmprel < base) jmprel += base;
    if (rela && rela < base) rela += base;
    if (jmprel && pltrelsz)
        patch_rela_table(base, (struct elf64_sym *)symtab, (const char *)strtab,
                         (struct elf64_rela *)jmprel, pltrelsz);
    if (rela && relasz)
        patch_rela_table(base, (struct elf64_sym *)symtab, (const char *)strtab,
                         (struct elf64_rela *)rela, relasz);
    return 0;
}

static void install_hook(void)
{
    void *egl = dlopen("libEGL.so", RTLD_LAZY);
    if (egl) {
        void *p = dlsym(egl, "eglSwapBuffers");
        if (p && p != (void *)&dbroot_swap)
            g_real_swap = (PFN_eglSwapBuffers)p;
    }
    g_hook_addr = (u64)&dbroot_swap;
    dl_iterate_phdr(patch_object, 0);
}

__attribute__((constructor)) static void dbroot_menu_ctor(void)
{
    init_paths();
    load_cfg();
    install_hook();
}
