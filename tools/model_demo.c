/* model_demo: desenha um Digimon do disco usando a libgs reimplementada.
 *   model_demo disco.bin [numero_do_digimon] [--png arquivo.ppm] [--janela]
 * Monta o modelo como o jogo faz (loadMMD + initializeDigimonObject + renderDigimon):
 * esqueleto, nomes e contagem de ossos vem do SLUS_010.32 dentro do disco. */
#include "../src/gs/gs_internal.h"
#include "../src/disc/disc.h"
#include "../src/psx/psx_mem.h"
#include "../src/gpu/gpu.h"
#include <libetc.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef DW_HAVE_SDL3
#include "../src/platform/present.h"
#endif

extern void dw_libgte_set_exe_ram(const uint8_t *ram);
#define FN(n) extern PACKET *n()
FN(GsTMDfastF3L); FN(GsTMDfastTF3L); FN(GsTMDfastTF3NL); FN(GsTMDfastTNF3); FN(GsTMDfastG3L);
FN(GsTMDfastTG3L); FN(GsTMDfastTG3NL); FN(GsTMDfastTNG3); FN(GsTMDfastF4L); FN(GsTMDfastTF4L);
FN(GsTMDfastTF4NL); FN(GsTMDfastTNF4); FN(GsTMDfastG4L); FN(GsTMDfastTG4L); FN(GsTMDfastTG4NL);
FN(GsTMDfastTNG4); FN(GsTMDfastF4NL); FN(GsTMDfastNF4);

/* enderecos de dados no exe (config/us/symbols.txt do decomp) */
#define A_DIGIMON_SKELETONS      0x8011CE60u
#define A_PTR_DIGIMON_FILE_NAMES 0x8011D19Cu
#define A_DIGIMON_DATA           0x8012CEB4u  /* 180 x 0x34 bytes, boneCount em +20 */

typedef struct { signed char objIndex, parentIndex; } SkeletonBone;
typedef struct {
    GsDOBJ2 obj;
    GsCOORDINATE2 coord;
    VECTOR scale; SVECTOR rot; VECTOR loc;
} Bone;

static u_long mmd_buf[0x40000 / 4];
static u_long ot_tags[2][1 << 10];
static PACKET packets[2][0x20000];
static u_long scratch[256];
static Bone bones[64];
static uint8_t *ram;

/* le do disco ou, se argv[1] for uma pasta com arquivos extraidos, da pasta */
static Disc *g_disc;
static const char *g_dir;
static uint8_t *read_any(const char *path, size_t *n)
{
    if (g_disc) return psx_read_disc_file(g_disc, path, n);
    {
        char full[512];
        FILE *f;
        uint8_t *b;
        long sz;
        snprintf(full, sizeof full, "%s/%s", g_dir, path);
        f = fopen(full, "rb");
        if (!f) return NULL;
        fseek(f, 0, SEEK_END); sz = ftell(f); fseek(f, 0, SEEK_SET);
        b = malloc(sz);
        if (fread(b, 1, sz, f) != (size_t)sz) { fclose(f); free(b); return NULL; }
        fclose(f);
        *n = (size_t)sz;
        return b;
    }
}

static uint32_t r32(uint32_t a) { uint32_t v; memcpy(&v, ram + (a & 0x1FFFFF), 4); return v; }

static void init_fcall(void)
{
    GsFCALL4.f3[GsDivMODE_NDIV][GsLMODE_NORMAL] = GsTMDfastF3L;
    GsFCALL4.tf3[GsDivMODE_NDIV][GsLMODE_NORMAL] = GsTMDfastTF3L;
    GsFCALL4.tf3[GsDivMODE_NDIV][GsLMODE_LOFF] = GsTMDfastTF3NL;
    GsFCALL4.ntf3[GsDivMODE_NDIV] = GsTMDfastTNF3;
    GsFCALL4.g3[GsDivMODE_NDIV][GsLMODE_NORMAL] = GsTMDfastG3L;
    GsFCALL4.tg3[GsDivMODE_NDIV][GsLMODE_NORMAL] = GsTMDfastTG3L;
    GsFCALL4.tg3[GsDivMODE_NDIV][GsLMODE_LOFF] = GsTMDfastTG3NL;
    GsFCALL4.ntg3[GsDivMODE_NDIV] = GsTMDfastTNG3;
    GsFCALL4.f4[GsDivMODE_NDIV][GsLMODE_NORMAL] = GsTMDfastF4L;
    GsFCALL4.tf4[GsDivMODE_NDIV][GsLMODE_NORMAL] = GsTMDfastTF4L;
    GsFCALL4.tf4[GsDivMODE_NDIV][GsLMODE_LOFF] = GsTMDfastTF4NL;
    GsFCALL4.ntf4[GsDivMODE_NDIV] = GsTMDfastTNF4;
    GsFCALL4.g4[GsDivMODE_NDIV][GsLMODE_NORMAL] = GsTMDfastG4L;
    GsFCALL4.tg4[GsDivMODE_NDIV][GsLMODE_NORMAL] = GsTMDfastTG4L;
    GsFCALL4.tg4[GsDivMODE_NDIV][GsLMODE_LOFF] = GsTMDfastTG4NL;
    GsFCALL4.ntg4[GsDivMODE_NDIV] = GsTMDfastTNG4;
    GsFCALL4.f4[GsDivMODE_NDIV][GsLMODE_LOFF] = GsTMDfastF4NL;
    GsFCALL4.nf4[GsDivMODE_NDIV] = GsTMDfastNF4;
}

/* graphics.c: updateTMDTextureData (copia do decomp) */
static void update_tmd_texture(int32_t *tmd, int32_t clutX, int32_t x, int32_t y, int32_t tpage)
{
    int32_t i, j, nobj, clut = (y << 8) + x, tpages = tpage << 16, clutXs = clutX << 16;
    u_long *o;
    tmd += 2;
    nobj = *tmd++;
    o = (u_long *)tmd;
    for (i = 0; i < nobj; i++, o += 7) {
        uint32_t *prim = (uint32_t *)(uintptr_t)o[4];
        int32_t n = (int32_t)o[5];
        for (j = 0; j < n; j++) {
            uint8_t mode = prim[0] >> 24;
            uint32_t len;
            if ((mode & 4) == 0) break;
            len = ((prim[0] & 0xFF00) >> 8) + 1;
            prim[1] += tpages + clut;
            prim[2] = clut + ((prim[2] & 0xFFE0FFFF) + clutXs);
            prim[3] += clut;
            if (mode & 8) prim[4] += clut;
            prim += len;
        }
    }
}

static void set_pose(Bone *b)
{
    RotMatrix(&b->rot, &b->coord.coord);
    ScaleMatrix(&b->coord.coord, &b->scale);
    TransMatrix(&b->coord.coord, &b->loc);
    b->coord.flg = 0;
}

static void write_ppm(const char *path)
{
    static uint32_t px[1024 * 512];
    int w, h, i;
    FILE *f = fopen(path, "wb");
    gpu_display_rgba(&dw_gpu, px, 1024, 512, &w, &h);
    if (!f) { perror(path); return; }
    fprintf(f, "P6\n%d %d\n255\n", w, h);
    for (i = 0; i < w * h; i++) {
        unsigned char c[3] = { (unsigned char)px[i], (unsigned char)(px[i] >> 8), (unsigned char)(px[i] >> 16) };
        fwrite(c, 1, 3, f);
    }
    fclose(f);
}

int main(int argc, char **argv)
{
    Disc d;
    PsxMachine m;
    PsxExeInfo info;
    size_t n, tn;
    uint8_t *exe, *mmd, *alltim;
    int type = 0, nb, i, frame, janela = 0;
    const char *ppm = NULL;
    char name[16], path[64];
    uint32_t mmd0, mmd1, tmd_off, skel;
    GsOT ot[2];
    GsRVIEW2 view;
    GsF_LIGHT light;
    int16_t *anim;

    for (i = 2; i < argc; i++) {
        if (!strcmp(argv[i], "--png") && i + 1 < argc) ppm = argv[++i];
        else if (!strcmp(argv[i], "--janela")) janela = 1;
        else type = atoi(argv[i]);
    }
    if (argc < 2) { fprintf(stderr, "uso: model_demo disco.bin [n] [--png f.ppm] [--janela]\n"); return 2; }
    if (disc_open(&d, argv[1]) == 0) g_disc = &d; else g_dir = argv[1];
    if ((uintptr_t)mmd_buf > 0xFFFFFF) { fprintf(stderr, "executavel precisa de base baixa\n"); return 1; }
    exe = read_any("SLUS_010.32", &n);
    psx_init(&m);
    if (!exe || psx_load_exe(&m, exe, n, &info)) { fprintf(stderr, "exe nao encontrado\n"); return 1; }
    ram = m.ram;
    dw_libgte_set_exe_ram(ram);
    if (type < 0 || type >= 180) type = 0;

    /* nome do arquivo, ossos e esqueleto a partir das tabelas do exe */
    strncpy(name, (const char *)ram + (r32(A_PTR_DIGIMON_FILE_NAMES + 4 * type) & 0x1FFFFF), 15);
    name[15] = 0;
    nb = (int)r32(A_DIGIMON_DATA + 0x34 * type + 20);
    skel = r32(A_DIGIMON_SKELETONS + 4 * type);
    snprintf(path, sizeof path, "CHDAT/MMD%d/%s.MMD", type / 30, name);
    printf("digimon %d: %s (%s), %d ossos\n", type, (const char *)ram + ((A_DIGIMON_DATA + 0x34 * type) & 0x1FFFFF), path, nb);
    mmd = read_any(path, &n);
    if (!mmd || n > sizeof mmd_buf || nb <= 0 || nb > 64) { fprintf(stderr, "modelo nao encontrado: %s\n", path); return 1; }
    memcpy(mmd_buf, mmd, n);
    mmd0 = mmd_buf[0]; mmd1 = mmd_buf[1];
    tmd_off = mmd0;

    /* GPU / libgs */
    GsInitGraph(320, 240, GsOFSGPU | GsNONINTER, 0, 0);
    GsDefDispBuff(0, 0, 0, 240);
    GsInit3D();
    init_fcall();
    for (i = 0; i < 2; i++) { ot[i].length = 10; ot[i].org = (GsOT_TAG *)ot_tags[i]; }

    /* textura: ALLTIM.TIM, 9 setores por digimon (loadDigimonTexture) */
    alltim = read_any("CHDAT/ALLTIM.TIM", &tn);
    if (alltim && (size_t)(type * 9 + 9) * 2048 <= tn) {
        GsIMAGE img;
        RECT r;
        static u_long tbuf[0x4800 / 4];
        int pixelPage = 0x16, clutPage = 0x7A02;
        memcpy(tbuf, alltim + (size_t)type * 9 * 2048, 0x4800);
        GsGetTimInfo(tbuf + 1, &img);
        img.px = (short)(((pixelPage % 16) << 6));
        img.py = (short)((pixelPage / 16) << 8);
        img.cx = (short)((clutPage & 0x3F) << 4);
        img.cy = (short)(clutPage >> 6);
        setRECT(&r, img.px, img.py, img.pw, img.ph); LoadImage(&r, img.pixel);
        if ((img.pmode >> 3) & 1) { setRECT(&r, img.cx, img.cy, img.cw, img.ch); LoadImage(&r, img.clut); }
        GsMapModelingData((unsigned long *)((u_char *)mmd_buf + tmd_off + 4));
        update_tmd_texture((int32_t *)((u_char *)mmd_buf + tmd_off), pixelPage, 0, 0, clutPage - 0x7A00);
    } else {
        GsMapModelingData((unsigned long *)((u_char *)mmd_buf + tmd_off + 4));
    }

    /* ossos (initializeDigimonObject) */
    anim = (int16_t *)((u_char *)mmd_buf + mmd1 + ((int32_t *)((u_char *)mmd_buf + mmd1))[0]);
    anim++;
    for (i = 0; i < nb; i++) {
        SkeletonBone sb;
        memcpy(&sb, ram + ((skel + 2 * i) & 0x1FFFFF), 2);
        if (sb.objIndex != -1) GsLinkObject4((unsigned long)((u_char *)mmd_buf + tmd_off + 12), &bones[i].obj, sb.objIndex);
        else bones[i].obj.tmd = NULL;
        GsInitCoordinate2(sb.parentIndex != -1 ? &bones[sb.parentIndex].coord : NULL, &bones[i].coord);
        bones[i].obj.attribute = 0;
        bones[i].obj.coord2 = &bones[i].coord;
        bones[i].scale.vx = bones[i].scale.vy = bones[i].scale.vz = 0x1000;
        if (i > 0) {
            bones[i].rot.vx = *anim++; bones[i].rot.vy = *anim++; bones[i].rot.vz = *anim++;
            bones[i].loc.vx = *anim++; bones[i].loc.vy = *anim++; bones[i].loc.vz = *anim++;
        }
        set_pose(&bones[i]);
    }

    /* camera e luz */
    GsSetProjection(300);
    memset(&view, 0, sizeof view);
    view.vpx = 0; view.vpy = -250; view.vpz = -800;
    view.vrx = 0; view.vry = -130; view.vrz = 0;
    view.super = WORLD;
    GsSetRefView2(&view);
    light.vx = 100; light.vy = 100; light.vz = 100; light.r = light.g = light.b = 0xFF;
    GsSetFlatLight(0, &light);
    GsSetAmbient(0x800, 0x800, 0x800);
    GsSetLightMode(0);

#ifdef DW_HAVE_SDL3
    if (janela && dw_present_init("Digimon World port - modelo", 3)) return 1;
#endif
    for (frame = 0;; frame++) {
        int buf = GsGetActiveBuff();
        GsSetWorkBase(packets[buf]);
        GsClearOt(0, 0, &ot[buf]);
        bones[0].rot.vy = (short)(1024 + frame * 24);
        set_pose(&bones[0]);
        for (i = 0; i < nb; i++) {
            MATRIX lw, ls;
            if (!bones[i].obj.tmd) continue;
            GsGetLws(bones[i].obj.coord2, &lw, &ls);
            GsSetLightMatrix(&lw);
            GsSetLsMatrix(&ls);
            GsSortObject4J(&bones[i].obj, &ot[buf], 2, scratch);
        }
        DrawSync(0);
        VSync(0);
        GsSwapDispBuff();
        GsSortClear(30, 40, 70, &ot[buf]);
        GsDrawOt(&ot[buf]);
#ifdef DW_HAVE_SDL3
        if (janela) { if (!dw_present_frame()) break; continue; }
#endif
        if (frame == 2) {
            if (ppm) write_ppm(ppm);
            if (getenv("DW_VRAM")) {   /* depuracao: VRAM inteira */
                FILE *f = fopen(getenv("DW_VRAM"), "wb");
                int x, y;
                fprintf(f, "P6\n1024 512\n255\n");
                for (y = 0; y < 512; y++) for (x = 0; x < 1024; x++) {
                    uint16_t c = dw_gpu.vram[y][x];
                    unsigned char rgb[3] = { (unsigned char)((c & 31) << 3), (unsigned char)(((c >> 5) & 31) << 3), (unsigned char)(((c >> 10) & 31) << 3) };
                    fwrite(rgb, 1, 3, f);
                }
                fclose(f);
            }
            break;
        }
    }
    printf("disp: en=%d x=%d y=%d w=%d h=%d; PSDIDX=%d\n", dw_gpu.disp_enabled, dw_gpu.disp_x, dw_gpu.disp_y, dw_gpu.disp_w, dw_gpu.disp_h, PSDIDX);
    printf("primitivas desenhadas: %u, desconhecidas: %u\n", dw_gpu.prims_drawn, dw_gpu.prims_unknown);
    return 0;
}
