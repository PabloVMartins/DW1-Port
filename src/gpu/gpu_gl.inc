/* Drawing of the high-resolution image on the graphics card (OpenGL 3.3).
 *
 * Included in gpu.c. The original VRAM (1024x512, 16 bits) is still drawn on the
 * CPU -- the textures and palettes come from it, exactly as on the PS1 -- and
 * goes to the card as an integer texture. The high-resolution commands (HCmd
 * queue) become triangles drawn into a card framebuffer:
 *   - fb_main: the whole VRAM at scale S (drawn textures, screens outside the 0..320 area);
 *   - fb_wide: the game screen area (x 0..320, y 0..480) with the widescreen margins.
 * Colours are RGBA8 with the PS1's 5 bits (value/31) and the mask bit in alpha.
 * PS1 semi-transparency uses "dual source blending": output 1 says how much of the background
 * stays, per pixel (opaque texels do not blend). Mode 2 (background - foreground) is drawn in
 * two passes (opaque texels, then the semi-transparent ones).
 * The final image is shown straight from the framebuffer (without going back to the CPU). */

#include <stddef.h>
#ifndef GL_COLOR_BUFFER_BIT
typedef unsigned int GLenum, GLuint, GLbitfield;
typedef int GLint, GLsizei;
typedef float GLfloat;
typedef unsigned char GLboolean;
typedef char GLchar;
typedef intptr_t GLintptr;
typedef intptr_t GLsizeiptr;
#define GL_COLOR_BUFFER_BIT 0x4000
#define GL_DEPTH_BUFFER_BIT 0x0100
#define GL_DEPTH_COMPONENT 0x1902
#define GL_DEPTH_COMPONENT24 0x81A6
#define GL_DEPTH_ATTACHMENT 0x8D00
#define GL_UNSIGNED_INT 0x1405
#define GL_GEQUAL 0x0206
#define GL_ALWAYS 0x0207
#define GL_TRIANGLES 4
#define GL_TEXTURE_2D 0x0DE1
#define GL_TEXTURE0 0x84C0
#define GL_TEXTURE_MIN_FILTER 0x2801
#define GL_TEXTURE_MAG_FILTER 0x2800
#define GL_TEXTURE_WRAP_S 0x2802
#define GL_TEXTURE_WRAP_T 0x2803
#define GL_NEAREST 0x2600
#define GL_LINEAR 0x2601
#define GL_CLAMP_TO_EDGE 0x812F
#define GL_R16UI 0x8234
#define GL_R8UI 0x8232
#define GL_RED_INTEGER 0x8D94
#define GL_UNSIGNED_SHORT 0x1403
#define GL_UNSIGNED_BYTE 0x1401
#define GL_RGBA 0x1908
#define GL_RGBA8 0x8058
#define GL_FLOAT 0x1406
#define GL_INT 0x1404
#define GL_FRAMEBUFFER 0x8D40
#define GL_READ_FRAMEBUFFER 0x8CA8
#define GL_DRAW_FRAMEBUFFER 0x8CA9
#define GL_COLOR_ATTACHMENT0 0x8CE0
#define GL_FRAMEBUFFER_COMPLETE 0x8CD5
#define GL_SCISSOR_TEST 0x0C11
#define GL_BLEND 0x0BE2
#define GL_ONE 1
#define GL_ZERO 0
#define GL_SRC1_COLOR 0x88F9
#define GL_FUNC_ADD 0x8006
#define GL_FUNC_REVERSE_SUBTRACT 0x800B
#define GL_ARRAY_BUFFER 0x8892
#define GL_STREAM_DRAW 0x88E0
#define GL_VERTEX_SHADER 0x8B31
#define GL_FRAGMENT_SHADER 0x8B30
#define GL_COMPILE_STATUS 0x8B81
#define GL_LINK_STATUS 0x8B82
#define GL_UNPACK_ALIGNMENT 0x0CF5
#define GL_PACK_ALIGNMENT 0x0D05
#define GL_UNPACK_ROW_LENGTH 0x0CF2
#define GL_UNPACK_SKIP_ROWS 0x0CF3
#define GL_UNPACK_SKIP_PIXELS 0x0CF4
#define GL_DEPTH_TEST 0x0B71
#define GL_CULL_FACE 0x0B44
#define GL_DITHER 0x0BD0
#endif

/* on 32-bit Windows the OpenGL functions use the __stdcall convention (APIENTRY) */
#ifdef _WIN32
#define GLAPI_CC __stdcall
#else
#define GLAPI_CC
#endif
#define GLF(ret, name, args) static ret (GLAPI_CC *p_##name) args;
#define GL_FUNCS \
    GLF(void, glGenTextures, (GLsizei, GLuint *)) \
    GLF(void, glDeleteTextures, (GLsizei, const GLuint *)) \
    GLF(void, glDeleteFramebuffers, (GLsizei, const GLuint *)) \
    GLF(void, glBindTexture, (GLenum, GLuint)) \
    GLF(void, glTexImage2D, (GLenum, GLint, GLint, GLsizei, GLsizei, GLint, GLenum, GLenum, const void *)) \
    GLF(void, glTexSubImage2D, (GLenum, GLint, GLint, GLint, GLsizei, GLsizei, GLenum, GLenum, const void *)) \
    GLF(void, glTexParameteri, (GLenum, GLenum, GLint)) \
    GLF(void, glPixelStorei, (GLenum, GLint)) \
    GLF(void, glActiveTexture, (GLenum)) \
    GLF(void, glGenFramebuffers, (GLsizei, GLuint *)) \
    GLF(void, glBindFramebuffer, (GLenum, GLuint)) \
    GLF(void, glFramebufferTexture2D, (GLenum, GLenum, GLenum, GLuint, GLint)) \
    GLF(GLenum, glCheckFramebufferStatus, (GLenum)) \
    GLF(void, glBlitFramebuffer, (GLint, GLint, GLint, GLint, GLint, GLint, GLint, GLint, GLbitfield, GLenum)) \
    GLF(void, glViewport, (GLint, GLint, GLsizei, GLsizei)) \
    GLF(void, glScissor, (GLint, GLint, GLsizei, GLsizei)) \
    GLF(void, glEnable, (GLenum)) \
    GLF(void, glDisable, (GLenum)) \
    GLF(void, glBlendFuncSeparate, (GLenum, GLenum, GLenum, GLenum)) \
    GLF(void, glBlendEquation, (GLenum)) \
    GLF(void, glBlendEquationSeparate, (GLenum, GLenum)) \
    GLF(void, glClearColor, (GLfloat, GLfloat, GLfloat, GLfloat)) \
    GLF(void, glClear, (GLbitfield)) \
    GLF(void, glDepthFunc, (GLenum)) \
    GLF(void, glDepthMask, (GLboolean)) \
    GLF(void, glClearDepth, (double)) \
    GLF(GLuint, glCreateShader, (GLenum)) \
    GLF(void, glShaderSource, (GLuint, GLsizei, const GLchar *const *, const GLint *)) \
    GLF(void, glCompileShader, (GLuint)) \
    GLF(void, glGetShaderiv, (GLuint, GLenum, GLint *)) \
    GLF(void, glGetShaderInfoLog, (GLuint, GLsizei, GLsizei *, GLchar *)) \
    GLF(GLuint, glCreateProgram, (void)) \
    GLF(void, glAttachShader, (GLuint, GLuint)) \
    GLF(void, glBindFragDataLocationIndexed, (GLuint, GLuint, GLuint, const GLchar *)) \
    GLF(void, glBindAttribLocation, (GLuint, GLuint, const GLchar *)) \
    GLF(void, glLinkProgram, (GLuint)) \
    GLF(void, glGetProgramiv, (GLuint, GLenum, GLint *)) \
    GLF(void, glGetProgramInfoLog, (GLuint, GLsizei, GLsizei *, GLchar *)) \
    GLF(void, glUseProgram, (GLuint)) \
    GLF(GLint, glGetUniformLocation, (GLuint, const GLchar *)) \
    GLF(void, glUniform1i, (GLint, GLint)) \
    GLF(void, glUniform2f, (GLint, GLfloat, GLfloat)) \
    GLF(void, glUniform4f, (GLint, GLfloat, GLfloat, GLfloat, GLfloat)) \
    GLF(void, glGenVertexArrays, (GLsizei, GLuint *)) \
    GLF(void, glBindVertexArray, (GLuint)) \
    GLF(void, glGenBuffers, (GLsizei, GLuint *)) \
    GLF(void, glBindBuffer, (GLenum, GLuint)) \
    GLF(void, glBufferData, (GLenum, GLsizeiptr, const void *, GLenum)) \
    GLF(void, glVertexAttribPointer, (GLuint, GLint, GLenum, GLboolean, GLsizei, const void *)) \
    GLF(void, glVertexAttribIPointer, (GLuint, GLint, GLenum, GLsizei, const void *)) \
    GLF(void, glEnableVertexAttribArray, (GLuint)) \
    GLF(void, glDrawArrays, (GLenum, GLint, GLsizei)) \
    GLF(void, glReadPixels, (GLint, GLint, GLsizei, GLsizei, GLenum, GLenum, void *)) \
    GLF(GLenum, glGetError, (void)) \
    GLF(void, glFinish, (void)) \
    GLF(const unsigned char *, glGetString, (GLenum))
GL_FUNCS
#undef GLF

int ggl_on;                 /* drawing on the graphics card active */
static int ggl_ready;       /* contexto pronto (funcoes carregadas) */
static int ggl_S, ggl_M;
static GLuint ggl_tex_vram, ggl_tex_atlas, ggl_tex_main, ggl_tex_wide, ggl_fb_main, ggl_fb_wide;
static GLuint ggl_pvao, ggl_prog, ggl_vao, ggl_vbo, ggl_pprog, ggl_ptex;
static GLint ggl_u_size, ggl_u_pass, ggl_u_abr, ggl_u_chk, ggl_pu_rect;
static GLuint ggl_z_main, ggl_z_wide;     /* depth of the models */
static GLuint ggl_tex_smain, ggl_tex_swide, ggl_fb_smain, ggl_fb_swide;   /* copies for the mask test */
static int ggl_dx0 = 1 << 30, ggl_dy0 = 1 << 30, ggl_dx1 = -1, ggl_dy1 = -1;   /* original VRAM changed */
static int ggl_ptex_w, ggl_ptex_h;
static GLuint b_fb = (GLuint)-1;   /* target of the current batch */

typedef struct {
    float x, y, u, v, r, g, b;
    int32_t cl[4];          /* clutx, cluty, tpx (or tile), tpy */
    int32_t fl[2];          /* flags, texture window */
    float uvc[4];           /* u/v limits of the polygon */
    float z;                /* depth (see HZ_NEAR); 0 = not a model */
} GV;
static GV *gv;
static int gv_n, gv_cap;

enum { GF_TEX = 1, GF_RAW = 2, GF_SEMI = 4, GF_SETM = 32, GF_RAM = 64, GF_BLACK = 128, GF_COPY = 256 };

static const char *ggl_vs =
    "#version 330 core\n"
    "layout(location=0) in vec2 aPos; layout(location=1) in vec2 aUV; layout(location=2) in vec3 aCol;\n"
    "layout(location=3) in ivec4 aCl; layout(location=4) in ivec2 aFl; layout(location=5) in vec4 aUVc; layout(location=6) in float aZ;\n"
    "uniform vec2 uSize;\n"
    "noperspective out vec2 vUV; noperspective out vec3 vCol;\n"
    "flat out ivec4 vCl; flat out ivec2 vFl; flat out vec4 vUVc;\n"
    "void main(){ vUV=aUV; vCol=aCol; vCl=aCl; vFl=aFl; vUVc=aUVc;\n"
    "  gl_Position=vec4((aPos+0.5)/uSize*2.0-1.0,aZ*2.0-1.0,1.0); }\n";

static const char *ggl_fs =
    "#version 330 core\n"
    "noperspective in vec2 vUV; noperspective in vec3 vCol;\n"
    "flat in ivec4 vCl; flat in ivec2 vFl; flat in vec4 vUVc;\n"
    "uniform usampler2D uVram; uniform usampler2D uAtlas; uniform int uPass; uniform int uAbr; uniform int uChk; uniform sampler2D uDst;\n"
    "layout(location=0,index=0) out vec4 oCol; layout(location=0,index=1) out vec4 oFac;\n"
    "uint vr(int x,int y){ return texelFetch(uVram, ivec2(x&1023,y&511),0).r; }\n"
    "void main(){\n"
    "  if(uChk!=0 && texelFetch(uDst, ivec2(gl_FragCoord.xy),0).a>0.5) discard;\n"
    "  int f=vFl.x; uint texel=0u; bool tex=(f&1)!=0;\n"
    "  if((f&256)!=0){ ivec2 p=ivec2(floor(vUV+1e-3)); texel=vr(p.x,p.y);\n"
    "    oCol=vec4(vec3(float(texel&31u),float((texel>>5)&31u),float((texel>>10)&31u))/31.0,float(texel>>15)); oFac=vec4(0.0); return; }\n"
    "  if((f&128)!=0){ oCol=vec4(0.0,0.0,0.0,1.0); oFac=vec4(0.0); return; }\n"
    "  if((f&64)!=0){ ivec2 p=ivec2(floor(vUV+1e-3)); uint idx=texelFetch(uAtlas, ivec2(p.x&127, vCl.z*128+(p.y&127)),0).r;\n"
    "    texel=vr(vCl.x+int(idx),vCl.y); if(texel==0u) discard; tex=true; }\n"
    "  else if(tex){\n"
    "    float fu=vUV.x<vUVc.x?vUVc.x:(vUV.x>vUVc.y?vUVc.y:vUV.x+1e-3);\n"
    "    float fv=vUV.y<vUVc.z?vUVc.z:(vUV.y>vUVc.w?vUVc.w:vUV.y+1e-3);\n"
    "    int u=int(floor(fu))&255, v=int(floor(fv))&255; int tw=vFl.y;\n"
    "    int mx=(tw&31)*8, my=((tw>>5)&31)*8, ox=((tw>>10)&31)*8, oy=((tw>>15)&31)*8;\n"
    "    u=(u&~mx)|(ox&mx); v=(v&~my)|(oy&my);\n"
    "    int d=(f>>3)&3;\n"
    "    if(d==0){ uint w=vr(vCl.z+(u>>2),vCl.w+v); texel=vr(vCl.x+int((w>>uint((u&3)*4))&15u),vCl.y); }\n"
    "    else if(d==1){ uint w=vr(vCl.z+(u>>1),vCl.w+v); texel=vr(vCl.x+int((w>>uint((u&1)*8))&255u),vCl.y); }\n"
    "    else texel=vr(vCl.z+u,vCl.w+v);\n"
    "    if(texel==0u) discard; }\n"
    "  ivec3 c=ivec3(vCol+1e-4); ivec3 o; int stp=0;\n"
    "  if(tex){ o=ivec3(int(texel&31u),int((texel>>5)&31u),int((texel>>10)&31u)); stp=int(texel>>15);\n"
    "    if((f&2)==0) o=min(ivec3(31),(o*c)>>7); }\n"
    "  else o=c>>3;\n"
    "  bool bl=(f&4)!=0 && (!tex || stp!=0);\n"
    "  if(uPass==1 && bl) discard; if(uPass==2 && !bl) discard;\n"
    "  vec3 col=vec3(o)/31.0; float a=float(stp|((f&32)!=0?1:0));\n"
    "  if(!bl){ oCol=vec4(col,a); oFac=vec4(0.0); return; }\n"
    "  if(uAbr==0){ oCol=vec4(col*0.5,a); oFac=vec4(0.5); }\n"
    "  else if(uAbr==3){ oCol=vec4(floor(vec3(o)/4.0)/31.0,a); oFac=vec4(1.0); }\n"
    "  else { oCol=vec4(col,a); oFac=vec4(1.0); }\n"
    "}\n";

static const char *ggl_pvs =
    "#version 330 core\n"
    "uniform vec4 uRect; out vec2 vT;\n"
    "void main(){ vec2 p=vec2(float(gl_VertexID&1),float(gl_VertexID>>1)); vT=p;\n"
    "  gl_Position=vec4(uRect.xy+p*uRect.zw,0.0,1.0); }\n";
static const char *ggl_pfs =
    "#version 330 core\n"
    "in vec2 vT; uniform sampler2D uTex; uniform vec4 uSrc; out vec4 o;\n"
    "void main(){ o=vec4(texture(uTex, uSrc.xy+vT*uSrc.zw).rgb,1.0); }\n";

static GLuint ggl_shader(GLenum type, const char *src)
{
    GLuint s = p_glCreateShader(type);
    GLint ok = 0;
    p_glShaderSource(s, 1, &src, NULL);
    p_glCompileShader(s);
    p_glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) { char log[2048]; p_glGetShaderInfoLog(s, sizeof log, NULL, log); fprintf(stderr, "[gl] shader: %s\n", log); return 0; }
    return s;
}

static GLuint ggl_program(const char *vs, const char *fs, int dual)
{
    GLuint p = p_glCreateProgram(), a = ggl_shader(GL_VERTEX_SHADER, vs), b = ggl_shader(GL_FRAGMENT_SHADER, fs);
    GLint ok = 0;
    if (!a || !b) return 0;
    p_glAttachShader(p, a); p_glAttachShader(p, b);
    (void)dual;
    p_glLinkProgram(p);
    p_glGetProgramiv(p, GL_LINK_STATUS, &ok);
    if (!ok) { char log[2048]; p_glGetProgramInfoLog(p, sizeof log, NULL, log); fprintf(stderr, "[gl] programa: %s\n", log); return 0; }
    return p;
}

/* loads the OpenGL functions (getproc: SDL_GL_GetProcAddress, OSMesaGetProcAddress...) */
int ggl_load(void *(*getproc)(const char *))
{
#define GLF(ret, name, args) p_##name = (ret (GLAPI_CC *) args)getproc(#name); if (!p_##name) { fprintf(stderr, "[gl] missing %s\n", #name); return 1; }
    fprintf(stderr, "[gl] loading functions\n");
    GL_FUNCS
#undef GLF
    fprintf(stderr, "[gl] %s | %s | %s\n", (const char *)p_glGetString(0x1F00), (const char *)p_glGetString(0x1F01),
            (const char *)p_glGetString(0x1F02));
    ggl_prog = ggl_program(ggl_vs, ggl_fs, 1);
    ggl_pprog = ggl_program(ggl_pvs, ggl_pfs, 0);
    fprintf(stderr, "[gl] shaders %s\n", ggl_prog && ggl_pprog ? "ok" : "with errors");
    if (!ggl_prog || !ggl_pprog) return 1;
    ggl_u_size = p_glGetUniformLocation(ggl_prog, "uSize");
    ggl_u_pass = p_glGetUniformLocation(ggl_prog, "uPass");
    ggl_u_abr = p_glGetUniformLocation(ggl_prog, "uAbr");
    ggl_u_chk = p_glGetUniformLocation(ggl_prog, "uChk");
    ggl_pu_rect = p_glGetUniformLocation(ggl_pprog, "uRect");
    p_glUseProgram(ggl_prog);
    p_glUniform1i(p_glGetUniformLocation(ggl_prog, "uVram"), 0);
    p_glUniform1i(p_glGetUniformLocation(ggl_prog, "uAtlas"), 1);
    p_glUniform1i(p_glGetUniformLocation(ggl_prog, "uDst"), 3);
    p_glUseProgram(ggl_pprog);
    p_glUniform1i(p_glGetUniformLocation(ggl_pprog, "uTex"), 2);
    p_glGenVertexArrays(1, &ggl_pvao);
    p_glGenVertexArrays(1, &ggl_vao);
    p_glBindVertexArray(ggl_vao);
    p_glGenBuffers(1, &ggl_vbo);
    p_glBindBuffer(GL_ARRAY_BUFFER, ggl_vbo);
    p_glVertexAttribPointer(0, 2, GL_FLOAT, 0, sizeof(GV), (void *)offsetof(GV, x));
    p_glVertexAttribPointer(1, 2, GL_FLOAT, 0, sizeof(GV), (void *)offsetof(GV, u));
    p_glVertexAttribPointer(2, 3, GL_FLOAT, 0, sizeof(GV), (void *)offsetof(GV, r));
    p_glVertexAttribIPointer(3, 4, GL_INT, sizeof(GV), (void *)offsetof(GV, cl));
    p_glVertexAttribIPointer(4, 2, GL_INT, sizeof(GV), (void *)offsetof(GV, fl));
    p_glVertexAttribPointer(5, 4, GL_FLOAT, 0, sizeof(GV), (void *)offsetof(GV, uvc));
    p_glVertexAttribPointer(6, 1, GL_FLOAT, 0, sizeof(GV), (void *)offsetof(GV, z));
    p_glClearDepth(0.0);
    { int i; for (i = 0; i < 7; i++) p_glEnableVertexAttribArray((GLuint)i); }
    p_glDisable(GL_DEPTH_TEST); p_glDisable(GL_CULL_FACE); p_glDisable(GL_DITHER);
    p_glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    p_glPixelStorei(GL_PACK_ALIGNMENT, 1);
    ggl_ready = 1;
    return 0;
}

static GLuint ggl_newtex(int w, int h, GLint ifmt, GLenum fmt, GLenum type, GLint filter)
{
    GLuint t;
    p_glGenTextures(1, &t);
    p_glBindTexture(GL_TEXTURE_2D, t);
    p_glTexImage2D(GL_TEXTURE_2D, 0, ifmt, w, h, 0, fmt, type, NULL);
    p_glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filter);
    p_glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, filter);
    p_glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    p_glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    return t;
}

/* depth attached to a framebuffer that is bound */
static GLuint ggl_newdepth(GLuint fb, int w, int h)
{
    GLuint t = ggl_newtex(w, h, GL_DEPTH_COMPONENT24, GL_DEPTH_COMPONENT, GL_UNSIGNED_INT, GL_NEAREST);
    p_glBindFramebuffer(GL_FRAMEBUFFER, fb);
    p_glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, t, 0);
    if (p_glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) fprintf(stderr, "[gl] framebuffer without depth\n");
    p_glClear(GL_DEPTH_BUFFER_BIT);
    return t;
}

static GLuint ggl_newfb(GLuint tex)
{
    GLuint f;
    p_glGenFramebuffers(1, &f);
    p_glBindFramebuffer(GL_FRAMEBUFFER, f);
    p_glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex, 0);
    if (p_glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) fprintf(stderr, "[gl] framebuffer incompleto\n");
    p_glClearColor(0, 0, 0, 0);
    p_glClear(GL_COLOR_BUFFER_BIT);
    return f;
}

/* framebuffers for scale S and margin M (called by gpu_set_scale) */
static void ggl_drop(void)      /* before a change of scale or margin with the game open */
{
    GLuint t[4] = { ggl_tex_main, ggl_tex_smain, ggl_tex_wide, ggl_tex_swide };
    GLuint f[4] = { ggl_fb_main, ggl_fb_smain, ggl_fb_wide, ggl_fb_swide };
    ggl_on = 0;
    if (!ggl_ready || !ggl_tex_main) return;
    p_glBindFramebuffer(GL_FRAMEBUFFER, 0);
    p_glDeleteFramebuffers(4, f); p_glDeleteTextures(4, t);
    p_glDeleteTextures(1, &ggl_z_main); p_glDeleteTextures(1, &ggl_z_wide);
    ggl_z_main = ggl_z_wide = 0;
    ggl_tex_main = ggl_tex_smain = ggl_tex_wide = ggl_tex_swide = 0;
    ggl_fb_main = ggl_fb_smain = ggl_fb_wide = ggl_fb_swide = 0;
    b_fb = (GLuint)-1;
}

static void ggl_setup(int S, int M)
{
    ggl_S = S; ggl_M = M;
    if (!ggl_tex_vram) {
        ggl_tex_vram = ggl_newtex(GPU_VRAM_W, GPU_VRAM_H, GL_R16UI, GL_RED_INTEGER, GL_UNSIGNED_SHORT, GL_NEAREST);
        ggl_tex_atlas = ggl_newtex(128, 128 * 64, GL_R8UI, GL_RED_INTEGER, GL_UNSIGNED_BYTE, GL_NEAREST);
    }
    if (!ggl_tex_main) {
        ggl_tex_main = ggl_newtex(GPU_VRAM_W * S, GPU_VRAM_H * S, GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE, GL_NEAREST);
        ggl_fb_main = ggl_newfb(ggl_tex_main);
        ggl_z_main = ggl_newdepth(ggl_fb_main, GPU_VRAM_W * S, GPU_VRAM_H * S);
        ggl_tex_smain = ggl_newtex(GPU_VRAM_W * S, GPU_VRAM_H * S, GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE, GL_NEAREST);
        ggl_fb_smain = ggl_newfb(ggl_tex_smain);
        if (M > 0) {
            ggl_tex_wide = ggl_newtex((WS_W + 2 * M) * S, WS_H * S, GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE, GL_NEAREST);
            ggl_fb_wide = ggl_newfb(ggl_tex_wide);
            ggl_z_wide = ggl_newdepth(ggl_fb_wide, (WS_W + 2 * M) * S, WS_H * S);
            ggl_tex_swide = ggl_newtex((WS_W + 2 * M) * S, WS_H * S, GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE, GL_NEAREST);
            ggl_fb_swide = ggl_newfb(ggl_tex_swide);
        }
    }
    ggl_dx0 = 0; ggl_dy0 = 0; ggl_dx1 = GPU_VRAM_W; ggl_dy1 = GPU_VRAM_H;
    {
        GLenum err = p_glGetError();
        if (err) { fprintf(stderr, "[gl] error 0x%X creating the framebuffers: drawing on the CPU\n", err); return; }
    }
    fprintf(stderr, "[gl] framebuffers prontos (escala %d, margem %d)\n", S, M);
    ggl_on = 1;
}

static void ggl_dirty(int x, int y, int w, int h)
{
    if (!ggl_on || w <= 0 || h <= 0) return;
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > GPU_VRAM_W || y + h > GPU_VRAM_H) { x = 0; w = GPU_VRAM_W; if (y + h > GPU_VRAM_H) { y = 0; h = GPU_VRAM_H; } }
    if (x < ggl_dx0) ggl_dx0 = x;
    if (y < ggl_dy0) ggl_dy0 = y;
    if (x + w > ggl_dx1) ggl_dx1 = x + w;
    if (y + h > ggl_dy1) ggl_dy1 = y + h;
}

static void ggl_sync_vram(const Gpu *g)
{
    if (ggl_dx1 <= ggl_dx0 || ggl_dy1 <= ggl_dy0) return;
    p_glActiveTexture(GL_TEXTURE0);
    p_glBindTexture(GL_TEXTURE_2D, ggl_tex_vram);
    p_glPixelStorei(GL_UNPACK_ROW_LENGTH, GPU_VRAM_W);
    p_glTexSubImage2D(GL_TEXTURE_2D, 0, ggl_dx0, ggl_dy0, ggl_dx1 - ggl_dx0, ggl_dy1 - ggl_dy0, GL_RED_INTEGER, GL_UNSIGNED_SHORT,
                      &g->vram[ggl_dy0][ggl_dx0]);
    p_glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
    ggl_dx0 = ggl_dy0 = 1 << 30; ggl_dx1 = ggl_dy1 = -1;
}

/* ---- batch of triangles with the same target/clip/blend ---- */
static int b_sx, b_sy, b_sw, b_sh, b_abr = -1, b_w, b_h, b_chk, b_zm;

static void ggl_draw_batch(void)
{
    if (!gv_n) return;
    if (b_chk) {
        /* mask test: the shader reads the mask bit from a copy of the target */
        GLuint sf = b_fb == ggl_fb_wide ? ggl_fb_swide : ggl_fb_smain, st = b_fb == ggl_fb_wide ? ggl_tex_swide : ggl_tex_smain;
        p_glBindFramebuffer(GL_READ_FRAMEBUFFER, b_fb);
        p_glBindFramebuffer(GL_DRAW_FRAMEBUFFER, sf);
        p_glBlitFramebuffer(b_sx, b_sy, b_sx + b_sw, b_sy + b_sh, b_sx, b_sy, b_sx + b_sw, b_sy + b_sh, GL_COLOR_BUFFER_BIT, GL_NEAREST);
        p_glActiveTexture(GL_TEXTURE0 + 3);
        p_glBindTexture(GL_TEXTURE_2D, st);
        p_glActiveTexture(GL_TEXTURE0);
    }
    p_glBindFramebuffer(GL_FRAMEBUFFER, b_fb);
    p_glViewport(0, 0, b_w, b_h);
    p_glEnable(GL_SCISSOR_TEST);
    p_glScissor(b_sx, b_sy, b_sw, b_sh);
    p_glUseProgram(ggl_prog);
    p_glUniform2f(ggl_u_size, (float)b_w, (float)b_h);
    p_glUniform1i(ggl_u_abr, b_abr < 0 ? 0 : b_abr);
    p_glUniform1i(ggl_u_chk, b_chk);
    p_glBindVertexArray(ggl_vao);
    p_glBindBuffer(GL_ARRAY_BUFFER, ggl_vbo);
    p_glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(sizeof(GV) * (size_t)gv_n), gv, GL_STREAM_DRAW);
    p_glEnable(GL_BLEND);
    /* models compare their depth; the rest covers what is there and erases it (z = 0) */
    p_glEnable(GL_DEPTH_TEST);
    p_glDepthFunc(b_zm == HZ_OFF ? GL_ALWAYS : GL_GEQUAL);
    p_glDepthMask(b_zm != HZ_TEST);
    if (b_abr == 2) {
        p_glBlendEquation(GL_FUNC_ADD);
        p_glBlendFuncSeparate(GL_ONE, GL_SRC1_COLOR, GL_ONE, GL_ZERO);
        p_glUniform1i(ggl_u_pass, 1);
        p_glDrawArrays(GL_TRIANGLES, 0, gv_n);
        p_glBlendEquationSeparate(GL_FUNC_REVERSE_SUBTRACT, GL_FUNC_ADD);
        p_glBlendFuncSeparate(GL_ONE, GL_ONE, GL_ONE, GL_ZERO);
        p_glUniform1i(ggl_u_pass, 2);
        p_glDrawArrays(GL_TRIANGLES, 0, gv_n);
        p_glBlendEquation(GL_FUNC_ADD);
    } else {
        p_glBlendEquation(GL_FUNC_ADD);
        p_glBlendFuncSeparate(GL_ONE, GL_SRC1_COLOR, GL_ONE, GL_ZERO);
        p_glUniform1i(ggl_u_pass, 0);
        p_glDrawArrays(GL_TRIANGLES, 0, gv_n);
    }
    p_glDepthMask(1);
    p_glDisable(GL_DEPTH_TEST);
    p_glDisable(GL_SCISSOR_TEST);
    gv_n = 0;
}

/* target of a pixel rectangle at scale S (with the clip): fb_wide if it is in the
   game screen area (the coordinates gain M*S in x), otherwise fb_main */
static void ggl_target(int wide, GLuint *fb, int *ox, int *w, int *h)
{
    if (wide) { *fb = ggl_fb_wide; *ox = ggl_M * ggl_S; *w = (WS_W + 2 * ggl_M) * ggl_S; *h = WS_H * ggl_S; }
    else { *fb = ggl_fb_main; *ox = 0; *w = GPU_VRAM_W * ggl_S; *h = GPU_VRAM_H * ggl_S; }
}

static void ggl_batch(GLuint fb, int fw, int fh, int sx, int sy, int sw, int sh, int abr, int chk, int zm)
{
    if (sx < 0) { sw += sx; sx = 0; }
    if (sy < 0) { sh += sy; sy = 0; }
    if (sw < 0) sw = 0;
    if (sh < 0) sh = 0;
    if (fb != b_fb || sx != b_sx || sy != b_sy || sw != b_sw || sh != b_sh || abr != b_abr || zm != b_zm || chk || b_chk) {
        ggl_draw_batch();
        b_fb = fb; b_sx = sx; b_sy = sy; b_sw = sw; b_sh = sh; b_abr = abr; b_w = fw; b_h = fh; b_chk = chk; b_zm = zm;
    }
}

static GV *ggl_alloc(int n)
{
    if (gv_n + n > gv_cap) { gv_cap = (gv_n + n) * 2 + 1024; gv = (GV *)realloc(gv, sizeof(GV) * (size_t)gv_cap); }
    gv_n += n;
    return &gv[gv_n - n];
}

static void ggl_vtx(GV *o, float x, float y, float u, float v, int r, int gr, int b, int clx, int cly, int tpx, int tpy,
                    int fl, int tw, const float *uvc)
{
    o->x = x; o->y = y; o->u = u; o->v = v; o->r = (float)r; o->g = (float)gr; o->b = (float)b;
    o->cl[0] = clx; o->cl[1] = cly; o->cl[2] = tpx; o->cl[3] = tpy; o->fl[0] = fl; o->fl[1] = tw;
    o->z = 0;
    o->uvc[0] = uvc[0]; o->uvc[1] = uvc[1]; o->uvc[2] = uvc[2]; o->uvc[3] = uvc[3];
}

static int ggl_atlas_n;
static const uint8_t *ggl_atlas_src[64];

static int ggl_atlas_slot(const uint8_t *img)
{
    int i;
    for (i = 0; i < ggl_atlas_n; i++) if (ggl_atlas_src[i] == img) return i;
    if (ggl_atlas_n >= 64) { ggl_draw_batch(); ggl_atlas_n = 0; }
    ggl_atlas_src[ggl_atlas_n] = img;
    p_glActiveTexture(GL_TEXTURE0 + 1);
    p_glBindTexture(GL_TEXTURE_2D, ggl_tex_atlas);
    p_glTexSubImage2D(GL_TEXTURE_2D, 0, 0, ggl_atlas_n * 128, 128, 128, GL_RED_INTEGER, GL_UNSIGNED_BYTE, img);
    p_glActiveTexture(GL_TEXTURE0);
    return ggl_atlas_n++;
}

static int ggl_flags(const HCmd *c)
{
    return (c->tex ? GF_TEX : 0) | (c->raw ? GF_RAW : 0) | (c->semi ? GF_SEMI : 0) | ((c->st.tp_depth & 3) << 3)
         | (c->st.set_mask ? GF_SETM : 0);
}
static int ggl_tw(const HState *st)
{
    return (st->tw_mask_x & 31) | ((st->tw_mask_y & 31) << 5) | ((st->tw_off_x & 31) << 10) | ((st->tw_off_y & 31) << 15);
}

/* runs the high-resolution command queue on the card */
static void ggl_exec(Gpu *g)
{
    int i, S = g->hs;
    static const float noclamp[4] = { -1e9f, 1e9f, -1e9f, 1e9f };
    ggl_sync_vram(g);
    p_glActiveTexture(GL_TEXTURE0); p_glBindTexture(GL_TEXTURE_2D, ggl_tex_vram);
    p_glActiveTexture(GL_TEXTURE0 + 1); p_glBindTexture(GL_TEXTURE_2D, ggl_tex_atlas);
    p_glActiveTexture(GL_TEXTURE0);
    ggl_atlas_n = 0;
    b_fb = (GLuint)-1;
    for (i = 0; i < hq_n; i++) {
        static uint32_t zep;
        HCmd e = hq[i];
        HState st = e.st;
        int wide, ox, fw, fh, abr;
        GLuint fb;
        /* target: game screen area -> fb_wide */
        wide = g->wsb && st.clip_x1 >= WS_X0 && st.clip_x2 < WS_X0 + WS_W && st.clip_y1 >= 0 && st.clip_y2 < WS_H;
        if (e.type == HC_FILL) {
            uint16_t col = (uint16_t)e.r;
            float cr = (col & 31) / 31.0f, cg = ((col >> 5) & 31) / 31.0f, cb = ((col >> 10) & 31) / 31.0f, ca = (col >> 15) ? 1.0f : 0.0f;
            ggl_draw_batch();
            b_fb = (GLuint)-1;
            p_glEnable(GL_SCISSOR_TEST);
            p_glClearColor(cr, cg, cb, ca);
            p_glBindFramebuffer(GL_FRAMEBUFFER, ggl_fb_main);
            p_glScissor(e.x * S, e.y * S, e.w * S, e.h * S);
            p_glClear(GL_COLOR_BUFFER_BIT);
            if (g->wsb) {
                /* part in the screen area (with the margins if it covers the full width) */
                int fx0 = imax(e.x, WS_X0), fx1 = imin(e.x + e.w, WS_X0 + WS_W), fy0 = imax(e.y, 0), fy1 = imin(e.y + e.h, WS_H);
                if (fx0 < fx1 && fy0 < fy1) {
                    if (fx0 == WS_X0 && fx1 == WS_X0 + WS_W && e.y >= 0 && e.y + e.h <= WS_H) { fx0 -= g->ws_m; fx1 += g->ws_m; }
                    p_glBindFramebuffer(GL_FRAMEBUFFER, ggl_fb_wide);
                    p_glScissor((fx0 + g->ws_m) * S, fy0 * S, (fx1 - fx0) * S, (fy1 - fy0) * S);
                    p_glClear(GL_COLOR_BUFFER_BIT);
                }
            }
            p_glDisable(GL_SCISSOR_TEST);
            continue;
        }
        if (e.type == HC_LOAD) continue;
        if (wide && g->wsb && st.clip_x1 <= WS_X0 && st.clip_x2 >= WS_X0 + WS_W - 1 && ws_world(&e)) {
            /* full-screen world: frees the margins; single-colour layers stretch */
            int bx1 = st.clip_x1, bx2 = st.clip_x2, flat = !e.tex, k;
            st.clip_x1 = WS_X0 - g->ws_m; st.clip_x2 = WS_X0 + WS_W - 1 + g->ws_m;
            if (e.tex && e.type == HC_TRI) {
                int du = imax(e.v[0].u, imax(e.v[1].u, e.v[2].u)) - imin(e.v[0].u, imin(e.v[1].u, e.v[2].u));
                int dv = imax(e.v[0].v, imax(e.v[1].v, e.v[2].v)) - imin(e.v[0].v, imin(e.v[1].v, e.v[2].v));
                flat = du <= 4 && dv <= 4;
            }
            if (flat && e.type == HC_RECT) {
                if (e.x <= bx1 && e.x + e.w > bx2 && e.hud != 2) { e.x -= g->ws_m; e.rfx -= g->ws_m; e.w += 2 * g->ws_m; e.tex = 0; }
            } else if (flat && e.type == HC_TRI) {
                int mn = imin(e.v[0].x, imin(e.v[1].x, e.v[2].x)), mx = imax(e.v[0].x, imax(e.v[1].x, e.v[2].x));
                if (mn <= bx1 && mx > bx2)
                    for (k = 0; k < 3; k++) {
                        if (e.v[k].x <= bx1) { e.v[k].x -= g->ws_m; e.v[k].fx -= g->ws_m; }
                        else if (e.v[k].x > bx2) { e.v[k].x += g->ws_m; e.v[k].fx += g->ws_m; }
                    }
            }
        }
        if (e.zm && e.zep != zep) {   /* first model of this ordering table */
            zep = e.zep;
            ggl_draw_batch();
            b_fb = (GLuint)-1;
            p_glBindFramebuffer(GL_FRAMEBUFFER, ggl_fb_main); p_glClear(GL_DEPTH_BUFFER_BIT);
            if (g->wsb) { p_glBindFramebuffer(GL_FRAMEBUFFER, ggl_fb_wide); p_glClear(GL_DEPTH_BUFFER_BIT); }
        }
        ggl_target(wide, &fb, &ox, &fw, &fh);
        abr = e.semi ? st.tp_abr : -1;
        ggl_batch(fb, fw, fh, st.clip_x1 * S + ox, st.clip_y1 * S, (st.clip_x2 - st.clip_x1 + 1) * S, (st.clip_y2 - st.clip_y1 + 1) * S, abr, st.check_mask, e.zm);
        if (e.type == HC_TRI) {
            Vtx *p[3] = { &e.v[0], &e.v[1], &e.v[2] };
            float uvc[4], X[3], Y[3];
            int k, fl = ggl_flags(&e), tw = ggl_tw(&st);
            GV *o, in[3];
            if (abs(e.v[0].x - e.v[1].x) > 1023 || abs(e.v[1].x - e.v[2].x) > 1023 || abs(e.v[0].x - e.v[2].x) > 1023) continue;
            if (abs(e.v[0].y - e.v[1].y) > 511 || abs(e.v[1].y - e.v[2].y) > 511 || abs(e.v[0].y - e.v[2].y) > 511) continue;
            for (k = 0; k < 3; k++) {
                if (p[k]->hp) { X[k] = (float)lrintf(p[k]->fx * S); Y[k] = (float)lrintf(p[k]->fy * S); }
                else { X[k] = (float)(p[k]->x * S); Y[k] = (float)(p[k]->y * S); }
            }
            uvc[0] = (float)imin(e.v[0].u, imin(e.v[1].u, e.v[2].u)); uvc[1] = (float)imax(e.v[0].u, imax(e.v[1].u, e.v[2].u));
            uvc[2] = (float)imin(e.v[0].v, imin(e.v[1].v, e.v[2].v)); uvc[3] = (float)imax(e.v[0].v, imax(e.v[1].v, e.v[2].v));
            uvc[1] = (float)uv_top(uvc[0], uvc[1]); uvc[3] = (float)uv_top(uvc[2], uvc[3]);
            o = ggl_alloc(3);
            for (k = 0; k < 3; k++)
                ggl_vtx(&o[k], X[k] + (float)ox, Y[k], (float)p[k]->u, (float)p[k]->v, p[k]->r, p[k]->g, p[k]->b,
                        e.clutx, e.cluty, st.tp_x, st.tp_y, fl, tw, uvc);
            in[0] = o[0]; in[1] = o[1]; in[2] = o[2];
            if (!e.semi && (e.v[0].hp == 1 || e.v[1].hp == 1 || e.v[2].hp == 1)) {
                /* precise geometry: the opaque polygon grows ~0.75 pixel outwards (closes the
                   gaps the original's rounding hid), as on the CPU */
                double ax = X[0], ay = Y[0], bx = X[1], by = Y[1], cx = X[2], cy = Y[2];
                double area = (bx - ax) * (cy - ay) - (by - ay) * (cx - ax), d = 0.75;
                if (fabs(area) > 0.5) {
                    double sgn = area > 0 ? 1 : -1, nx[3], ny[3];
                    int j;
                    for (j = 0; j < 3; j++) {   /* outward normal of edge j -> j+1 */
                        double ex = X[(j + 1) % 3] - X[j], ey = Y[(j + 1) % 3] - Y[j], l = sqrt(ex * ex + ey * ey);
                        if (l < 1e-9) l = 1;
                        nx[j] = sgn * ey / l; ny[j] = -sgn * ex / l;
                    }
                    for (j = 0; j < 3; j++) {
                        int a1 = (j + 2) % 3, a2 = j;   /* edges arriving at and leaving vertex j */
                        double sx = nx[a1] + nx[a2], sy = ny[a1] + ny[a2], dd = 1 + nx[a1] * nx[a2] + ny[a1] * ny[a2];
                        double qx, qy, l0, l1, l2, len;
                        if (dd < 0.2) dd = 0.2;
                        sx *= d / dd; sy *= d / dd;
                        len = sqrt(sx * sx + sy * sy);
                        if (len > 3 * d) { sx *= 3 * d / len; sy *= 3 * d / len; }
                        qx = X[j] + sx; qy = Y[j] + sy;
                        /* attributes at the new point from the original triangle's plane */
                        l0 = ((bx - qx) * (cy - qy) - (by - qy) * (cx - qx)) / area;
                        l1 = ((cx - qx) * (ay - qy) - (cy - qy) * (ax - qx)) / area;
                        l2 = 1 - l0 - l1;
                        o[j].x = (float)qx + (float)ox; o[j].y = (float)qy;
                        o[j].u = (float)(l0 * p[0]->u + l1 * p[1]->u + l2 * p[2]->u);
                        o[j].v = (float)(l0 * p[0]->v + l1 * p[1]->v + l2 * p[2]->v);
                        /* the colour stays the vertex's: extrapolated, it could leave the valid range */
                    }
                }
            }
            if (e.zm) {
                HPlane pl = hz_plane(e.v, e.zrank, S);
                double iuv[3][2];
                uv_inset(p[0], p[1], p[2], iuv);
                for (k = 0; k < 3; k++) {
                    double d = pl.c + pl.dx * (in[k].x - ox) + pl.dy * in[k].y;
                    o[k].z = (float)pl.e[k];
                    o[k].u = (float)iuv[k][0]; o[k].v = (float)iuv[k][1];
                    if (pl.thin) { in[k].u = o[k].u; in[k].v = o[k].v; }
                    in[k].z = (float)(d < pl.lo ? pl.lo : d > pl.hi ? pl.hi : d);
                }
                if (e.semi) memcpy(o, in, sizeof in);              /* has no border */
                else memcpy(ggl_alloc(3), in, sizeof in);          /* the polygon itself, over its border */
            }
        } else if (e.type == HC_RECT) {
            float x0 = (float)lrintf(e.rfx * S) + (float)ox, y0 = (float)lrintf(e.rfy * S), x1 = x0 + (float)(e.w * S), y1 = y0 + (float)(e.h * S);
            float u0 = (float)e.u0, v0 = (float)e.v0, u1 = u0 + (float)e.w, v1 = v0 + (float)e.h;
            int fl = ggl_flags(&e), tw = ggl_tw(&st), clx = e.clutx, cly = e.cluty, tpx = st.tp_x, tpy = st.tp_y;
            GV *o;
            if (e.ram) {
                if (e.ram == ws_black) fl = GF_BLACK;
                else { fl = GF_RAM | GF_TEX | (e.raw ? GF_RAW : 0) | (e.semi ? GF_SEMI : 0); tpx = ggl_atlas_slot(e.ram); }
                u0 = 0; v0 = 0; u1 = (float)e.w; v1 = (float)e.h;
            }
            o = ggl_alloc(6);
            ggl_vtx(&o[0], x0, y0, u0, v0, e.r, e.gr, e.b, clx, cly, tpx, tpy, fl, tw, noclamp);
            ggl_vtx(&o[1], x1, y0, u1, v0, e.r, e.gr, e.b, clx, cly, tpx, tpy, fl, tw, noclamp);
            ggl_vtx(&o[2], x0, y1, u0, v1, e.r, e.gr, e.b, clx, cly, tpx, tpy, fl, tw, noclamp);
            o[3] = o[1]; o[4] = o[2];
            ggl_vtx(&o[5], x1, y1, u1, v1, e.r, e.gr, e.b, clx, cly, tpx, tpy, fl, tw, noclamp);
        } else if (e.type == HC_LINE) {
            /* line: 1-pixel band of the original (S pixels) */
            float ax = (e.v[0].hp ? (float)lrintf(e.v[0].fx * S) : (float)(e.v[0].x * S)) + (float)ox, ay = e.v[0].hp ? (float)lrintf(e.v[0].fy * S) : (float)(e.v[0].y * S);
            float bx = (e.v[1].hp ? (float)lrintf(e.v[1].fx * S) : (float)(e.v[1].x * S)) + (float)ox, by = e.v[1].hp ? (float)lrintf(e.v[1].fy * S) : (float)(e.v[1].y * S);
            float dx = bx - ax, dy = by - ay, hs = (float)S;
            int fl = e.semi ? GF_SEMI : 0;
            GV *o;
            if (fabsf(dx) > 1023.0f * S || fabsf(dy) > 511.0f * S) continue;
            o = ggl_alloc(6);
            if (fabsf(dx) >= fabsf(dy)) {   /* more horizontal: thickens in y */
                float x0 = dx >= 0 ? ax : ax + hs, x1 = dx >= 0 ? bx + hs : bx;
                ggl_vtx(&o[0], x0, ay, 0, 0, e.v[0].r, e.v[0].g, e.v[0].b, 0, 0, 0, 0, fl, 0, noclamp);
                ggl_vtx(&o[1], x1, by, 0, 0, e.v[1].r, e.v[1].g, e.v[1].b, 0, 0, 0, 0, fl, 0, noclamp);
                ggl_vtx(&o[2], x0, ay + hs, 0, 0, e.v[0].r, e.v[0].g, e.v[0].b, 0, 0, 0, 0, fl, 0, noclamp);
                o[3] = o[1]; o[4] = o[2];
                ggl_vtx(&o[5], x1, by + hs, 0, 0, e.v[1].r, e.v[1].g, e.v[1].b, 0, 0, 0, 0, fl, 0, noclamp);
            } else {
                float y0 = dy >= 0 ? ay : ay + hs, y1 = dy >= 0 ? by + hs : by;
                ggl_vtx(&o[0], ax, y0, 0, 0, e.v[0].r, e.v[0].g, e.v[0].b, 0, 0, 0, 0, fl, 0, noclamp);
                ggl_vtx(&o[1], ax + hs, y0, 0, 0, e.v[0].r, e.v[0].g, e.v[0].b, 0, 0, 0, 0, fl, 0, noclamp);
                ggl_vtx(&o[2], bx, y1, 0, 0, e.v[1].r, e.v[1].g, e.v[1].b, 0, 0, 0, 0, fl, 0, noclamp);
                o[3] = o[1]; o[4] = o[2];
                ggl_vtx(&o[5], bx + hs, y1, 0, 0, e.v[1].r, e.v[1].g, e.v[1].b, 0, 0, 0, 0, fl, 0, noclamp);
            }
        }
    }
    ggl_draw_batch();
    b_fb = (GLuint)-1;
}

/* piece of original VRAM -> card (LoadImage, clear, MoveImage without detail) */
static void ggl_copy_region(int wide, int x, int y, int w, int h)
{
    int S = ggl_S, ox, fw, fh;
    GLuint fb;
    static const float noclamp[4] = { -1e9f, 1e9f, -1e9f, 1e9f };
    GV *o;
    if (w <= 0 || h <= 0) return;
    ggl_target(wide, &fb, &ox, &fw, &fh);
    ggl_draw_batch();
    b_fb = (GLuint)-1;
    ggl_batch(fb, fw, fh, x * S + ox, y * S, w * S, h * S, -1, 0, HZ_OFF);
    o = ggl_alloc(6);
    ggl_vtx(&o[0], (float)(x * S + ox), (float)(y * S), (float)x, (float)y, 0, 0, 0, 0, 0, 0, 0, GF_COPY, 0, noclamp);
    ggl_vtx(&o[1], (float)((x + w) * S + ox), (float)(y * S), (float)(x + w), (float)y, 0, 0, 0, 0, 0, 0, 0, GF_COPY, 0, noclamp);
    ggl_vtx(&o[2], (float)(x * S + ox), (float)((y + h) * S), (float)x, (float)(y + h), 0, 0, 0, 0, 0, 0, 0, GF_COPY, 0, noclamp);
    o[3] = o[1]; o[4] = o[2];
    ggl_vtx(&o[5], (float)((x + w) * S + ox), (float)((y + h) * S), (float)(x + w), (float)(y + h), 0, 0, 0, 0, 0, 0, 0, GF_COPY, 0, noclamp);
    ggl_draw_batch();
    b_fb = (GLuint)-1;
}

/* splits a VRAM rectangle between fb_wide (screen area, x < 320, y < 480) and fb_main */
static void ggl_from_native(Gpu *g, int x, int y, int w, int h)
{
    int xa, xb, ya, yb;
    ggl_dirty(x, y, w, h);
    ggl_sync_vram(g);
    p_glActiveTexture(GL_TEXTURE0); p_glBindTexture(GL_TEXTURE_2D, ggl_tex_vram);
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > GPU_VRAM_W) w = GPU_VRAM_W - x;
    if (y + h > GPU_VRAM_H) h = GPU_VRAM_H - y;
    if (!g->wsb) { ggl_copy_region(0, x, y, w, h); return; }
    /* part in the screen area */
    xa = x; xb = imin(x + w, WS_X0 + WS_W); ya = y; yb = imin(y + h, WS_H);
    if (xa < xb && ya < yb) ggl_copy_region(1, xa, ya, xb - xa, yb - ya);
    /* the rest goes to the big VRAM */
    if (x + w > WS_X0 + WS_W && ya < yb) ggl_copy_region(0, imax(x, WS_X0 + WS_W), ya, x + w - imax(x, WS_X0 + WS_W), yb - ya);
    if (y + h > WS_H) ggl_copy_region(0, x, imax(y, WS_H), w, y + h - imax(y, WS_H));
}

static int ggl_in_screen(const Gpu *g, int x, int y, int w, int h)
{
    return g->wsb && x >= WS_X0 && x + w <= WS_X0 + WS_W && y >= 0 && y + h <= WS_H;
}

/* MoveImage in high resolution: copies between framebuffers when it fits in one */
static void ggl_move(Gpu *g, int sx, int sy, int dx, int dy, int w, int h)
{
    int S = ggl_S, sw = ggl_in_screen(g, sx, sy, w, h), dw = ggl_in_screen(g, dx, dy, w, h);
    int sout = !sw && g->wsb && sx < WS_X0 + WS_W && sy < WS_H, dout = !dw && g->wsb && dx < WS_X0 + WS_W && dy < WS_H;
    GLuint sf, df;
    int sox, dox, fw, fh;
    ggl_dirty(dx, dy, w, h);
    if (sout || dout || sx + w > GPU_VRAM_W || dx + w > GPU_VRAM_W || sy + h > GPU_VRAM_H || dy + h > GPU_VRAM_H) {
        ggl_from_native(g, dx, dy, w, h);   /* crosses the areas: without the high-resolution detail */
        return;
    }
    ggl_target(sw, &sf, &sox, &fw, &fh);
    ggl_target(dw, &df, &dox, &fw, &fh);
    ggl_draw_batch();
    b_fb = (GLuint)-1;
    if (sf == df) {
        /* same source and destination: an overlapping blit is undefined; goes through the VRAM */
        ggl_from_native(g, dx, dy, w, h);
        return;
    }
    p_glBindFramebuffer(GL_READ_FRAMEBUFFER, sf);
    p_glBindFramebuffer(GL_DRAW_FRAMEBUFFER, df);
    p_glBlitFramebuffer(sx * S + sox, sy * S, (sx + w) * S + sox, (sy + h) * S,
                        dx * S + dox, dy * S, (dx + w) * S + dox, (dy + h) * S, GL_COLOR_BUFFER_BIT, GL_NEAREST);
    p_glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

/* clear covering the whole screen: the widescreen margins too */
static void ggl_fill_margins(Gpu *g, int y, int h, uint16_t c)
{
    int S = ggl_S;
    ggl_draw_batch();
    b_fb = (GLuint)-1;
    p_glBindFramebuffer(GL_FRAMEBUFFER, ggl_fb_wide);
    p_glEnable(GL_SCISSOR_TEST);
    p_glClearColor((c & 31) / 31.0f, ((c >> 5) & 31) / 31.0f, ((c >> 10) & 31) / 31.0f, (c >> 15) ? 1.0f : 0.0f);
    p_glScissor(0, y * S, g->ws_m * S, h * S);
    p_glClear(GL_COLOR_BUFFER_BIT);
    p_glScissor((WS_W + g->ws_m) * S, y * S, g->ws_m * S, h * S);
    p_glClear(GL_COLOR_BUFFER_BIT);
    p_glDisable(GL_SCISSOR_TEST);
}

/* displayed area: framebuffer, rectangle in pixels and size (w, h) */
static int ggl_display_src(const Gpu *g, GLuint *tex, GLuint *fb, int *x, int *y, int *w, int *h, int *tw, int *th)
{
    int S = ggl_S, ex = (g->wsb && g->disp_x == WS_X0 && g->disp_w == WS_W && g->disp_y >= 0 && g->disp_y + g->disp_h <= WS_H) ? g->ws_m : 0;
    if (!ggl_on || g->disp_rgb24 || !g->disp_enabled) return 0;
    if (ex) { *tex = ggl_tex_wide; *fb = ggl_fb_wide; *x = 0; *tw = (WS_W + 2 * ggl_M) * S; *th = WS_H * S; }
    else if (g->wsb && g->disp_y < WS_H && g->disp_x < WS_X0 + WS_W) {
        /* non-standard screen inside the wide area: reads from the central part */
        *tex = ggl_tex_wide; *fb = ggl_fb_wide; *x = (g->disp_x + ggl_M) * S; *tw = (WS_W + 2 * ggl_M) * S; *th = WS_H * S;
    } else { *tex = ggl_tex_main; *fb = ggl_fb_main; *x = g->disp_x * S; *tw = GPU_VRAM_W * S; *th = GPU_VRAM_H * S; }
    *y = g->disp_y * S;
    *w = (g->disp_w + 2 * ex) * S;
    *h = g->disp_h * S;
    if (*x + *w > *tw) *w = *tw - *x;
    if (*y + *h > *th) *h = *th - *y;
    gpu_display_aspect = (4.0f / 3.0f) * (float)(g->disp_w + 2 * ex) / (float)g->disp_w;
    return 1;
}

/* reads the displayed image (captures and tests) */
static int ggl_read_display(const Gpu *g, uint32_t *out, int max_w, int max_h, int *w, int *h)
{
    GLuint tex, fb;
    int x, y, ww, hh, tw, th, j;
    if (!ggl_display_src(g, &tex, &fb, &x, &y, &ww, &hh, &tw, &th)) return 0;
    if (ww > max_w) ww = max_w;
    if (hh > max_h) hh = max_h;
    p_glBindFramebuffer(GL_FRAMEBUFFER, fb);
    p_glReadPixels(x, y, ww, hh, GL_RGBA, GL_UNSIGNED_BYTE, out);
    p_glBindFramebuffer(GL_FRAMEBUFFER, 0);
    /* 8 bits -> 5 bits -> 8 bits, like the CPU conversion; opaque alpha */
    for (j = 0; j < ww * hh; j++) {
        uint32_t p = out[j], r = ((p & 255) * 31 + 127) / 255, gg = (((p >> 8) & 255) * 31 + 127) / 255, b = (((p >> 16) & 255) * 31 + 127) / 255;
        out[j] = (r << 3 | r >> 2) | ((gg << 3 | gg >> 2) << 8) | ((b << 3 | b >> 2) << 16) | 0xFF000000u;
    }
    *w = ww; *h = hh;
    return 1;
}

/* shows in the window (framebuffer 0): displayed area stretched into (dx, dy, dw, dh) from (ow, oh).
   Without high resolution (movie, 24 bits), rgba != NULL brings the ready pixels. */
void ggl_present(const Gpu *g, int ow, int oh, float dx, float dy, float dw, float dh, int linear,
                 const uint32_t *rgba, int rw, int rh)
{
    GLuint tex, fb;
    int x, y, w, h, tw, th;
    float sx, sy, sw, sh;
    if (!ggl_ready) return;
    ggl_draw_batch();
    b_fb = (GLuint)-1;
    if (rgba) {
        if (!ggl_ptex || rw != ggl_ptex_w || rh != ggl_ptex_h) {
            ggl_ptex = ggl_newtex(rw, rh, GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE, GL_LINEAR);
            ggl_ptex_w = rw; ggl_ptex_h = rh;
        }
        p_glActiveTexture(GL_TEXTURE0 + 2);
        p_glBindTexture(GL_TEXTURE_2D, ggl_ptex);
        p_glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, rw, rh, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
        tex = ggl_ptex; x = 0; y = 0; w = rw; h = rh; tw = rw; th = rh;
        /* rgba comes top to bottom: flips */
        sx = 0; sy = 1; sw = 1; sh = -1;
    } else {
        if (!ggl_display_src(g, &tex, &fb, &x, &y, &w, &h, &tw, &th)) return;
        sx = (float)x / tw; sy = (float)y / th; sw = (float)w / tw; sh = (float)h / th;
        /* the framebuffer keeps VRAM row 0 at the bottom: the image comes out upside down
           unless we flip y on screen */
    }
    p_glActiveTexture(GL_TEXTURE0 + 2);
    p_glBindTexture(GL_TEXTURE_2D, tex);
    p_glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, linear ? GL_LINEAR : GL_NEAREST);
    p_glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, linear ? GL_LINEAR : GL_NEAREST);
    p_glBindFramebuffer(GL_FRAMEBUFFER, 0);
    p_glViewport(0, 0, ow, oh);
    p_glDisable(GL_SCISSOR_TEST);
    p_glDisable(GL_BLEND);
    p_glClearColor(0, 0, 0, 1);
    p_glClear(GL_COLOR_BUFFER_BIT);
    p_glUseProgram(ggl_pprog);
    {
        GLint us = p_glGetUniformLocation(ggl_pprog, "uSrc");
        /* screen: the window's y grows upwards in GL */
        float nx = dx / ow * 2 - 1, ny = 1 - (dy + dh) / oh * 2, nw = dw / ow * 2, nh = dh / oh * 2;
        p_glUniform4f(ggl_pu_rect, nx, ny, nw, nh);
        /* vT.y = 1 at the top of the screen -> must read the top row of the image (small y) */
        if (rgba) p_glUniform4f(us, 0, 1, 1, -1);
        else p_glUniform4f(us, sx, sy + sh, sw, -sh);
    }
    p_glBindVertexArray(ggl_pvao);
    p_glDrawArrays(5 /* GL_TRIANGLE_STRIP */, 0, 4);
    p_glActiveTexture(GL_TEXTURE0 + 2);
    p_glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    p_glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    p_glActiveTexture(GL_TEXTURE0);
    (void)sx; (void)sy; (void)sw; (void)sh;
}
/* panel over the already drawn image (framebuffer 0): rgba top to bottom, opaque */
void ggl_overlay(int ow, int oh, float dx, float dy, float dw, float dh, const uint32_t *rgba, int rw, int rh)
{
    static GLuint otex;
    static int ow_, oh_;
    float nx, ny, nw, nh;
    if (!ggl_ready || !rgba) return;
    if (!otex || rw != ow_ || rh != oh_) {
        otex = ggl_newtex(rw, rh, GL_RGBA8, GL_RGBA, GL_UNSIGNED_BYTE, GL_LINEAR);
        ow_ = rw; oh_ = rh;
    }
    p_glActiveTexture(GL_TEXTURE0 + 2);
    p_glBindTexture(GL_TEXTURE_2D, otex);
    p_glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, rw, rh, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
    p_glBindFramebuffer(GL_FRAMEBUFFER, 0);
    p_glViewport(0, 0, ow, oh);
    p_glDisable(GL_SCISSOR_TEST);
    p_glDisable(GL_BLEND);
    p_glUseProgram(ggl_pprog);
    nx = dx / ow * 2 - 1; ny = 1 - (dy + dh) / oh * 2; nw = dw / ow * 2; nh = dh / oh * 2;
    p_glUniform4f(ggl_pu_rect, nx, ny, nw, nh);
    p_glUniform4f(p_glGetUniformLocation(ggl_pprog, "uSrc"), 0, 1, 1, -1);
    p_glBindVertexArray(ggl_pvao);
    p_glDrawArrays(5 /* GL_TRIANGLE_STRIP */, 0, 4);
    p_glActiveTexture(GL_TEXTURE0);
    b_fb = (GLuint)-1;
}
int ggl_is_ready(void) { return ggl_ready; }
/* size of the displayed image when it comes from the card framebuffer (0 = it does not) */
int ggl_display_size(const Gpu *g, int *w, int *h)
{
    GLuint tex, fb;
    int x, y, tw, th;
    if (!ggl_on) return 0;
    gpu_hflush((Gpu *)g);
    return ggl_display_src(g, &tex, &fb, &x, &y, w, h, &tw, &th);
}
