/**
 * STARDUST NOVA — PS Vita Space Shooter
 * =======================================
 * Controls:
 *   Left Stick / D-Pad   — Move ship
 *   Cross (×)            — Fire bullet
 *   Square (■)           — Fire missile (slow but wide)
 *   R-Trigger            — Shield (limited energy)
 *   Start                — Pause / Resume
 *   Select               — Quit to LiveArea
 *
 * Build with VitaSDK:
 *   arm-vita-eabi-gcc main.c -o eboot.elf \
 *     -I$VITASDK/arm-vita-eabi/include \
 *     -L$VITASDK/arm-vita-eabi/lib \
 *     -lSceDisplay_stub -lSceCtrl_stub -lSceSysmodule_stub \
 *     -lSceGxm_stub -lmath -Wl,-q
 *   vita-elf-create eboot.elf eboot.velf
 *   vita-make-fself eboot.velf eboot.bin
 */

#include <psp2/kernel/processmgr.h>
#include <psp2/ctrl.h>
#include <psp2/display.h>
#include <psp2/gxm.h>
#include <psp2/types.h>
#include <string.h>
#include <stdlib.h>
#include <math.h>
#include <stdio.h>

/* ─── Screen ─────────────────────────────────────────────── */
#define SCR_W   960
#define SCR_H   544
#define PITCH   960

/* ─── Game constants ─────────────────────────────────────── */
#define MAX_BULLETS   32
#define MAX_ENEMIES   24
#define MAX_PARTICLES 128
#define MAX_STARS     200
#define PLAYER_SPEED  5.0f
#define BULLET_SPEED  12.0f
#define ENEMY_SPEED   2.2f
#define FIRE_COOLDOWN 8       /* frames */
#define SHIELD_MAX    300
#define SHIELD_REGEN  1

/* ─── Colour helpers (RGBA8888 → display format) ─────────── */
typedef unsigned int u32;
#define RGBA(r,g,b,a) (((a)<<24)|((b)<<16)|((g)<<8)|(r))
#define RGB(r,g,b)    RGBA(r,g,b,0xFF)

static const u32 COL_BG         = RGB(2,   3,  18);
static const u32 COL_SHIP       = RGB(0, 210, 255);
static const u32 COL_SHIP_DARK  = RGB(0, 100, 180);
static const u32 COL_BULLET     = RGB(255, 240,  60);
static const u32 COL_ENEMY      = RGB(255,  60,  80);
static const u32 COL_ENEMY_DARK = RGB(140,  10,  20);
static const u32 COL_SHIELD     = RGBA(0, 160, 255, 100);
static const u32 COL_PARTICLE   = RGB(255, 180,  60);
static const u32 COL_HUD        = RGB(0,  220, 255);
static const u32 COL_WHITE      = RGB(255, 255, 255);
static const u32 COL_RED        = RGB(255,  50,  50);
static const u32 COL_GREEN      = RGB( 50, 220,  80);

/* ─── Types ──────────────────────────────────────────────── */
typedef struct { float x, y; int  alive; float vx, vy; } Bullet;
typedef struct { float x, y; int  alive; int   hp;  float vy; int type; } Enemy;
typedef struct { float x, y; float vx, vy; int life; u32 color; } Particle;
typedef struct { float x, y; int brightness; } Star;

/* ─── Globals ────────────────────────────────────────────── */
static u32 *framebuf;

static float   px, py;           /* player pos */
static int     pshield;
static int     pfire_cd;
static int     plives;
static long    score;
static int     wave;
static int     paused;
static int     game_over;

static Bullet   bullets[MAX_BULLETS];
static Enemy    enemies[MAX_ENEMIES];
static Particle particles[MAX_PARTICLES];
static Star     stars[MAX_STARS];

/* ─── Pixel drawing ──────────────────────────────────────── */
static inline void put_pixel(int x, int y, u32 col) {
    if ((unsigned)x < SCR_W && (unsigned)y < SCR_H)
        framebuf[y * PITCH + x] = col;
}

static void fill_rect(int x, int y, int w, int h, u32 col) {
    for (int dy = 0; dy < h; dy++)
        for (int dx = 0; dx < w; dx++)
            put_pixel(x+dx, y+dy, col);
}

/* Bresenham circle */
static void draw_circle(int cx, int cy, int r, u32 col) {
    int x = r, y = 0, err = 0;
    while (x >= y) {
        put_pixel(cx+x, cy+y, col); put_pixel(cx+y, cy+x, col);
        put_pixel(cx-y, cy+x, col); put_pixel(cx-x, cy+y, col);
        put_pixel(cx-x, cy-y, col); put_pixel(cx-y, cy-x, col);
        put_pixel(cx+y, cy-x, col); put_pixel(cx+x, cy-y, col);
        y++; err += 2*y+1;
        if (err > 2*x) { x--; err -= 2*x+1; }
    }
}

static void fill_circle(int cx, int cy, int r, u32 col) {
    for (int dy = -r; dy <= r; dy++)
        for (int dx = -r; dx <= r; dx++)
            if (dx*dx + dy*dy <= r*r)
                put_pixel(cx+dx, cy+dy, col);
}

/* Simple 5×7 font (digits 0-9 and A-Z subset) */
static const unsigned char FONT5[128][5] = {
  /* 0x30 '0' */ [0x30]={0x7E,0x81,0x81,0x81,0x7E},
  [0x31]={0x00,0x41,0xFF,0x01,0x00},
  [0x32]={0x43,0x85,0x89,0x91,0x61},
  [0x33]={0x42,0x81,0x91,0xB1,0xCE},
  [0x34]={0x18,0x28,0x48,0xFF,0x08},
  [0x35]={0xF2,0x91,0x91,0x91,0x8E},
  [0x36]={0x3E,0x51,0x91,0x91,0x0E},
  [0x37]={0x80,0x8F,0x90,0xA0,0xC0},
  [0x38]={0x6E,0x91,0x91,0x91,0x6E},
  [0x39]={0x70,0x89,0x89,0x8A,0x7C},
  [0x41]={0x7F,0x88,0x88,0x88,0x7F}, /* A */
  [0x42]={0xFF,0x91,0x91,0x91,0x6E},
  [0x43]={0x7E,0x81,0x81,0x81,0x42},
  [0x44]={0xFF,0x81,0x81,0x42,0x3C},
  [0x45]={0xFF,0x91,0x91,0x91,0x81},
  [0x46]={0xFF,0x90,0x90,0x90,0x80},
  [0x47]={0x7E,0x81,0x89,0x89,0x4F},
  [0x48]={0xFF,0x10,0x10,0x10,0xFF},
  [0x49]={0x81,0xFF,0x81,0x00,0x00},
  [0x4C]={0xFF,0x01,0x01,0x01,0x01},
  [0x4D]={0xFF,0x40,0x20,0x40,0xFF},
  [0x4E]={0xFF,0x40,0x20,0x10,0xFF},
  [0x4F]={0x7E,0x81,0x81,0x81,0x7E},
  [0x50]={0xFF,0x88,0x88,0x88,0x70},
  [0x52]={0xFF,0x88,0x8C,0x8A,0x71},
  [0x53]={0x62,0x91,0x91,0x91,0x4E},
  [0x54]={0x80,0x80,0xFF,0x80,0x80},
  [0x55]={0xFE,0x01,0x01,0x01,0xFE},
  [0x56]={0xF0,0x0C,0x03,0x0C,0xF0},
  [0x57]={0xFF,0x02,0x0C,0x02,0xFF},
  [0x58]={0xC3,0x24,0x18,0x24,0xC3},
  [0x59]={0xE0,0x10,0x0F,0x10,0xE0},
  [0x5A]={0x87,0x89,0x91,0xA1,0xC1},
  [0x20]={0,0,0,0,0},              /* space */
  [0x2F]={0x01,0x06,0x18,0x60,0x80}, /* / */
  [0x3A]={0x00,0x36,0x36,0x00,0x00}, /* : */
  [0x2D]={0x10,0x10,0x10,0x10,0x10}, /* - */
};

static void draw_char(int x, int y, char c, u32 col, int scale) {
    const unsigned char *bmp = FONT5[(unsigned char)c];
    for (int col_i = 0; col_i < 5; col_i++)
        for (int row = 0; row < 7; row++)
            if (bmp[col_i] & (1 << row))
                fill_rect(x + col_i*scale, y + row*scale, scale, scale, col);
}

static void draw_text(int x, int y, const char *str, u32 col, int scale) {
    for (; *str; str++, x += (5+1)*scale)
        draw_char(x, y, *str, col, scale);
}

/* ─── Particle system ────────────────────────────────────── */
static void spawn_particles(float x, float y, int n, u32 col) {
    for (int i = 0; i < MAX_PARTICLES && n > 0; i++) {
        if (particles[i].life <= 0) {
            float angle = (rand() % 628) / 100.0f;
            float speed = 1.0f + (rand()%40)/10.0f;
            particles[i].x    = x;
            particles[i].y    = y;
            particles[i].vx   = cosf(angle)*speed;
            particles[i].vy   = sinf(angle)*speed;
            particles[i].life = 20 + rand()%20;
            particles[i].color= col;
            n--;
        }
    }
}

/* ─── Ship drawing ────────────────────────────────────────── */
static void draw_ship(int cx, int cy) {
    /* Thrust flame */
    int fh = 4 + rand()%5;
    fill_rect(cx-3, cy+10, 6, fh, RGB(255,140,0));
    fill_rect(cx-2, cy+10, 4, fh-2, RGB(255,255,80));

    /* Body */
    for (int i = 0; i < 14; i++) {
        int hw = 1 + (i < 8 ? i/2 : (14-i)/1);
        u32 c  = (i < 5) ? COL_SHIP : COL_SHIP_DARK;
        fill_rect(cx-hw, cy-7+i, hw*2, 1, c);
    }
    /* Cockpit */
    fill_circle(cx, cy-2, 3, RGB(180,240,255));
    /* Wings */
    for (int i = 0; i < 6; i++) {
        fill_rect(cx+5+i, cy+i,   2, 1, COL_SHIP_DARK);
        fill_rect(cx-7-i, cy+i,   2, 1, COL_SHIP_DARK);
    }
    /* Engine pods */
    fill_rect(cx+4, cy+6, 4, 5, RGB(0,150,200));
    fill_rect(cx-8, cy+6, 4, 5, RGB(0,150,200));
}

/* ─── Enemy drawing ──────────────────────────────────────── */
static void draw_enemy(int cx, int cy, int type) {
    if (type == 0) { /* Fighter */
        for (int i = 0; i < 12; i++) {
            int hw = 2 + (i < 6 ? i : 12-i);
            fill_rect(cx-hw, cy-6+i, hw*2, 1, (i<4)?COL_ENEMY:COL_ENEMY_DARK);
        }
        fill_circle(cx, cy, 3, RGB(255,100,100));
    } else if (type == 1) { /* Heavy */
        fill_rect(cx-10, cy-8, 20, 16, COL_ENEMY_DARK);
        fill_rect(cx-8,  cy-10, 16, 20, COL_ENEMY_DARK);
        fill_circle(cx, cy, 7, COL_ENEMY);
        fill_circle(cx, cy, 3, RGB(255,200,200));
    } else { /* Scout – diamond */
        for (int i = 0; i < 8; i++) {
            int hw = (i < 4 ? i+1 : 8-i);
            fill_rect(cx-hw, cy-4+i, hw*2, 1,
                      (i==3||i==4)?RGB(255,130,50):COL_ENEMY);
        }
    }
}

/* ─── Wave spawning ──────────────────────────────────────── */
static void spawn_wave(void) {
    int count = 4 + wave * 2;
    if (count > MAX_ENEMIES) count = MAX_ENEMIES;
    for (int i = 0; i < count; i++) {
        enemies[i].alive = 1;
        enemies[i].x     = 60.0f + (float)(i % 8) * 105.0f;
        enemies[i].y     = -40.0f - (float)(i / 8) * 60.0f;
        enemies[i].vy    = ENEMY_SPEED + wave * 0.15f;
        enemies[i].hp    = (i % 3 == 1) ? 3 : 1;
        enemies[i].type  = i % 3;
    }
}

/* ─── Init ───────────────────────────────────────────────── */
static void game_init(void) {
    px = SCR_W / 2.0f;
    py = SCR_H - 80.0f;
    pshield   = SHIELD_MAX;
    pfire_cd  = 0;
    plives    = 3;
    score     = 0;
    wave      = 1;
    paused    = 0;
    game_over = 0;

    memset(bullets,   0, sizeof(bullets));
    memset(enemies,   0, sizeof(enemies));
    memset(particles, 0, sizeof(particles));

    /* Starfield */
    srand(12345);
    for (int i = 0; i < MAX_STARS; i++) {
        stars[i].x          = rand() % SCR_W;
        stars[i].y          = rand() % SCR_H;
        stars[i].brightness = 80 + rand() % 176;
    }
    spawn_wave();
}

/* ─── Fire ───────────────────────────────────────────────── */
static void fire_bullet(int missile) {
    for (int i = 0; i < MAX_BULLETS; i++) {
        if (!bullets[i].alive) {
            bullets[i].alive = 1;
            bullets[i].x     = px;
            bullets[i].y     = py - 12;
            bullets[i].vx    = missile ? 0 : 0;
            bullets[i].vy    = missile ? -6.0f : -BULLET_SPEED;
            if (missile) {  /* fire two side missiles */
                if (i+1 < MAX_BULLETS) {
                    bullets[i+1].alive = 1;
                    bullets[i+1].x  = px - 10;
                    bullets[i+1].y  = py - 6;
                    bullets[i+1].vx = -1.5f;
                    bullets[i+1].vy = -6.0f;
                }
            }
            break;
        }
    }
}

/* ─── Update ─────────────────────────────────────────────── */
static void game_update(SceCtrlData *ctrl) {
    if (paused) return;

    /* Player movement */
    float ax = 0, ay = 0;
    if (ctrl->lx < 100) ax = -PLAYER_SPEED;
    if (ctrl->lx > 155) ax =  PLAYER_SPEED;
    if (ctrl->ly < 100) ay = -PLAYER_SPEED;
    if (ctrl->ly > 155) ay =  PLAYER_SPEED;
    if (ctrl->buttons & SCE_CTRL_LEFT)  ax = -PLAYER_SPEED;
    if (ctrl->buttons & SCE_CTRL_RIGHT) ax =  PLAYER_SPEED;
    if (ctrl->buttons & SCE_CTRL_UP)    ay = -PLAYER_SPEED;
    if (ctrl->buttons & SCE_CTRL_DOWN)  ay =  PLAYER_SPEED;

    px += ax; py += ay;
    if (px < 16)       px = 16;
    if (px > SCR_W-16) px = SCR_W-16;
    if (py < 20)       py = 20;
    if (py > SCR_H-20) py = SCR_H-20;

    /* Fire */
    if (pfire_cd > 0) pfire_cd--;
    if ((ctrl->buttons & SCE_CTRL_CROSS) && pfire_cd == 0) {
        fire_bullet(0);
        pfire_cd = FIRE_COOLDOWN;
    }
    if ((ctrl->buttons & SCE_CTRL_SQUARE) && pfire_cd == 0) {
        fire_bullet(1);
        pfire_cd = FIRE_COOLDOWN * 2;
    }

    /* Shield regen */
    if (ctrl->buttons & SCE_CTRL_RTRIGGER) {
        pshield -= 3; if (pshield < 0) pshield = 0;
    } else {
        pshield += SHIELD_REGEN;
        if (pshield > SHIELD_MAX) pshield = SHIELD_MAX;
    }

    /* Bullets */
    for (int i = 0; i < MAX_BULLETS; i++) {
        if (!bullets[i].alive) continue;
        bullets[i].x += bullets[i].vx;
        bullets[i].y += bullets[i].vy;
        if (bullets[i].y < -10 || bullets[i].x < 0 || bullets[i].x > SCR_W)
            bullets[i].alive = 0;
    }

    /* Enemies */
    int alive_count = 0;
    for (int i = 0; i < MAX_ENEMIES; i++) {
        if (!enemies[i].alive) continue;
        alive_count++;
        enemies[i].y += enemies[i].vy;
        enemies[i].x += sinf(enemies[i].y * 0.03f) * 1.2f;

        /* Off screen → reset */
        if (enemies[i].y > SCR_H + 30) {
            enemies[i].alive = 0;
            plives--;
            if (plives <= 0) game_over = 1;
            continue;
        }

        /* Bullet collision */
        for (int b = 0; b < MAX_BULLETS; b++) {
            if (!bullets[b].alive) continue;
            float dx = bullets[b].x - enemies[i].x;
            float dy = bullets[b].y - enemies[i].y;
            if (dx*dx + dy*dy < 20*20) {
                bullets[b].alive = 0;
                enemies[i].hp--;
                spawn_particles(enemies[i].x, enemies[i].y, 6, COL_PARTICLE);
                if (enemies[i].hp <= 0) {
                    enemies[i].alive = 0;
                    score += 100 * (enemies[i].type + 1) * wave;
                    spawn_particles(enemies[i].x, enemies[i].y, 14, COL_ENEMY);
                    alive_count--;
                }
            }
        }

        /* Player collision */
        float dx = px - enemies[i].x, dy = py - enemies[i].y;
        if (dx*dx + dy*dy < 25*25) {
            if (pshield > 50) {
                pshield -= 60;
                spawn_particles(px, py, 10, COL_SHIELD);
            } else {
                plives--;
                spawn_particles(px, py, 20, COL_SHIP);
                if (plives <= 0) game_over = 1;
            }
            enemies[i].alive = 0;
        }
    }

    /* Next wave */
    if (alive_count == 0) {
        wave++;
        score += 500 * wave;
        spawn_wave();
    }

    /* Particles */
    for (int i = 0; i < MAX_PARTICLES; i++) {
        if (particles[i].life <= 0) continue;
        particles[i].x += particles[i].vx;
        particles[i].y += particles[i].vy;
        particles[i].vy += 0.1f;
        particles[i].life--;
    }

    /* Scroll stars */
    for (int i = 0; i < MAX_STARS; i++) {
        stars[i].y += 0.5f + (i % 3) * 0.3f;
        if (stars[i].y >= SCR_H) stars[i].y -= SCR_H;
    }
}

/* ─── Draw ───────────────────────────────────────────────── */
static void game_draw(void) {
    /* Background */
    for (int i = 0; i < SCR_W * SCR_H; i++) framebuf[i] = COL_BG;

    /* Stars */
    for (int i = 0; i < MAX_STARS; i++) {
        int b = stars[i].brightness;
        put_pixel((int)stars[i].x, (int)stars[i].y, RGB(b,b,b));
    }

    /* Particles */
    for (int i = 0; i < MAX_PARTICLES; i++) {
        if (particles[i].life <= 0) continue;
        fill_circle((int)particles[i].x, (int)particles[i].y, 2, particles[i].color);
    }

    /* Bullets */
    for (int i = 0; i < MAX_BULLETS; i++) {
        if (!bullets[i].alive) continue;
        fill_rect((int)bullets[i].x-1, (int)bullets[i].y-4, 3, 8, COL_BULLET);
        fill_rect((int)bullets[i].x,   (int)bullets[i].y-6, 1, 3, COL_WHITE);
    }

    /* Enemies */
    for (int i = 0; i < MAX_ENEMIES; i++) {
        if (!enemies[i].alive) continue;
        draw_enemy((int)enemies[i].x, (int)enemies[i].y, enemies[i].type);
        /* HP bar */
        if (enemies[i].hp > 1)
            fill_rect((int)enemies[i].x-8, (int)enemies[i].y+14,
                      enemies[i].hp*5, 2, COL_GREEN);
    }

    /* Player ship */
    if (!game_over)
        draw_ship((int)px, (int)py);

    /* Shield ring */
    if (pshield > 50)
        draw_circle((int)px, (int)py, 18, RGBA(0,160,255, 80 + pshield/6));

    /* ── HUD ── */
    char buf[64];

    /* Score */
    draw_text(10, 10, "SCORE", COL_HUD, 1);
    snprintf(buf, sizeof(buf), "%07ld", score);
    draw_text(10, 20, buf, COL_WHITE, 2);

    /* Wave */
    draw_text(SCR_W/2 - 20, 10, "WAVE", COL_HUD, 1);
    snprintf(buf, sizeof(buf), "%02d", wave);
    draw_text(SCR_W/2 - 6, 20, buf, COL_WHITE, 2);

    /* Lives */
    draw_text(SCR_W - 80, 10, "LIVES", COL_HUD, 1);
    for (int i = 0; i < plives && i < 5; i++)
        fill_rect(SCR_W - 80 + i*14, 22, 10, 8, COL_SHIP);

    /* Shield bar */
    int sb_w = (int)(120.0f * pshield / SHIELD_MAX);
    fill_rect(10, SCR_H-18, 120, 8, RGB(20,20,60));
    fill_rect(10, SCR_H-18, sb_w, 8,
              pshield > 150 ? RGB(0,180,255) : RGB(255,80,80));
    draw_text(10, SCR_H-30, "SHIELD", COL_HUD, 1);

    /* Controls hint */
    draw_text(SCR_W-200, SCR_H-20, "X:FIRE SQ:MSLE R:SHLD", RGB(80,80,120), 1);

    /* PAUSED overlay */
    if (paused) {
        fill_rect(SCR_W/2-60, SCR_H/2-16, 120, 32, RGB(0,0,0));
        draw_text(SCR_W/2-30, SCR_H/2-6, "PAUSED", COL_HUD, 2);
    }

    /* GAME OVER */
    if (game_over) {
        fill_rect(0, SCR_H/2-40, SCR_W, 80, RGB(0,0,0));
        draw_text(SCR_W/2-60, SCR_H/2-20, "GAME OVER", COL_RED, 3);
        snprintf(buf, sizeof(buf), "SCORE %07ld", score);
        draw_text(SCR_W/2-56, SCR_H/2+20, buf, COL_WHITE, 2);
        draw_text(SCR_W/2-70, SCR_H/2+42, "START:RESTART  SELECT:QUIT", COL_HUD, 1);
    }
}

/* ─── Entry point ────────────────────────────────────────── */
int main(void) {
    /* Display setup */
    SceDisplayFrameBuf fb;
    static unsigned int _fb[SCR_W * SCR_H];
    framebuf = _fb;
    memset(&fb, 0, sizeof(fb));
    fb.size        = sizeof(fb);
    fb.base        = framebuf;
    fb.pitch       = PITCH;
    fb.pixelformat = SCE_DISPLAY_PIXELFORMAT_A8B8G8R8;
    fb.width       = SCR_W;
    fb.height      = SCR_H;
    sceDisplaySetFrameBuf(&fb, SCE_DISPLAY_SETBUF_NEXTFRAME);

    sceCtrlSetSamplingMode(SCE_CTRL_MODE_ANALOG);
    game_init();

    SceCtrlData ctrl_prev = {0}, ctrl = {0};

    while (1) {
        ctrl_prev = ctrl;
        sceCtrlReadBufferPositive(0, &ctrl, 1);

        /* Edge-triggered buttons */
        unsigned int just = ctrl.buttons & ~ctrl_prev.buttons;

        if (just & SCE_CTRL_START) {
            if (game_over) {
                game_init();
            } else {
                paused ^= 1;
            }
        }
        if (just & SCE_CTRL_SELECT)
            sceKernelExitProcess(0);

        game_update(&ctrl);
        game_draw();

        sceDisplaySetFrameBuf(&fb, SCE_DISPLAY_SETBUF_NEXTFRAME);
        sceDisplayWaitVblankStart();
    }
    return 0;
}
