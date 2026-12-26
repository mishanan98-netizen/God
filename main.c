// Ash Warden: прототип 3D-слэшера для PSP
#include <pspkernel.h>
#include <pspdisplay.h>
#include <pspctrl.h>
#include <pspgu.h>
#include <pspgum.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

PSP_MODULE_INFO("AshWarden", 0, 1, 0);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER | THREAD_ATTR_VFPU);

#define MAXE 5
#define WAVES 3
#define VFMT (GU_COLOR_8888 | GU_VERTEX_32BITF)
#define SKIN 0xff90b8e0

typedef struct { unsigned int c; float x, y, z; } V;
typedef struct { float x, z, yaw, kx, kz; int hp, wind, cool, stun; } Enemy;
typedef struct { float x, z, yaw; int hp, en, atk, heavy, step, chain, dodge, inv, burst, hits, hitsT; } Hero;

static unsigned int __attribute__((aligned(16))) list[262144];
static volatile int running = 1;
static Enemy foe[MAXE];
static Hero p;
static int wave, state, tick;   // state: 0 бой, 1 поражение, 2 победа
static float cam;

static int exit_cb(int a, int b, void *c) { running = 0; return 0; }

static int cb_thread(SceSize args, void *argp) {
    sceKernelRegisterExitCallback(sceKernelCreateCallback("exit", exit_cb, NULL));
    sceKernelSleepThreadCB();
    return 0;
}

static void init(void) {
    int th = sceKernelCreateThread("cb", cb_thread, 0x11, 0xFA0, 0, NULL);
    if (th >= 0) sceKernelStartThread(th, 0, NULL);
    sceCtrlSetSamplingCycle(0);
    sceCtrlSetSamplingMode(PSP_CTRL_MODE_ANALOG);
    sceGuInit();
    sceGuStart(GU_DIRECT, list);
    sceGuDrawBuffer(GU_PSM_8888, (void *)0, 512);
    sceGuDispBuffer(480, 272, (void *)0x88000, 512);
    sceGuDepthBuffer((void *)0x110000, 512);
    sceGuOffset(2048 - 240, 2048 - 136);
    sceGuViewport(2048, 2048, 480, 272);
    sceGuDepthRange(65535, 0);
    sceGuScissor(0, 0, 480, 272);
    sceGuEnable(GU_SCISSOR_TEST);
    sceGuDepthFunc(GU_GEQUAL);
    sceGuEnable(GU_DEPTH_TEST);
    sceGuEnable(GU_CLIP_PLANES);
    sceGuShadeModel(GU_SMOOTH);
    sceGuFinish();
    sceGuSync(0, 0);
    sceDisplayWaitVblankStart();
    sceGuDisplay(GU_TRUE);
}

/* ---------- 3D ---------- */
static unsigned int shade(unsigned int c, int k) {
    unsigned int r = ((c & 255) * k) >> 8;
    unsigned int g = (((c >> 8) & 255) * k) >> 8;
    unsigned int b = (((c >> 16) & 255) * k) >> 8;
    return 0xff000000 | (b << 16) | (g << 8) | r;
}

static void box(float x, float y, float z, float w, float h, float d, unsigned int c) {
    static const unsigned char face[6][4] = {{2,3,7,6},{4,5,7,6},{1,5,7,3},{0,4,6,2},{0,1,3,2},{0,1,5,4}};
    static const int light[6] = {256, 215, 185, 170, 140, 100}, tri[6] = {0,1,2,0,2,3};
    V *v = sceGuGetMemory(36 * sizeof(V));
    for (int n = 0; n < 36; n++) {
        int k = face[n / 6][tri[n % 6]];
        v[n].c = shade(c, light[n / 6]);
        v[n].x = x + ((k & 1) ? w : -w) * 0.5f;
        v[n].y = y + ((k & 2) ? h : -h) * 0.5f;
        v[n].z = z + ((k & 4) ? d : -d) * 0.5f;
    }
    sceGumDrawArray(GU_TRIANGLES, VFMT | GU_TRANSFORM_3D, 36, 0, v);
}

static void shift(float x, float y, float z) {
    ScePspFVector3 t = {x, y, z};
    sceGumTranslate(&t);
}

static void place(float x, float z, float yaw) {
    sceGumMatrixMode(GU_MODEL);
    sceGumLoadIdentity();
    shift(x, 0, z);
    sceGumRotateY(yaw);
}

static void arena(void) {
    static const int tri[6] = {0,1,2,0,2,3};
    static const float qx[4] = {0,2,2,0}, qz[4] = {0,0,2,2};
    V *v = sceGuGetMemory(12 * 12 * 6 * sizeof(V));
    for (int n = 0; n < 12 * 12 * 6; n++) {
        int i = n / 6 % 12, j = n / 72, k = tri[n % 6];
        v[n].c = ((i + j) & 1) ? 0xff5a5058 : 0xff463e44;
        v[n].x = -12 + i * 2 + qx[k];
        v[n].y = 0;
        v[n].z = -12 + j * 2 + qz[k];
    }
    place(0, 0, 0);
    sceGumDrawArray(GU_TRIANGLES, VFMT | GU_TRANSFORM_3D, 12 * 12 * 6, 0, v);
    for (int s = -1; s <= 1; s += 2) {
        for (int i = 0; i < 6; i++) {
            float a = -10 + i * 4;
            box(a, 0.25f, s * 12.3f, 3.9f, 0.5f, 0.6f, 0xff6a6a72);
            box(s * 12.3f, 0.25f, a, 0.6f, 0.5f, 3.9f, 0xff6a6a72);
        }
        for (int t = -1; t <= 1; t += 2) {
            box(s * 12.3f, 1.8f, t * 12.3f, 1.2f, 3.6f, 1.2f, 0xff7a7a85);
            box(s * 12.3f, 3.85f, t * 12.3f, 0.6f, 0.5f, 0.6f, 0xff20a0ff);
        }
    }
}

static void draw_hero(void) {
    if (p.inv && !p.dodge && (tick & 4)) return;    // мигает после урона
    place(p.x, p.z, p.yaw);
    if (p.dodge) {
        shift(0, 0.9f, 0);
        sceGumRotateX((18 - p.dodge) * 0.349f);
        shift(0, -0.9f, 0);
    }
    box(-0.22f, 0.35f, 0, 0.3f, 0.7f, 0.35f, 0xff3a3040);
    box(0.22f, 0.35f, 0, 0.3f, 0.7f, 0.35f, 0xff3a3040);
    box(0, 1.08f, 0, 0.85f, 0.75f, 0.5f, 0xffa07850);
    box(0, 0.72f, 0, 0.88f, 0.13f, 0.53f, 0xff30b0e0);
    box(0, 1.0f, -0.31f, 0.7f, 0.95f, 0.08f, 0xff606010);
    box(0, 1.68f, 0, 0.45f, 0.45f, 0.45f, SKIN);
    box(0, 1.94f, 0, 0.53f, 0.16f, 0.53f, 0xffc0b0a0);
    box(0, 2.1f, 0, 0.1f, 0.2f, 0.5f, 0xffd0d020);
    box(0.55f, 1.05f, 0, 0.2f, 0.65f, 0.22f, SKIN);

    shift(-0.55f, 1.25f, 0);                         // рука с молотом
    if (p.atk && p.heavy) {
        sceGumRotateX(p.atk > 14 ? -2.4f * (34 - p.atk) / 20.0f :
                      p.atk > 10 ? -2.4f + (14 - p.atk) * 0.75f : 0.6f);
    } else if (p.atk) {
        float a = -1.9f + (16 - p.atk) * 0.22f;
        sceGumRotateY(p.step == 2 ? -a - 0.6f : a);
    } else {
        sceGumRotateX(0.5f);
    }
    box(0, 0, 0.22f, 0.22f, 0.22f, 0.45f, SKIN);
    box(0, 0, 0.9f, 0.1f, 0.1f, 1.2f, 0xff305070);
    box(0, 0, 1.55f, 0.7f, 0.42f, 0.42f, 0xffd8c8b8);
    box(0, 0, 1.55f, 0.2f, 0.46f, 0.46f, 0xffd0d020);
}

static void draw_enemy(Enemy *e) {
    place(e->x, e->z, e->yaw);
    unsigned int c = e->stun > 8 ? 0xffffffff : (e->wind && (tick & 4)) ? 0xff3030d0 : 0xff403848;
    float arm = e->wind ? 1.55f : 0.75f;            // замах = руки вверх
    box(-0.25f, 0.2f, 0, 0.3f, 0.4f, 0.35f, c);
    box(0.25f, 0.2f, 0, 0.3f, 0.4f, 0.35f, c);
    box(0, 0.85f, 0, 0.95f, 0.9f, 0.65f, c);
    box(0, 1.48f, 0.05f, 0.5f, 0.38f, 0.5f, c);
    box(-0.12f, 1.52f, 0.31f, 0.1f, 0.08f, 0.04f, 0xff1090ff);
    box(0.12f, 1.52f, 0.31f, 0.1f, 0.08f, 0.04f, 0xff1090ff);
    box(-0.65f, arm, 0.1f, 0.3f, 0.75f, 0.35f, c);
    box(0.65f, arm, 0.1f, 0.3f, 0.75f, 0.35f, c);
    box(0, 2.05f, 0, e->hp * 0.015f, 0.09f, 0.09f, 0xff2060ff);
}

/* ---------- HUD ---------- */
static void rect(int x, int y, int w, int h, unsigned int c) {
    V *v = sceGuGetMemory(2 * sizeof(V));
    v[0].c = v[1].c = c;
    v[0].x = x;     v[0].y = y;     v[0].z = 0;
    v[1].x = x + w; v[1].y = y + h; v[1].z = 0;
    sceGuDrawArray(GU_SPRITES, VFMT | GU_TRANSFORM_2D, 2, 0, v);
}

static void text(int x, int y, int s, unsigned int c, const char *t) {
    static const unsigned short dig[10] = {075557,026227,071747,071717,055711,074717,074757,071111,075757,075717};
    static const unsigned short abc[26] = {025755,065656,034443,065556,074747,074744,034553,055755,072227,
        011152,055655,044447,057755,065555,025552,065644,025573,065655,034216,072222,055557,055552,
        055775,055255,055222,071247};
    for (; *t; t++, x += 4 * s) {
        unsigned short g = 0;
        if (*t >= '0' && *t <= '9') g = dig[*t - '0'];
        else if (*t >= 'A' && *t <= 'Z') g = abc[*t - 'A'];
        for (int i = 0; i < 15; i++)
            if (g & (1 << (14 - i))) rect(x + (i % 3) * s, y + (i / 3) * s, s, s, c);
    }
}

static void hud(void) {
    char s[24];
    sceGuDisable(GU_DEPTH_TEST);
    text(8, 9, 2, 0xffffffff, "HP");
    rect(30, 8, 154, 12, 0xff101010);
    rect(32, 10, p.hp * 3 / 2, 8, 0xff60d050);
    text(8, 25, 2, 0xffffffff, "EN");
    rect(30, 24, 104, 12, 0xff101010);
    rect(32, 26, p.en, 8, p.en >= 50 ? 0xff20d0ff : 0xff107090);
    sprintf(s, "WAVE %d", wave);
    text(422, 9, 2, 0xffffffff, s);
    if (p.hits > 1) {
        sprintf(s, "%d HITS", p.hits);
        text(390, 70, 3, 0xff20d0ff, s);
    }
    text(8, 258, 2, 0xffc0c0c0, "SQUARE HIT  TRIANGLE SMASH  X ROLL  O BLAST");
    if (state) {
        rect(120, 96, 240, 80, 0xff181014);
        if (state == 2) text(184, 110, 4, 0xff20d0ff, "YOU WIN");
        else text(192, 110, 4, 0xff3030e0, "DEFEAT");
        text(196, 150, 2, 0xffffffff, "PRESS START");
    }
    sceGuEnable(GU_DEPTH_TEST);
}

/* ---------- игра ---------- */
static float clampf(float v) { return v < -11.3f ? -11.3f : v > 11.3f ? 11.3f : v; }

static void spawn(void) {
    memset(foe, 0, sizeof(foe));
    for (int i = 0; i < 2 + wave; i++) {
        float a = 6.2832f * i / (2 + wave) + wave;
        foe[i].x = sinf(a) * 9;
        foe[i].z = cosf(a) * 9;
        foe[i].hp = 40 + wave * 10;
        foe[i].cool = 60 + i * 20;
    }
}

static void reset(void) {
    memset(&p, 0, sizeof(p));
    p.hp = 100;
    p.en = 50;
    wave = 1;
    state = 0;
    cam = 0;
    spawn();
}

static void strike(float range, float arc, int dmg, float push) {
    float fx = sinf(p.yaw), fz = cosf(p.yaw);
    for (int i = 0; i < MAXE; i++) {
        Enemy *e = &foe[i];
        float dx = e->x - p.x, dz = e->z - p.z, d = sqrtf(dx * dx + dz * dz) + 0.001f;
        if (e->hp <= 0 || d > range || (dx * fx + dz * fz) / d < arc) continue;
        e->hp -= dmg;
        e->kx = dx / d * push;
        e->kz = dz / d * push;
        e->stun = 14;
        e->wind = 0;
        p.hits++;
        p.hitsT = 90;
        p.en = p.en + 5 > 100 ? 100 : p.en + 5;
    }
}

static void update(SceCtrlData *pad, unsigned int pressed) {
    static unsigned int buf;
    float ax = (pad->Lx - 128) / 127.0f, ay = (pad->Ly - 128) / 127.0f;
    if (ax * ax + ay * ay < 0.09f) ax = ay = 0;
    if (pad->Buttons & PSP_CTRL_LEFT) ax = -1;
    if (pad->Buttons & PSP_CTRL_RIGHT) ax = 1;
    if (pad->Buttons & PSP_CTRL_UP) ay = -1;
    if (pad->Buttons & PSP_CTRL_DOWN) ay = 1;
    if (pad->Buttons & PSP_CTRL_LTRIGGER) cam += 0.04f;
    if (pad->Buttons & PSP_CTRL_RTRIGGER) cam -= 0.04f;
    float mx = -cosf(cam) * ax - sinf(cam) * ay;
    float mz = sinf(cam) * ax - cosf(cam) * ay;
    int moving = mx != 0 || mz != 0;

    if (p.chain) p.chain--; else p.step = 0;
    if (p.inv) p.inv--;
    if (p.burst) p.burst--;
    if (p.hitsT) p.hitsT--; else p.hits = 0;

    buf |= pressed;
    if (!p.atk && !p.dodge) {
        if (moving) p.yaw = atan2f(mx, mz);
        if (buf & PSP_CTRL_CROSS) {
            p.dodge = 18;
            if (p.inv < 18) p.inv = 18;
        } else if (buf & PSP_CTRL_SQUARE) {
            p.heavy = 0;
            p.step = p.step % 3 + 1;
            p.atk = 16;
            p.chain = 40;
        } else if (buf & PSP_CTRL_TRIANGLE) {
            p.heavy = 1;
            p.atk = 34;
            p.step = 0;
        } else if ((buf & PSP_CTRL_CIRCLE) && p.en >= 50) {
            p.en -= 50;
            p.burst = 24;
            strike(6, -2, 35, 0.6f);
        } else if (moving) {
            p.x += mx * 0.11f;
            p.z += mz * 0.11f;
        }
        buf = 0;
    }
    if (p.atk) {
        p.atk--;
        if (!p.heavy && p.atk == 8)
            strike(2.6f, 0.3f, p.step == 3 ? 18 : 10, p.step == 3 ? 0.4f : 0.15f);
        if (p.heavy && p.atk == 10) strike(3.2f, 0, 28, 0.5f);
    }
    if (p.dodge) {
        p.dodge--;
        p.x += sinf(p.yaw) * 0.22f;
        p.z += cosf(p.yaw) * 0.22f;
    }
    p.x = clampf(p.x);
    p.z = clampf(p.z);

    int alive = 0;
    for (int i = 0; i < MAXE; i++) {
        Enemy *e = &foe[i];
        if (e->hp <= 0) continue;
        alive++;
        float dx = p.x - e->x, dz = p.z - e->z, d = sqrtf(dx * dx + dz * dz) + 0.001f;
        e->x += e->kx;
        e->z += e->kz;
        e->kx *= 0.85f;
        e->kz *= 0.85f;
        if (e->cool) e->cool--;
        if (e->stun) {
            e->stun--;
        } else {
            e->yaw = atan2f(dx, dz);
            if (e->wind) {
                if (--e->wind == 0) {
                    e->cool = 70;
                    if (d < 2.1f && !p.inv) { p.hp -= 8; p.inv = 30; p.hits = 0; }
                }
            } else if (d > 1.5f) {
                e->x += dx / d * 0.045f;
                e->z += dz / d * 0.045f;
            } else if (!e->cool) {
                e->wind = 32;
            }
        }
        for (int j = 0; j < MAXE; j++) {
            float sx = e->x - foe[j].x, sz = e->z - foe[j].z, d2 = sqrtf(sx * sx + sz * sz);
            if (j != i && foe[j].hp > 0 && d2 < 1.2f && d2 > 0.001f) {
                e->x += sx / d2 * 0.04f;
                e->z += sz / d2 * 0.04f;
            }
        }
        e->x = clampf(e->x);
        e->z = clampf(e->z);
    }
    if (p.hp <= 0) {
        p.hp = 0;
        state = 1;
    } else if (!alive) {
        if (wave == WAVES) {
            state = 2;
        } else {
            wave++;
            p.hp = p.hp + 25 > 100 ? 100 : p.hp + 25;
            spawn();
        }
    }
}

int main(void) {
    SceCtrlData pad;
    unsigned int old = 0;
    init();
    reset();
    while (running) {
        sceCtrlReadBufferPositive(&pad, 1);
        unsigned int pressed = pad.Buttons & ~old;
        old = pad.Buttons;
        if (!state) update(&pad, pressed);
        else if (pressed & PSP_CTRL_START) reset();
        tick++;

        sceGuStart(GU_DIRECT, list);
        sceGuClearColor(0xff30181c);
        sceGuClearDepth(0);
        sceGuClear(GU_COLOR_BUFFER_BIT | GU_DEPTH_BUFFER_BIT);
        sceGumMatrixMode(GU_PROJECTION);
        sceGumLoadIdentity();
        sceGumPerspective(55.0f, 16.0f / 9.0f, 0.5f, 100.0f);
        sceGumMatrixMode(GU_VIEW);
        sceGumLoadIdentity();
        ScePspFVector3 eye = {p.x - sinf(cam) * 9, 7, p.z - cosf(cam) * 9};
        ScePspFVector3 at = {p.x, 0.8f, p.z}, up = {0, 1, 0};
        sceGumLookAt(&eye, &at, &up);

        arena();
        draw_hero();
        for (int i = 0; i < MAXE; i++)
            if (foe[i].hp > 0) draw_enemy(&foe[i]);
        if (p.burst) {
            float r = (24 - p.burst) * 0.26f;
            place(p.x, p.z, 0);
            for (int i = 0; i < 16; i++)
                box(sinf(i * 0.3927f) * r, 0.35f, cosf(i * 0.3927f) * r, 0.3f, 0.7f, 0.3f, 0xffffe060);
        }
        hud();

        sceGuFinish();
        sceGuSync(0, 0);
        sceDisplayWaitVblankStart();
        sceGuSwapBuffers();
    }
    sceGuTerm();
    sceKernelExitGame();
    return 0;
}
