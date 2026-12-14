/*
 * P.A.C.I.F.I.C D.R.I.V.E  -  homebrew para PS3 (PSL1GHT + tiny3D)
 * Desarrollado por Lublack766
 *
 * Fase 1: menu pulido, mundo 3D con ciclo de dia/noche, coche conducible,
 * anomalias (Tormenta de Deriva y Orbes de Interferencia) y estacion de carga.
 * Todo el contenido (modelos, texturas, nombres) es original.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <malloc.h>
#include <unistd.h>

#include <io/pad.h>
#include <tiny3d.h>

#include "font_metrics.h"
#include "font_bin.h"

/* ------------------------------------------------------------------ util */
#define PI_F 3.14159265f
#define CLAMP(v, a, b) ((v) < (a) ? (a) : ((v) > (b) ? (b) : (v)))

typedef struct { float x, y, z; } V3;
static V3 v3(float x, float y, float z) { V3 r = { x, y, z }; return r; }
static V3 vsub(V3 a, V3 b) { return v3(a.x - b.x, a.y - b.y, a.z - b.z); }
static V3 vcross(V3 a, V3 b) { return v3(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x); }
static float lerpf(float a, float b, float t) { return a + (b - a) * t; }

static unsigned hash2(int x, int z)
{
    unsigned h = (unsigned)x * 374761393u + (unsigned)z * 668265263u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}

/* ------------------------------------------------------------- texturas */
static u32 font_off = 0;

static void init_textures(void)
{
    u32 size = FONT_ATLAS_W * FONT_ATLAS_H * 4;
    u8 *mem = (u8 *)tiny3d_AllocTexture(4 * 1024 * 1024);
    if (!mem) return;
    mem = (u8 *)(((u64)mem + 15) & ~15ULL);
    memcpy(mem, font_bin, size);
    font_off = tiny3d_TextureOffset(mem);
}

/* ------------------------------------------------------------------- 2D */
#define Z2D 1.0f

static void rect(float x, float y, float w, float h, u32 top, u32 bot)
{
    tiny3d_SetPolygon(TINY3D_QUADS);
    tiny3d_VertexPos(x, y, Z2D);         tiny3d_VertexColor(top);
    tiny3d_VertexPos(x + w, y, Z2D);     tiny3d_VertexColor(top);
    tiny3d_VertexPos(x + w, y + h, Z2D); tiny3d_VertexColor(bot);
    tiny3d_VertexPos(x, y + h, Z2D);     tiny3d_VertexColor(bot);
    tiny3d_End();
}

static void rect_h(float x, float y, float w, float h, u32 left, u32 right)
{
    tiny3d_SetPolygon(TINY3D_QUADS);
    tiny3d_VertexPos(x, y, Z2D);         tiny3d_VertexColor(left);
    tiny3d_VertexPos(x + w, y, Z2D);     tiny3d_VertexColor(right);
    tiny3d_VertexPos(x + w, y + h, Z2D); tiny3d_VertexColor(right);
    tiny3d_VertexPos(x, y + h, Z2D);     tiny3d_VertexColor(left);
    tiny3d_End();
}

static float text_width(const char *s, float sc)
{
    float w = 0;
    for (; *s; s++) {
        int c = (unsigned char)*s;
        if (c < 32 || c > 126) c = 63;
        w += font_adv[c - 32] * sc;
    }
    return w;
}

static void draw_text(float x, float y, float sc, u32 col, const char *s)
{
    if (!font_off) return;
    tiny3d_SetTexture(0, font_off, FONT_ATLAS_W, FONT_ATLAS_H, FONT_ATLAS_W * 4,
                      TINY3D_TEX_FORMAT_A8R8G8B8, TEXTURE_LINEAR);
    tiny3d_SetPolygon(TINY3D_QUADS);
    for (; *s; s++) {
        int c = (unsigned char)*s;
        if (c < 32 || c > 126) c = 63;
        int i = c - 32;
        float u0 = (float)((i % FONT_COLS) * FONT_CELL_W) / FONT_ATLAS_W;
        float v0 = (float)((i / FONT_COLS) * FONT_CELL_H) / FONT_ATLAS_H;
        float u1 = u0 + (float)FONT_CELL_W / FONT_ATLAS_W;
        float v1 = v0 + (float)FONT_CELL_H / FONT_ATLAS_H;
        float w = FONT_CELL_W * sc, h = FONT_CELL_H * sc;
        tiny3d_VertexPos(x, y, Z2D);         tiny3d_VertexColor(col); tiny3d_VertexTexture(u0, v0);
        tiny3d_VertexPos(x + w, y, Z2D);     tiny3d_VertexColor(col); tiny3d_VertexTexture(u1, v0);
        tiny3d_VertexPos(x + w, y + h, Z2D); tiny3d_VertexColor(col); tiny3d_VertexTexture(u1, v1);
        tiny3d_VertexPos(x, y + h, Z2D);     tiny3d_VertexColor(col); tiny3d_VertexTexture(u0, v1);
        x += font_adv[i] * sc;
    }
    tiny3d_End();
}

static void draw_text_sh(float x, float y, float sc, u32 col, const char *s)
{
    draw_text(x + 1.5f, y + 1.5f, sc, 0x000000a0, s);
    draw_text(x, y, sc, col, s);
}

static void draw_text_c(float cx, float y, float sc, u32 col, const char *s)
{
    draw_text_sh(cx - text_width(s, sc) * 0.5f, y, sc, col, s);
}

/* --------------------------------------------------------------- camara */
static float cam_x, cam_y, cam_z, cam_ch, cam_sh, cam_cp, cam_sp;

static void cam_set(float x, float y, float z, float heading, float pitch)
{
    cam_x = x; cam_y = y; cam_z = z;
    cam_ch = cosf(heading); cam_sh = sinf(heading);
    cam_cp = cosf(pitch);   cam_sp = sinf(pitch);
}

static void to_view(float wx, float wy, float wz, float *ox, float *oy, float *oz)
{
    float dx = wx - cam_x, dy = wy - cam_y, dz = wz - cam_z;
    float xr = dx * cam_ch - dz * cam_sh;
    float zf = dx * cam_sh + dz * cam_ch;
    *ox = xr;
    *oy = dy * cam_cp + zf * cam_sp;
    *oz = -dy * cam_sp + zf * cam_cp;
}

/* --------------------------------------------------------- luz / entorno */
static float g_light[3] = { 0.4f, 0.8f, 0.4f };
static float g_amb = 0.5f, g_dif = 0.6f;
static float g_tint[3] = { 1, 1, 1 };
static float g_fog[3] = { 150, 170, 200 };
static float g_fog_near = 60.0f, g_fog_far = 330.0f;
static float g_night = 0.0f;

static u32 pack(float r, float g, float b, float a)
{
    u32 R = (u32)CLAMP(r, 0.0f, 255.0f), G = (u32)CLAMP(g, 0.0f, 255.0f);
    u32 B = (u32)CLAMP(b, 0.0f, 255.0f), A = (u32)CLAMP(a, 0.0f, 255.0f);
    return (R << 24) | (G << 16) | (B << 8) | A;
}

static void emit(V3 p, float r, float g, float b, float a, int fog)
{
    float x, y, z;
    to_view(p.x, p.y, p.z, &x, &y, &z);
    if (fog) {
        float f = CLAMP((z - g_fog_near) / (g_fog_far - g_fog_near), 0.0f, 1.0f);
        r = lerpf(r, g_fog[0], f); g = lerpf(g, g_fog[1], f); b = lerpf(b, g_fog[2], f);
    }
    tiny3d_VertexPos(x, y, z);
    tiny3d_VertexColor(pack(r, g, b, a));
}

/* triangulo con iluminacion plana (a dos caras) */
static void tri(V3 a, V3 b, V3 c, float r, float g, float bl)
{
    V3 n = vcross(vsub(b, a), vsub(c, a));
    float len = sqrtf(n.x * n.x + n.y * n.y + n.z * n.z);
    float d = 0.0f;
    if (len > 1e-6f) d = fabsf(n.x * g_light[0] + n.y * g_light[1] + n.z * g_light[2]) / len;
    float f = g_amb + g_dif * d;
    r *= f * g_tint[0]; g *= f * g_tint[1]; bl *= f * g_tint[2];
    emit(a, r, g, bl, 255, 1);
    emit(b, r, g, bl, 255, 1);
    emit(c, r, g, bl, 255, 1);
}

static void quad(V3 a, V3 b, V3 c, V3 d, float r, float g, float bl)
{
    tri(a, b, c, r, g, bl);
    tri(a, c, d, r, g, bl);
}

/* triangulo emisivo (sin luz) */
static void etri(V3 a, V3 b, V3 c, float r, float g, float bl, float al)
{
    emit(a, r, g, bl, al, 0);
    emit(b, r, g, bl, al, 0);
    emit(c, r, g, bl, al, 0);
}

/* ------------------------------------------------- objetos con transform */
typedef struct { float px, py, pz, ch, sh; } XF;

static V3 xf_pt(const XF *t, float lx, float ly, float lz)
{
    /* derecha=(cos h,0,-sin h) arriba=(0,1,0) adelante=(sin h,0,cos h) */
    return v3(t->px + lx * t->ch + lz * t->sh, t->py + ly, t->pz - lx * t->sh + lz * t->ch);
}

static void box(const XF *t, float cx, float cy, float cz, float sx, float sy, float sz,
                float r, float g, float b, int emissive)
{
    float x0 = cx - sx * 0.5f, x1 = cx + sx * 0.5f;
    float y0 = cy - sy * 0.5f, y1 = cy + sy * 0.5f;
    float z0 = cz - sz * 0.5f, z1 = cz + sz * 0.5f;
    V3 p[8] = {
        xf_pt(t, x0, y0, z0), xf_pt(t, x1, y0, z0), xf_pt(t, x1, y1, z0), xf_pt(t, x0, y1, z0),
        xf_pt(t, x0, y0, z1), xf_pt(t, x1, y0, z1), xf_pt(t, x1, y1, z1), xf_pt(t, x0, y1, z1)
    };
    static const int f[6][4] = { {0,1,2,3}, {5,4,7,6}, {4,0,3,7}, {1,5,6,2}, {3,2,6,7}, {4,5,1,0} };
    int i;
    for (i = 0; i < 6; i++) {
        if (emissive) {
            etri(p[f[i][0]], p[f[i][1]], p[f[i][2]], r, g, b, 255);
            etri(p[f[i][0]], p[f[i][2]], p[f[i][3]], r, g, b, 255);
        } else {
            quad(p[f[i][0]], p[f[i][1]], p[f[i][2]], p[f[i][3]], r, g, b);
        }
    }
}

/* cilindro con eje en X (ruedas) */
static void wheel(const XF *t, float cx, float cy, float cz, float rad, float wd, float spin)
{
    int i, n = 10;
    for (i = 0; i < n; i++) {
        float a0 = spin + i * 2 * PI_F / n, a1 = spin + (i + 1) * 2 * PI_F / n;
        float y0 = cy + sinf(a0) * rad, z0 = cz + cosf(a0) * rad;
        float y1 = cy + sinf(a1) * rad, z1 = cz + cosf(a1) * rad;
        float s = (i & 1) ? 14.0f : 22.0f;
        V3 a = xf_pt(t, cx - wd * 0.5f, y0, z0), b = xf_pt(t, cx + wd * 0.5f, y0, z0);
        V3 c = xf_pt(t, cx + wd * 0.5f, y1, z1), d = xf_pt(t, cx - wd * 0.5f, y1, z1);
        quad(a, b, c, d, s, s, s + 4);
        tri(xf_pt(t, cx + wd * 0.5f, cy, cz), b, c, 70, 72, 78);
        tri(xf_pt(t, cx - wd * 0.5f, cy, cz), a, d, 70, 72, 78);
    }
}

/* ------------------------------------------------------------ estado juego */
#define ROAD_R 140.0f
#define ROAD_HW 7.0f
#define N_ORBS 12
#define DAY_LEN 240.0f
#define STORM_CYCLE 150.0f

typedef struct {
    float x, z, h, speed, steer, energy, wheel;
    int lights, dead;
} Car;

static Car car;
static float game_time = 0.0f;
static float lightning = 0.0f, lightning_cd = 3.0f;
static float storm = 0.0f;       /* 0..1 intensidad de la tormenta */
static float orb_near = 0.0f;    /* 0..1 cercania a orbes */
static float charging = 0.0f;
static V3 orbs[N_ORBS];
static float rain_x[120], rain_y[120];

static void car_reset(void)
{
    memset(&car, 0, sizeof(car));
    car.x = ROAD_R; car.z = 0; car.h = 0.0f;   /* h=0 => adelante = +Z */
    car.energy = 100.0f;
}

static void world_init(void)
{
    int i;
    for (i = 0; i < N_ORBS; i++) {
        float a = (i + 0.5f) * 2 * PI_F / N_ORBS + (hash2(i, 7) % 100) * 0.001f;
        float rr = ROAD_R + ((int)(hash2(i, 3) % 50) - 25) * 0.6f;
        orbs[i] = v3(cosf(a) * rr, 2.0f, sinf(a) * rr);
    }
    for (i = 0; i < 120; i++) {
        rain_x[i] = (float)(hash2(i, 11) % 848);
        rain_y[i] = (float)(hash2(i, 13) % 512);
    }
    car_reset();
    game_time = 60.0f;
}

/* ----------------------------------------------- ciclo de dia y noche */
static float sun_dir[3];
static float sky_top[3], sky_bot[3];
static float day_t = 0.3f;

static void update_environment(void)
{
    float t = fmodf(game_time / DAY_LEN + 0.30f, 1.0f);
    float elev = -cosf(2 * PI_F * t);               /* -1 medianoche, +1 mediodia */
    float c = sqrtf(fmaxf(0.0f, 1.0f - elev * elev));
    float dayf = CLAMP((elev + 0.12f) / 0.45f, 0.0f, 1.0f);
    float warm = CLAMP(1.0f - fabsf(elev) * 3.2f, 0.0f, 1.0f);
    float st, i;
    day_t = t;
    sun_dir[0] = 0.5f * c; sun_dir[1] = elev; sun_dir[2] = 0.85f * c;
    g_night = 1.0f - dayf;

    /* tormenta: ocurre cada STORM_CYCLE s durante 40 s */
    st = fmodf(game_time, STORM_CYCLE);
    {
        float target = (st > 90.0f && st < 130.0f) ? 1.0f : 0.0f;
        storm = lerpf(storm, target, 0.01f);
    }

    for (i = 0; i < 3; i++) {
        static const float dt[3] = { 62, 120, 215 }, db[3] = { 185, 212, 240 };
        static const float nt[3] = { 4, 7, 22 },    nb[3] = { 16, 26, 52 };
        static const float wm[3] = { 255, 140, 70 };
        static const float stt[3] = { 38, 24, 58 }, stb[3] = { 70, 52, 96 };
        float top = lerpf(nt[(int)i], dt[(int)i], dayf);
        float bot = lerpf(nb[(int)i], db[(int)i], dayf);
        bot = lerpf(bot, wm[(int)i], warm * 0.75f);
        top = lerpf(top, wm[(int)i] * 0.35f + nt[(int)i], warm * 0.35f);
        top = lerpf(top, stt[(int)i] * (0.4f + 0.6f * dayf), storm * 0.85f);
        bot = lerpf(bot, stb[(int)i] * (0.4f + 0.6f * dayf), storm * 0.85f);
        sky_top[(int)i] = top; sky_bot[(int)i] = bot;
        g_fog[(int)i] = bot;
    }
    /* luz: sol de dia, luna de noche */
    if (elev > -0.05f) {
        g_light[0] = sun_dir[0]; g_light[1] = fmaxf(sun_dir[1], 0.15f); g_light[2] = sun_dir[2];
    } else {
        g_light[0] = -sun_dir[0]; g_light[1] = fmaxf(-sun_dir[1], 0.15f); g_light[2] = -sun_dir[2];
    }
    g_amb = lerpf(0.16f, 0.52f, dayf) * (1.0f - 0.3f * storm);
    g_dif = lerpf(0.20f, 0.62f, dayf) * (1.0f - 0.4f * storm);
    g_tint[0] = lerpf(0.55f, lerpf(1.0f, 1.12f, warm), dayf);
    g_tint[1] = lerpf(0.65f, lerpf(1.0f, 0.88f, warm), dayf);
    g_tint[2] = lerpf(1.05f, lerpf(1.0f, 0.78f, warm), dayf);
    g_fog_far = lerpf(330.0f, 150.0f, storm);
    g_fog_near = lerpf(60.0f, 25.0f, storm);

    /* relampagos */
    lightning_cd -= 1.0f / 60.0f;
    if (storm > 0.6f && lightning_cd <= 0.0f) {
        lightning = 1.0f;
        lightning_cd = 1.5f + (hash2((int)(game_time * 10), 5) % 400) * 0.01f;
    }
    lightning *= 0.90f;
}

/* ------------------------------------------------------------- dibujado 3D */
static void draw_sky(void)
{
    float hy = 500.0f * cam_sp;       /* y del horizonte en espacio vista */
    float zs = 500.0f;
    tiny3d_SetPolygon(TINY3D_QUADS);
    {
        float lt = lightning * 90.0f;
        float tr = sky_top[0] + lt, tg = sky_top[1] + lt, tb = sky_top[2] + lt;
        tiny3d_VertexPos(-900, 600, zs);  tiny3d_VertexColor(pack(tr, tg, tb, 255));
        tiny3d_VertexPos(900, 600, zs);   tiny3d_VertexColor(pack(tr, tg, tb, 255));
        tiny3d_VertexPos(900, hy, zs);    tiny3d_VertexColor(pack(sky_bot[0], sky_bot[1], sky_bot[2], 255));
        tiny3d_VertexPos(-900, hy, zs);   tiny3d_VertexColor(pack(sky_bot[0], sky_bot[1], sky_bot[2], 255));
        tiny3d_VertexPos(-900, hy, zs);   tiny3d_VertexColor(pack(sky_bot[0], sky_bot[1], sky_bot[2], 255));
        tiny3d_VertexPos(900, hy, zs);    tiny3d_VertexColor(pack(sky_bot[0], sky_bot[1], sky_bot[2], 255));
        tiny3d_VertexPos(900, -600, zs);  tiny3d_VertexColor(pack(sky_bot[0], sky_bot[1], sky_bot[2], 255));
        tiny3d_VertexPos(-900, -600, zs); tiny3d_VertexColor(pack(sky_bot[0], sky_bot[1], sky_bot[2], 255));
    }
    tiny3d_End();

    /* estrellas, sol y luna (billboards a distancia fija) */
    tiny3d_SetPolygon(TINY3D_TRIANGLES);
    {
        int i;
        float sa = CLAMP(g_night * (1.0f - storm * 0.8f), 0.0f, 1.0f) * 255.0f;
        if (sa > 4.0f) {
            for (i = 0; i < 90; i++) {
                unsigned h = hash2(i, 99);
                float az = (h % 6283) * 0.001f, el = 0.10f + ((h >> 12) % 1000) * 0.0012f;
                float dx = cosf(az) * cosf(el), dz = sinf(az) * cosf(el), dy = sinf(el);
                float x, y, z, s = 1.3f + (h % 3) * 0.5f;
                to_view(cam_x + dx * 450, cam_y + dy * 450, cam_z + dz * 450, &x, &y, &z);
                if (z > 20.0f) {
                    tiny3d_VertexPos(x - s, y - s, z); tiny3d_VertexColor(pack(255, 255, 255, sa));
                    tiny3d_VertexPos(x + s, y - s, z); tiny3d_VertexColor(pack(255, 255, 255, sa));
                    tiny3d_VertexPos(x, y + s, z);     tiny3d_VertexColor(pack(255, 255, 255, sa));
                }
            }
        }
    }
    tiny3d_End();

    tiny3d_SetPolygon(TINY3D_QUADS);
    {
        int k;
        for (k = 0; k < 2; k++) {
            float sg = k ? -1.0f : 1.0f;
            float dx = sun_dir[0] * sg, dy = sun_dir[1] * sg, dz = sun_dir[2] * sg;
            float x, y, z, s = k ? 14.0f : 22.0f;
            u32 col = k ? pack(220, 230, 255, 255) : pack(255, 235, 170, 255);
            to_view(cam_x + dx * 440, cam_y + dy * 440, cam_z + dz * 440, &x, &y, &z);
            if (z > 20.0f && dy > -0.05f && !(storm > 0.7f)) {
                tiny3d_VertexPos(x - s, y - s, z - 1); tiny3d_VertexColor(col);
                tiny3d_VertexPos(x + s, y - s, z - 1); tiny3d_VertexColor(col);
                tiny3d_VertexPos(x + s, y + s, z - 1); tiny3d_VertexColor(col);
                tiny3d_VertexPos(x - s, y + s, z - 1); tiny3d_VertexColor(col);
            }
        }
    }
    tiny3d_End();
}

static void draw_ground(void)
{
    const float T = 30.0f;
    int gx = (int)floorf(cam_x / T), gz = (int)floorf(cam_z / T), i, j;
    tiny3d_SetPolygon(TINY3D_TRIANGLES);
    for (i = -8; i <= 8; i++) {
        for (j = -8; j <= 8; j++) {
            int cx = gx + i, cz = gz + j;
            unsigned h = hash2(cx, cz);
            float n = (h % 100) * 0.01f;
            float x0 = cx * T, z0 = cz * T;
            float dx, dz, d;
            V3 a = v3(x0, 0, z0), b = v3(x0 + T, 0, z0), c = v3(x0 + T, 0, z0 + T), dd = v3(x0, 0, z0 + T);
            dx = x0 + T * 0.5f - cam_x; dz = z0 + T * 0.5f - cam_z;
            d = dx * cam_ch * 0 + sqrtf(dx * dx + dz * dz);
            if (d > 270.0f) continue;
            /* hierba oscura con variaciones y parches de tierra */
            if ((h >> 8) % 7 == 0) quad(a, b, c, dd, 70 + n * 20, 58 + n * 16, 44 + n * 10);
            else quad(a, b, c, dd, 38 + n * 22, 84 + n * 34, 46 + n * 16);
        }
    }
    tiny3d_End();
}

static void draw_road(void)
{
    int i, n = 96;
    tiny3d_SetPolygon(TINY3D_TRIANGLES);
    for (i = 0; i < n; i++) {
        float a0 = i * 2 * PI_F / n, a1 = (i + 1) * 2 * PI_F / n;
        float mx = cosf((a0 + a1) * 0.5f) * ROAD_R - cam_x, mz = sinf((a0 + a1) * 0.5f) * ROAD_R - cam_z;
        float s = (i & 1) ? 0.0f : 6.0f;
        float ro = ROAD_R + ROAD_HW, ri = ROAD_R - ROAD_HW;
        V3 o0, o1, i0, i1;
        if (mx * mx + mz * mz > 300.0f * 300.0f) continue;
        o0 = v3(cosf(a0) * ro, 0.04f, sinf(a0) * ro); o1 = v3(cosf(a1) * ro, 0.04f, sinf(a1) * ro);
        i0 = v3(cosf(a0) * ri, 0.04f, sinf(a0) * ri); i1 = v3(cosf(a1) * ri, 0.04f, sinf(a1) * ri);
        quad(i0, o0, o1, i1, 58 + s, 60 + s, 66 + s);
        /* lineas de borde */
        {
            float lo = ROAD_R + ROAD_HW - 0.5f, li = ROAD_R - ROAD_HW + 0.2f;
            V3 e0 = v3(cosf(a0) * lo, 0.06f, sinf(a0) * lo), e1 = v3(cosf(a1) * lo, 0.06f, sinf(a1) * lo);
            V3 f0 = v3(cosf(a0) * (lo + 0.3f), 0.06f, sinf(a0) * (lo + 0.3f)), f1 = v3(cosf(a1) * (lo + 0.3f), 0.06f, sinf(a1) * (lo + 0.3f));
            V3 g0 = v3(cosf(a0) * li, 0.06f, sinf(a0) * li), g1 = v3(cosf(a1) * li, 0.06f, sinf(a1) * li);
            V3 h0 = v3(cosf(a0) * (li + 0.3f), 0.06f, sinf(a0) * (li + 0.3f)), h1 = v3(cosf(a1) * (li + 0.3f), 0.06f, sinf(a1) * (li + 0.3f));
            quad(e0, f0, f1, e1, 210, 205, 190);
            quad(g0, h0, h1, g1, 210, 205, 190);
        }
        /* linea central discontinua */
        if (!(i & 1)) {
            float cr0 = ROAD_R - 0.2f, cr1 = ROAD_R + 0.2f;
            quad(v3(cosf(a0) * cr0, 0.06f, sinf(a0) * cr0), v3(cosf(a0) * cr1, 0.06f, sinf(a0) * cr1),
                 v3(cosf(a1) * cr1, 0.06f, sinf(a1) * cr1), v3(cosf(a1) * cr0, 0.06f, sinf(a1) * cr0),
                 225, 200, 90);
        }
    }
    tiny3d_End();
}

static void cone(float x, float y, float z, float rad, float hgt, float r, float g, float b)
{
    int i, n = 7;
    V3 top = v3(x, y + hgt, z);
    for (i = 0; i < n; i++) {
        float a0 = i * 2 * PI_F / n, a1 = (i + 1) * 2 * PI_F / n;
        tri(v3(x + cosf(a0) * rad, y, z + sinf(a0) * rad), v3(x + cosf(a1) * rad, y, z + sinf(a1) * rad), top, r, g, b);
    }
}

static void draw_scenery(void)
{
    const float C = 28.0f;
    int gx = (int)floorf(cam_x / C), gz = (int)floorf(cam_z / C), i, j;
    XF t;
    tiny3d_SetPolygon(TINY3D_TRIANGLES);
    for (i = -9; i <= 9; i++) {
        for (j = -9; j <= 9; j++) {
            int cx = gx + i, cz = gz + j;
            unsigned h = hash2(cx * 7 + 1, cz * 13 + 5);
            float px, pz, dr, dx, dz, s;
            if (h % 100 >= 42) continue;
            px = (cx + 0.15f + ((h >> 8) % 70) * 0.01f) * C;
            pz = (cz + 0.15f + ((h >> 16) % 70) * 0.01f) * C;
            dr = sqrtf(px * px + pz * pz);
            if (fabsf(dr - ROAD_R) < 15.0f) continue;               /* sin arboles en la carretera */
            if (fabsf(px - (ROAD_R + 22.0f)) < 6.0f && fabsf(pz) < 6.0f) continue;
            dx = px - cam_x; dz = pz - cam_z;
            if (dx * dx + dz * dz > 280.0f * 280.0f) continue;
            s = 0.8f + ((h >> 4) % 60) * 0.01f;
            t.px = px; t.py = 0; t.pz = pz; t.ch = 1; t.sh = 0;
            if (h % 5 == 0) {                                         /* roca */
                float rs = 1.2f * s;
                box(&t, 0, rs * 0.4f, 0, rs * 1.8f, rs * 0.9f, rs * 1.4f, 92, 92, 100, 0);
                box(&t, 0.3f * rs, rs * 0.9f, 0.1f * rs, rs, rs * 0.6f, rs * 0.9f, 104, 104, 112, 0);
            } else {                                                  /* pino */
                box(&t, 0, 1.2f * s, 0, 0.5f * s, 2.4f * s, 0.5f * s, 74, 50, 32, 0);
                cone(px, 1.6f * s, pz, 2.6f * s, 4.2f * s, 18, 70 + (h % 30), 40);
                cone(px, 3.6f * s, pz, 2.0f * s, 3.8f * s, 22, 86 + (h % 30), 48);
                cone(px, 5.4f * s, pz, 1.3f * s, 3.2f * s, 28, 100 + (h % 30), 56);
            }
        }
    }
    tiny3d_End();
}

static void draw_station(void)
{
    XF t = { ROAD_R + 22.0f, 0, 0, 1, 0 };
    float pulse = 0.5f + 0.5f * sinf(game_time * 4.0f);
    tiny3d_SetPolygon(TINY3D_TRIANGLES);
    box(&t, 0, 0.3f, 0, 4.0f, 0.6f, 4.0f, 70, 74, 82, 0);
    box(&t, 0, 3.0f, 0, 0.9f, 5.4f, 0.9f, 96, 100, 110, 0);
    box(&t, 0, 6.0f, 0, 2.2f, 0.7f, 2.2f, 60 + 195 * pulse * 0.2f, 255 * (0.6f + 0.4f * pulse), 220, 1);
    box(&t, 0, 0.7f, 0, 3.4f, 0.12f, 3.4f, 80, 255, 220, 1);
    tiny3d_End();
}

static void draw_orbs(void)
{
    int i;
    tiny3d_SetPolygon(TINY3D_TRIANGLES);
    for (i = 0; i < N_ORBS; i++) {
        float bob = sinf(game_time * 1.6f + i) * 0.6f;
        float r = 1.1f + 0.15f * sinf(game_time * 5.0f + i * 2.0f);
        float dx = orbs[i].x - cam_x, dz = orbs[i].z - cam_z;
        V3 c = v3(orbs[i].x, orbs[i].y + bob + 1.0f, orbs[i].z);
        V3 px = v3(c.x + r, c.y, c.z), nx = v3(c.x - r, c.y, c.z);
        V3 py = v3(c.x, c.y + r * 1.3f, c.z), ny = v3(c.x, c.y - r * 1.3f, c.z);
        V3 pz = v3(c.x, c.y, c.z + r), nz = v3(c.x, c.y, c.z - r);
        if (dx * dx + dz * dz > 260.0f * 260.0f) continue;
        etri(px, py, pz, 90, 255, 225, 255); etri(pz, py, nx, 70, 235, 205, 255);
        etri(nx, py, nz, 90, 255, 225, 255); etri(nz, py, px, 60, 220, 190, 255);
        etri(pz, ny, px, 70, 235, 205, 255); etri(nx, ny, pz, 90, 255, 225, 255);
        etri(nz, ny, nx, 60, 220, 190, 255); etri(px, ny, nz, 90, 255, 225, 255);
    }
    tiny3d_End();
}

static void draw_car(const Car *c, int with_lights)
{
    XF t;
    float spin = c->wheel;
    int lights = with_lights && c->lights;
    t.px = c->x; t.py = 0.0f; t.pz = c->z; t.ch = cosf(c->h); t.sh = sinf(c->h);
    tiny3d_SetPolygon(TINY3D_TRIANGLES);
    box(&t, 0, 0.68f, 0, 1.9f, 0.72f, 4.3f, 190, 96, 46, 0);          /* carroceria */
    box(&t, 0, 1.20f, -0.25f, 1.6f, 0.46f, 2.3f, 28, 40, 52, 0);      /* cabina cristal */
    box(&t, 0, 1.46f, -0.25f, 1.7f, 0.07f, 2.1f, 176, 88, 40, 0);     /* techo */
    box(&t, 0, 0.98f, 1.25f, 1.7f, 0.12f, 1.6f, 200, 104, 50, 0);     /* capo */
    box(&t, 0, 0.45f, 2.15f, 1.9f, 0.3f, 0.2f, 40, 40, 44, 0);        /* parachoques */
    box(&t, 0, 0.45f, -2.15f, 1.9f, 0.3f, 0.2f, 40, 40, 44, 0);
    box(&t, 0, 1.72f, -0.4f, 0.3f, 0.2f, 0.5f, 60, 255, 225, 1);      /* baliza de anomalias */
    box(&t, 0.0f, 1.6f, -1.3f, 1.2f, 0.06f, 0.5f, 40, 44, 50, 0);     /* portaequipajes */
    wheel(&t, -1.02f, 0.42f, 1.35f, 0.44f, 0.30f, spin);
    wheel(&t, 1.02f, 0.42f, 1.35f, 0.44f, 0.30f, spin);
    wheel(&t, -1.02f, 0.42f, -1.35f, 0.44f, 0.30f, spin);
    wheel(&t, 1.02f, 0.42f, -1.35f, 0.44f, 0.30f, spin);
    box(&t, -0.62f, 0.78f, 2.17f, 0.42f, 0.2f, 0.06f, lights ? 255 : 150, lights ? 244 : 140, lights ? 210 : 120, 1);
    box(&t, 0.62f, 0.78f, 2.17f, 0.42f, 0.2f, 0.06f, lights ? 255 : 150, lights ? 244 : 140, lights ? 210 : 120, 1);
    {
        float br = (c->speed < -0.1f) ? 255 : 150;
        box(&t, -0.66f, 0.80f, -2.17f, 0.4f, 0.18f, 0.06f, br, 24, 20, 1);
        box(&t, 0.66f, 0.80f, -2.17f, 0.4f, 0.18f, 0.06f, br, 24, 20, 1);
    }
    tiny3d_End();

    if (lights && g_night > 0.25f) {            /* conos de luz translucidos */
        float al = 60.0f * g_night;
        tiny3d_SetPolygon(TINY3D_TRIANGLES);
        {
            int k;
            for (k = -1; k <= 1; k += 2) {
                V3 a = xf_pt(&t, k * 0.62f, 0.78f, 2.2f);
                V3 b = xf_pt(&t, k * 0.62f - 2.8f, 0.05f, 22.0f);
                V3 d = xf_pt(&t, k * 0.62f + 2.8f, 0.05f, 22.0f);
                etri(a, b, d, 255, 240, 200, al);
            }
        }
        tiny3d_End();
    }
}

static void draw_world(int show_car, const Car *c)
{
    draw_sky();
    draw_ground();
    draw_road();
    draw_scenery();
    draw_station();
    draw_orbs();
    if (show_car) draw_car(c, 1);
}

/* ------------------------------------------------------------ proyeccion */
static void set_3d(void)
{
    MATRIX proj, id;
    proj = MatrixProjPerspective(72.0f, (Video_aspect == 1) ? 9.0f / 16.0f : 1.0f, 0.2f, 900.0f);
    id = MatrixIdentity();
    tiny3d_Project3D();
    tiny3d_SetProjectionMatrix(&proj);
    tiny3d_SetMatrixModelView(&id);
}

static void set_blend(void)
{
    tiny3d_BlendFunc(1, TINY3D_BLEND_FUNC_SRC_RGB_SRC_ALPHA | TINY3D_BLEND_FUNC_SRC_ALPHA_SRC_ALPHA,
                     TINY3D_BLEND_FUNC_DST_RGB_ONE_MINUS_SRC_ALPHA | TINY3D_BLEND_FUNC_DST_ALPHA_ZERO,
                     TINY3D_BLEND_RGB_FUNC_ADD | TINY3D_BLEND_ALPHA_FUNC_ADD);
}

/* --------------------------------------------------------------- entrada */
static padData pad_now, pad_prev;
static int pad_ok = 0;

static void pad_update(void)
{
    padInfo info;
    pad_prev = pad_now;
    memset(&pad_now, 0, sizeof(pad_now));
    ioPadGetInfo(&info);
    pad_ok = 0;
    if (info.status[0]) {
        ioPadGetData(0, &pad_now);
        pad_ok = 1;
    }
}
#define PRESSED(b) (pad_now.b && !pad_prev.b)

/* ----------------------------------------------------------------- juego */
static void update_game(void)
{
    float steer_in = 0.0f, accel = 0.0f;
    float spd_abs, cx, cz;
    int i;
    float dt = 1.0f / 60.0f;

    game_time += dt;

    if (pad_ok) {
        steer_in = ((float)pad_now.ANA_L_H - 128.0f) / 128.0f;
        if (fabsf(steer_in) < 0.12f) steer_in = 0.0f;
        if (pad_now.BTN_LEFT) steer_in = -1.0f;
        if (pad_now.BTN_RIGHT) steer_in = 1.0f;
        if (pad_now.BTN_R2 || pad_now.BTN_CROSS) accel += 1.0f;
        if (pad_now.BTN_L2 || pad_now.BTN_SQUARE) accel -= 1.0f;
        if (PRESSED(BTN_TRIANGLE)) car.lights = !car.lights;
        if (pad_now.BTN_SELECT && PRESSED(BTN_CIRCLE)) car_reset();
    }

    if (car.energy <= 0.0f) { car.dead = 1; accel = 0.0f; }
    else car.dead = 0;

    /* fisica arcade */
    if (accel > 0.0f) car.speed += 14.0f * dt * accel * (1.0f - car.speed / 48.0f);
    else if (accel < 0.0f) car.speed += (car.speed > 0.5f ? 26.0f : 9.0f) * dt * accel;
    car.speed -= car.speed * 0.35f * dt;                 /* rozamiento */
    if (car.speed > 0.0f) car.speed -= 1.0f * dt; else if (car.speed < 0.0f) car.speed += 1.0f * dt;
    car.speed = CLAMP(car.speed, -10.0f, 48.0f);
    spd_abs = fabsf(car.speed);
    car.steer = lerpf(car.steer, steer_in, 0.18f);
    {
        float turn = car.steer * 1.5f * CLAMP(spd_abs / 8.0f, 0.0f, 1.0f) * (car.speed >= 0 ? 1.0f : -1.0f);
        car.h += turn * dt;
    }
    cx = sinf(car.h); cz = cosf(car.h);
    car.x += cx * car.speed * dt;
    car.z += cz * car.speed * dt;
    car.wheel += car.speed * dt / 0.44f;

    /* mas lento fuera de la carretera */
    {
        float dr = sqrtf(car.x * car.x + car.z * car.z);
        if (fabsf(dr - ROAD_R) > ROAD_HW + 0.5f && car.speed > 18.0f) car.speed -= 20.0f * dt;
    }

    /* energia */
    if (spd_abs > 0.5f) car.energy -= (0.12f + spd_abs * 0.004f) * dt * 10.0f * 0.1f * 10.0f * 0.1f;
    if (car.lights) car.energy -= 0.015f * dt * 10.0f * 0.1f * 10.0f;

    orb_near = 0.0f;
    for (i = 0; i < N_ORBS; i++) {
        float dx = orbs[i].x - car.x, dz = orbs[i].z - car.z;
        float d = sqrtf(dx * dx + dz * dz);
        if (d < 22.0f) {
            float k = 1.0f - d / 22.0f;
            if (k > orb_near) orb_near = k;
            car.energy -= 9.0f * k * dt;
        }
    }
    {
        float dx = car.x - (ROAD_R + 22.0f), dz = car.z;
        charging = 0.0f;
        if (dx * dx + dz * dz < 64.0f) {
            charging = 1.0f;
            car.energy += 22.0f * dt;
            car.speed *= (1.0f - 1.5f * dt);
        }
    }
    car.energy = CLAMP(car.energy, 0.0f, 100.0f);
    update_environment();
}

static void draw_game_view(void)
{
    float behind = 7.5f, height = 3.2f;
    float cx = car.x - sinf(car.h) * behind, cz = car.z - cosf(car.h) * behind;
    float pitch = atan2f(height - 1.0f, behind);
    cam_set(cx, height, cz, car.h, pitch * 0.95f);
    set_3d();
    draw_world(1, &car);
}

static void draw_hud(void)
{
    char buf[64];
    int hh = (int)(day_t * 24.0f), mm = (int)((day_t * 24.0f - hh) * 60.0f);
    float e = car.energy / 100.0f;
    u32 ec = e > 0.5f ? 0x5ff0b0ff : (e > 0.2f ? 0xffd060ff : 0xff4a40ff);
    /* reloj */
    rect_h(24, 18, 190, 40, 0x000000b0, 0x00000000);
    snprintf(buf, sizeof(buf), "%02d:%02d", hh, mm);
    draw_text_sh(36, 20, 0.62f, 0xfff4d6ff, buf);
    draw_text_sh(128, 29, 0.30f, 0xc8d0dcff, g_night > 0.5f ? "NOCHE" : "DIA");
    /* energia */
    rect(34, 452, 230, 22, 0x000000b8, 0x000000b8);
    rect(37, 455, 224.0f * e, 16, ec, (ec & 0xffffff00) | 0x90);
    draw_text_sh(36, 424, 0.34f, 0xe8ecf4ff, "ENERGIA");
    /* velocidad */
    snprintf(buf, sizeof(buf), "%d", (int)(fabsf(car.speed) * 3.6f));
    draw_text_sh(700 - text_width(buf, 0.9f), 430, 0.9f, 0xffffffff, buf);
    draw_text_sh(710, 458, 0.32f, 0xc8d0dcff, "KM/H");
    /* avisos */
    if (storm > 0.4f && ((int)(game_time * 2) & 1))
        draw_text_c(424, 70, 0.46f, 0xd9a8ffff, "ANOMALIA: TORMENTA DE DERIVA");
    if (orb_near > 0.05f) {
        float a = 90.0f + 160.0f * orb_near;
        rect(0, 0, 848, 512, pack(255, 40, 40, 40.0f * orb_near), pack(255, 40, 40, 90.0f * orb_near));
        if ((int)(game_time * 6) & 1)
            draw_text_c(424, 110, 0.46f, pack(255, 120, 110, a), "INTERFERENCIA: ALEJATE DE LOS ORBES");
    }
    if (charging > 0.5f) draw_text_c(424, 150, 0.46f, 0x80ffd8ff, "ESTACION DE CARGA");
    if (car.dead) {
        rect(0, 0, 848, 512, 0x000000b0, 0x000000d8);
        draw_text_c(424, 190, 1.0f, 0xff5a4aff, "SIN ENERGIA");
        draw_text_c(424, 270, 0.42f, 0xe0e4ecff, "SELECT + CIRCULO: reiniciar   START: menu");
    }
    /* lluvia */
    if (storm > 0.2f) {
        int i, n = (int)(120 * storm);
        float a = 120.0f * storm;
        tiny3d_SetPolygon(TINY3D_QUADS);
        for (i = 0; i < n; i++) {
            float x = rain_x[i], y = rain_y[i];
            tiny3d_VertexPos(x, y, Z2D);               tiny3d_VertexColor(pack(190, 205, 255, a));
            tiny3d_VertexPos(x + 1.2f, y, Z2D);        tiny3d_VertexColor(pack(190, 205, 255, a));
            tiny3d_VertexPos(x - 5.0f, y + 26.0f, Z2D); tiny3d_VertexColor(pack(190, 205, 255, a * 0.2f));
            tiny3d_VertexPos(x - 6.2f, y + 26.0f, Z2D); tiny3d_VertexColor(pack(190, 205, 255, a * 0.2f));
            rain_y[i] += 14.0f; rain_x[i] -= 3.0f;
            if (rain_y[i] > 512.0f) { rain_y[i] = -20.0f; rain_x[i] = (float)(hash2(i, (int)(game_time * 10)) % 900); }
            if (rain_x[i] < -10.0f) rain_x[i] += 860.0f;
        }
        tiny3d_End();
    }
    if (lightning > 0.05f) rect(0, 0, 848, 512, pack(230, 235, 255, 150.0f * lightning), pack(230, 235, 255, 150.0f * lightning));
}

/* ------------------------------------------------------------------ menu */
enum { ST_MENU, ST_GAME, ST_CREDITS, ST_SOON };
static int state = ST_MENU, sel = 0;
static float menu_t = 0.0f, fade = 1.0f;
static const char *soon_text = "";
#define N_ITEMS 5
static const char *items[N_ITEMS] = {
    "UN JUGADOR", "DOS JUGADORES", "ONLINE", "CREDITOS", "SALIR"
};

static void draw_menu_scene(void)
{
    Car show;
    float a = menu_t * 0.18f;
    float tx = ROAD_R, tz = 0.0f;
    float cx = tx + sinf(a) * 9.5f, cz = tz + cosf(a) * 9.5f, cy = 2.6f;
    float dx = tx - cx, dz = tz - cz;
    memset(&show, 0, sizeof(show));
    show.x = tx; show.z = tz; show.h = 0.4f; show.lights = 1; show.wheel = menu_t * 0.5f;
    cam_set(cx, cy, cz, atan2f(dx, dz), atan2f(cy - 0.9f, sqrtf(dx * dx + dz * dz)));
    set_3d();
    draw_world(1, &show);
}

static void draw_menu_ui(void)
{
    int i;
    float pulse = 0.5f + 0.5f * sinf(menu_t * 2.2f);
    rect_h(0, 0, 440, 512, 0x000000d8, 0x00000000);
    rect(0, 0, 848, 4, 0x80ffd8ff, 0x80ffd800);
    /* titulo */
    draw_text_sh(40, 28, 0.92f, 0xfff4d6ff, "P.A.C.I.F.I.C");
    draw_text_sh(40, 82, 0.92f, 0x78ffe1ff, "D.R.I.V.E");
    draw_text_sh(42, 142, 0.30f, 0xc4ccd8ff, "Patrulla de Anomalias, Contencion e Inspeccion");
    draw_text_sh(42, 158, 0.30f, 0xc4ccd8ff, "de la Frontera, Investigacion y Carreteras");
    for (i = 0; i < N_ITEMS; i++) {
        float y = 205.0f + i * 46.0f;
        u32 col = 0xaab2c0ff;
        if (i == sel) {
            rect_h(26, y - 4, 360, 42, pack(80, 255, 216, 70 + 60 * pulse), 0x00000000);
            rect(26, y - 4, 4, 42, 0x80ffd8ff, 0x80ffd8ff);
            col = 0xffffffff;
        }
        draw_text_sh(48, y, 0.58f, col, items[i]);
        if (i == 1 || i == 2) draw_text_sh(262, y + 12, 0.28f, 0xffc060ff, "EN DESARROLLO");
    }
    if (!pad_ok) draw_text_sh(40, 450, 0.34f, 0xff8070ff, "CONECTA UN MANDO PARA JUGAR");
    else draw_text_sh(40, 450, 0.30f, 0xaab2c0ff, "ARRIBA/ABAJO: mover    X: elegir");
    draw_text_sh(40, 478, 0.34f, 0xe0e4ecff, "Desarrollado por Lublack766");
    draw_text_sh(660, 484, 0.26f, 0x9aa2b0ff, "v0.1 fase 1");
}

static void draw_overlay_box(const char *title, const char *l1, const char *l2, const char *l3, const char *l4)
{
    rect(120, 110, 608, 290, 0x0a0e18ecU, 0x060810f4U);
    rect(120, 110, 608, 4, 0x80ffd8ff, 0x80ffd8ff);
    draw_text_c(424, 128, 0.6f, 0xfff4d6ff, title);
    draw_text_c(424, 208, 0.34f, 0xe0e4ecff, l1);
    draw_text_c(424, 238, 0.34f, 0xe0e4ecff, l2);
    draw_text_c(424, 268, 0.34f, 0xe0e4ecff, l3);
    draw_text_c(424, 298, 0.34f, 0xe0e4ecff, l4);
    draw_text_c(424, 356, 0.30f, 0x78ffe1ff, "Pulsa O para volver");
}

/* ------------------------------------------------------------------ main */
int main(int argc, const char *argv[])
{
    (void)argc; (void)argv;
    ioPadInit(7);
    tiny3d_Init(8 * 1024 * 1024);
    init_textures();
    world_init();
    update_environment();

    while (1) {
        pad_update();
        menu_t += 1.0f / 60.0f;

        if (state == ST_MENU) {
            game_time += 1.0f / 60.0f * 6.0f;          /* el menu muestra el ciclo dia/noche rapido */
            update_environment();
            if (PRESSED(BTN_DOWN)) sel = (sel + 1) % N_ITEMS;
            if (PRESSED(BTN_UP)) sel = (sel + N_ITEMS - 1) % N_ITEMS;
            if (PRESSED(BTN_CROSS)) {
                if (sel == 0) { world_init(); state = ST_GAME; fade = 1.0f; }
                else if (sel == 1) { state = ST_SOON; soon_text = "2"; }
                else if (sel == 2) { state = ST_SOON; soon_text = "3"; }
                else if (sel == 3) state = ST_CREDITS;
                else if (sel == 4) exit(0);
            }
        } else if (state == ST_GAME) {
            update_game();
            if (PRESSED(BTN_START)) { state = ST_MENU; fade = 1.0f; }
        } else {
            if (PRESSED(BTN_CIRCLE) || PRESSED(BTN_CROSS)) state = ST_MENU;
            game_time += 1.0f / 60.0f * 6.0f;
            update_environment();
        }

        if (fade > 0.0f) fade -= 0.03f;

        tiny3d_Clear(0xff0a1020, TINY3D_CLEAR_ALL);
        set_blend();

        if (state == ST_GAME) {
            draw_game_view();
            tiny3d_Project2D();
            draw_hud();
        } else {
            draw_menu_scene();
            tiny3d_Project2D();
            if (state == ST_MENU) draw_menu_ui();
            else if (state == ST_CREDITS)
                draw_overlay_box("CREDITOS", "P.A.C.I.F.I.C D.R.I.V.E",
                                 "Desarrollado por Lublack766",
                                 "Homebrew para PS3 (PSL1GHT + tiny3D)",
                                 "Todo el contenido es original");
            else
                draw_overlay_box("EN DESARROLLO",
                                 soon_text[0] == '2' ? "Pantalla dividida para 2 jugadores" : "Salas online: privadas con codigo y publicas",
                                 soon_text[0] == '2' ? "llegara en la fase 3." : "llegaran en la fase 4.",
                                 "La fase 1 incluye conduccion, ciclo de dia y noche,",
                                 "tormenta de deriva y orbes de interferencia.");
        }
        if (fade > 0.0f) rect(0, 0, 848, 512, pack(0, 0, 0, 255 * fade), pack(0, 0, 0, 255 * fade));

        tiny3d_Flip();
    }
    return 0;
}
