// Street Chaos 3D - an original third-person open-world crime game for Flipper Zero.
// Raycast city with mountains, cars, motorbikes, stunt ramps, police and a story.

#pragma GCC optimize("O2")
#include <string.h>
#include <furi.h>
#include <furi_hal.h>
#include <gui/gui.h>
#include <input/input.h>
#include <notification/notification_messages.h>
#include <storage/storage.h>
#include <stdio.h>
#include <stdlib.h>
#include <math.h>

typedef struct {
    uint8_t w, h;
    const char* const* rows;
} Bmp;

#include "street_chaos_art.h"
#include "street_chaos_font.h"

// 0 = English, 1 = Russian
static uint8_t g_lang = 0;
#define TR(en, ru) (g_lang ? (ru) : (en))

#define TILE      8
#define MAP_W     96
#define MAP_H     96
#define CITY_MAX  90 // last road column/row, beyond is sea
#define HILLS_MAX 16 // tiles <= this on both axes are the mountain district
#define SCR_W     128
#define SCR_H     64
#define FPS       30

#define MAX_NPC    16
#define CIV_TARGET 9
#define MAX_COPS   4
#define MAX_CASH   5

#ifndef M_PI
#define M_PI 3.14159265f
#endif
#define PI_F ((float)M_PI)

enum { T_ROAD, T_BUILD, T_PARK, T_WATER, T_SPRAY, T_ROCK, T_DIRT, T_RAMP, T_SAND, T_PIER };
enum { R_CITY, R_HILLS, R_STUNT, R_DOWNTOWN, R_BEACH, R_SUBURB, R_SWAMP, R_KEYS };
enum { K_NONE, K_CIV, K_PARKED, K_COP, K_WRECK };
enum { V_CAR, V_BIKE };
enum { ST_TITLE, ST_PLAY, ST_PAUSE, ST_DEAD, ST_CUT, ST_MAP, ST_HELP, ST_LANG };
enum { MS_NONE, MS_DELIVER, MS_ESCAPE, MS_RAMPAGE, MS_BIKE, MS_STUNT };
enum { WHO_NONE, WHO_KAI, WHO_LENA, WHO_SABLE };
enum { CA_NONE, CA_START, CA_NEXT };

static const int8_t DX[4] = {0, 1, 0, -1};
static const int8_t DY[4] = {-1, 0, 1, 0};
static const int8_t SPRAYS[3][2] = {{20, 33}, {36, 49}, {52, 25}};
static const int8_t RAMPS[][2] = {
    {36, 10}, {44, 41}, {13, 33}, {9, 13}, {28, 4}, {31, 5}, {29, 7}, {32, 7}};
#define N_RAMPS (int)(sizeof(RAMPS) / sizeof(RAMPS[0]))

// Neon Pier sticks out into the ocean east of the beach
#define PIER_X0 91
#define PIER_X1 92
#define PIER_Y0 45
#define PIER_Y1 46
// Gator Key: swamp island block (tiles 19..24 x 75..80)
#define GATOR_BX 2
#define GATOR_BY 9
#define MAX_GATORS 5

enum { W_FIST, W_PISTOL, W_SHOTGUN, W_SMG, W_COUNT };

#define HOR_DEFAULT 27
#define AIM_Y       32 // crosshair row in first-person aim
static int g_hor = HOR_DEFAULT;
// level of detail: 2 full, 1 half-res floor & lighter models, 0 lowest
static uint8_t g_lod = 2;
static const char* const WEAPON_EN[W_COUNT] = {"FISTS", "PISTOL", "SHOTGUN", "SMG"};
static const char* const WEAPON_RU[W_COUNT] = {"КУЛАКИ", "ПИСТОЛЕТ", "ДРОБОВИК", "ПП"};
#define WEAPON_NAME (g_lang ? WEAPON_RU : WEAPON_EN)

// ---------------------------------------------------------------- story

typedef struct {
    uint8_t who;
    const char* a;
    const char* b;
    const char* ra; // Russian
    const char* rb;
} Line;

typedef struct {
    const Line* lines;
    uint8_t n;
} Scene;

#define SCENE(x) {x, (uint8_t)(sizeof(x) / sizeof(x[0]))}
#define LA(l) TR((l)->a, (l)->ra)
#define LB(l) TR((l)->b, (l)->rb)

// every line fits 17 characters of the 5x7 font
static const Line L_INTRO[] = {
    {WHO_NONE, "NEON BAY", "Prologue: Home", "NEON BAY", "Пролог: Дом"},
    {WHO_KAI, "Three years gone.", "Same old city.", "Три года не был.", "А тут всё то же."},
    {WHO_LENA, "Kai Mercer! You", "are finally out.", "Кай Мерсер! Ты", "наконец на воле."},
    {WHO_KAI, "Lena. Missed you.", "What is going on?", "Лена. Скучал.", "Что тут творится?"},
    {WHO_LENA, "Sable runs this", "town. Took my bay", "Тут рулит Сейбл.", "Отжал мой гараж."},
    {WHO_LENA, "We need cash,", "wheels, respect.", "Нужны деньги,", "тачки и уважение."},
    {WHO_KAI, "Then we take it", "back. Bit by bit.", "Вернём своё.", "Шаг за шагом."},
    {WHO_LENA, "Meet me at the !", "Don't be late.", "Жду у знака !", "Не опаздывай."},
};
static const Line L_C1A[] = {
    {WHO_NONE, "CHAPTER 1", "Wheels", "ГЛАВА 1", "Колёса"},
    {WHO_LENA, "First job: steal", "any car you see.", "Дело первое:", "угони любую тачку"},
    {WHO_LENA, "Bring it to the X", "on the beach. Go!", "Пригони её к X", "на пляж. Быстро."},
    {WHO_KAI, "Easy money.", "", "Лёгкие деньги.", ""},
};
static const Line L_C1B[] = {
    {WHO_LENA, "Clean job, Kai.", "", "Чисто сработано.", ""},
    {WHO_LENA, "But Sable's guys", "saw everything...", "Но люди Сейбла", "всё видели..."},
};
static const Line L_C2A[] = {
    {WHO_NONE, "CHAPTER 2", "Heat", "ГЛАВА 2", "Жара"},
    {WHO_SABLE, "Mercer. You took", "what is mine.", "Мерсер. Ты взял", "моё."},
    {WHO_SABLE, "Cops are coming.", "Enjoy the ride.", "Копы уже едут.", "Приятной поездки."},
    {WHO_KAI, "Gotta shake them!", "", "Надо оторваться!", ""},
};
static const Line L_C2B[] = {
    {WHO_LENA, "You lost them!", "Meet me by hills.", "Ушёл от них!", "Жду тебя у гор."},
};
static const Line L_C3A[] = {
    {WHO_NONE, "CHAPTER 3", "Hill Run", "ГЛАВА 3", "Горный забег"},
    {WHO_LENA, "See that bike?", "It is yours now.", "Видишь байк?", "Теперь он твой."},
    {WHO_LENA, "Ride it up to the", "mountain view X.", "Гони на нём к", "смотровой X."},
    {WHO_KAI, "Up the mountain?", "On two wheels?", "В горы? На двух", "колёсах?"},
    {WHO_LENA, "Scared?", "", "Страшно?", ""},
};
static const Line L_C3B[] = {
    {WHO_KAI, "What a view.", "The whole city.", "Ну и вид.", "Весь город внизу."},
    {WHO_LENA, "Now show me what", "that bike can do.", "Теперь покажи,", "что умеет байк."},
};
static const Line L_C4A[] = {
    {WHO_NONE, "CHAPTER 4", "Big Air", "ГЛАВА 4", "Большой прыжок"},
    {WHO_LENA, "Stunt park right", "here. Ramps!", "Стант-парк прямо", "здесь. Трамплины!"},
    {WHO_LENA, "Sable bets you", "can't fly 1.4 sec", "Сейбл спорит, что", "не пролетишь 1.4с"},
    {WHO_KAI, "Hold my helmet.", "", "Подержи шлем.", ""},
};
static const Line L_C4B[] = {
    {WHO_LENA, "HA! Sable just", "lost a fortune.", "ХА! Сейбл продул", "целое состояние."},
    {WHO_KAI, "He won't like it.", "", "Он взбесится.", ""},
};
static const Line L_C5A[] = {
    {WHO_NONE, "CHAPTER 5", "Payback", "ГЛАВА 5", "Расплата"},
    {WHO_SABLE, "You made me look", "bad, Mercer.", "Ты меня опозорил,", "Мерсер."},
    {WHO_KAI, "You did that", "all by yourself.", "Ты сам справился,", "без меня."},
    {WHO_LENA, "His crew's cars", "are out. Wreck 4!", "Машины его банды", "везде. Разбей 4!"},
};
static const Line L_C5B[] = {
    {WHO_SABLE, "This isn't over.", "", "Это не конец...", ""},
    {WHO_KAI, "It is for today.", "", "На сегодня конец.", ""},
    {WHO_LENA, "Neon Bay is ours.", "The shop is back!", "Neon Bay наш.", "Гараж вернулся!"},
    {WHO_NONE, "THE END", "Free roam", "КОНЕЦ", "Свободная игра"},
};

static const Scene SC_INTRO = SCENE(L_INTRO);

typedef struct {
    Scene pre, post;
    int8_t mx, my; // where the chapter starts
    uint8_t type;
    int8_t tx, ty; // target for deliver / bike
    uint16_t secs;
    int32_t reward;
    const char* goal;
    const char* goal_ru;
} Chapter;

static const Chapter CHAPTERS[] = {
    {SCENE(L_C1A), SCENE(L_C1B), 36, 25, MS_DELIVER, 76, 57, 110, 500, "Steal a car, to X", "Угони тачку, к X"},
    {SCENE(L_C2A), SCENE(L_C2B), 84, 57, MS_ESCAPE, 0, 0, 90, 800, "Lose the cops!", "Оторвись от копов!"},
    {SCENE(L_C3A), SCENE(L_C3B), 20, 9, MS_BIKE, 5, 1, 80, 600, "Bike to lookout X", "Байк к смотровой X"},
    {SCENE(L_C4A), SCENE(L_C4B), 30, 1, MS_STUNT, 0, 0, 120, 1000, "Fly 1.4s off ramp", "Пролети 1.4с с рампы"},
    {SCENE(L_C5A), SCENE(L_C5B), 36, 9, MS_RAMPAGE, 0, 0, 60, 2000, "Wreck 4 cars!", "Разбей 4 машины!"},
};
#define N_CHAPTERS (int)(sizeof(CHAPTERS) / sizeof(CHAPTERS[0]))

// ---------------------------------------------------------------- state

typedef struct {
    int16_t x, y; // center, world px
    uint8_t dir;
    uint8_t kind;
    uint8_t veh;
    uint16_t timer; // wait / wreck lifetime
    uint8_t hits;   // bullet damage taken
} Npc;

typedef struct {
    int16_t x, y;
    bool active;
} Cash;

typedef struct {
    float x, y, ang; // tile units
    float hx, hy;    // home
    float ph;
    int8_t hp;
    uint16_t timer; // wander re-think / respawn countdown
    bool alive;
} Gator;

typedef struct {
    float x, y, d;
    float hx, hy; // heading
    uint8_t type;
} Spr;

typedef struct {
    float cx, cy, camH;
    float dx, dy, plx, ply;
} Cam;

// one projected face of the 3D hero model
#define MAX_FV 8
typedef struct {
    float sx[MAX_FV], sy[MAX_FV];
    uint8_t n;
    float depth;
    float light; // 0 black .. 1 white
} Face;

#define MAX_SPR   48
#define MAX_FACES 128

typedef enum { EvTick, EvKey } EvType;
typedef struct {
    EvType type;
    InputEvent input;
} Event;

typedef struct {
    uint8_t map[MAP_H][MAP_W];
    uint8_t state;
    uint32_t tick;
    uint32_t rng;
    bool held[InputKeyMAX];
    bool want_exit;

    // player
    float px, py, pa; // position (px) and heading
    bool in_car;
    uint8_t veh;
    uint8_t car_dir;
    bool walking;
    float car_speed; // signed, px per tick
    int16_t car_hp;
    int16_t hp;
    int32_t money;
    uint8_t wanted;
    uint16_t cool;
    uint16_t spawn_cd;
    uint16_t shoot_cd;
    uint8_t hurt_flash;

    // air time
    float pz, vz, va; // height (tiles), vertical speed, flight heading
    float pitch, air_yaw, air_pitch;
    uint16_t air_t;

    Npc npc[MAX_NPC];
    Cash cash[MAX_CASH];

    // missions
    uint8_t mission;
    bool m_story;
    int32_t m_timer;
    int16_t m_tx, m_ty;
    int16_t mk_x, mk_y; // side job marker
    uint8_t m_count;
    uint16_t m_need_air;
    int32_t m_reward;

    // story / cutscenes
    uint8_t chapter; // index of the next chapter to start
    const Scene* cs;
    uint8_t cs_line;
    uint16_t cs_t;
    uint8_t cs_after;
    float cs_ang;
    bool cs_lena, cs_sable;

    // on-foot moves
    bool swimming, diving;
    float foot_v;   // horizontal speed while airborne on foot
    float dive_p;   // body pitch during a dive
    uint16_t walk_t; // ticks walked continuously (running after a while)
    uint8_t splash_t;
    float splash_x, splash_y;
    uint8_t region;
    uint8_t bite_cd;

    // weapons
    uint8_t weapon, wheel_sel;
    bool wheel_open;
    bool aiming; // first-person aim mode

    // menus
    uint8_t menu_sel;
    uint8_t help_scroll;
    uint8_t help_back; // state to return to from the controls screen
    bool has_save;
    uint8_t hitmark_t;
    uint8_t fire_cd, muzzle_t, punch_t;
    float tr_x0, tr_y0, tr_x1, tr_y1;
    uint8_t tr_t;

    Gator gators[MAX_GATORS];

    char msg[64];
    uint16_t msg_t;

    bool busted;
    uint16_t dead_t;

    NotificationApp* notif;
    FuriMutex* mutex;

    uint8_t fb[SCR_W * SCR_H / 8];    // back buffer (main thread renders here)
    uint8_t front[SCR_W * SCR_H / 8]; // shown by the GUI thread
    uint16_t fps;
    uint8_t frame_ms;
    float zbuf[SCR_W];
    Spr spr[MAX_SPR];
    Face faces[MAX_FACES];
    uint8_t mask[SCR_W * SCR_H / 8]; // hero silhouette
    uint8_t radar[33 * 5];           // cached minimap pixels (33x33)
    uint32_t radar_tick;
    float cam_a;   // camera yaw, lags behind the hero for a 3D feel
    float walk_ph; // walk cycle phase
} Game;

// ---------------------------------------------------------------- utils

static uint32_t rnd(Game* g) {
    uint32_t x = g->rng;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    g->rng = x;
    return x;
}

static uint32_t hash2(int x, int y) {
    uint32_t h = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u + 1234567u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}

static float distf(float ax, float ay, float bx, float by) {
    float dx = ax - bx, dy = ay - by;
    return sqrtf(dx * dx + dy * dy);
}

static float wrapf(float a) {
    while(a > PI_F) a -= 2 * PI_F;
    while(a < -PI_F) a += 2 * PI_F;
    return a;
}

static uint8_t dir_from_angle(float a) {
    int k = (int)lroundf(a / (PI_F / 2));
    k = ((k % 4) + 4) % 4; // 0 east, 1 south, 2 west, 3 north
    static const uint8_t m[4] = {1, 2, 3, 0};
    return m[k];
}

static float angle_from_dir(uint8_t d) {
    return ((int)d - 1) * (PI_F / 2);
}

static void toast(Game* g, const char* s) {
    strncpy(g->msg, s, sizeof(g->msg) - 1);
    g->msg[sizeof(g->msg) - 1] = 0;
    g->msg_t = FPS * 2;
}

static inline uint8_t tile_at(Game* g, int tx, int ty) {
    if(tx < 0 || ty < 0 || tx >= MAP_W || ty >= MAP_H) return T_WATER;
    return g->map[ty][tx];
}

static inline bool passable(uint8_t t) {
    return t == T_ROAD || t == T_PARK || t == T_SPRAY || t == T_DIRT || t == T_RAMP || t == T_SAND ||
           t == T_PIER;
}

static inline bool drivable(uint8_t t) {
    return t == T_ROAD || t == T_SPRAY || t == T_DIRT || t == T_RAMP;
}

static inline bool solid(uint8_t t) {
    return t == T_BUILD || t == T_ROCK;
}

static bool point_free(Game* g, float x, float y) {
    if(x < 0 || y < 0) return false;
    return passable(tile_at(g, (int)(x / TILE), (int)(y / TILE)));
}

static bool box_free(Game* g, float x, float y, float r) {
    return point_free(g, x - r, y - r) && point_free(g, x + r, y - r) &&
           point_free(g, x - r, y + r) && point_free(g, x + r, y + r);
}

static bool is_road_tile(int tx, int ty) {
    return (tx % 8 == 1 || tx % 8 == 2 || ty % 8 == 1 || ty % 8 == 2);
}

static inline float tile_c(int t) {
    return (float)(t * TILE + 4);
}

// ---------------------------------------------------------------- map

static uint8_t region_of(int bx, int by) {
    if(bx <= 1 && by <= 1) return R_HILLS;
    if(bx == 3 && by == 0) return R_STUNT;
    if(bx >= 9) return R_BEACH;
    if(by >= 8) return bx <= 4 ? R_SWAMP : R_KEYS;
    if(by >= 6 && bx <= 5) return R_SUBURB;
    if(bx >= 3 && bx <= 6 && by >= 2 && by <= 5) return R_DOWNTOWN;
    return R_CITY;
}

static uint8_t tile_region(int tx, int ty) {
    int bx = (tx - 3) / 8, by = (ty - 3) / 8;
    if(bx < 0) bx = 0;
    if(by < 0) by = 0;
    return region_of(bx, by);
}

static const char* region_name(Game* g, int tx, int ty) {
    if(tile_at(g, tx, ty) == T_PIER) return TR("NEON PIER", "НЕОН-ПИРС");
    if((tx - 3) / 8 == GATOR_BX && (ty - 3) / 8 == GATOR_BY && tx >= 3 && ty >= 3)
        return TR("GATOR KEY", "ОСТРОВ АЛЛИГАТОРОВ");
    static const char* const en[] = {
        "MIDTOWN", "RED RIDGE", "STUNT PARK", "DOWNTOWN", "NEON BEACH", "PALM GROVE", "THE BAYOU", "THE KEYS"};
    static const char* const ru[] = {
        "ЦЕНТР", "КРАСНЫЙ ХРЕБЕТ", "СТАНТ-ПАРК", "ДАУНТАУН", "НЕОН-ПЛЯЖ", "ПАЛЬМОВАЯ РОЩА", "БОЛОТА", "ОСТРОВА"};
    return TR(en, ru)[tile_region(tx, ty)];
}

static void gen_map(Game* g) {
    for(int y = 0; y < MAP_H; y++) {
        for(int x = 0; x < MAP_W; x++) {
            uint8_t t;
            bool hills = x <= HILLS_MAX && y <= HILLS_MAX;
            if(x == 0 || y == 0 || x > CITY_MAX || y > CITY_MAX) {
                t = T_WATER;
            } else if(is_road_tile(x, y)) {
                t = hills ? T_DIRT : T_ROAD;
            } else {
                int bx = (x - 3) / 8, by = (y - 3) / 8;
                int lx = (x - 3) % 8, ly = (y - 3) % 8;
                uint32_t h = hash2(bx, by) % 10;
                bool inner = lx >= 2 && lx <= 3 && ly >= 2 && ly <= 3;
                bool edge = lx == 0 || lx == 5 || ly == 0 || ly == 5;
                switch(region_of(bx, by)) {
                case R_HILLS: t = T_ROCK; break;
                case R_STUNT: t = T_DIRT; break;
                case R_BEACH: t = (inner && h % 3 == 0) ? T_BUILD : T_SAND; break;
                case R_SUBURB: // little houses with yards
                    t = ((lx <= 1 || lx >= 4) && (ly <= 1 || ly >= 4)) ? T_BUILD : T_PARK;
                    break;
                case R_SWAMP: t = (hash2(x, y) % 10 < 3) ? T_PARK : T_WATER; break;
                case R_KEYS: // islands between bridges
                    if(h < 5)
                        t = edge ? T_SAND : (inner ? T_BUILD : T_PARK);
                    else
                        t = T_WATER;
                    break;
                case R_DOWNTOWN:
                    if(h == 0)
                        t = inner ? T_BUILD : T_PARK; // plaza
                    else if(h < 7)
                        t = T_BUILD;
                    else
                        t = (lx == 2 || lx == 3) ? T_PARK : T_BUILD;
                    break;
                default:
                    if(h < 2)
                        t = T_PARK;
                    else if(h == 2)
                        t = inner ? T_BUILD : T_PARK;
                    else if(h < 6)
                        t = T_BUILD;
                    else if(h < 8)
                        t = (lx == 2 || lx == 3) ? T_PARK : T_BUILD;
                    else
                        t = (ly == 2 || ly == 3) ? T_PARK : T_BUILD;
                    break;
                }
            }
            g->map[y][x] = t;
        }
    }
    for(int i = 0; i < 3; i++) g->map[SPRAYS[i][1]][SPRAYS[i][0]] = T_SPRAY;
    for(int i = 0; i < N_RAMPS; i++) g->map[RAMPS[i][1]][RAMPS[i][0]] = T_RAMP;
    for(int y = PIER_Y0; y <= PIER_Y1; y++)
        for(int x = PIER_X0; x <= PIER_X1; x++) g->map[y][x] = T_PIER;
    // Gator Key: sandy shore, grass in the middle, a lagoon pool
    for(int ly = 0; ly < 6; ly++)
        for(int lx = 0; lx < 6; lx++) {
            int x = 3 + GATOR_BX * 8 + lx, y = 3 + GATOR_BY * 8 + ly;
            bool shore = lx == 0 || lx == 5 || ly == 0 || ly == 5;
            bool pool = (lx == 3 || lx == 4) && (ly == 2 || ly == 3);
            g->map[y][x] = shore ? T_SAND : (pool ? T_WATER : T_PARK);
        }
}

// Lane rule for right-hand traffic.
static bool lane_ok(uint8_t dir, int tx, int ty) {
    switch(dir) {
    case 2: return tx % 8 == 1; // down
    case 0: return tx % 8 == 2; // up
    case 1: return ty % 8 == 2; // right
    default: return ty % 8 == 1; // left
    }
}

// random road tile in a distance band from the player
static bool find_spot(Game* g, float mind, float maxd, int16_t* ox, int16_t* oy, uint8_t* odir) {
    for(int i = 0; i < 60; i++) {
        int tx = 1 + rnd(g) % CITY_MAX;
        int ty = 1 + rnd(g) % CITY_MAX;
        if(g->map[ty][tx] != T_ROAD) continue;
        bool vert = (tx % 8 == 1 || tx % 8 == 2);
        bool horz = (ty % 8 == 1 || ty % 8 == 2);
        if(vert && horz) continue;
        int16_t x = tx * TILE + 4, y = ty * TILE + 4;
        float d = distf(x, y, g->px, g->py);
        if(d < mind || d > maxd) continue;
        *ox = x;
        *oy = y;
        if(odir) {
            if(vert)
                *odir = (tx % 8 == 1) ? 2 : 0;
            else
                *odir = (ty % 8 == 2) ? 1 : 3;
        }
        return true;
    }
    return false;
}

// ---------------------------------------------------------------- npcs

static int count_kind(Game* g, uint8_t k, int veh) {
    int c = 0;
    for(int i = 0; i < MAX_NPC; i++)
        if(g->npc[i].kind == k && (veh < 0 || g->npc[i].veh == veh)) c++;
    return c;
}

static Npc* free_slot(Game* g) {
    for(int i = 0; i < MAX_NPC; i++)
        if(g->npc[i].kind == K_NONE) return &g->npc[i];
    return NULL;
}

// drop a parked vehicle right next to the player
static void spawn_parked_near(Game* g, uint8_t veh) {
    Npc* n = free_slot(g);
    if(!n) {
        for(int i = 0; i < MAX_NPC; i++)
            if(g->npc[i].kind == K_CIV) n = &g->npc[i];
    }
    if(!n) return;
    for(int k = 0; k < 8; k++) {
        float d = 10 + (k / 4) * 6;
        uint8_t dir = k & 3;
        float x = g->px + DX[dir] * d, y = g->py + DY[dir] * d;
        if(box_free(g, x, y, 3)) {
            *n = (Npc){(int16_t)x, (int16_t)y, dir, K_PARKED, veh, 0, 0};
            return;
        }
    }
}

// ---------------------------------------------------------------- crimes & missions

static void new_marker(Game* g) {
    int16_t x, y;
    if(!find_spot(g, 120, 400, &x, &y, NULL)) find_spot(g, 0, 9999, &x, &y, NULL);
    g->mk_x = x;
    g->mk_y = y;
}

static void add_wanted(Game* g, int n) {
    int w = g->wanted + n;
    if(w > 5) w = 5;
    if(w > g->wanted) notification_message(g->notif, &sequence_blink_red_10);
    g->wanted = w;
    g->cool = 0;
}


// ---------------------------------------------------------------- save game (SD card)

#define SAVE_PATH    APP_DATA_PATH("save.bin")
#define SAVE_MAGIC   0x33484353u // "SCH3"
#define SAVE_VERSION 1

typedef struct {
    uint32_t magic;
    uint16_t version;
    uint8_t chapter;
    uint8_t weapon;
    int32_t money;
    float px, py, pa;
    int16_t hp;
    uint16_t reserved;
    uint32_t sum;
} SaveData;

static uint32_t save_sum(const SaveData* d) {
    const uint8_t* b = (const uint8_t*)d;
    uint32_t h = 2166136261u;
    for(size_t i = 0; i < offsetof(SaveData, sum); i++) h = (h ^ b[i]) * 16777619u;
    return h;
}

static bool save_read(SaveData* d) {
    Storage* st = furi_record_open(RECORD_STORAGE);
    File* f = storage_file_alloc(st);
    bool ok = storage_file_open(f, SAVE_PATH, FSAM_READ, FSOM_OPEN_EXISTING) &&
              storage_file_read(f, d, sizeof(*d)) == sizeof(*d);
    storage_file_close(f);
    storage_file_free(f);
    furi_record_close(RECORD_STORAGE);
    return ok && d->magic == SAVE_MAGIC && d->version == SAVE_VERSION && d->sum == save_sum(d) &&
           d->px > 0 && d->py > 0 && d->px < MAP_W * TILE && d->py < MAP_H * TILE;
}

static bool save_game(Game* g) {
    SaveData d;
    memset(&d, 0, sizeof(d));
    d.magic = SAVE_MAGIC;
    d.version = SAVE_VERSION;
    d.chapter = g->chapter;
    d.weapon = g->weapon;
    d.money = g->money;
    d.px = g->px;
    d.py = g->py;
    d.pa = g->pa;
    d.hp = g->hp > 0 ? g->hp : 100;
    d.sum = save_sum(&d);
    Storage* st = furi_record_open(RECORD_STORAGE);
    File* f = storage_file_alloc(st);
    bool ok = storage_file_open(f, SAVE_PATH, FSAM_WRITE, FSOM_CREATE_ALWAYS) &&
              storage_file_write(f, &d, sizeof(d)) == sizeof(d);
    storage_file_close(f);
    storage_file_free(f);
    furi_record_close(RECORD_STORAGE);
    if(ok) g->has_save = true;
    return ok;
}

static void game_reset(Game* g);

#define SETTINGS_PATH  APP_DATA_PATH("settings.bin")
#define SETTINGS_MAGIC 0x4C534353u // "SCSL"

static bool settings_load(void) {
    uint32_t d[2] = {0, 0};
    Storage* st = furi_record_open(RECORD_STORAGE);
    File* f = storage_file_alloc(st);
    bool ok = storage_file_open(f, SETTINGS_PATH, FSAM_READ, FSOM_OPEN_EXISTING) &&
              storage_file_read(f, d, sizeof(d)) == sizeof(d);
    storage_file_close(f);
    storage_file_free(f);
    furi_record_close(RECORD_STORAGE);
    if(!ok || d[0] != SETTINGS_MAGIC || d[1] > 1) return false;
    g_lang = (uint8_t)d[1];
    return true;
}

static void settings_save(void) {
    uint32_t d[2] = {SETTINGS_MAGIC, g_lang};
    Storage* st = furi_record_open(RECORD_STORAGE);
    File* f = storage_file_alloc(st);
    if(storage_file_open(f, SETTINGS_PATH, FSAM_WRITE, FSOM_CREATE_ALWAYS)) storage_file_write(f, d, sizeof(d));
    storage_file_close(f);
    storage_file_free(f);
    furi_record_close(RECORD_STORAGE);
}

static void start_scene(Game* g, const Scene* s, uint8_t after) {
    g->cs = s;
    g->cs_line = 0;
    g->cs_t = 0;
    g->cs_after = after;
    g->cs_ang = g->pa + 2.3f;
    g->cs_lena = g->cs_sable = false;
    for(int i = 0; i < s->n; i++) {
        if(s->lines[i].who == WHO_LENA) g->cs_lena = true;
        if(s->lines[i].who == WHO_SABLE) g->cs_sable = true;
    }
    g->car_speed = 0;
    g->pz = g->vz = 0;
    g->pitch = 0;
    memset(g->held, 0, sizeof(g->held));
    g->state = ST_CUT;
}

static void mission_fail(Game* g, const char* why) {
    if(g->mission == MS_NONE) return;
    g->mission = MS_NONE;
    g->m_story = false;
    toast(g, why);
    notification_message(g->notif, &sequence_error);
}

static void mission_pass(Game* g) {
    char b[64];
    g->money += g->m_reward;
    snprintf(b, sizeof(b), TR("PASSED! +$%ld", "ПРОЙДЕНО! +$%ld"), (long)g->m_reward);
    toast(g, b);
    g->mission = MS_NONE;
    notification_message(g->notif, &sequence_success);
    if(g->m_story) {
        g->m_story = false;
        start_scene(g, &CHAPTERS[g->chapter].post, CA_NEXT);
    } else {
        new_marker(g);
    }
}

static void begin_mission(Game* g, uint8_t type, int secs, int32_t reward) {
    g->mission = type;
    g->m_timer = FPS * secs;
    g->m_reward = reward;
    g->m_count = 0;
    notification_message(g->notif, &sequence_blink_blue_10);
}

static void story_start_objective(Game* g) {
    const Chapter* c = &CHAPTERS[g->chapter];
    begin_mission(g, c->type, c->secs, c->reward);
    g->m_story = true;
    g->m_tx = (int16_t)tile_c(c->tx);
    g->m_ty = (int16_t)tile_c(c->ty);
    g->m_need_air = 42;
    if(c->type == MS_ESCAPE) add_wanted(g, 3);
    if(c->type == MS_BIKE) spawn_parked_near(g, V_BIKE);
    if(c->type == MS_DELIVER) spawn_parked_near(g, V_CAR);
    toast(g, TR(c->goal, c->goal_ru));
}

static void end_scene(Game* g) {
    g->state = ST_PLAY;
    if(g->cs_after == CA_START)
        story_start_objective(g);
    else if(g->cs_after == CA_NEXT) {
        g->chapter++;
        if(save_game(g)) toast(g, TR("Autosaved to SD", "Автосохранение"));
    }
    g->cs = NULL;
}

static void kill_player(Game* g, bool busted) {
    g->busted = busted;
    g->state = ST_DEAD;
    g->dead_t = FPS * 3;
    mission_fail(g, TR("Mission failed", "Миссия провалена"));
    notification_message(g->notif, &sequence_double_vibro);
}

static void hurt(Game* g, int dmg) {
    g->hp -= dmg;
    g->hurt_flash = 6;
    if(g->hp <= 0) kill_player(g, false);
}

// leave the vehicle where it is (parked or wrecked) and put the player beside it
static void eject(Game* g, uint8_t kind) {
    Npc* n = NULL;
    if(kind == K_PARKED) {
        for(int i = 0; i < MAX_NPC; i++)
            if(g->npc[i].kind == K_PARKED && g->npc[i].veh == g->veh &&
               distf(g->npc[i].x, g->npc[i].y, g->px, g->py) > 200)
                n = &g->npc[i];
    }
    if(!n) n = free_slot(g);
    if(n) *n = (Npc){(int16_t)g->px, (int16_t)g->py, g->car_dir, kind, g->veh, FPS * 8, 0};
    g->in_car = false;
    g->car_speed = 0;
    g->pz = g->vz = 0;
    g->pitch = 0;
    g->cam_a = g->pa;
    for(int k = 0; k < 8; k++) {
        uint8_t d = (g->car_dir + 1 + k) & 3;
        float r = k < 4 ? 8 : 14;
        float nx = g->px + DX[d] * r, ny = g->py + DY[d] * r;
        if(box_free(g, nx, ny, 1.5f)) {
            g->px = nx;
            g->py = ny;
            break;
        }
    }
}

static void wreck_vehicle(Game* g) {
    eject(g, K_WRECK);
    toast(g, g->veh == V_BIKE ? TR("Bike destroyed!", "Байк разбит!") : TR("Car destroyed!", "Машина разбита!"));
    notification_message(g->notif, &sequence_double_vibro);
    hurt(g, 30);
}

static void bail(Game* g) {
    eject(g, K_PARKED);
    toast(g, TR("BAILED!", "ВЫЛЕТЕЛ!"));
    notification_message(g->notif, &sequence_double_vibro);
    hurt(g, 20);
}

// ---------------------------------------------------------------- npc AI

static void civ_choose(Game* g, Npc* n) {
    int tx = n->x / TILE, ty = n->y / TILE;
    uint8_t rev = (n->dir + 2) & 3;
    uint8_t opts[4];
    int c = 0;
    bool straight = false;
    for(uint8_t d = 0; d < 4; d++) {
        if(d == rev) continue;
        if(!drivable(tile_at(g, tx + DX[d], ty + DY[d]))) continue;
        if(!lane_ok(d, tx, ty)) continue;
        opts[c++] = d;
        if(d == n->dir) straight = true;
    }
    if(c == 0) {
        n->dir = rev;
        return;
    }
    if(straight && (rnd(g) % 3)) return;
    n->dir = opts[rnd(g) % c];
}

static void cop_choose(Game* g, Npc* n) {
    int tx = n->x / TILE, ty = n->y / TILE;
    uint8_t rev = (n->dir + 2) & 3;
    int best = -1;
    float bd = 1e9f;
    int c = 0;
    uint8_t opts[4];
    for(uint8_t d = 0; d < 4; d++) {
        if(d == rev) continue;
        if(!passable(tile_at(g, tx + DX[d], ty + DY[d]))) continue;
        opts[c++] = d;
        float dd = distf(tile_c(tx + DX[d]), tile_c(ty + DY[d]), g->px, g->py);
        if(dd < bd) {
            bd = dd;
            best = d;
        }
    }
    if(best < 0) {
        n->dir = rev;
        return;
    }
    n->dir = (rnd(g) % 6 == 0) ? opts[rnd(g) % c] : (uint8_t)best;
}

static bool civ_blocked(Game* g, Npc* n) {
    int ax = n->x + DX[n->dir] * 9, ay = n->y + DY[n->dir] * 9;
    for(int i = 0; i < MAX_NPC; i++) {
        Npc* o = &g->npc[i];
        if(o == n || o->kind == K_NONE) continue;
        if(abs(o->x - ax) < 6 && abs(o->y - ay) < 6) return true;
    }
    if(g->pz < 0.4f && fabsf(g->px - ax) < 6 && fabsf(g->py - ay) < 6) return true;
    return false;
}

static void npc_update(Game* g, Npc* n) {
    if(n->kind == K_WRECK) {
        if(n->timer) n->timer--;
        if(!n->timer) n->kind = K_NONE;
        return;
    }
    if(n->kind == K_PARKED) return;

    int speed = 1;
    if(n->kind == K_CIV) {
        if(n->timer > 0 && n->timer < 1000) {
            n->timer--;
            return;
        }
        if(civ_blocked(g, n)) {
            if(++n->timer >= 1000 + FPS * 2)
                n->timer = 0;
            else if(n->timer < 1000)
                n->timer = 1000;
            if(n->timer >= 1000) return;
        } else {
            n->timer = 0;
        }
        if((g->tick & 1) && n->veh == V_CAR) return; // cars cruise at half speed
    } else if(n->kind == K_COP) {
        speed = g->wanted >= 3 ? 2 : 1;
    }

    for(int s = 0; s < speed; s++) {
        if(((n->x - 4) & 7) == 0 && ((n->y - 4) & 7) == 0) {
            if(n->kind == K_CIV)
                civ_choose(g, n);
            else
                cop_choose(g, n);
        }
        n->x += DX[n->dir];
        n->y += DY[n->dir];
    }
}

static void manage_npcs(Game* g) {
    for(int i = 0; i < MAX_NPC; i++) {
        Npc* n = &g->npc[i];
        if(n->kind == K_NONE) continue;
        float d = distf(n->x, n->y, g->px, g->py);
        if((n->kind == K_CIV || n->kind == K_PARKED) && d > 280) n->kind = K_NONE;
        if(n->kind == K_COP) {
            if(d > 240)
                n->kind = K_NONE;
            else if(g->wanted == 0 && d > 80)
                n->kind = K_NONE;
        }
    }
    int16_t x, y;
    uint8_t d;
    if(count_kind(g, K_CIV, -1) < CIV_TARGET) {
        Npc* n = free_slot(g);
        if(n && find_spot(g, 80, 200, &x, &y, &d))
            *n = (Npc){x, y, d, K_CIV, (rnd(g) % 5 == 0) ? V_BIKE : V_CAR, 0, 0};
    }
    if(count_kind(g, K_PARKED, V_BIKE) < 2) {
        Npc* n = free_slot(g);
        if(n && find_spot(g, 50, 160, &x, &y, &d)) *n = (Npc){x, y, d, K_PARKED, V_BIKE, 0, 0};
    }
    int want_cops = g->wanted > MAX_COPS ? MAX_COPS : g->wanted;
    if(g->spawn_cd) g->spawn_cd--;
    if(count_kind(g, K_COP, -1) < want_cops && !g->spawn_cd) {
        Npc* n = free_slot(g);
        if(n && find_spot(g, 80, 170, &x, &y, &d)) {
            *n = (Npc){x, y, d, K_COP, V_CAR, 0, 0};
            g->spawn_cd = FPS * 2;
        }
    }
    for(int i = 0; i < MAX_CASH; i++) {
        Cash* c = &g->cash[i];
        if(c->active && distf(c->x, c->y, g->px, g->py) > 320) c->active = false;
        if(!c->active && find_spot(g, 70, 250, &x, &y, NULL)) {
            c->x = x;
            c->y = y;
            c->active = true;
        }
    }
}

// ---------------------------------------------------------------- player

static bool try_enter_exit(Game* g) {
    if(g->in_car) {
        if(fabsf(g->car_speed) > 1.0f || g->pz > 0) return true;
        eject(g, K_PARKED);
        return true;
    }
    if(g->swimming || g->pz > 0) return false;
    Npc* best = NULL;
    float bd = g->weapon == W_FIST ? 14 : 9; // armed: OK shoots unless right next to a ride
    for(int i = 0; i < MAX_NPC; i++) {
        Npc* n = &g->npc[i];
        if(n->kind != K_CIV && n->kind != K_PARKED && n->kind != K_COP) continue;
        float d = distf(n->x, n->y, g->px, g->py);
        if(d < bd) {
            bd = d;
            best = n;
        }
    }
    if(!best) return false;
    if(best->kind == K_COP) {
        add_wanted(g, 2);
        toast(g, TR("Stole a police car!", "Угнал машину копов!"));
    } else if(best->kind == K_CIV) {
        if(rnd(g) % 100 < 35) {
            add_wanted(g, 1);
            toast(g, TR("Carjacking witnessed!", "Угон заметили!"));
        } else {
            toast(g, best->veh == V_BIKE ? TR("Bike stolen", "Байк угнан") : TR("Car stolen", "Тачка угнана"));
        }
    }
    g->px = best->x;
    g->py = best->y;
    g->car_dir = best->dir;
    g->pa = angle_from_dir(best->dir);
    g->veh = best->veh;
    g->car_speed = 0;
    g->car_hp = g->veh == V_BIKE ? 60 : 100;
    g->in_car = true;
    best->kind = K_NONE;
    notification_message(g->notif, &sequence_single_vibro);
    return true;
}

static void land(Game* g) {
    g->pz = 0;
    g->vz = 0;
    float dy = wrapf(g->pa - g->va);
    float p = wrapf(g->pitch);
    bool backwards = fabsf(dy) > PI_F - 0.7f;
    bool bad = fabsf(p) > 0.8f || (fabsf(dy) > 0.7f && !backwards);
    int halves = (int)((fabsf(g->air_yaw) + 0.6f) / PI_F);
    int flips = (int)((fabsf(g->air_pitch) + 1.0f) / (2 * PI_F));
    uint16_t air = g->air_t;
    g->pitch = 0;
    g->air_t = 0;
    if(backwards)
        g->car_speed = -g->car_speed * 0.5f;
    else
        g->car_speed *= 0.9f;
    if(bad) {
        toast(g, TR("CRASH LANDING!", "ЖЁСТКАЯ ПОСАДКА!"));
        if(g->veh == V_BIKE) {
            bail(g);
        } else {
            g->car_hp -= 30;
            g->car_speed *= 0.2f;
            g->hurt_flash = 6;
            notification_message(g->notif, &sequence_double_vibro);
        }
        return;
    }
    notification_message(g->notif, &sequence_single_vibro);
    if(air > 18) {
        int bonus = air * 3 + halves * 100 + flips * 300;
        bool insane = (halves >= 2 || flips >= 1) && air > 35;
        char b[64];
        snprintf(b, sizeof(b), "%s +$%d", insane ? TR("INSANE STUNT", "БЕЗУМНЫЙ ТРЮК") : TR("STUNT", "ТРЮК"), bonus);
        toast(g, b);
        g->money += bonus;
        if(g->mission == MS_STUNT && air >= g->m_need_air) mission_pass(g);
    }
}


// on-foot collision: land or water, but never off the map
static bool foot_free(Game* g, float x, float y) {
    const float r = 1.5f;
    float xs[2] = {x - r, x + r}, ys[2] = {y - r, y + r};
    for(int i = 0; i < 2; i++)
        for(int j = 0; j < 2; j++) {
            int tx = (int)(xs[i] / TILE), ty = (int)(ys[j] / TILE);
            if(xs[i] < TILE || ys[j] < TILE || tx >= MAP_W - 1 || ty >= MAP_H - 1) return false;
            uint8_t t = g->map[ty][tx];
            if(!passable(t) && t != T_WATER) return false;
        }
    return true;
}

static inline uint8_t tile_under(Game* g, float x, float y) {
    return tile_at(g, (int)(x / TILE), (int)(y / TILE));
}

static void foot_jump(Game* g) {
    if(g->pz > 0 || g->swimming || g->in_car) return;
    bool pier = tile_under(g, g->px, g->py) == T_PIER;
    g->vz = pier ? 0.15f : 0.11f;
    g->pz = 0.001f;
    g->va = g->pa;
    g->foot_v = g->walking ? (g->walk_t > 40 ? 1.6f : 1.0f) : 0.0f;
    if(pier) g->foot_v = fmaxf(g->foot_v, 1.1f);
    g->diving = pier;
    g->dive_p = 0;
    g->air_t = 0;
}

static void foot_move(Game* g, bool kl, bool kr, bool ku, bool kd) {
    // airborne: jump arc, dive pose builds up
    if(g->pz > 0 || g->vz > 0) {
        float nx = g->px + cosf(g->va) * g->foot_v, ny = g->py + sinf(g->va) * g->foot_v;
        if(foot_free(g, nx, ny)) {
            g->px = nx;
            g->py = ny;
        } else {
            g->foot_v = 0;
        }
        if(kl) g->pa -= 0.04f;
        if(kr) g->pa += 0.04f;
        g->vz -= 0.012f;
        g->pz += g->vz;
        g->air_t++;
        if(g->diving) g->dive_p = fminf(g->dive_p + 0.07f, 1.5f);
        if(g->pz <= 0) {
            g->pz = 0;
            g->vz = 0;
            if(tile_under(g, g->px, g->py) == T_WATER) {
                g->swimming = true;
                g->splash_t = 24;
                g->splash_x = g->px / TILE;
                g->splash_y = g->py / TILE;
                notification_message(g->notif, &sequence_single_vibro);
                if(g->diving && g->air_t > 18) {
                    g->money += 50;
                    toast(g, TR("NICE DIVE! +$50", "КЛАССНЫЙ НЫРОК +$50"));
                }
            }
            g->diving = false;
            g->dive_p = 0;
        }
        return;
    }

    float turn = g->swimming ? 0.05f : 0.075f;
    if(kl) g->pa -= turn;
    if(kr) g->pa += turn;
    float sp = 0;
    if(ku) sp = g->swimming ? 0.55f : (g->walk_t > 40 ? 1.6f : 1.0f);
    if(kd) sp = g->swimming ? -0.3f : -0.6f;
    g->walking = sp != 0;
    g->walk_t = (sp > 0) ? (g->walk_t < 1000 ? g->walk_t + 1 : g->walk_t) : 0;
    float phs = g->swimming ? 0.12f : (g->walk_t > 40 ? 0.42f : 0.3f);
    if(sp != 0) g->walk_ph += phs * (sp > 0 ? 1.0f : -1.0f);
    if(g->swimming) g->walk_ph += 0.03f; // keep treading water
    if(sp == 0) return;

    float mx = cosf(g->pa) * sp, my = sinf(g->pa) * sp;
    float nx = g->px + mx, ny = g->py + my;
    uint8_t cur = tile_under(g, g->px, g->py);
    uint8_t nxt = tile_under(g, nx, ny);
    if(!g->swimming && nxt == T_WATER && foot_free(g, nx, ny)) {
        if(cur == T_PIER) { // walked off the pier: dive!
            foot_jump(g);
            return;
        }
        g->swimming = true; // wade in from the shore
    }
    if(g->swimming && nxt != T_WATER && passable(nxt) && foot_free(g, nx, ny)) g->swimming = false;
    if(foot_free(g, nx, g->py)) g->px = nx;
    if(foot_free(g, g->px, ny)) g->py = ny;
}

static void player_move(Game* g) {
    bool wheel = g->wheel_open;
    bool kl = g->held[InputKeyLeft] && !wheel, kr = g->held[InputKeyRight] && !wheel;
    bool ku = g->held[InputKeyUp] && !wheel, kd = g->held[InputKeyDown] && !wheel;
    if(!g->in_car && g->aiming) {
        if(kl) g->pa -= 0.035f;
        if(kr) g->pa += 0.035f;
        // look up / down by shearing the view; faster the longer it is held
        int step = g->walk_t > 10 ? 2 : 1;
        if(ku || kd)
            g->walk_t++;
        else
            g->walk_t = 0;
        if(ku && g_hor < 60) g_hor += step;
        if(kd && g_hor > -30) g_hor -= step;
        g->walking = false;
        g->pa = wrapf(g->pa);
        g->cam_a = g->pa;
        return;
    }
    if(!g->in_car) {
        foot_move(g, kl, kr, ku, kd);
        g->pa = wrapf(g->pa);
        g->cam_a = wrapf(g->cam_a + wrapf(g->pa - g->cam_a) * 0.12f);
        g->car_dir = dir_from_angle(g->pa);
        return;
    }
    g->cam_a = g->pa;

    bool bike = g->veh == V_BIKE;
    float r = bike ? 2.0f : 3.0f;
    float sp = g->car_speed;

    if(g->pz > 0 || g->vz > 0) {
        // airborne: momentum carries us, arrows do tricks
        if(kl) {
            g->pa -= 0.14f;
            g->air_yaw -= 0.14f;
        }
        if(kr) {
            g->pa += 0.14f;
            g->air_yaw += 0.14f;
        }
        if(bike && ku) {
            g->pitch += 0.18f;
            g->air_pitch += 0.18f;
        }
        if(bike && kd) {
            g->pitch -= 0.18f;
            g->air_pitch -= 0.18f;
        }
        float nx = g->px + cosf(g->va) * sp, ny = g->py + sinf(g->va) * sp;
        if(box_free(g, nx, ny, r)) {
            g->px = nx;
            g->py = ny;
        } else {
            g->car_speed = sp = -sp * 0.3f;
        }
        g->vz -= 0.012f;
        g->pz += g->vz;
        g->air_t++;
        g->pa = wrapf(g->pa);
        if(g->pz <= 0) land(g);
        g->car_dir = dir_from_angle(g->pa);
        return;
    }

    uint8_t under = tile_at(g, (int)(g->px / TILE), (int)(g->py / TILE));
    float maxs;
    if(under == T_PARK || under == T_SAND)
        maxs = bike ? 1.8f : 1.3f;
    else if(under == T_DIRT)
        maxs = bike ? 3.4f : 2.0f;
    else
        maxs = bike ? 3.6f : 2.8f;
    float acc = bike ? 0.12f : 0.09f;
    if(ku) {
        sp += sp < 0 ? 0.2f : acc;
        if(sp > maxs) sp = fmaxf(maxs, sp - 0.15f);
    } else if(kd) {
        if(sp > 0) {
            sp -= 0.2f;
            if(sp < 0) sp = 0;
        } else {
            sp -= 0.05f;
            if(sp < -1.0f) sp = -1.0f;
        }
    } else {
        sp *= 0.96f;
        if(fabsf(sp) < 0.03f) sp = 0;
    }
    float steer = fminf(fabsf(sp) / 1.2f, 1.0f) * (bike ? 0.085f : 0.065f) * (sp < 0 ? -1.0f : 1.0f);
    if(kl) g->pa -= steer;
    if(kr) g->pa += steer;

    float c = cosf(g->pa), s_ = sinf(g->pa);
    int steps = (int)ceilf(fabsf(sp));
    for(int i = 0; i < steps; i++) {
        float st = sp / steps;
        float nx = g->px + c * st, ny = g->py + s_ * st;
        if(box_free(g, nx, ny, r)) {
            g->px = nx;
            g->py = ny;
        } else if(box_free(g, nx, g->py, r)) {
            g->px = nx;
            sp *= 0.85f;
        } else if(box_free(g, g->px, ny, r)) {
            g->py = ny;
            sp *= 0.85f;
        } else {
            if(fabsf(sp) > 1.6f) {
                g->car_hp -= (int)(fabsf(sp) * 6);
                g->hurt_flash = 4;
                notification_message(g->notif, &sequence_single_vibro);
                if(bike && fabsf(sp) > 2.6f) {
                    g->car_speed = 0;
                    bail(g);
                    return;
                }
            }
            sp = -sp * 0.2f;
            break;
        }
    }
    g->car_speed = sp;
    g->pa = wrapf(g->pa);
    g->car_dir = dir_from_angle(g->pa);

    // take off from a ramp
    if(tile_at(g, (int)(g->px / TILE), (int)(g->py / TILE)) == T_RAMP && sp > 1.3f) {
        g->vz = sp * (bike ? 0.085f : 0.07f);
        g->pz = 0.001f;
        g->va = g->pa;
        g->air_t = 0;
        g->air_yaw = g->air_pitch = 0;
        g->pitch = 0;
    }
    if(g->car_hp <= 0) wreck_vehicle(g);
}

static void collisions(Game* g) {
    bool airborne = g->pz > 0.4f;
    for(int i = 0; i < MAX_NPC && !airborne; i++) {
        Npc* n = &g->npc[i];
        if(n->kind == K_NONE || n->kind == K_WRECK) continue;
        float dx = fabsf(n->x - g->px), dy = fabsf(n->y - g->py);
        if(g->in_car) {
            if(dx >= 8 || dy >= 8) continue;
            float sp = fabsf(g->car_speed);
            if(n->kind == K_COP) {
                if(sp >= 2.0f) {
                    n->kind = K_WRECK;
                    n->timer = FPS * 8;
                    add_wanted(g, 1);
                    g->car_hp -= 15;
                    g->car_speed *= 0.3f;
                    toast(g, TR("Cop car wrecked!", "Копов разнёс!"));
                } else if(g->tick % 3 == 0) {
                    g->car_hp -= 1;
                }
            } else if(n->kind == K_PARKED && n->veh == V_BIKE && sp >= 1.0f) {
                n->kind = K_WRECK;
                n->timer = FPS * 8;
            } else if(sp >= 1.5f) {
                n->kind = K_WRECK;
                n->timer = FPS * 8;
                g->car_hp -= g->veh == V_BIKE ? 20 : 8;
                g->car_speed *= 0.4f;
                notification_message(g->notif, &sequence_single_vibro);
                if(g->mission == MS_RAMPAGE)
                    g->m_count++;
                else if(rnd(g) % 100 < 30)
                    add_wanted(g, 1);
                if(g->veh == V_BIKE && sp > 2.5f) {
                    bail(g);
                    return;
                }
            } else if(sp > 0.3f) {
                float back = g->car_speed > 0 ? -2.0f : 2.0f;
                g->car_speed = 0;
                if(n->kind == K_CIV) n->timer = FPS;
                float nx = g->px + cosf(g->pa) * back, ny = g->py + sinf(g->pa) * back;
                if(box_free(g, nx, ny, 3)) {
                    g->px = nx;
                    g->py = ny;
                }
            }
            if(g->car_hp <= 0) {
                wreck_vehicle(g);
                return;
            }
        } else if(n->kind == K_COP && dx < 7 && dy < 7 && !g->swimming) {
            kill_player(g, true);
            return;
        }
    }
    for(int i = 0; i < MAX_CASH; i++) {
        Cash* c = &g->cash[i];
        if(c->active && !airborne && fabsf(c->x - g->px) < 6 && fabsf(c->y - g->py) < 6) {
            c->active = false;
            int v = 25 + (rnd(g) % 8) * 25;
            g->money += v;
            char b[24];
            snprintf(b, sizeof(b), "+$%d", v);
            toast(g, b);
        }
    }
    int tx = (int)(g->px / TILE), ty = (int)(g->py / TILE);
    if(g->in_car && tile_at(g, tx, ty) == T_SPRAY && g->wanted > 0 && fabsf(g->car_speed) < 1.5f) {
        if(g->mission == MS_ESCAPE) {
            if(g->msg_t == 0) toast(g, TR("No cheating! Lose them", "Без читов! Оторвись"));
        } else if(g->money >= 250) {
            g->money -= 250;
            g->wanted = 0;
            g->car_hp = g->veh == V_BIKE ? 60 : 100;
            toast(g, TR("Resprayed! -$250", "Перекрашено -$250"));
            notification_message(g->notif, &sequence_success);
        } else if(g->msg_t == 0) {
            toast(g, TR("Respray costs $250", "Покраска стоит $250"));
        }
    }
}

static void police_logic(Game* g) {
    bool cop_near = false;
    for(int i = 0; i < MAX_NPC; i++) {
        Npc* n = &g->npc[i];
        if(n->kind != K_COP) continue;
        float d = distf(n->x, n->y, g->px, g->py);
        if(d < 90) cop_near = true;
        if(g->wanted >= 3 && d < 48 && !g->shoot_cd) {
            g->shoot_cd = FPS * 3 / 2 - g->wanted * 4;
            if(rnd(g) % 100 < 60) {
                if(g->in_car) {
                    g->car_hp -= 6;
                    g->hurt_flash = 3;
                } else {
                    hurt(g, 9);
                }
            }
        }
    }
    if(g->shoot_cd) g->shoot_cd--;
    if(g->wanted > 0) {
        if(cop_near)
            g->cool = 0;
        else if(++g->cool > FPS * 8) {
            g->wanted--;
            g->cool = 0;
            if(g->wanted == 0) toast(g, TR("Lost the cops", "Копы отстали"));
        }
    } else if(g->tick % (FPS * 2) == 0 && g->hp < 100) {
        g->hp++;
    }
    if(g->in_car && g->car_hp <= 0) wreck_vehicle(g);
}

static void mission_logic(Game* g) {
    if(g->mission == MS_NONE) {
        // story marker
        if(g->chapter < N_CHAPTERS) {
            const Chapter* c = &CHAPTERS[g->chapter];
            if(distf(g->px, g->py, tile_c(c->mx), tile_c(c->my)) < 10 && g->pz == 0) {
                start_scene(g, &c->pre, CA_START);
                return;
            }
        }
        // side job marker
        if(distf(g->px, g->py, g->mk_x, g->mk_y) < 9) {
            uint32_t r = rnd(g) % 4;
            int16_t x, y;
            g->m_story = false;
            if(r == 0) {
                if(!g->in_car) {
                    if(g->msg_t == 0) toast(g, TR("Job needs wheels!", "Нужна тачка!"));
                    return;
                }
                if(!find_spot(g, 220, 600, &x, &y, NULL)) return;
                float d = distf(x, y, g->px, g->py);
                begin_mission(g, MS_DELIVER, 15 + (int)(d / 14), 200 + (int32_t)d);
                g->m_tx = x;
                g->m_ty = y;
                toast(g, TR("Deliver it to X!", "Пригони к X!"));
            } else if(r == 1) {
                begin_mission(g, MS_ESCAPE, 80, 700);
                add_wanted(g, 3);
                toast(g, TR("Shake off the cops!", "Оторвись от копов!"));
            } else if(r == 2) {
                begin_mission(g, MS_RAMPAGE, 45, 500);
                toast(g, TR("Wreck 4 cars!", "Разбей 4 машины!"));
            } else {
                begin_mission(g, MS_STUNT, 90, 600);
                g->m_need_air = 30;
                toast(g, TR("Jump a ramp, 1s air!", "Прыжок: 1с в воздухе"));
            }
        }
        return;
    }
    if(--g->m_timer <= 0) {
        mission_fail(g, TR("Time's up! Failed", "Время вышло!"));
        return;
    }
    switch(g->mission) {
    case MS_DELIVER:
        if(g->in_car && distf(g->px, g->py, g->m_tx, g->m_ty) < 12) mission_pass(g);
        break;
    case MS_BIKE:
        if(distf(g->px, g->py, g->m_tx, g->m_ty) < 12) {
            if(g->in_car && g->veh == V_BIKE)
                mission_pass(g);
            else if(g->msg_t == 0)
                toast(g, TR("Come back on a bike!", "Нужен байк!"));
        }
        break;
    case MS_ESCAPE:
        if(g->wanted == 0) mission_pass(g);
        break;
    case MS_RAMPAGE:
        if(g->m_count >= 4) mission_pass(g);
        break;
    default: break;
    }
}


// ---------------------------------------------------------------- gators

static bool gator_free(Game* g, float x, float y) {
    int tx = (int)floorf(x), ty = (int)floorf(y);
    if(tx < 1 || ty < 1 || tx >= MAP_W - 1 || ty >= MAP_H - 1) return false;
    uint8_t t = g->map[ty][tx];
    return t == T_WATER || t == T_PARK || t == T_SAND;
}

static void gators_init(Game* g) {
    float cx = 3 + GATOR_BX * 8 + 3.0f, cy = 3 + GATOR_BY * 8 + 3.0f;
    static const float off[MAX_GATORS][2] = {{-1.5f, -1.5f}, {1.5f, -1.0f}, {0.0f, 1.8f}, {-4.2f, 0.5f}, {4.0f, 2.5f}};
    for(int i = 0; i < MAX_GATORS; i++) {
        Gator* a = &g->gators[i];
        a->hx = cx + off[i][0];
        a->hy = cy + off[i][1];
        a->x = a->hx;
        a->y = a->hy;
        a->ang = i * 1.3f;
        a->hp = 3;
        a->alive = true;
        a->timer = 20 + i * 13;
    }
}

static void gators_update(Game* g) {
    float ux = g->px / TILE, uy = g->py / TILE;
    if(g->bite_cd) g->bite_cd--;
    for(int i = 0; i < MAX_GATORS; i++) {
        Gator* a = &g->gators[i];
        if(!a->alive) {
            if(a->timer) a->timer--;
            float d = distf(a->hx, a->hy, ux, uy);
            if(!a->timer && d > 16) {
                a->alive = true;
                a->hp = 3;
                a->x = a->hx;
                a->y = a->hy;
            }
            continue;
        }
        float dx = ux - a->x, dy = uy - a->y;
        float d = sqrtf(dx * dx + dy * dy);
        if(d > 40) continue; // asleep when far away
        bool water = g->map[(int)a->y][(int)a->x] == T_WATER;
        bool hunt = d < 6 && !g->in_car && g->state == ST_PLAY;
        float sp;
        if(hunt) {
            a->ang = atan2f(dy, dx);
            sp = water ? 0.085f : 0.06f;
        } else {
            if(a->timer) a->timer--;
            if(!a->timer) {
                a->timer = 40 + rnd(g) % 80;
                if(distf(a->x, a->y, a->hx, a->hy) > 4)
                    a->ang = atan2f(a->hy - a->y, a->hx - a->x);
                else
                    a->ang += ((int)(rnd(g) % 200) - 100) / 60.0f;
            }
            sp = (a->timer % 50 < 30) ? (water ? 0.03f : 0.02f) : 0.0f; // stop-and-go
        }
        if(sp > 0) {
            float nx = a->x + cosf(a->ang) * sp, ny = a->y + sinf(a->ang) * sp;
            if(gator_free(g, nx, ny)) {
                a->x = nx;
                a->y = ny;
                a->ph += sp * 9;
            } else {
                a->ang += 1.7f;
            }
        }
        // bite
        if(hunt && d < 0.75f && g->pz < 0.3f && !g->bite_cd) {
            g->bite_cd = 40;
            toast(g, TR("GATOR BITE!", "УКУС АЛЛИГАТОРА!"));
            notification_message(g->notif, &sequence_double_vibro);
            hurt(g, 10);
        }
        // run over by a vehicle
        if(g->in_car && d < 0.8f && fabsf(g->car_speed) > 1.4f) {
            a->alive = false;
            a->timer = FPS * 20;
            toast(g, TR("Gator flattened!", "Аллигатора задавил"));
        }
    }
}

// ---------------------------------------------------------------- weapons

static void kill_gator(Game* g, Gator* a) {
    a->alive = false;
    a->timer = FPS * 20;
    g->money += 40;
    toast(g, TR("Gator down! +$40", "Аллигатор +$40"));
}

static void aim_exit(Game* g) {
    g->aiming = false;
    g_hor = HOR_DEFAULT;
    g->cam_a = g->pa;
}

// does the shot pass a target of height h at distance `along`, lateral offset `lat`?
static bool shot_hits(Game* g, float along, float lat, float h, float cone) {
    if(!g->aiming) return lat < 0.45f + cone * along;
    if(lat > 0.25f + cone * 0.5f * along) return false;
    // height of the crosshair ray at that distance (eye at 0.88)
    float z = 0.88f + (g_hor - AIM_Y) * along / 97.0f;
    return z > -0.15f && z < h + 0.15f;
}

static void attack(Game* g) {
    if(g->fire_cd || g->in_car) return;
    float ux = g->px / TILE, uy = g->py / TILE;
    float fx = cosf(g->pa), fy = sinf(g->pa);
    if(g->weapon == W_FIST || g->swimming) {
        g->fire_cd = 12;
        g->punch_t = 10;
        for(int i = 0; i < MAX_GATORS; i++) {
            Gator* a = &g->gators[i];
            if(!a->alive) continue;
            float rx = a->x - ux, ry = a->y - uy;
            float along = rx * fx + ry * fy, lat = fabsf(rx * -fy + ry * fx);
            if(along > 0 && along < 1.0f && lat < 0.6f && --a->hp <= 0) kill_gator(g, a);
        }
        return;
    }
    static const float RANGE[W_COUNT] = {1, 12, 6, 10};
    static const float CONE[W_COUNT] = {0, 0.06f, 0.25f, 0.1f};
    static const uint8_t DMG[W_COUNT] = {1, 1, 3, 1};
    static const uint8_t CD[W_COUNT] = {12, 9, 26, 4};
    uint8_t w = g->weapon;
    g->fire_cd = CD[w];
    g->muzzle_t = 3;
    float range = RANGE[w];
    // walls stop bullets
    for(float t = 0.3f; t < range; t += 0.25f)
        if(solid(tile_at(g, (int)floorf(ux + fx * t), (int)floorf(uy + fy * t)))) {
            range = t;
            break;
        }
    float best = range;
    Gator* hit_g = NULL;
    Npc* hit_n = NULL;
    for(int i = 0; i < MAX_GATORS; i++) {
        Gator* a = &g->gators[i];
        if(!a->alive) continue;
        float rx = a->x - ux, ry = a->y - uy;
        float along = rx * fx + ry * fy, lat = fabsf(rx * -fy + ry * fx);
        if(along > 0.2f && along < best && shot_hits(g, along, lat, 0.15f, CONE[w])) {
            best = along;
            hit_g = a;
            hit_n = NULL;
        }
    }
    for(int i = 0; i < MAX_NPC; i++) {
        Npc* n = &g->npc[i];
        if(n->kind == K_NONE || n->kind == K_WRECK) continue;
        float rx = n->x / (float)TILE - ux, ry = n->y / (float)TILE - uy;
        float along = rx * fx + ry * fy, lat = fabsf(rx * -fy + ry * fx);
        float h = n->kind == K_COP ? 0.7f : (n->veh == V_BIKE ? 0.9f : 0.62f);
        if(along > 0.2f && along < best && shot_hits(g, along, lat + (g->aiming ? 0 : -0.1f), h, CONE[w])) {
            best = along;
            hit_n = n;
            hit_g = NULL;
        }
    }
    g->tr_x0 = ux + fx * 0.35f;
    g->tr_y0 = uy + fy * 0.35f;
    g->tr_x1 = ux + fx * best;
    g->tr_y1 = uy + fy * best;
    g->tr_t = 3;
    notification_message(g->notif, &sequence_single_vibro);
    if(hit_g || hit_n) g->hitmark_t = 6;
    if(hit_g) {
        hit_g->hp -= DMG[w];
        if(hit_g->hp <= 0) kill_gator(g, hit_g);
    } else if(hit_n) {
        hit_n->hits += DMG[w];
        uint8_t need = hit_n->kind == K_COP ? 6 : (hit_n->veh == V_BIKE ? 2 : 4);
        if(hit_n->kind == K_COP) add_wanted(g, 1);
        if(hit_n->hits >= need) {
            hit_n->kind = K_WRECK;
            hit_n->timer = FPS * 8;
            if(g->mission == MS_RAMPAGE) g->m_count++;
            if(rnd(g) % 100 < 50) add_wanted(g, 1);
        }
    }
    // gunfire near cops is a crime
    if(g->wanted == 0)
        for(int i = 0; i < MAX_NPC; i++)
            if(g->npc[i].kind == K_COP && distf(g->npc[i].x, g->npc[i].y, g->px, g->py) < 100) {
                add_wanted(g, 1);
                break;
            }
}

static void region_check(Game* g) {
    int tx = (int)(g->px / TILE), ty = (int)(g->py / TILE);
    uint8_t r = tile_region(tx, ty) + 1;
    if(tile_at(g, tx, ty) == T_PIER) r = 100;
    if((tx - 3) / 8 == GATOR_BX && (ty - 3) / 8 == GATOR_BY) r = 101;
    if(r != g->region) {
        bool first = g->region == 0;
        g->region = r;
        if(!first && g->msg_t == 0) toast(g, region_name(g, tx, ty));
    }
}

static void respawn_player(Game* g) {
    g->px = tile_c(28);
    g->py = tile_c(25);
    g->in_car = false;
    g->car_speed = 0;
    g->pa = 0;
    g->cam_a = 0;
    g->car_dir = 1;
    g->hp = 100;
    g->wanted = 0;
    g->cool = 0;
    g->pz = g->vz = 0;
    g->pitch = 0;
    g->swimming = g->diving = false;
    g->wheel_open = false;
    g->aiming = false;
    g_hor = HOR_DEFAULT;
    for(int i = 0; i < MAX_NPC; i++)
        if(g->npc[i].kind == K_COP) g->npc[i].kind = K_NONE;
}

static bool game_continue(Game* g) {
    SaveData d;
    if(!save_read(&d)) return false;
    game_reset(g);
    g->state = ST_PLAY;
    g->cs = NULL;
    g->chapter = d.chapter <= N_CHAPTERS ? d.chapter : N_CHAPTERS;
    g->weapon = d.weapon < W_COUNT ? d.weapon : W_PISTOL;
    g->money = d.money;
    g->px = d.px;
    g->py = d.py;
    g->pa = wrapf(d.pa);
    g->cam_a = g->pa;
    g->hp = d.hp;
    if(tile_at(g, (int)(g->px / TILE), (int)(g->py / TILE)) == T_WATER) g->swimming = true;
    toast(g, TR("Game loaded", "Игра загружена"));
    return true;
}

static void game_reset(Game* g) {
    memset(g->npc, 0, sizeof(g->npc));
    memset(g->cash, 0, sizeof(g->cash));
    g->money = 100;
    g->mission = MS_NONE;
    g->m_story = false;
    g->chapter = 0;
    g->msg_t = 0;
    g->weapon = W_PISTOL;
    gators_init(g);
    respawn_player(g);
    new_marker(g);
    spawn_parked_near(g, V_CAR);
    start_scene(g, &SC_INTRO, CA_NONE);
}

static void game_tick(Game* g) {
    g->tick++;
    if(g->msg_t) g->msg_t--;
    if(g->hurt_flash) g->hurt_flash--;

    if(g->state == ST_CUT) {
        g->cs_ang += 0.006f;
        if(g->cs_t < 200) g->cs_t++;
        return;
    }
    if(g->state == ST_DEAD) {
        if(--g->dead_t == 0) {
            int32_t loss = g->busted ? g->money * 3 / 10 : 100;
            if(loss > g->money) loss = g->money;
            g->money -= loss;
            respawn_player(g);
            g->state = ST_PLAY;
        }
        return;
    }
    if(g->state != ST_PLAY) return;
    if(g->wheel_open && (g->tick & 1)) return; // slow motion while choosing a weapon
    if(g->fire_cd) g->fire_cd--;
    if(g->muzzle_t) g->muzzle_t--;
    if(g->punch_t) g->punch_t--;
    if(g->tr_t) g->tr_t--;
    if(g->hitmark_t) g->hitmark_t--;
    if(g->aiming && (g->in_car || g->swimming || g->pz > 0 || g->weapon == W_FIST)) aim_exit(g);
    if(g->splash_t) g->splash_t--;
    if(g->tick % 15 == 0) region_check(g);

    player_move(g);
    if(g->state != ST_PLAY) return;
    for(int i = 0; i < MAX_NPC; i++)
        if(g->npc[i].kind != K_NONE) npc_update(g, &g->npc[i]);
    collisions(g);
    if(g->state != ST_PLAY) return;
    gators_update(g);
    if(g->state != ST_PLAY) return;
    police_logic(g);
    if(g->state != ST_PLAY) return;
    mission_logic(g);
    if(g->state != ST_PLAY) return;
    manage_npcs(g);
}


// ---------------------------------------------------------------- text (own 5x7 font, Latin + Cyrillic)

static bool g_bold = false;

// next glyph from a UTF-8 string; returns NULL at the end
static const uint8_t* next_glyph(const char** sp) {
    const unsigned char* s = (const unsigned char*)*sp;
    if(!*s) return NULL;
    uint32_t cp;
    if(*s < 0x80) {
        cp = *s;
        s++;
    } else if((*s & 0xE0) == 0xC0) {
        if(!s[1]) {
            *sp = (const char*)(s + 1);
            return NULL; // cut in the middle of a letter (typewriter)
        }
        cp = ((s[0] & 0x1F) << 6) | (s[1] & 0x3F);
        s += 2;
    } else {
        s++;
        while((*s & 0xC0) == 0x80) s++;
        cp = '?';
    }
    *sp = (const char*)s;
    if(cp >= 'a' && cp <= 'z') cp -= 32;
    if(cp >= 0x430 && cp <= 0x44F) cp -= 0x20;
    if(cp == 0x451) cp = 0x401;
    if(cp >= 0x410 && cp <= 0x42F) return FONT_CYR[cp - 0x410];
    if(cp == 0x401) return FONT_CYR[32];
    if(cp >= 32 && cp < 96) return FONT_ASCII[cp - 32];
    return FONT_ASCII['?' - 32];
}

static int txt_width(Canvas* c, const char* s) {
    UNUSED(c);
    int n = 0;
    while(next_glyph(&s)) n++;
    return n ? n * 6 - 1 : 0;
}

// x = left, y = baseline (like canvas_draw_str)
static void txt_draw(Canvas* c, int x, int y, const char* s) {
    int top = y - (g_bold ? 8 : 7);
    const uint8_t* gl;
    while((gl = next_glyph(&s))) {
        for(int r = 0; r < 7; r++)
            for(int b = 0; b < 5; b++)
                if(gl[r] & (1 << (4 - b))) {
                    int px = x + b, py = top + r;
                    if(px >= 0 && py >= 0 && px < 128 && py < 64) canvas_draw_dot(c, px, py);
                    if(g_bold && px >= 0 && px < 128 && py + 1 >= 0 && py + 1 < 64) canvas_draw_dot(c, px, py + 1);
                }
        x += 6;
    }
}

static void txt_aligned(Canvas* c, int x, int y, Align h, Align v, const char* s) {
    int w = txt_width(c, s);
    if(h == AlignCenter) x -= w / 2;
    if(h == AlignRight) x -= w;
    int base = y;
    if(v == AlignCenter) base = y + 4;
    if(v == AlignTop) base = y + 7;
    txt_draw(c, x, base, s);
}

// ---------------------------------------------------------------- canvas helpers

static void dot(Canvas* c, int x, int y) {
    if(x >= 0 && y >= 0 && x < SCR_W && y < SCR_H) canvas_draw_dot(c, x, y);
}

static void box(Canvas* c, int x, int y, int w, int h) {
    if(x < 0) {
        w += x;
        x = 0;
    }
    if(y < 0) {
        h += y;
        y = 0;
    }
    if(x + w > SCR_W) w = SCR_W - x;
    if(y + h > SCR_H) h = SCR_H - y;
    if(w > 0 && h > 0) canvas_draw_box(c, x, y, w, h);
}

static void hline(Canvas* c, int x0, int x1, int y) {
    if(x0 > x1) {
        int t = x0;
        x0 = x1;
        x1 = t;
    }
    box(c, x0, y, x1 - x0 + 1, 1);
}

static void frame(Canvas* c, int x, int y, int w, int h) {
    box(c, x, y, w, 1);
    box(c, x, y + h - 1, w, 1);
    box(c, x, y, 1, h);
    box(c, x + w - 1, y, 1, h);
}

static void draw_star(Canvas* c, int x, int y, bool on) {
    if(on) {
        dot(c, x + 2, y);
        hline(c, x, x + 4, y + 1);
        hline(c, x + 1, x + 3, y + 2);
        dot(c, x, y + 3);
        dot(c, x + 1, y + 3);
        dot(c, x + 3, y + 3);
        dot(c, x + 4, y + 3);
    } else {
        dot(c, x + 2, y + 1);
        dot(c, x + 1, y + 2);
        dot(c, x + 3, y + 2);
    }
}

// ---------------------------------------------------------------- 3D renderer

#define FOV_K   0.66f
#define FOCAL   97.0f // (SCR_W/2) / FOV_K
#define HORIZON g_hor
#define VIEW_D  22.0f
#define ROCK_D  44.0f
#define SUN_A   (-1.25f)

enum {
    SP_CAR,
    SP_COP,
    SP_BIKE,
    SP_PBIKE,
    SP_WRECK,
    SP_PALM,
    SP_RAMP,
    SP_CASH,
    SP_BM,
    SP_BX,
    SP_BSPRAY,
    SP_BSTORY,
    SP_KAI,
    SP_LENA,
    SP_SABLE,
    SP_TREE,
    SP_POST,
    SP_SPLASH,
    SP_PCAR, // the player's own vehicle, seen from outside in cutscenes
    SP_PBIKE_RIDDEN,
};


static inline __attribute__((always_inline)) void fbp(Game* g, int x, int y, bool black) {
    if(x < 0 || y < 0 || x >= SCR_W || y >= SCR_H) return;
    uint8_t* p = &g->fb[y * (SCR_W / 8) + (x >> 3)];
    uint8_t m = (uint8_t)(1u << (x & 7));
    if(black)
        *p |= m;
    else
        *p &= (uint8_t)~m;
}

static bool chr_px(char ch, uint32_t tick, int x, int y, bool* black) {
    switch(ch) {
    case '#': *black = true; return true;
    case '.': *black = false; return true;
    case ':': *black = ((x + y) & 1) == 0; return true;
    case 'L': *black = (tick & 4) != 0; return true;
    case 'R': *black = (tick & 4) == 0; return true;
    default: return false;
    }
}

// scaled, depth tested
static void blit_scaled(
    Game* g, const Bmp* b, int x0, int y0, int pw, int ph, float depth, bool flip) {
    if(pw <= 0 || ph <= 0) return;
    int i0 = x0 < 0 ? -x0 : 0, i1 = (x0 + pw > SCR_W) ? SCR_W - x0 : pw;
    int j0 = y0 < 0 ? -y0 : 0, j1 = (y0 + ph > SCR_H) ? SCR_H - y0 : ph;
    for(int i = i0; i < i1; i++) {
        int col = x0 + i;
        if(depth >= g->zbuf[col]) continue;
        int u = i * b->w / pw;
        if(flip) u = b->w - 1 - u;
        for(int j = j0; j < j1; j++) {
            int v = j * b->h / ph;
            bool blk;
            if(chr_px(b->rows[v][u], g->tick, col, y0 + j, &blk)) fbp(g, col, y0 + j, blk);
        }
    }
}

// integer scale, quarter-turn rotation, no depth test (foreground)
static void blit_fixed(Game* g, const Bmp* b, int cx, int bottom, int s, int rot, bool flip) {
    rot &= 3;
    int bw = b->w, bh = b->h;
    int dw = (rot & 1) ? bh : bw, dh = (rot & 1) ? bw : bh;
    int x0 = cx - dw * s / 2, y0 = bottom - dh * s;
    for(int j = 0; j < dh * s; j++) {
        for(int i = 0; i < dw * s; i++) {
            int di = i / s, dj = j / s;
            int u, v;
            switch(rot) {
            case 1: u = dj; v = bh - 1 - di; break;
            case 2: u = bw - 1 - di; v = bh - 1 - dj; break;
            case 3: u = bw - 1 - dj; v = di; break;
            default: u = di; v = dj; break;
            }
            if(flip) u = bw - 1 - u;
            bool blk;
            if(chr_px(b->rows[v][u], g->tick, x0 + i, y0 + j, &blk)) fbp(g, x0 + i, y0 + j, blk);
        }
    }
}

static float block_h(int tx, int ty) {
    int bx = (tx - 3) / 8, by = (ty - 3) / 8;
    uint32_t h = hash2(bx, by);
    switch(region_of(bx, by)) {
    case R_DOWNTOWN: {
        static const float dt[6] = {3.0f, 3.8f, 4.6f, 5.4f, 6.2f, 7.2f};
        return dt[(h >> 8) % 6];
    }
    case R_SUBURB: return 0.95f + (hash2(tx / 2, ty / 2) % 3) * 0.15f;
    case R_BEACH: return 0.85f;
    case R_KEYS: return 1.3f;
    default: break;
    }
    if(h % 10 == 2) return 1.2f;
    static const float hs[6] = {1.4f, 1.9f, 2.4f, 3.0f, 3.6f, 4.4f};
    return hs[(h >> 8) % 6];
}

static uint8_t block_style(int tx, int ty) {
    int bx = (tx - 3) / 8, by = (ty - 3) / 8;
    uint8_t r = region_of(bx, by);
    if(r == R_SUBURB || r == R_BEACH || r == R_KEYS) return 3;
    uint8_t st = (hash2(bx, by) >> 12) % 3;
    if(r == R_DOWNTOWN && st == 2) st = 1; // downtown: towers, no brick
    return st;
}

static float rock_h(int tx, int ty, float u) {
    uint32_t h = hash2(tx * 7, ty * 13);
    float base = 2.2f + (h % 4) * 0.5f + ((tx < 9 || ty < 9) ? 1.4f : 0.0f);
    float pk = ((h >> 4) & 255) / 255.0f * 0.6f + 0.2f;
    float d = fabsf(u - pk);
    return base + 1.8f * (1.0f - d * 1.7f);
}

static void render_sky(Game* g, float a) {
    // retro striped sun
    float diff = wrapf(SUN_A - a);
    if(fabsf(diff) < 0.9f) {
        int sx = 64 + (int)(FOCAL * tanf(diff)), sy = 11 + (HORIZON - HOR_DEFAULT), r = 8;
        for(int yy = -r; yy <= r; yy++)
            for(int xx = -r; xx <= r; xx++) {
                int d2 = xx * xx + yy * yy;
                if(d2 > r * r) continue;
                int x = sx + xx, y = sy + yy;
                bool ring = d2 > (r - 1) * (r - 1);
                bool stripe = yy > 0 && (yy % 3 != 0);
                bool top = yy <= 0 && ((x + y) & 1);
                if(ring || stripe || top) fbp(g, x, y, true);
            }
    }
    for(int x = 0; x < SCR_W; x++) {
        float ang = a + atanf((x - 64) / FOCAL);
        // far mountain range with snow caps
        float m = 9.0f + 4.0f * sinf(ang * 3) + 2.5f * sinf(ang * 7 + 1) + 1.5f * sinf(ang * 13 + 2);
        int mt = HORIZON - (int)m;
        for(int y = mt; y < HORIZON; y++) {
            bool b;
            if(y == mt)
                b = true;
            else if(y < mt + 3)
                b = false;
            else
                b = ((x + y) % 3) == 0 || (y == mt + 3 && (x & 1));
            fbp(g, x, y, b);
        }
        // city skyline in front
        int idx = (int)floorf(ang * 12.0f) % 75;
        if(idx < 0) idx += 75;
        uint32_t h = hash2(idx, 7);
        if(h % 3 == 0) continue;
        int bh = 2 + (int)(h % 8);
        for(int y = HORIZON - bh; y < HORIZON; y++) fbp(g, x, y, ((x + y) & 1) == 0 || y == HORIZON - bh);
        fbp(g, x, HORIZON, true);
    }
}

typedef struct {
    int tx, ty;
    uint8_t t;
    bool nl, nr, nt, nb; // neighbour not drivable (road edges)
} TileCache;

static inline int ffloor(float v) {
    return (int)(v + 1024.0f) - 1024;
}

static bool floor_px(Game* g, float wx, float wy, bool detail, TileCache* tc) {
    int tx = ffloor(wx), ty = ffloor(wy);
    float u = wx - tx, v = wy - ty;
    if(tx != tc->tx || ty != tc->ty) {
        tc->tx = tx;
        tc->ty = ty;
        tc->t = tile_at(g, tx, ty);
        if(tc->t == T_ROAD) {
            tc->nl = !drivable(tile_at(g, tx - 1, ty));
            tc->nr = !drivable(tile_at(g, tx + 1, ty));
            tc->nt = !drivable(tile_at(g, tx, ty - 1));
            tc->nb = !drivable(tile_at(g, tx, ty + 1));
        }
    }
    uint8_t t = tc->t;
    switch(t) {
    case T_SPRAY: return (((int)(u * 4)) + ((int)(v * 4))) & 1;
    case T_PIER: {
        if((v < 0.07f && tile_at(g, tx, ty - 1) == T_WATER) || (v > 0.93f && tile_at(g, tx, ty + 1) == T_WATER) ||
           (u > 0.93f && tile_at(g, tx + 1, ty) == T_WATER))
            return true;
        float pl = u * 5;
        return (pl - floorf(pl)) < 0.14f || (detail && (hash2((int)(wx * 10), (int)(wy * 3)) % 9) == 0);
    }
    case T_RAMP: {
        float s = (u + v) * 3;
        return (s - floorf(s)) < 0.5f;
    }
    case T_DIRT: {
        uint32_t h = hash2((int)(wx * 5), (int)(wy * 5));
        return (h % 5) == 0;
    }
    case T_ROAD: {
        const float SW = 0.3f;
        bool l = u < SW && tc->nl;
        bool r = u > 1 - SW && tc->nr;
        bool t_ = v < SW && tc->nt;
        bool b = v > 1 - SW && tc->nb;
        if(l || r || t_ || b) {
            if((l && u > SW - 0.06f) || (r && u < 1 - SW + 0.06f) || (t_ && v > SW - 0.06f) ||
               (b && v < 1 - SW + 0.06f))
                return true; // curb
            if(!detail) return false;
            float a = u * 3, c = v * 3;
            return (a - floorf(a)) < 0.1f || (c - floorf(c)) < 0.1f; // paving
        }
        if(!detail) return false;
        int mx = tx & 7, my = ty & 7;
        bool vert = (mx == 1 || mx == 2), horz = (my == 1 || my == 2);
        if(vert && !horz) {
            bool dash = ((int)(v * 2)) == 0;
            if(dash && ((mx == 1 && u > 0.95f) || (mx == 2 && u < 0.05f))) return true;
            if(my == 3 || my == 0) {
                bool near = (my == 3) ? v < 0.35f : v > 0.65f;
                if(near && ((int)(u * 6)) % 2 == 0) return true; // crosswalk
            }
        }
        if(horz && !vert) {
            bool dash = ((int)(u * 2)) == 0;
            if(dash && ((my == 1 && v > 0.95f) || (my == 2 && v < 0.05f))) return true;
            if(mx == 3 || mx == 0) {
                bool near = (mx == 3) ? u < 0.35f : u > 0.65f;
                if(near && ((int)(v * 6)) % 2 == 0) return true;
            }
        }
        return false;
    }
    case T_PARK: return (hash2((int)(wx * 6), (int)(wy * 6)) & 7) == 0;
    case T_SAND: {
        float rp = v * 2.5f + u * 0.7f;
        if(detail && (rp - floorf(rp)) < 0.05f) return true; // wind ripples
        return (hash2((int)(wx * 7), (int)(wy * 7)) % 11) == 0;
    }
    case T_WATER: {
        // surf where water meets land
        if((u < 0.12f && passable(tile_at(g, tx - 1, ty))) || (u > 0.88f && passable(tile_at(g, tx + 1, ty))) ||
           (v < 0.12f && passable(tile_at(g, tx, ty - 1))) || (v > 0.88f && passable(tile_at(g, tx, ty + 1))))
            return ((int)(u * 9 + v * 9 + g->tick / 6)) & 1;
        float w = v * 3 + (u < 0.5f ? u : 1 - u) * 0.8f + g->tick * 0.02f;
        w -= floorf(w);
        return w < 0.2f;
    }
    default: return true;
    }
}

static void render_floor(Game* g, const Cam* c) {
    float r0x = c->dx - c->plx, r0y = c->dy - c->ply;
    float r1x = c->dx + c->plx, r1y = c->dy + c->ply;
    for(int y = HORIZON + 1; y < SCR_H; y++) {
        float rd = c->camH * FOCAL / (float)(y - HORIZON);
        if(rd > (g_lod == 0 ? 14.0f : VIEW_D)) continue;
        float fx = c->cx + rd * r0x, fy = c->cy + rd * r0y;
        float sx = rd * (r1x - r0x) / SCR_W, sy = rd * (r1y - r0y) / SCR_W;
        bool detail = rd < (g_lod == 2 ? 10 : 6);
        int step = (g_lod == 2 || rd < 3) ? 1 : 2;
        if(g_lod == 0 && (y & 1) && rd > 4) { // every other far row reuses the one above
            int y0 = y - 1;
            for(int x = 0; x < SCR_W; x++)
                if(g->fb[y0 * (SCR_W / 8) + (x >> 3)] & (1u << (x & 7))) fbp(g, x, y, true);
            continue;
        }
        sx *= step;
        sy *= step;
        TileCache tc = {-9999, -9999, 0, false, false, false, false};
        for(int x = 0; x < SCR_W; x += step) {
            if(floor_px(g, fx, fy, detail, &tc)) {
                fbp(g, x, y, true);
                if(step == 2) fbp(g, x + 1, y, true);
            }
            fx += sx;
            fy += sy;
        }
    }
}

// everything about a facade that depends only on the column (u), computed once per column
typedef struct {
    bool glass, glass_edge;       // shop windows
    bool grid_win, grid_border;   // classic window grid
    bool mull;                    // glass tower mullion
    bool bwin, bwin_border, bm0, bm1; // brick windows / vertical mortar (even/odd rows)
    bool door, knob, hwin, hwin_border; // houses
} ColU;

static inline void col_u(float u, ColU* k) {
    float u4 = u * 4;
    float f0 = u4 - (int)u4, f1 = (u4 + 0.5f) - (int)(u4 + 0.5f);
    k->glass = u > 0.12f && u < 0.88f;
    k->glass_edge = u < 0.16f || u > 0.84f;
    k->grid_win = u > 0.25f && u < 0.75f;
    k->grid_border = u < 0.3f || u > 0.7f;
    k->mull = f0 < 0.12f;
    k->bwin = u > 0.35f && u < 0.65f;
    k->bwin_border = u < 0.39f || u > 0.61f;
    k->bm0 = f0 < 0.08f;
    k->bm1 = f1 < 0.08f;
    k->door = u > 0.12f && u < 0.32f;
    k->knob = u > 0.27f && u < 0.3f;
    k->hwin = u > 0.5f && u < 0.85f;
    k->hwin_border = u < 0.54f || u > 0.81f || (u > 0.66f && u < 0.69f);
}

static inline __attribute__((always_inline)) bool
    building_px(uint8_t style, bool dark, const ColU* k, float z, float H, bool far, int x, int y) {
    bool d50 = ((x + y) & 1) == 0;
    if(z < 0.04f) return true;
    if(z < 0.44f) { // shop level
        if(z > 0.37f) return true;
        if(far) return dark ? d50 : false;
        bool glass = k->glass && z > 0.07f;
        if(glass && (k->glass_edge || z < 0.1f)) return true;
        return glass ? (d50 && (y & 1)) : dark;
    }
    if(z > H - 0.08f) return dark ? d50 : (y & 1);
    float fz = (z - 0.44f) * 2.2f;
    fz -= (int)fz;
    switch(style) {
    case 1: { // glass tower: mullions and floor bands
        if(far) return d50 || dark;
        bool line = k->mull || fz < 0.1f;
        if(dark) return line ? false : d50;
        return line || ((x & 1) && (y & 1) && (x & 2));
    }
    case 2: { // brick with small windows
        bool win = k->bwin && fz > 0.35f && fz < 0.75f;
        if(far) return dark ? d50 : ((x + y) % 4 == 0);
        if(win) return dark ? false : (k->bwin_border || fz < 0.39f || fz > 0.71f || d50);
        float row = z * 10;
        int ri = (int)row;
        bool mortar = (row - ri) < 0.18f || ((ri & 1) ? k->bm1 : k->bm0);
        if(dark) return !mortar && d50 ? true : mortar ? false : ((x + y) % 4 == 0);
        return mortar;
    }
    case 3: { // house / beach hut: plain walls, a door, a window, dark roof band
        if(z > H - 0.2f) return (z > H - 0.06f) || ((x + y) & 1) == 0;
        if(k->door && z < 0.62f) return !(k->knob && z > 0.28f && z < 0.34f);
        if(k->hwin && z > 0.38f && z < 0.68f) return k->hwin_border || z < 0.42f || z > 0.64f;
        if(far) return dark && ((x + y) & 1) == 0;
        float sd = z * 7;
        bool siding = (sd - (int)sd) < 0.12f;
        return dark ? (siding || ((x + y) % 4) == 0) : siding && (x & 1);
    }
    default: { // classic window grid
        if(far) return dark ? d50 : false;
        bool win = k->grid_win && fz > 0.35f && fz < 0.8f;
        if(dark) return win ? false : d50;
        if(!win) return false;
        return k->grid_border || fz < 0.42f || fz > 0.73f || ((x & 1) && (y & 1));
    }
    }
}

static inline __attribute__((always_inline)) bool rock_px(bool dark, float u, float z, float H, float dist, int x, int y) {
    if(z < 0.05f) return true;
    float snow = H - 0.9f;
    if(z > snow) {
        if(z < snow + 0.07f) return true;
        return dist < 12 && ((x * 7 + y * 3) % 11) == 0;
    }
    float st = z * 3.0f + u * 0.3f;
    if((st - floorf(st)) < 0.06f && dist < 20) return true; // rock strata
    uint32_t h = hash2((int)(u * 12) + 977 * (int)(z * 9), (int)(z * 9));
    bool speck = (h % 7) == 0 && ((x + y) & 1);
    if(dark) return speck ? false : ((x + y) & 1) == 0;
    return speck || ((x + y) % 6 == 0 && (y & 1));
}

static void render_walls(Game* g, const Cam* c) {
    int xstep = g_lod == 0 ? 2 : 1; // lowest detail: every other column is a copy
    for(int x = 0; x < SCR_W; x += xstep) {
        g->zbuf[x] = ROCK_D + 10;
        if(xstep == 2) g->zbuf[x + 1] = ROCK_D + 10;
        float camX = 2.0f * x / SCR_W - 1.0f;
        float rdx = c->dx + c->plx * camX, rdy = c->dy + c->ply * camX;
        int mx = (int)floorf(c->cx), my = (int)floorf(c->cy);
        float ddx = rdx == 0 ? 1e30f : fabsf(1.0f / rdx);
        float ddy = rdy == 0 ? 1e30f : fabsf(1.0f / rdy);
        int stx, sty;
        float sdx, sdy;
        if(rdx < 0) {
            stx = -1;
            sdx = (c->cx - mx) * ddx;
        } else {
            stx = 1;
            sdx = (mx + 1.0f - c->cx) * ddx;
        }
        if(rdy < 0) {
            sty = -1;
            sdy = (c->cy - my) * ddy;
        } else {
            sty = 1;
            sdy = (my + 1.0f - c->cy) * ddy;
        }
        int side = 0;
        uint8_t hit = 0;
        for(int i = 0; i < 96; i++) {
            if(sdx < sdy) {
                sdx += ddx;
                mx += stx;
                side = 0;
            } else {
                sdy += ddy;
                my += sty;
                side = 1;
            }
            if(mx < 0 || my < 0 || mx >= MAP_W || my >= MAP_H) break;
            uint8_t t = g->map[my][mx];
            if(solid(t)) {
                hit = t;
                break;
            }
        }
        if(!hit) continue;
        float dist = side == 0 ? sdx - ddx : sdy - ddy;
        if(dist > (hit == T_ROCK ? ROCK_D : VIEW_D)) continue;
        if(dist < 0.05f) dist = 0.05f;
        g->zbuf[x] = dist;
        float wu = side == 0 ? c->cy + dist * rdy : c->cx + dist * rdx;
        wu -= floorf(wu);
        float H;
        bool edge = false;
        if(hit == T_ROCK) {
            H = rock_h(mx, my, wu);
        } else {
            H = block_h(mx, my);
            if(side == 0)
                edge = (wu < 0.06f && tile_at(g, mx, my - 1) != T_BUILD) ||
                       (wu > 0.94f && tile_at(g, mx, my + 1) != T_BUILD);
            else
                edge = (wu < 0.06f && tile_at(g, mx - 1, my) != T_BUILD) ||
                       (wu > 0.94f && tile_at(g, mx + 1, my) != T_BUILD);
        }
        float sc = FOCAL / dist;
        int top = HORIZON - (int)((H - c->camH) * sc);
        int bot = HORIZON + (int)(c->camH * sc);
        int y0 = top < 0 ? 0 : top, y1 = bot >= SCR_H ? SCR_H - 1 : bot;
        bool dark = side == 1;
        uint8_t style = hit == T_BUILD ? block_style(mx, my) : 0;
        uint8_t* col = &g->fb[x >> 3];
        uint8_t bit = (uint8_t)(1u << (x & 7));
        ColU ku;
        memset(&ku, 0, sizeof(ku));
        if(hit == T_BUILD) col_u(wu, &ku);
        bool far = dist > 11;
        float dz = dist / FOCAL;
        float z = c->camH + (HORIZON - y0) * dz;
        for(int y = y0; y <= y1; y++, z -= dz) {
            bool b;
            if(y == top || edge)
                b = true;
            else
                b = hit == T_ROCK ? rock_px(dark, wu, z, H, dist, x, y) :
                                    building_px(style, dark, &ku, z, H, far, x, y);
            if(b)
                col[y * (SCR_W / 8)] |= bit;
            else
                col[y * (SCR_W / 8)] &= (uint8_t)~bit;
        }
        if(xstep == 2) {
            g->zbuf[x + 1] = dist;
            uint8_t bit2 = (uint8_t)(bit << 1); // x is even, so x+1 is in the same byte
            for(int y = y0; y <= y1; y++) {
                uint8_t* p = &col[y * (SCR_W / 8)];
                if(*p & bit)
                    *p |= bit2;
                else
                    *p &= (uint8_t)~bit2;
            }
        }
    }
}

static void add_spr(Spr* s, int* n, float x, float y, uint8_t type, float hx, float hy) {
    if(*n >= MAX_SPR) return;
    s[*n] = (Spr){x, y, 0, hx, hy, type};
    (*n)++;
}

// pick front / rear / side art depending on how we look at a heading
static const Bmp*
    view_of(const Bmp* rear, const Bmp* front, const Bmp* side, float hx, float hy, float rx, float ry, const Cam* c, bool* flip) {
    float len = sqrtf(rx * rx + ry * ry) + 1e-3f;
    float dot = (hx * rx + hy * ry) / len;
    *flip = false;
    if(dot > 0.6f) return rear;
    if(dot < -0.6f) return front;
    *flip = (hx * (-c->dy) + hy * c->dx) < 0;
    return side;
}

static void lena_spot(Game* g, float cx, float cy, float* ox, float* oy) {
    static const float offs[4][2] = {{0.9f, 0}, {0, 0.9f}, {-0.9f, 0}, {0, -0.9f}};
    for(int i = 0; i < 4; i++) {
        float x = cx + offs[i][0], y = cy + offs[i][1];
        if(passable(tile_at(g, (int)floorf(x), (int)floorf(y)))) {
            *ox = x;
            *oy = y;
            return;
        }
    }
    *ox = cx + 0.5f;
    *oy = cy;
}

static void render_sprites(Game* g, const Cam* c, bool cut) {
    Spr* spr = g->spr;
    int n = 0;
    float ux = g->px / TILE, uy = g->py / TILE;
    if(cut) {
        float hx = cosf(g->pa), hy = sinf(g->pa);
        if(g->in_car)
            add_spr(spr, &n, ux, uy, g->veh == V_BIKE ? SP_PBIKE_RIDDEN : SP_PCAR, hx, hy);

    } else {
        if(g->mission == MS_NONE) {
            add_spr(spr, &n, g->mk_x / (float)TILE, g->mk_y / (float)TILE, SP_BM, 0, 0);
            if(g->chapter < N_CHAPTERS) {
                float sx = CHAPTERS[g->chapter].mx + 0.5f, sy = CHAPTERS[g->chapter].my + 0.5f;
                add_spr(spr, &n, sx, sy, SP_BSTORY, 0, 0);
            }
        } else if(g->mission == MS_DELIVER || g->mission == MS_BIKE) {
            add_spr(spr, &n, g->m_tx / (float)TILE, g->m_ty / (float)TILE, SP_BX, 0, 0);
        }
    }
    for(int i = 0; i < 3; i++)
        add_spr(spr, &n, SPRAYS[i][0] + 0.5f, SPRAYS[i][1] + 0.5f, SP_BSPRAY, 0, 0);
    if(fabsf(PIER_X0 - c->cx) < 18 && fabsf(PIER_Y0 - c->cy) < 18)
        for(int x = PIER_X0; x <= PIER_X1 + 1; x++) {
            add_spr(spr, &n, x + 0.02f, PIER_Y0 + 0.06f, SP_POST, 0, 0);
            add_spr(spr, &n, x + 0.02f, PIER_Y1 + 0.94f, SP_POST, 0, 0);
        }
    if(g->splash_t) add_spr(spr, &n, g->splash_x, g->splash_y, SP_SPLASH, 0, 0);
    for(int i = 0; i < MAX_NPC; i++) {
        Npc* k = &g->npc[i];
        if(k->kind == K_NONE) continue;
        uint8_t t;
        if(k->kind == K_COP)
            t = SP_COP;
        else if(k->kind == K_WRECK)
            t = SP_WRECK;
        else if(k->veh == V_BIKE)
            t = k->kind == K_PARKED ? SP_PBIKE : SP_BIKE;
        else
            t = SP_CAR;
        add_spr(spr, &n, k->x / (float)TILE, k->y / (float)TILE, t, DX[k->dir], DY[k->dir]);
    }
    for(int i = 0; i < MAX_CASH; i++)
        if(g->cash[i].active)
            add_spr(spr, &n, g->cash[i].x / (float)TILE, g->cash[i].y / (float)TILE, SP_CASH, 0, 0);
    for(int i = 0; i < N_RAMPS; i++)
        if(fabsf(RAMPS[i][0] - c->cx) < 16 && fabsf(RAMPS[i][1] - c->cy) < 16)
            add_spr(spr, &n, RAMPS[i][0] + 0.5f, RAMPS[i][1] + 0.5f, SP_RAMP, 0, 0);
    int ctx = (int)c->cx, cty = (int)c->cy;
    for(int ty = cty - 12; ty <= cty + 12; ty++)
        for(int tx = ctx - 12; tx <= ctx + 12; tx++) {
            uint8_t tt = tile_at(g, tx, ty);
            if(tt != T_PARK && tt != T_SAND) continue;
            uint8_t rg = tile_region(tx, ty);
            if(rg == R_SUBURB || rg == R_SWAMP) {
                if(tt == T_PARK && hash2(tx * 5, ty * 3) % 3 == 0)
                    add_spr(spr, &n, tx + 0.5f, ty + 0.5f, SP_TREE, 0, 0);
                continue;
            }
            if(hash2(tx * 5, ty * 3) % 3) continue;
            bool by_road = drivable(tile_at(g, tx + 1, ty)) || drivable(tile_at(g, tx - 1, ty)) ||
                           drivable(tile_at(g, tx, ty + 1)) || drivable(tile_at(g, tx, ty - 1));
            if(by_road || tt == T_SAND) add_spr(spr, &n, tx + 0.5f, ty + 0.5f, SP_PALM, 0, 0);
        }

    float inv = 1.0f / (c->plx * c->dy - c->dx * c->ply);
    int m = 0;
    for(int i = 0; i < n; i++) {
        float rx = spr[i].x - c->cx, ry = spr[i].y - c->cy;
        float tY = inv * (-c->ply * rx + c->plx * ry);
        if(tY < 0.25f || tY > VIEW_D) continue;
        spr[i].d = tY;
        spr[m++] = spr[i];
    }
    for(int i = 1; i < m; i++) {
        Spr k = spr[i];
        int j = i - 1;
        while(j >= 0 && spr[j].d < k.d) {
            spr[j + 1] = spr[j];
            j--;
        }
        spr[j + 1] = k;
    }

    for(int i = 0; i < m; i++) {
        Spr* s = &spr[i];
        float rx = s->x - c->cx, ry = s->y - c->cy;
        float tX = inv * (c->dy * rx - c->dx * ry);
        float tY = s->d;
        float sc = FOCAL / tY;
        int sx = (int)(SCR_W / 2 * (1 + tX / tY));
        const Bmp* b;
        float unit = 0.06f, elev = 0;
        bool flip = false;
        switch(s->type) {
        case SP_CAR:
        case SP_PCAR: b = view_of(&CAR_REAR, &CAR_FRONT, &CAR_SIDE, s->hx, s->hy, rx, ry, c, &flip); break;
        case SP_COP: b = view_of(&COP_REAR, &COP_REAR, &COP_SIDE, s->hx, s->hy, rx, ry, c, &flip); break;
        case SP_BIKE:
        case SP_PBIKE_RIDDEN:
            b = view_of(&BIKE_REAR, &BIKE_FRONT, &BIKE_SIDE, s->hx, s->hy, rx, ry, c, &flip);
            break;
        case SP_PBIKE:
            b = view_of(&PBIKE_REAR, &PBIKE_REAR, &PBIKE_SIDE, s->hx, s->hy, rx, ry, c, &flip);
            break;
        case SP_KAI:
            b = view_of(&KAI_BACK, &KAI_FRONT, &KAI_SIDE, s->hx, s->hy, rx, ry, c, &flip);
            unit = 0.036f;
            break;
        case SP_LENA: b = &LENA; unit = 0.036f; break;
        case SP_SABLE: b = &SABLE; unit = 0.038f; break;
        case SP_WRECK: b = &WRECK; break;
        case SP_PALM: b = &PALM; unit = 0.13f; break;
        case SP_TREE: b = &TREE; unit = 0.11f; break;
        case SP_POST: b = &POST; unit = 0.05f; break;
        case SP_SPLASH:
            b = (g->splash_t / 4) & 1 ? &SPLASH : &SPLASH2;
            unit = 0.05f + (24 - g->splash_t) * 0.003f;
            break;
        case SP_RAMP: b = &RAMP; unit = 0.055f; break;
        case SP_CASH:
            b = &CASH;
            unit = 0.05f;
            elev = 0.15f + 0.05f * ((g->tick / 8) & 1);
            break;
        case SP_BM: b = &BEACON_M; unit = 0.12f; break;
        case SP_BX: b = &BEACON_X; unit = 0.12f; break;
        case SP_BSTORY: b = &BEACON_ST; unit = 0.12f; break;
        default: b = &BEACON_D; unit = 0.08f; break;
        }
        int pw = (int)(b->w * unit * sc), ph = (int)(b->h * unit * sc);
        if(pw < 1) pw = 1;
        if(ph < 1) ph = 1;
        int base = HORIZON + (int)((c->camH - elev) * sc);
        blit_scaled(g, b, sx - pw / 2, base - ph, pw, ph, tY, flip);
    }
}

static void radar_obj(Game* g, int ox, int oy, int r, float dx, float dy, const Cam* c, bool cross) {
    const float scale = 1.0f;
    float px_ = (dx * -c->dy + dy * c->dx) / scale, py_ = -(dx * c->dx + dy * c->dy) / scale;
    float l = sqrtf(px_ * px_ + py_ * py_);
    if(l > r - 3) {
        px_ = px_ / l * (r - 3);
        py_ = py_ / l * (r - 3);
    }
    int bx = ox + (int)lroundf(px_), by = oy + (int)lroundf(py_);
    bool on = (g->tick / 6) & 1;
    for(int a = -1; a <= 1; a++)
        for(int b2 = -1; b2 <= 1; b2++) {
            bool centre = a == 0 && b2 == 0;
            bool diag = a != 0 && b2 != 0;
            if(cross)
                fbp(g, bx + a, by + b2, (diag || centre) ? on || centre : false);
            else
                fbp(g, bx + a, by + b2, on || centre);
        }
}

static void render_radar(Game* g, const Cam* c) {
    const int ox = 16, oy = 47, r = 16;
    float ux = g->px / TILE, uy = g->py / TILE;
    // terrain under the radar only changes on logic ticks: cache it
    bool fresh = g->radar_tick != g->tick + 1;
    if(fresh) g->radar_tick = g->tick + 1;
    for(int yy = -r; yy <= r; yy++)
        for(int xx = -r; xx <= r; xx++) {
            int d2 = xx * xx + yy * yy;
            if(d2 > r * r) continue;
            int x = ox + xx, y = oy + yy;
            int ci = (yy + r) * 33 + (xx + r);
            if(!fresh) {
                fbp(g, x, y, g->radar[ci >> 3] & (1u << (ci & 7)));
                continue;
            }
            bool b;
            if(d2 > (r - 1) * (r - 1)) {
                b = true;
            } else {
                float wx = ux + (xx * -c->dy - yy * c->dx);
                float wy = uy + (xx * c->dx - yy * c->dy);
                uint8_t t = tile_at(g, ffloor(wx), ffloor(wy));
                switch(t) {
                case T_BUILD: b = ((x + y) & 1) == 0; break;
                case T_ROCK: b = true; break;
                case T_WATER: b = (x & 1) && (y & 1); break;
                case T_DIRT: b = ((x + y) % 4) == 0; break;
                case T_SAND: b = ((x * 3 + y) % 7) == 0; break;
                case T_RAMP:
                case T_SPRAY: b = true; break;
                default: b = false; break;
                }
            }
            if(b)
                g->radar[ci >> 3] |= (uint8_t)(1u << (ci & 7));
            else
                g->radar[ci >> 3] &= (uint8_t)~(1u << (ci & 7));
            fbp(g, x, y, b);
        }
    for(int i = 0; i < MAX_NPC; i++) {
        Npc* k = &g->npc[i];
        if(k->kind != K_COP) continue;
        float dx = k->x / (float)TILE - ux, dy = k->y / (float)TILE - uy;
        float px_ = dx * -c->dy + dy * c->dx, py_ = -(dx * c->dx + dy * c->dy);
        if(px_ * px_ + py_ * py_ > (r - 2) * (r - 2) || !(g->tick & 4)) continue;
        for(int a = 0; a < 2; a++)
            for(int b2 = 0; b2 < 2; b2++) fbp(g, ox + (int)px_ + a, oy + (int)py_ + b2, true);
    }
    if(g->mission == MS_NONE) {
        radar_obj(g, ox, oy, r, g->mk_x / (float)TILE - ux, g->mk_y / (float)TILE - uy, c, false);
        if(g->chapter < N_CHAPTERS)
            radar_obj(
                g, ox, oy, r, CHAPTERS[g->chapter].mx + 0.5f - ux, CHAPTERS[g->chapter].my + 0.5f - uy, c, true);
    } else if(g->mission == MS_DELIVER || g->mission == MS_BIKE) {
        radar_obj(g, ox, oy, r, g->m_tx / (float)TILE - ux, g->m_ty / (float)TILE - uy, c, true);
    }
    fbp(g, ox, oy - 2, true);
    fbp(g, ox, oy - 1, true);
    fbp(g, ox - 1, oy, true);
    fbp(g, ox, oy, true);
    fbp(g, ox + 1, oy, true);
    fbp(g, ox - 1, oy + 1, true);
    fbp(g, ox + 1, oy + 1, true);
}

static void make_cam(Game* g, Cam* c, float px, float py, float ang, float back, float camH) {
    c->dx = cosf(ang);
    c->dy = sinf(ang);
    c->plx = -c->dy * FOV_K;
    c->ply = c->dx * FOV_K;
    float cb = 0.3f;
    while(cb < back) {
        float tx = px - c->dx * (cb + 0.15f), ty = py - c->dy * (cb + 0.15f);
        if(solid(tile_at(g, (int)floorf(tx), (int)floorf(ty)))) break;
        cb += 0.1f;
    }
    c->cx = px - c->dx * cb;
    c->cy = py - c->dy * cb;
    c->camH = camH;
}

static void render_scene(Game* g, const Cam* c, bool cut) {
    memset(g->fb, 0, sizeof(g->fb));
    float a = atan2f(c->dy, c->dx);
    render_sky(g, a);
    render_floor(g, c);
    render_walls(g, c);
    render_sprites(g, c, cut);
}


// ---------------------------------------------------------------- 3D hero model
// Kai is built from tapered polygonal segments (local X right, Y forward,
// Z up, tile units) with jointed knees and elbows. Faces are transformed,
// back-face culled, depth sorted, lit and dithered; a silhouette mask gives
// him a clean outline against the busy city.

static const uint8_t BAYER[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};

typedef struct {
    const Cam* c;
    float wx, wy, wz;
    float fx, fy, rx, ry;
    int nf;
    float sc;
    float pitch; // whole body lean (+ = forward), pivot at hip height
    bool clip;   // hide what is under the water line
    float pc, ps; // cos/sin of pitch, filled in once per model
} MCtx;

static void m_world(const MCtx* m, float X, float Y, float Z, float* ox, float* oy, float* oz) {
    if(m->pitch != 0) {
        float c = m->pc, s = m->ps;
        float y = Y * c + (Z - 0.5f) * s;
        float z = 0.5f + (Z - 0.5f) * c - Y * s;
        Y = y;
        Z = z;
    }
    X *= m->sc;
    Y *= m->sc;
    Z *= m->sc;
    *ox = m->wx + m->rx * X + m->fx * Y;
    *oy = m->wy + m->ry * X + m->fy * Y;
    *oz = m->wz + Z;
}


// a model vertex transformed to world space and projected once, shared by faces
typedef struct {
    float wx, wy, wz;
    float sx, sy;
    bool ok; // in front of the camera
} PV;

static void proj_vert(const MCtx* m, const float* P, PV* o) {
    m_world(m, P[0], P[1], P[2], &o->wx, &o->wy, &o->wz);
    const Cam* c = m->c;
    float vx = o->wx - c->cx, vy = o->wy - c->cy;
    float depth = vx * c->dx + vy * c->dy;
    o->ok = depth >= 0.15f;
    if(!o->ok) return;
    float inv = FOCAL / depth;
    o->sx = 64 + (vx * -c->dy + vy * c->dx) * inv;
    o->sy = HORIZON - (o->wz - c->camH) * inv;
}

static void emit_face(Game* g, MCtx* m, const PV* const* v, int n, float nx, float ny, float nz, float tone) {
    if(m->nf >= MAX_FACES) return;
    float cx = 0, cy = 0, cz = 0;
    for(int k = 0; k < n; k++) {
        if(!v[k]->ok) return;
        cx += v[k]->wx;
        cy += v[k]->wy;
        cz += v[k]->wz;
    }
    float inv_n = 1.0f / n;
    cx *= inv_n;
    cy *= inv_n;
    cz *= inv_n;
    if(m->clip && cz < -0.01f) return; // under water
    if(m->pitch != 0) {
        float y = ny * m->pc + nz * m->ps;
        nz = nz * m->pc - ny * m->ps;
        ny = y;
    }
    const Cam* c = m->c;
    float wnx = m->rx * nx + m->fx * ny, wny = m->ry * nx + m->fy * ny, wnz = nz;
    float vx = cx - c->cx, vy = cy - c->cy, vz = cz - c->camH;
    if(wnx * vx + wny * vy + wnz * vz >= 0) return; // facing away
    Face* f = &g->faces[m->nf];
    for(int k = 0; k < n; k++) {
        f->sx[k] = v[k]->sx;
        f->sy[k] = v[k]->sy;
    }
    f->n = n;
    f->depth = vx * c->dx + vy * c->dy;
    const float lx = -0.36f, ly = -0.48f, lz = 0.80f;
    float lam = wnx * lx + wny * ly + wnz * lz;
    if(lam < 0) lam = 0;
    f->light = tone * (0.5f + 0.5f * lam);
    m->nf++;
}

// cos/sin rings for 4, 6 and 8 sided segments (built once)
static float RING_C[9][MAX_FV], RING_S[9][MAX_FV];
static bool ring_ready = false;

static void ring_init(void) {
    for(int n = 4; n <= 8; n += 2)
        for(int i = 0; i < n; i++) {
            float ang = 2 * PI_F * i / n + PI_F / n;
            RING_C[n][i] = cosf(ang);
            RING_S[n][i] = sinf(ang);
        }
    ring_ready = true;
}

// tapered n-gon prism from p0 (radii a) to p1 (radii b); axis lies in the Y-Z plane
static void seg(
    Game* g,
    MCtx* m,
    const float* p0,
    const float* p1,
    float rxa,
    float rya,
    float rxb,
    float ryb,
    int n,
    float tone,
    bool caps) {
    if(!ring_ready) ring_init();
    if(g_lod < 2 && n > 4) n = (g_lod == 0 || n <= 6) ? 4 : 6;
    if(n != 4 && n != 6 && n != 8) n = 4;
    float ax = p1[0] - p0[0], ay = p1[1] - p0[1], az = p1[2] - p0[2];
    float len = sqrtf(ax * ax + ay * ay + az * az);
    if(len < 1e-4f) return;
    float il = 1.0f / len;
    ax *= il;
    ay *= il;
    az *= il;
    // u = lateral X, v = axis x u (points forward for an upright segment)
    float vy = az, vz = -ay;
    const float* ca = RING_C[n];
    const float* sa = RING_S[n];
    PV bot[MAX_FV], top[MAX_FV];
    for(int i = 0; i < n; i++) {
        float pb[3] = {p0[0] + rxa * ca[i], p0[1] + vy * rya * sa[i], p0[2] + vz * rya * sa[i]};
        float pt[3] = {p1[0] + rxb * ca[i], p1[1] + vy * ryb * sa[i], p1[2] + vz * ryb * sa[i]};
        proj_vert(m, pb, &bot[i]);
        proj_vert(m, pt, &top[i]);
    }
    for(int i = 0; i < n; i++) {
        int j = (i + 1) % n;
        const PV* q[4] = {&bot[i], &bot[j], &top[j], &top[i]};
        float cm = (ca[i] + ca[j]) * 0.5f, sm = (sa[i] + sa[j]) * 0.5f;
        float nx = cm, ny = vy * sm, nz = vz * sm;
        float nl = 1.0f / (sqrtf(nx * nx + ny * ny + nz * nz) + 1e-6f);
        emit_face(g, m, q, 4, nx * nl, ny * nl, nz * nl, tone);
    }
    if(caps) {
        const PV* tq[MAX_FV];
        const PV* bq[MAX_FV];
        for(int i = 0; i < n; i++) {
            tq[i] = &top[i];
            bq[i] = &bot[n - 1 - i];
        }
        emit_face(g, m, tq, n, ax, ay, az, tone);
        emit_face(g, m, bq, n, -ax, -ay, -az, tone);
    }
}

static void limb_dir(float th, float* d) {
    d[0] = 0;
    d[1] = sinf(th);
    d[2] = -cosf(th);
}

static void add3(float* o, const float* a, const float* d, float l) {
    o[0] = a[0] + d[0] * l;
    o[1] = a[1] + d[1] * l;
    o[2] = a[2] + d[2] * l;
}

// Character looks (all original designs)
enum { HAIR_SHORT, HAIR_LONG, HAIR_HAT };

typedef struct {
    float sc;
    float top, pants, skin, hair, shoes;
    float sh_w, waist_w, hip_w; // shoulder / waist / hip half widths
    uint8_t hair_style;
    bool open_jacket; // white tee under an open jacket
    bool crop_top;    // bare midriff
    bool tie, shades, stubble, collar;
} Look;

// Kai: dark leather jacket with collar, white tee, jeans, short hair, stubble
static const Look LOOK_KAI = {1.0f, 0.2f, 0.55f, 1.0f, 0.03f, 0.03f, 0.165f, 0.11f, 0.12f, HAIR_SHORT, true, false, false, false, true, true};
// Lena: light cropped jacket, dark leggings, long hair in a ponytail, light sneakers
static const Look LOOK_LENA = {0.93f, 0.7f, 0.12f, 1.0f, 0.03f, 0.85f, 0.14f, 0.09f, 0.115f, HAIR_LONG, false, true, false, false, false, false};
// Sable: black suit, white shirt and tie, wide-brim hat, shades
static const Look LOOK_SABLE = {1.05f, 0.08f, 0.08f, 1.0f, 0.03f, 0.03f, 0.19f, 0.15f, 0.14f, HAIR_HAT, true, false, true, true, false, true};

typedef struct {
    float ph;      // gait phase
    float run;     // 0 walk .. 1 run
    bool moving;
    float tuck;    // jump: knees up
    bool dive;     // arms over the head, body tilting forward
    bool swim;     // front crawl
    uint8_t weapon;
    float punch;   // 0..1 right jab
    float recoil;  // gun kick
} Pose;

static const Pose POSE_IDLE = {0, 0, false, 0, false, false, W_FIST, 0, 0};

static void build_person(Game* g, MCtx* m, const Pose* P, const Look* L) {
    bool moving = P->moving;
    float ph = P->ph;
    float sw = moving ? sinf(ph) : 0;
    float breathe = (moving || P->swim) ? 0 : 0.004f * sinf(g->tick * 0.15f);
    float d[3], k[3], a[3], t[3];
    float leg_amp = 0.5f + 0.35f * P->run, knee_amp = 0.9f + 0.5f * P->run;
    float arm_amp = 0.45f + 0.4f * P->run, elbow = 0.35f + 0.9f * P->run;
    // legs with knees
    for(int side = -1; side <= 1; side += 2) {
        float s = side < 0 ? sw : -sw;
        float th = leg_amp * s;
        float bend = moving ? fmaxf(0, -s) * knee_amp : 0.05f;
        if(P->tuck > 0) {
            th = 0.8f * P->tuck + (side < 0 ? 0.15f : -0.1f);
            bend = 1.6f * P->tuck;
        }
        if(P->dive) {
            th = -0.1f;
            bend = 0.05f;
        }
        if(P->swim) {
            th = 0.3f * sinf(ph * 2 + (side < 0 ? 0 : PI_F));
            bend = 0.25f;
        }
        float hip[3] = {side * 0.06f, 0, 0.47f};
        limb_dir(th, d);
        add3(k, hip, d, 0.23f);
        seg(g, m, hip, k, 0.055f, 0.06f, 0.045f, 0.048f, 6, L->pants, false);
        limb_dir(th - bend, d);
        add3(a, k, d, 0.22f);
        seg(g, m, k, a, 0.045f, 0.048f, 0.036f, 0.04f, 6, L->pants, false);
        float toe[3] = {a[0], a[1] + 0.1f * cosf(th - bend), a[2] + 0.1f * sinf(th - bend) - 0.005f};
        float heel[3] = {a[0], a[1] - 0.03f, a[2] - 0.005f};
        seg(g, m, heel, toe, 0.042f, 0.03f, 0.04f, 0.025f, 4, L->shoes, true);
    }
    // pelvis and torso
    float p0[3] = {0, 0, 0.43f}, p1[3] = {0, 0, 0.51f};
    seg(g, m, p0, p1, L->hip_w, 0.07f, L->waist_w + 0.005f, 0.07f, 6, L->pants, true);
    float top0 = L->crop_top ? 0.6f : 0.46f, top1 = 0.75f + breathe;
    if(L->crop_top) {
        float mid0[3] = {0, 0, 0.5f}, mid1[3] = {0, 0, 0.6f};
        seg(g, m, mid0, mid1, L->waist_w, 0.062f, L->waist_w + 0.01f, 0.065f, 6, L->skin, false);
    }
    float tb[3] = {0, 0, top0}, tt[3] = {0, 0, top1};
    float wb = L->crop_top ? L->waist_w + 0.015f : L->waist_w + 0.01f;
    seg(g, m, tb, tt, wb, 0.07f, L->sh_w, 0.08f, 8, L->top, true);
    if(L->open_jacket) { // shirt showing through the open front
        float s0[3] = {0, 0.068f, top0 + 0.04f}, s1[3] = {0, 0.079f, top1 - 0.02f};
        seg(g, m, s0, s1, 0.03f, 0.004f, 0.045f, 0.004f, 4, 1.0f, false);
        if(L->tie) {
            float t0[3] = {0, 0.082f, top0 + 0.08f}, t1[3] = {0, 0.083f, top1 - 0.03f};
            seg(g, m, t0, t1, 0.014f, 0.003f, 0.01f, 0.003f, 4, 0.0f, false);
        }
    }
    if(L->collar) {
        for(int side = -1; side <= 1; side += 2) {
            float c0[3] = {side * 0.045f, 0.05f, top1 - 0.04f}, c1[3] = {side * 0.05f, 0.045f, top1 + 0.03f};
            seg(g, m, c0, c1, 0.02f, 0.012f, 0.028f, 0.012f, 4, L->top * 0.6f, true);
        }
    }
    // arms with elbows
    bool armed = P->weapon != W_FIST && !P->swim && !P->dive;
    bool two_hand = P->weapon == W_SHOTGUN || P->weapon == W_SMG;
    for(int side = -1; side <= 1; side += 2) {
        float s = side < 0 ? -sw : sw;
        float th = arm_amp * s, el = elbow;
        bool gun_arm = armed && (side > 0 || two_hand);
        if(gun_arm) { // aim straight ahead, kick on fire
            th = PI_F / 2 - 0.08f - (side < 0 ? 0.3f : 0) + P->recoil;
            el = side < 0 ? 0.5f : 0.0f;
        } else if(side > 0 && P->punch > 0) {
            th = PI_F / 2 * P->punch;
            el = 0.9f * (1 - P->punch);
        }
        if(P->tuck > 0 && !gun_arm) {
            th = 2.3f * P->tuck;
            el = 0.4f;
        }
        if(P->dive) {
            th = PI_F - 0.15f;
            el = 0;
        }
        if(P->swim) {
            th = ph + (side < 0 ? 0 : PI_F);
            el = 0.25f;
        }
        float sh[3] = {side * (L->sh_w + 0.01f), 0, 0.73f + breathe};
        limb_dir(th, d);
        add3(k, sh, d, 0.2f);
        seg(g, m, sh, k, 0.048f, 0.05f, 0.04f, 0.042f, 6, L->top, true);
        limb_dir(th + el, d);
        add3(a, k, d, 0.19f);
        seg(g, m, k, a, 0.04f, 0.042f, 0.032f, 0.034f, 6, L->top, false);
        add3(t, a, d, 0.06f);
        seg(g, m, a, t, 0.03f, 0.028f, 0.025f, 0.022f, 4, L->skin, true);
        if(gun_arm && side > 0) { // the gun itself
            float len = P->weapon == W_PISTOL ? 0.1f : (P->weapon == W_SHOTGUN ? 0.34f : 0.22f);
            float g0[3] = {t[0], t[1] - 0.02f, t[2] + 0.02f};
            float g1[3];
            add3(g1, g0, d, len);
            seg(g, m, g0, g1, 0.018f, 0.026f, 0.014f, 0.018f, 4, 0.0f, true);
            float gr1[3] = {t[0], t[1] - 0.01f, t[2] - 0.05f};
            seg(g, m, gr1, g0, 0.014f, 0.014f, 0.014f, 0.014f, 4, 0.0f, false); // grip
        }
    }
    // neck, jaw, head
    float n0[3] = {0, 0, 0.74f}, n1[3] = {0, 0, 0.79f};
    seg(g, m, n0, n1, 0.036f, 0.038f, 0.034f, 0.038f, 6, L->skin, false);
    float j0[3] = {0, 0.008f, 0.785f}, j1[3] = {0, 0.008f, 0.84f};
    seg(g, m, j0, j1, 0.043f, 0.048f, 0.062f, 0.068f, 8, L->stubble ? 0.72f : L->skin, true);
    float h0[3] = {0, 0.005f, 0.84f}, h1[3] = {0, 0, 0.93f};
    seg(g, m, h0, h1, 0.062f, 0.068f, 0.068f, 0.072f, 8, L->skin, false);
    // hair / hat
    if(L->hair_style == HAIR_HAT) {
        float b0[3] = {0, 0, 0.925f}, b1[3] = {0, 0, 0.94f};
        seg(g, m, b0, b1, 0.13f, 0.13f, 0.13f, 0.13f, 8, L->hair, true); // brim
        float c0[3] = {0, 0, 0.94f}, c1[3] = {0, 0, 1.03f};
        seg(g, m, c0, c1, 0.075f, 0.075f, 0.065f, 0.065f, 8, L->hair, true);
        float r0[3] = {0, 0, 0.94f}, r1[3] = {0, 0, 0.96f};
        seg(g, m, r0, r1, 0.077f, 0.077f, 0.076f, 0.076f, 8, 0.9f, false); // hat band
    } else {
        float hr0[3] = {0, -0.008f, 0.905f}, hr1[3] = {0, -0.012f, 0.975f};
        seg(g, m, hr0, hr1, 0.074f, 0.078f, 0.056f, 0.058f, 8, L->hair, true);
        if(L->hair_style == HAIR_LONG) {
            float lb0[3] = {0, -0.05f, 0.7f}, lb1[3] = {0, -0.05f, 0.94f};
            seg(g, m, lb0, lb1, 0.07f, 0.03f, 0.074f, 0.035f, 6, L->hair, true);
            float pt0[3] = {0, -0.09f, 0.93f}, pt1[3] = {0, -0.12f, 0.72f};
            seg(g, m, pt0, pt1, 0.025f, 0.025f, 0.012f, 0.012f, 4, L->hair, true); // ponytail
        } else {
            float bh0[3] = {0, -0.05f, 0.83f}, bh1[3] = {0, -0.045f, 0.93f};
            seg(g, m, bh0, bh1, 0.06f, 0.03f, 0.068f, 0.035f, 6, L->hair, false);
        }
    }
    // face
    if(L->shades) {
        float g0[3] = {0, 0.068f, 0.872f}, g1[3] = {0, 0.07f, 0.895f};
        seg(g, m, g0, g1, 0.058f, 0.004f, 0.058f, 0.004f, 4, 0.0f, true);
    } else {
        for(int side = -1; side <= 1; side += 2) {
            float e0[3] = {side * 0.026f, 0.07f, 0.875f}, e1[3] = {side * 0.026f, 0.072f, 0.89f};
            seg(g, m, e0, e1, 0.011f, 0.004f, 0.011f, 0.004f, 4, 0.0f, true);
            float w0[3] = {side * 0.026f, 0.071f, 0.898f}, w1[3] = {side * 0.026f, 0.072f, 0.905f};
            seg(g, m, w0, w1, 0.017f, 0.004f, 0.017f, 0.004f, 4, 0.0f, true);
        }
    }
}

static void fill_poly(Game* g, const Face* f, bool to_mask, int* bb) {
    float minx = f->sx[0], maxx = minx, miny = f->sy[0], maxy = miny;
    int n = f->n;
    for(int i = 1; i < n; i++) {
        minx = fminf(minx, f->sx[i]);
        maxx = fmaxf(maxx, f->sx[i]);
        miny = fminf(miny, f->sy[i]);
        maxy = fmaxf(maxy, f->sy[i]);
    }
    int x0 = ffloor(minx), x1 = ffloor(maxx) + 1, y0 = ffloor(miny), y1 = ffloor(maxy) + 1;
    if(x0 < 0) x0 = 0;
    if(y0 < 0) y0 = 0;
    if(x1 > SCR_W - 1) x1 = SCR_W - 1;
    if(y1 > SCR_H - 1) y1 = SCR_H - 1;
    if(x0 > x1 || y0 > y1) return;
    float area = 0;
    for(int i = 0; i < n; i++) {
        int j = (i + 1) % n;
        area += f->sx[i] * f->sy[j] - f->sx[j] * f->sy[i];
    }
    if(fabsf(area) < 0.01f) return;
    float sgn = area > 0 ? 1.0f : -1.0f;
    // edge functions e(x,y) = A*x + B*y + C, stepped incrementally
    float A[MAX_FV], B[MAX_FV], C[MAX_FV];
    for(int i = 0; i < n; i++) {
        int j = (i + 1) % n;
        float ex = f->sx[j] - f->sx[i], ey = f->sy[j] - f->sy[i];
        A[i] = -ey * sgn;
        B[i] = ex * sgn;
        C[i] = (-ex * f->sy[i] + ey * f->sx[i]) * sgn + 0.05f;
    }
    int lt = (int)(f->light * 16.0f + 0.5f); // black when bayer < lt fails
    float depth = f->depth;
    for(int y = y0; y <= y1; y++) {
        float py = y + 0.5f;
        float e[MAX_FV];
        for(int i = 0; i < n; i++) e[i] = A[i] * (x0 + 0.5f) + B[i] * py + C[i];
        uint8_t* row = &g->fb[y * (SCR_W / 8)];
        uint8_t* mrow = &g->mask[y * (SCR_W / 8)];
        const uint8_t* bay = BAYER[y & 3];
        for(int x = x0; x <= x1; x++) {
            bool in = true;
            for(int i = 0; i < n; i++) {
                if(e[i] < 0) in = false;
                e[i] += A[i];
            }
            if(!in || depth >= g->zbuf[x]) continue;
            uint8_t bit = (uint8_t)(1u << (x & 7));
            if(lt <= bay[x & 3])
                row[x >> 3] |= bit;
            else
                row[x >> 3] &= (uint8_t)~bit;
            if(to_mask) {
                mrow[x >> 3] |= bit;
                if(x < bb[0]) bb[0] = x;
                if(x > bb[1]) bb[1] = x;
                if(y < bb[2]) bb[2] = y;
                if(y > bb[3]) bb[3] = y;
            }
        }
    }
}


// draw Kai standing at world (wx,wy) facing ang
static void draw_faces(Game* g, int nf);

static void render_person(
    Game* g,
    const Cam* c,
    float wx,
    float wy,
    float wz,
    float ang,
    const Pose* P,
    float pitch,
    const Look* L) {
    float ca = cosf(ang), sa = sinf(ang);
    MCtx m = {c, wx, wy, wz, ca, sa, -sa, ca, 0, L->sc, pitch, P->swim, cosf(pitch), sinf(pitch)};
    build_person(g, &m, P, L);
    draw_faces(g, m.nf);
}

// depth sort, silhouette outline, shaded fill
static void draw_faces(Game* g, int nf) {
    for(int i = 1; i < nf; i++) {
        Face k = g->faces[i];
        int j = i - 1;
        while(j >= 0 && g->faces[j].depth < k.depth) {
            g->faces[j + 1] = g->faces[j];
            j--;
        }
        g->faces[j + 1] = k;
    }
    // shaded body + silhouette mask in one pass, then outline/halo around it
    // (the outline only touches pixels outside the mask, so order is free)
    memset(g->mask, 0, sizeof(g->mask));
    int bb[4] = {SCR_W, -1, SCR_H, -1};
    for(int i = 0; i < nf; i++) fill_poly(g, &g->faces[i], true, bb);
    if(bb[1] < 0) return;
    // 1px black outline + 1px white halo, computed 128 pixels at a time
    // (a row is two 64-bit words, bit i = pixel i)
    int ya = bb[2] - 2 < 0 ? 0 : bb[2] - 2, yb = bb[3] + 2 > SCR_H - 1 ? SCR_H - 1 : bb[3] + 2;
    for(int y = ya; y <= yb; y++) {
        uint64_t m[5][2];
        for(int k = 0; k < 5; k++) {
            int yy = y + k - 2;
            if(yy < 0 || yy >= SCR_H) {
                m[k][0] = m[k][1] = 0;
            } else {
                memcpy(&m[k][0], &g->mask[yy * 16], 8);
                memcpy(&m[k][1], &g->mask[yy * 16 + 8], 8);
            }
        }
#define SHL(a, n) ((a)[0] << (n)), (((a)[1] << (n)) | ((a)[0] >> (64 - (n))))
#define SHR(a, n) (((a)[0] >> (n)) | ((a)[1] << (64 - (n)))), ((a)[1] >> (n))
        uint64_t l1[2] = {SHL(m[2], 1)}, r1[2] = {SHR(m[2], 1)};
        uint64_t l2[2] = {SHL(m[2], 2)}, r2[2] = {SHR(m[2], 2)};
        uint64_t ul[2] = {SHL(m[1], 1)}, ur[2] = {SHR(m[1], 1)};
        uint64_t dl[2] = {SHL(m[3], 1)}, dr[2] = {SHR(m[3], 1)};
#undef SHL
#undef SHR
        for(int w = 0; w < 2; w++) {
            uint64_t me = m[2][w];
            uint64_t d1 = me | l1[w] | r1[w] | m[1][w] | m[3][w];
            uint64_t d2 = d1 | l2[w] | r2[w] | m[0][w] | m[4][w] | ul[w] | ur[w] | dl[w] | dr[w];
            uint64_t outline = d1 & ~me, halo = d2 & ~d1;
            uint64_t row;
            memcpy(&row, &g->fb[y * 16 + w * 8], 8);
            row = (row | outline) & ~halo;
            memcpy(&g->fb[y * 16 + w * 8], &row, 8);
        }
    }
}


static void build_gator(Game* g, MCtx* m, float ph) {
    const float SKIN = 0.32f, BELLY = 0.55f;
    float sway = 0.07f * sinf(ph * 0.7f);
    float b0[3] = {0, -0.22f, 0.07f}, b1[3] = {0, 0.2f, 0.07f};
    seg(g, m, b0, b1, 0.11f, 0.06f, 0.1f, 0.055f, 6, SKIN, true);
    float r0[3] = {0, -0.2f, 0.125f}, r1[3] = {0, 0.17f, 0.125f};
    seg(g, m, r0, r1, 0.03f, 0.012f, 0.03f, 0.012f, 4, 0.12f, false); // back ridge
    float h0[3] = {0, 0.2f, 0.065f}, h1[3] = {0, 0.47f, 0.045f};
    seg(g, m, h0, h1, 0.075f, 0.045f, 0.03f, 0.022f, 6, SKIN, true);
    float jw0[3] = {0, 0.22f, 0.035f}, jw1[3] = {0, 0.45f, 0.03f};
    seg(g, m, jw0, jw1, 0.06f, 0.015f, 0.025f, 0.01f, 4, BELLY, false); // pale jaw
    for(int s = -1; s <= 1; s += 2) {
        float e0[3] = {s * 0.04f, 0.25f, 0.1f}, e1[3] = {s * 0.04f, 0.28f, 0.12f};
        seg(g, m, e0, e1, 0.016f, 0.012f, 0.012f, 0.008f, 4, 1.0f, true);
    }
    float t0[3] = {0, -0.22f, 0.07f}, t1[3] = {sway, -0.48f, 0.06f}, t2[3] = {-sway * 1.6f, -0.74f, 0.045f};
    seg(g, m, t0, t1, 0.075f, 0.05f, 0.05f, 0.035f, 6, SKIN, false);
    seg(g, m, t1, t2, 0.05f, 0.035f, 0.012f, 0.012f, 4, SKIN, true);
    for(int sx = -1; sx <= 1; sx += 2)
        for(int sy = -1; sy <= 1; sy += 2) {
            float step = 0.04f * sinf(ph + (sx * sy > 0 ? 0 : PI_F));
            float l0[3] = {sx * 0.09f, sy * 0.12f + 0.02f, 0.06f};
            float l1[3] = {sx * 0.15f, sy * 0.13f + 0.02f + step, 0.0f};
            seg(g, m, l0, l1, 0.025f, 0.025f, 0.02f, 0.02f, 4, SKIN, true);
        }
}

static void render_gator(Game* g, const Cam* c, const Gator* a) {
    bool water = tile_at(g, (int)a->x, (int)a->y) == T_WATER;
    MCtx m = {c, a->x, a->y, water ? -0.05f : 0.0f, cosf(a->ang), sinf(a->ang), -sinf(a->ang), cosf(a->ang), 0, 1.0f, 0, water, 1.0f, 0.0f};
    build_gator(g, &m, a->ph);
    draw_faces(g, m.nf);
}

static void render_gators(Game* g, const Cam* c) {
    // the three nearest visible gators
    int idx[MAX_GATORS], n = 0;
    float dep[MAX_GATORS];
    for(int i = 0; i < MAX_GATORS; i++) {
        const Gator* a = &g->gators[i];
        if(!a->alive) continue;
        float d = (a->x - c->cx) * c->dx + (a->y - c->cy) * c->dy;
        if(d < 0.5f || d > 14) continue;
        idx[n] = i;
        dep[n++] = d;
    }
    for(int i = 0; i < n; i++)
        for(int j = i + 1; j < n; j++)
            if(dep[j] > dep[i]) {
                float t = dep[i];
                dep[i] = dep[j];
                dep[j] = t;
                int u = idx[i];
                idx[i] = idx[j];
                idx[j] = u;
            }
    for(int i = n > 3 ? n - 3 : 0; i < n; i++) render_gator(g, c, &g->gators[idx[i]]);
}


// first person: eyes of Kai, gun in the lower right, crosshair in the middle
static void render_aim(Game* g) {
    Cam c;
    c.dx = cosf(g->pa);
    c.dy = sinf(g->pa);
    c.plx = -c.dy * FOV_K;
    c.ply = c.dx * FOV_K;
    c.cx = g->px / TILE + c.dx * 0.05f;
    c.cy = g->py / TILE + c.dy * 0.05f;
    c.camH = 0.88f;
    render_scene(g, &c, false);
    render_gators(g, &c);
    if(g->mission == MS_NONE && g->chapter < N_CHAPTERS) {
        float sx = CHAPTERS[g->chapter].mx + 0.5f, sy = CHAPTERS[g->chapter].my + 0.5f, lx, ly;
        lena_spot(g, sx, sy, &lx, &ly);
        float d = (lx - c.cx) * c.dx + (ly - c.cy) * c.dy;
        if(d > 0.4f && d < 14)
            render_person(g, &c, lx, ly, 0, atan2f(c.cy - ly, c.cx - lx), &POSE_IDLE, 0, &LOOK_LENA);
    }
    // viewmodel: idle sway, kick on fire
    const Bmp* vm = g->weapon == W_PISTOL ? &VM_PISTOL : (g->weapon == W_SHOTGUN ? &VM_SHOTGUN : &VM_SMG);
    int kick = g->muzzle_t ? (g->weapon == W_SHOTGUN ? 5 : 3) : 0;
    int swx = (int)lroundf(1.5f * sinf(g->tick * 0.07f));
    int swy = (int)lroundf(1.0f * sinf(g->tick * 0.11f));
    // drawn at 2x so the gun owns the lower-right corner
    int right = SCR_W + 4 + kick + swx;
    int bottom = SCR_H + 4 + kick + swy;
    {
        // white rim first so the gun separates from the street behind it
        int x0 = right - vm->w * 2, y0 = bottom - vm->h * 2;
        for(int v = 0; v < vm->h; v++)
            for(int u = 0; u < vm->w; u++) {
                if(vm->rows[v][u] == ' ') continue;
                for(int yy = -1; yy <= 2; yy++)
                    for(int xx = -1; xx <= 2; xx++) fbp(g, x0 + u * 2 + xx, y0 + v * 2 + yy, false);
            }
    }
    blit_fixed(g, vm, right - vm->w, bottom, 2, 0, false);
    int tipx = right - vm->w * 2 + 3, tipy = bottom - vm->h * 2 + 3;
    // tracer from the muzzle into the crosshair, muzzle flash
    if(g->tr_t) {
        for(int i = 2; i < 24; i++) {
            if((i + g->tr_t) % 3 == 0) continue;
            float t = i / 24.0f;
            fbp(g, (int)(tipx + (64 - tipx) * t), (int)(tipy + (AIM_Y - tipy) * t), true);
        }
    }
    if(g->muzzle_t) {
        for(int r = -4; r <= 4; r++) {
            fbp(g, tipx + r, tipy, false);
            fbp(g, tipx, tipy + r, false);
            if(r & 1) {
                fbp(g, tipx + r, tipy + r, true);
                fbp(g, tipx + r, tipy - r, true);
            }
        }
    }
    render_radar(g, &c);
}

static void render_play(Game* g) {
    if(g->aiming) {
        render_aim(g);
        return;
    }
    Cam c;
    bool air = g->pz > 0 && g->in_car;
    float ang = air ? g->va : (g->in_car ? g->pa : g->cam_a);
    float back = g->in_car ? (g->veh == V_BIKE ? 1.8f : 2.0f) : 2.8f;
    float camH;
    if(g->in_car)
        camH = 0.75f + g->pz;
    else if(g->swimming)
        camH = 0.55f;
    else
        camH = 0.8f + g->pz * 0.6f;
    make_cam(g, &c, g->px / TILE, g->py / TILE, ang, back, camH);
    render_scene(g, &c, false);
    render_gators(g, &c);
    // bullet tracer
    if(g->tr_t) {
        float v0x = g->tr_x0 - c.cx, v0y = g->tr_y0 - c.cy, v1x = g->tr_x1 - c.cx, v1y = g->tr_y1 - c.cy;
        float d0 = v0x * c.dx + v0y * c.dy, d1 = v1x * c.dx + v1y * c.dy;
        if(d0 > 0.2f && d1 > 0.2f) {
            float sx0 = 64 + FOCAL * (v0x * -c.dy + v0y * c.dx) / d0, sy0 = HORIZON - FOCAL * (0.62f - c.camH) / d0;
            float sx1 = 64 + FOCAL * (v1x * -c.dy + v1y * c.dx) / d1, sy1 = HORIZON - FOCAL * (0.5f - c.camH) / d1;
            for(int i = 0; i <= 24; i++) {
                if((i + g->tr_t) % 3 == 0) continue;
                float t = i / 24.0f;
                fbp(g, (int)(sx0 + (sx1 - sx0) * t), (int)(sy0 + (sy1 - sy0) * t), true);
            }
            for(int r = -2; r <= 2; r++) { // impact spark
                fbp(g, (int)sx1 + r, (int)sy1, true);
                fbp(g, (int)sx1, (int)sy1 + r, true);
            }
        }
    }

    if(!(g->hurt_flash & 2)) {
        int lift = air ? (int)fminf(g->pz * 4, 6) : 0;
        if(g->in_car) {
            float rel = air ? wrapf(g->pa - g->va) : 0;
            bool bike = g->veh == V_BIKE;
            int lean = 0;
            if(!air && fabsf(g->car_speed) > 0.3f) {
                if(g->held[InputKeyLeft]) lean = -2;
                if(g->held[InputKeyRight]) lean = 2;
            }
            int rot = bike ? (((int)lroundf(g->pitch / (PI_F / 2))) & 3) : 0;
            const Bmp* b;
            bool flip = false;
            if(rot != 0)
                b = &BIKE_SIDE;
            else if(fabsf(rel) < 0.8f)
                b = bike ? &BIKE_REAR : &CAR_REAR;
            else if(fabsf(rel) > 2.35f)
                b = bike ? &BIKE_FRONT : &CAR_FRONT;
            else {
                b = bike ? &BIKE_SIDE : &CAR_SIDE;
                flip = rel < 0;
            }
            int s = (b->w > 16 && !bike) ? 1 : 2;
            if(bike && b == &BIKE_SIDE) s = 1;
            blit_fixed(g, b, 64 + lean, 63 - lift, s, rot, flip);
        } else {
            Pose P = POSE_IDLE;
            P.moving = g->walking && g->pz == 0;
            P.ph = g->walk_ph;
            P.run = g->walk_t > 40 ? 1.0f : 0.0f;
            P.swim = g->swimming;
            if(g->swimming) P.ph = g->walk_ph;
            P.dive = g->diving && g->pz > 0;
            if(g->pz > 0 && !g->diving) P.tuck = fminf(1.0f, g->air_t / 6.0f);
            P.weapon = g->weapon;
            P.punch = g->punch_t ? sinf((10 - g->punch_t) / 10.0f * PI_F) : 0;
            P.recoil = g->muzzle_t ? -0.25f : 0;
            float pitch = 0, wz = g->pz;
            if(g->swimming) {
                pitch = 1.45f;
                wz = -0.5f + 0.02f * sinf(g->tick * 0.2f);
            } else if(P.dive) {
                pitch = g->dive_p;
            } else if(P.moving && P.run > 0) {
                pitch = 0.16f;
            }
            float bob = P.moving ? 0.012f * fabsf(sinf(g->walk_ph)) : 0;
            render_person(g, &c, g->px / TILE, g->py / TILE, wz + bob, g->pa, &P, pitch, &LOOK_KAI);
            // muzzle flash
            if(g->muzzle_t && g->weapon != W_FIST) {
                float fx = cosf(g->pa), fy = sinf(g->pa);
                float mx = g->px / TILE + fx * 0.5f - fy * 0.17f, my = g->py / TILE + fy * 0.5f + fx * 0.17f;
                float vx = mx - c.cx, vy = my - c.cy, dep = vx * c.dx + vy * c.dy;
                if(dep > 0.2f) {
                    int sx = 64 + (int)(FOCAL * (vx * -c.dy + vy * c.dx) / dep);
                    int sy = HORIZON - (int)(FOCAL * (0.66f - c.camH) / dep);
                    for(int r = -3; r <= 3; r++) {
                        fbp(g, sx + r, sy, false);
                        fbp(g, sx, sy + r, false);
                        fbp(g, sx + r, sy + r, (r & 1));
                        fbp(g, sx + r, sy - r, (r & 1));
                    }
                }
            }
        }
    }
    // Lena waits for Kai next to the story marker
    if(g->mission == MS_NONE && g->chapter < N_CHAPTERS) {
        float sx = CHAPTERS[g->chapter].mx + 0.5f, sy = CHAPTERS[g->chapter].my + 0.5f, lx, ly;
        lena_spot(g, sx, sy, &lx, &ly);
        float d = (lx - c.cx) * c.dx + (ly - c.cy) * c.dy;
        if(d > 0.4f && d < 14)
            render_person(g, &c, lx, ly, 0, atan2f(g->py / TILE - ly, g->px / TILE - lx), &POSE_IDLE, 0, &LOOK_LENA);
    }
    render_radar(g, &c);
}

typedef struct {
    float x, y, ang;
    const Look* look;
    bool on;
} Actor;

// Kai at the player, Lena beside him, Sable opposite; everyone faces Kai
static void cut_cast(Game* g, Actor* kai, Actor* lena, Actor* sable) {
    float ux = g->px / TILE, uy = g->py / TILE, lx, ly;
    lena_spot(g, ux, uy, &lx, &ly);
    float sx = ux + (ux - lx), sy = uy + (uy - ly);
    if(!passable(tile_at(g, (int)floorf(sx), (int)floorf(sy)))) {
        sx = ux + (ly - uy);
        sy = uy - (lx - ux);
    }
    float look_at_x = g->cs_lena ? lx : sx, look_at_y = g->cs_lena ? ly : sy;
    *kai = (Actor){ux, uy, atan2f(look_at_y - uy, look_at_x - ux), &LOOK_KAI, !g->in_car};
    *lena = (Actor){lx, ly, atan2f(uy - ly, ux - lx), &LOOK_LENA, g->cs_lena};
    *sable = (Actor){sx, sy, atan2f(uy - sy, ux - sx), &LOOK_SABLE, g->cs_sable};
}

static void render_cut(Game* g) {
    Cam c;
    Actor cast[3];
    cut_cast(g, &cast[0], &cast[1], &cast[2]);
    const Line* l = &g->cs->lines[g->cs_line];
    const Actor* spk = NULL;
    if(l->who == WHO_KAI && cast[0].on) spk = &cast[0];
    if(l->who == WHO_LENA) spk = &cast[1];
    if(l->who == WHO_SABLE) spk = &cast[2];
    if(spk) {
        // close-up from the front, three-quarter angle, slow drift
        float va = spk->ang + PI_F + 0.45f + 0.15f * sinf(g->tick * 0.02f);
        make_cam(g, &c, spk->x, spk->y, va, 1.25f, 0.86f);
    } else {
        make_cam(g, &c, g->px / TILE, g->py / TILE, g->cs_ang, 2.6f, 0.75f);
    }
    render_scene(g, &c, true);
    // draw actors far to near
    int order[3] = {0, 1, 2};
    float dep[3];
    for(int i = 0; i < 3; i++) dep[i] = (cast[i].x - c.cx) * c.dx + (cast[i].y - c.cy) * c.dy;
    for(int i = 0; i < 3; i++)
        for(int j = i + 1; j < 3; j++)
            if(dep[order[j]] > dep[order[i]]) {
                int t = order[i];
                order[i] = order[j];
                order[j] = t;
            }
    for(int i = 0; i < 3; i++) {
        const Actor* a = &cast[order[i]];
        if(a->on && dep[order[i]] > 0.3f) render_person(g, &c, a->x, a->y, 0, a->ang, &POSE_IDLE, 0, a->look);
    }
    for(int y = 0; y < 5; y++)
        for(int x = 0; x < SCR_W; x++) fbp(g, x, y, true);
}

static void render_title(Game* g) {
    Cam c;
    // orbit around Kai so the 3D model shows from every side
    make_cam(g, &c, g->px / TILE, g->py / TILE, g->pa, 2.6f, 0.9f);
    render_scene(g, &c, false);
    render_person(g, &c, g->px / TILE, g->py / TILE, 0, 0.3f, &POSE_IDLE, 0, &LOOK_KAI);
}

// whole-city map, 1 pixel per tile
static void render_fullmap(Game* g) {
    memset(g->fb, 0, sizeof(g->fb));
    const int x0 = 32;
    // 96 tiles -> 64 pixels (1.5 tiles per pixel)
    for(int y = 0; y < 64; y++)
        for(int x = 0; x < 64; x++) {
            int tx = x * 3 / 2, ty = y * 3 / 2;
            int px = x0 + x;
            bool b;
            switch(g->map[ty][tx]) {
            case T_BUILD: b = true; break;
            case T_ROCK: b = ((px + y) & 1) == 0; break;
            case T_PARK: b = (px & 1) && (y & 1); break;
            case T_WATER: b = (y % 3 == 0) && ((px + y / 3) % 4 == 0); break;
            case T_DIRT: b = ((px + y) % 3) == 0; break;
            case T_SAND: b = ((px * 3 + y) % 7) == 0; break;
            case T_RAMP:
            case T_SPRAY: b = true; break;
            default: b = false; break;
            }
            fbp(g, px, y, b);
        }
    for(int y = 0; y < SCR_H; y++) {
        fbp(g, x0 - 1, y, true);
        fbp(g, x0 + 64, y, true);
    }
#define MAPX(t) (x0 + (int)((t) * 2 / 3))
#define MAPY(t) ((int)((t) * 2 / 3))
    bool on = (g->tick / 6) & 1;
    if(g->mission == MS_NONE) {
        int mx = MAPX(g->mk_x / TILE), my = MAPY(g->mk_y / TILE);
        for(int a = -1; a <= 1; a++)
            for(int b2 = -1; b2 <= 1; b2++) fbp(g, mx + a, my + b2, a == 0 && b2 == 0 ? false : on);
        if(g->chapter < N_CHAPTERS) {
            int sx = MAPX(CHAPTERS[g->chapter].mx), sy = MAPY(CHAPTERS[g->chapter].my);
            for(int a = -2; a <= 2; a++) {
                fbp(g, sx + a, sy, on);
                fbp(g, sx, sy + a, on);
            }
        }
    } else if(g->mission == MS_DELIVER || g->mission == MS_BIKE) {
        int tx = MAPX(g->m_tx / TILE), ty = MAPY(g->m_ty / TILE);
        for(int a = -2; a <= 2; a++) {
            fbp(g, tx + a, ty + a, on);
            fbp(g, tx + a, ty - a, on);
        }
    }
    int px = MAPX(g->px / TILE), py = MAPY(g->py / TILE);
    for(int a = -1; a <= 1; a++)
        for(int b2 = -1; b2 <= 1; b2++) fbp(g, px + a, py + b2, !on || (a == 0 && b2 == 0));
    fbp(g, px + (int)lroundf(cosf(g->pa) * 3), py + (int)lroundf(sinf(g->pa) * 3), true);
#undef MAPX
#undef MAPY
}

// ---------------------------------------------------------------- canvas overlays

static void canvas_bmp(Canvas* c, const Bmp* b, int x0, int y0) {
    for(int v = 0; v < b->h; v++)
        for(int u = 0; u < b->w; u++) {
            bool blk;
            if(!chr_px(b->rows[v][u], 0, x0 + u, y0 + v, &blk)) continue;
            canvas_set_color(c, blk ? ColorBlack : ColorWhite);
            dot(c, x0 + u, y0 + v);
        }
    canvas_set_color(c, ColorBlack);
}

static void draw_hud(Canvas* cv, Game* g) {
    char b[24];
    g_bold = false;
    snprintf(b, sizeof(b), "$%06ld", (long)g->money);
    int w = txt_width(cv, b);
    canvas_set_color(cv, ColorWhite);
    box(cv, SCR_W - w - 4, 0, w + 4, 23);
    canvas_set_color(cv, ColorBlack);
    txt_aligned(cv, SCR_W - 1, 0, AlignRight, AlignTop, b);
    int hp = g->in_car ? g->car_hp * 100 / (g->veh == V_BIKE ? 60 : 100) : g->hp;
    if(hp < 0) hp = 0;
    int bx = SCR_W - 30;
    if(g->in_car) {
        box(cv, bx - 7, 11, 5, 3);
        dot(cv, bx - 6, 10);
        dot(cv, bx - 4, 10);
    } else {
        dot(cv, bx - 6, 10);
        dot(cv, bx - 4, 10);
        hline(cv, bx - 7, bx - 3, 11);
        hline(cv, bx - 6, bx - 4, 12);
        dot(cv, bx - 5, 13);
    }
    frame(cv, bx, 10, 29, 5);
    box(cv, bx + 1, 11, hp * 27 / 100, 3);
    bool flash = g->wanted && g->cool == 0 && ((g->tick / 8) & 1);
    for(int i = 0; i < 5; i++) draw_star(cv, SCR_W - 26 + i * 5, 17, i < g->wanted && !flash);

    if(g->mission != MS_NONE) {
        if(g->mission == MS_RAMPAGE)
            snprintf(b, sizeof(b), TR("%d/4 %lds", "%d/4 %ldс"), g->m_count, (long)(g->m_timer / FPS));
        else
            snprintf(b, sizeof(b), TR("%lds", "%ldс"), (long)(g->m_timer / FPS));
        int tw = txt_width(cv, b);
        canvas_set_color(cv, ColorWhite);
        box(cv, 0, 0, tw + 4, 10);
        canvas_set_color(cv, ColorBlack);
        txt_draw(cv, 1, 8, b);
    }
    if(g->aiming) {
        // crosshair with a white rim so it reads on any background
        int cx = 64, cy = AIM_Y;
        int gap = g->weapon == W_SHOTGUN ? 4 : 2, len = 4 + (g->muzzle_t ? 2 : 0);
        canvas_set_color(cv, ColorWhite);
        box(cv, cx - gap - len - 1, cy - 1, len + 2, 3);
        box(cv, cx + gap, cy - 1, len + 2, 3);
        box(cv, cx - 1, cy - gap - len - 1, 3, len + 2);
        box(cv, cx - 1, cy + gap, 3, len + 2);
        canvas_set_color(cv, ColorBlack);
        hline(cv, cx - gap - len, cx - gap, cy);
        hline(cv, cx + gap, cx + gap + len, cy);
        box(cv, cx, cy - gap - len, 1, len + 1);
        box(cv, cx, cy + gap, 1, len + 1);
        dot(cv, cx, cy);
        if(g->weapon == W_SHOTGUN) canvas_draw_circle(cv, cx, cy, 9);
        if(g->hitmark_t)
            for(int i = 3; i <= 6; i++) {
                dot(cv, cx - i, cy - i);
                dot(cv, cx + i, cy - i);
                dot(cv, cx - i, cy + i);
                dot(cv, cx + i, cy + i);
            }
    }
    if(g->weapon != W_FIST && !g->in_car) {
        const Bmp* ic = g->weapon == W_PISTOL ? &I_PISTOL : (g->weapon == W_SHOTGUN ? &I_SHOTGUN : &I_SMG);
        int y0 = g->mission != MS_NONE ? 11 : 1;
        canvas_set_color(cv, ColorWhite);
        box(cv, 0, y0 - 1, ic->w + 2, ic->h + 2);
        canvas_set_color(cv, ColorBlack);
        canvas_bmp(cv, ic, 1, y0);
    }
    if(g->in_car && g->pz > 0 && g->air_t > 10) {
        snprintf(b, sizeof(b), TR("AIR %ld.%lds", "ПОЛЁТ %ld.%ldс"), (long)(g->air_t / FPS), (long)((g->air_t % FPS) / 3));
        int tw = txt_width(cv, b);
        canvas_set_color(cv, ColorWhite);
        box(cv, 64 - tw / 2 - 2, 12, tw + 4, 10);
        canvas_set_color(cv, ColorBlack);
        txt_aligned(cv, 64, 20, AlignCenter, AlignBottom, b);
    }
    if(g->msg_t) {
        int tw = txt_width(cv, g->msg) + 6;
        int x = (SCR_W - tw) / 2;
        canvas_set_color(cv, ColorWhite);
        box(cv, x, 24, tw, 11);
        canvas_set_color(cv, ColorBlack);
        frame(cv, x, 24, tw, 11);
        txt_aligned(cv, SCR_W / 2, 33, AlignCenter, AlignBottom, g->msg);
    }
    if(g->hurt_flash) {
        frame(cv, 0, 0, SCR_W, SCR_H);
        frame(cv, 1, 1, SCR_W - 2, SCR_H - 2);
    }
}

static void draw_cut_ui(Canvas* cv, Game* g) {
    const Line* l = &g->cs->lines[g->cs_line];
    char a[48], b[48];
    int la = strlen(LA(l)), lb = strlen(LB(l));
    int shown = g->cs_t;
    snprintf(a, sizeof(a), "%.*s", shown < la ? shown : la, LA(l));
    int sb = shown - la;
    if(sb < 0) sb = 0;
    snprintf(b, sizeof(b), "%.*s", sb < lb ? sb : lb, LB(l));

    if(l->who == WHO_NONE) {
        canvas_set_color(cv, ColorWhite);
        box(cv, 10, 18, 108, 30);
        canvas_set_color(cv, ColorBlack);
        frame(cv, 10, 18, 108, 30);
        frame(cv, 12, 20, 104, 26);
        g_bold = true;
        txt_aligned(cv, 64, 30, AlignCenter, AlignCenter, LA(l));
        g_bold = false;
        txt_aligned(cv, 64, 40, AlignCenter, AlignCenter, LB(l));
    } else {
        canvas_set_color(cv, ColorWhite);
        box(cv, 0, 37, SCR_W, 27);
        canvas_set_color(cv, ColorBlack);
        hline(cv, 0, SCR_W - 1, 37);
        hline(cv, 0, SCR_W - 1, 39);
        const Bmp* p = l->who == WHO_KAI ? &P_KAI : (l->who == WHO_LENA ? &P_LENA : &P_SABLE);
        canvas_bmp(cv, p, 1, 42);
        g_bold = true;
        txt_draw(cv, 24, 47, l->who == WHO_KAI ? TR("KAI", "КАЙ") : (l->who == WHO_LENA ? TR("LENA", "ЛЕНА") : TR("SABLE", "СЕЙБЛ")));
        g_bold = false;
        txt_draw(cv, 24, 55, a);
        txt_draw(cv, 24, 63, b);
    }
    if(shown >= la + lb && ((g->tick / 10) & 1)) {
        g_bold = false;
        txt_draw(cv, 122, 47, ">");
    }
}


static const char* const HELP_EN[] = {
    "- ON FOOT -",
    "Up/Down  walk",
    "Left/Right  turn",
    "OK  get in a car,",
    "    else shoot/punch",
    "Back  jump",
    "hold Back: weapons",
    " Up    pistol",
    " Right shotgun",
    " Left  SMG",
    " Down  fists",
    "hold OK: aim (gun)",
    "  or map (no gun)",
    "- AIM (1ST PERSON) -",
    "Left/Right  turn",
    "Up/Down  look",
    "OK  fire",
    "hold OK  SMG burst",
    "Back  exit aim",
    "- DRIVING -",
    "Up  gas",
    "Down  brake/reverse",
    "Left/Right  steer",
    "OK  get out",
    "Back  pause",
    "hold OK  map",
    "- AIR & STUNTS -",
    "Left/Right  spin",
    "Up/Down  flip (bike)",
    "Land straight!",
    "- WATER -",
    "Walk off the pier",
    " or Back on it: dive",
    "Up  swim",
    "Back  pause",
    "- MAP & MENUS -",
    "Map: OK back,",
    "     Back = menu",
    "Scene: OK next,",
    "       Back skip",
    "Save: pause menu.",
    "Autosave: chapters",
};
static const char* const HELP_RU[] = {
    "- ПЕШКОМ -",
    "Вверх/Вниз  ходьба",
    "Влево/Вправо поворот",
    "OK  сесть в машину,",
    "    иначе выстрел",
    "Back  прыжок",
    "держать Back: оружие",
    " Вверх  пистолет",
    " Вправо дробовик",
    " Влево  ПП",
    " Вниз   кулаки",
    "держать OK: прицел",
    "  без оружия: карта",
    "- ПРИЦЕЛ -",
    "Влево/Вправо поворот",
    "Вверх/Вниз  взгляд",
    "OK  выстрел",
    "держать OK: очередь",
    "Back  выйти",
    "- ВОЖДЕНИЕ -",
    "Вверх  газ",
    "Вниз  тормоз/назад",
    "Влево/Вправо  руль",
    "OK  выйти",
    "Back  пауза",
    "держать OK: карта",
    "- ТРЮКИ -",
    "Влево/Вправо: крутка",
    "Вверх/Вниз: сальто",
    "Садись ровно!",
    "- ВОДА -",
    "Сойди с пирса или",
    " Back на нём: нырок",
    "Вверх  плыть",
    "Back  пауза",
    "- КАРТА И МЕНЮ -",
    "Карта: OK назад,",
    "      Back - меню",
    "Сцена: OK дальше,",
    "       Back пропуск",
    "Сохранить: пауза.",
    "Автосейв после главы",
};
#define HELP_LINES (g_lang ? HELP_RU : HELP_EN)
#define N_HELP (int)(sizeof(HELP_EN) / sizeof(HELP_EN[0]))
#define HELP_ROWS 6

#define N_TITLE_ITEMS 5
static const char* const TITLE_EN[N_TITLE_ITEMS] = {"CONTINUE", "NEW GAME", "CONTROLS", "LANGUAGE", "QUIT"};
static const char* const TITLE_RU[N_TITLE_ITEMS] = {"ПРОДОЛЖИТЬ", "НОВАЯ ИГРА", "УПРАВЛЕНИЕ", "ЯЗЫК", "ВЫХОД"};
static const char* const PAUSE_EN[] = {"RESUME", "SAVE GAME", "MAP", "CONTROLS", "QUIT TO MENU"};
static const char* const PAUSE_RU[] = {"ПРОДОЛЖИТЬ", "СОХРАНИТЬ", "КАРТА", "УПРАВЛЕНИЕ", "В МЕНЮ"};
#define TITLE_ITEMS (g_lang ? TITLE_RU : TITLE_EN)
#define PAUSE_ITEMS (g_lang ? PAUSE_RU : PAUSE_EN)

static void draw_menu_list(Canvas* c, const char* const* items, int n, int sel, int x, int y, int w, bool dim0) {
    g_bold = false;
    for(int i = 0; i < n; i++) {
        int yy = y + i * 9;
        if(i == sel) {
            box(c, x, yy - 8, w, 9);
            canvas_set_color(c, ColorWhite);
        }
        txt_draw(c, x + 4, yy, items[i]);
        if(i == 0 && dim0) { // greyed out
            for(int k = x + 4; k < x + w - 4; k += 2) dot(c, k, yy - 3);
        }
        canvas_set_color(c, ColorBlack);
    }
}

static void draw_help(Canvas* c, Game* g) {
    canvas_clear(c);
    g_bold = true;
    txt_draw(c, 2, 9, TR("CONTROLS", "УПРАВЛЕНИЕ"));
    g_bold = false;
    char b[12];
    snprintf(b, sizeof(b), "%d/%d", g->help_scroll + 1, N_HELP - HELP_ROWS + 1);
    txt_aligned(c, 126, 9, AlignRight, AlignBottom, b);
    hline(c, 0, SCR_W - 1, 11);
    for(int i = 0; i < HELP_ROWS; i++) {
        int k = g->help_scroll + i;
        if(k >= N_HELP) break;
        const char* l = HELP_LINES[k];
        if(l[0] == '-') {
            g_bold = true;
            txt_draw(c, 2, 20 + i * 8, l);
            g_bold = false;
        } else {
            txt_draw(c, 2, 20 + i * 8, l);
        }
    }
    // scroll bar
    int bar_h = 50 * HELP_ROWS / N_HELP;
    int bar_y = 13 + (50 - bar_h) * g->help_scroll / (N_HELP - HELP_ROWS);
    box(c, 126, 13, 1, 50);
    box(c, 125, bar_y, 3, bar_h);
}


static void draw_lang(Canvas* c, Game* g) {
    canvas_set_color(c, ColorWhite);
    box(c, 20, 10, 88, 46);
    canvas_set_color(c, ColorBlack);
    frame(c, 20, 10, 88, 46);
    frame(c, 22, 12, 84, 42);
    txt_aligned(c, 64, 19, AlignCenter, AlignCenter, "LANGUAGE/ЯЗЫК");
    static const char* const items[2] = {"ENGLISH", "РУССКИЙ"};
    for(int i = 0; i < 2; i++) {
        int y = 36 + i * 11;
        if(g->menu_sel == i) {
            box(c, 30, y - 8, 68, 10);
            canvas_set_color(c, ColorWhite);
        }
        txt_aligned(c, 64, y, AlignCenter, AlignBottom, items[i]);
        canvas_set_color(c, ColorBlack);
    }
}

static void draw_title(Canvas* c, Game* g) {
    canvas_set_color(c, ColorWhite);
    box(c, 0, 0, SCR_W, 19);
    canvas_set_color(c, ColorBlack);
    box(c, 0, 18, SCR_W, 1);
    g_bold = true;
    txt_aligned(c, 64, 5, AlignCenter, AlignCenter, "STREET CHAOS");
    g_bold = false;
    txt_aligned(c, 64, 13, AlignCenter, AlignCenter, TR("Neon Bay Stories", "Истории Neon Bay"));
    canvas_set_color(c, ColorWhite);
    box(c, 60, 19, 68, 45);
    canvas_set_color(c, ColorBlack);
    frame(c, 60, 19, 68, 45);
    draw_menu_list(c, TITLE_ITEMS, N_TITLE_ITEMS, g->menu_sel, 61, 26, 66, !g->has_save);
}

static void draw_map_ui(Canvas* c, Game* g) {
    char b[16];
    g_bold = false;
    txt_draw(c, 1, 8, "NEON");
    txt_draw(c, 1, 17, "BAY");
    if(g->chapter < N_CHAPTERS)
        snprintf(b, sizeof(b), TR("Ch%d/%d", "Гл%d/%d"), g->chapter + 1, N_CHAPTERS);
    else
        snprintf(b, sizeof(b), "%s", TR("Done!", "Всё!"));
    txt_draw(c, 1, 30, b);
    snprintf(b, sizeof(b), "$%ld", (long)g->money);
    txt_draw(c, 1, 40, b);
    txt_draw(c, 98, 8, TR("+plot", "+сюж"));
    txt_draw(c, 98, 17, TR("o job", "o раб"));
    txt_draw(c, 98, 26, TR("x aim", "x цел"));
    txt_draw(c, 98, 35, TR("#hill", "#горы"));
    txt_draw(c, 98, 62, "OK:x");
}

static void draw_wheel(Canvas* c, Game* g) {
    canvas_set_color(c, ColorWhite);
    canvas_draw_disc(c, 64, 35, 27);
    canvas_set_color(c, ColorBlack);
    canvas_draw_circle(c, 64, 35, 27);
    canvas_draw_circle(c, 64, 35, 25);
    static const int8_t pos[W_COUNT][2] = {{64, 55}, {64, 15}, {86, 35}, {42, 35}}; // fist down, pistol up, shotgun right, smg left
    const Bmp* icons[W_COUNT] = {&I_FIST, &I_PISTOL, &I_SHOTGUN, &I_SMG};
    for(int i = 0; i < W_COUNT; i++) {
        const Bmp* b = icons[i];
        int x = pos[i][0] - b->w / 2, y = pos[i][1] - b->h / 2;
        if(i == g->wheel_sel) {
            box(c, x - 2, y - 2, b->w + 4, b->h + 4);
            canvas_set_color(c, ColorWhite);
            box(c, x - 1, y - 1, b->w + 2, b->h + 2);
            canvas_set_color(c, ColorBlack);
        }
        canvas_bmp(c, b, x, y);
    }
    g_bold = false;
    const char* nm = WEAPON_NAME[g->wheel_sel];
    int tw = txt_width(c, nm);
    canvas_set_color(c, ColorWhite);
    box(c, 64 - tw / 2 - 3, 0, tw + 6, 9);
    canvas_set_color(c, ColorBlack);
    frame(c, 64 - tw / 2 - 3, 0, tw + 6, 9);
    txt_aligned(c, 64, 8, AlignCenter, AlignBottom, nm);
}

static void draw_pause(Canvas* c, Game* g) {
    canvas_set_color(c, ColorWhite);
    box(c, 26, 6, 76, 58);
    canvas_set_color(c, ColorBlack);
    frame(c, 26, 6, 76, 58);
    g_bold = true;
    txt_aligned(c, 64, 11, AlignCenter, AlignCenter, TR("PAUSED", "ПАУЗА"));
    hline(c, 27, 100, 16);
    draw_menu_list(c, PAUSE_ITEMS, 5, g->menu_sel, 27, 26, 74, false);
    char b[24];
    snprintf(b, sizeof(b), "%u FPS  Q%u", g->fps, g_lod);
    canvas_set_color(c, ColorWhite);
    box(c, 0, 55, txt_width(c, b) + 3, 9);
    canvas_set_color(c, ColorBlack);
    txt_draw(c, 1, 63, b);
}

static void draw_dead(Canvas* c, Game* g) {
    canvas_set_color(c, ColorWhite);
    box(c, 14, 20, 100, 28);
    canvas_set_color(c, ColorBlack);
    frame(c, 14, 20, 100, 28);
    frame(c, 16, 22, 96, 24);
    g_bold = true;
    txt_aligned(c, 64, 31, AlignCenter, AlignCenter, g->busted ? TR("ARRESTED", "АРЕСТОВАН") : TR("KNOCKED OUT", "ВЫРУБИЛИ"));
    g_bold = false;
    txt_aligned(
        c, 64, 41, AlignCenter, AlignCenter, g->busted ? TR("cops took 30%", "копы взяли 30%") : TR("hospital -$100", "больница -$100"));
}

static void draw_cb(Canvas* c, void* ctx) {
    Game* g = ctx;
    if(furi_mutex_acquire(g->mutex, 25) != FuriStatusOk) return;
    canvas_clear(c);
    canvas_set_color(c, ColorBlack);
    // the 3D frame was rendered by the main loop; just show it
    if(g->state != ST_HELP) canvas_draw_xbm(c, 0, 0, SCR_W, SCR_H, g->front);
    switch(g->state) {
    case ST_TITLE: draw_title(c, g); break;
    case ST_HELP: draw_help(c, g); break;
    case ST_LANG: draw_lang(c, g); break;
    case ST_CUT: draw_cut_ui(c, g); break;
    case ST_MAP: draw_map_ui(c, g); break;
    default:
        draw_hud(c, g);
        if(g->wheel_open) draw_wheel(c, g);
        if(g->state == ST_PAUSE) draw_pause(c, g);
        if(g->state == ST_DEAD) draw_dead(c, g);
        break;
    }
    furi_mutex_release(g->mutex);
}


// main-thread renderer: draws the current state into the back buffer
static void render_frame(Game* g) {
    switch(g->state) {
    case ST_TITLE:
    case ST_LANG: render_title(g); break;
    case ST_HELP: break;
    case ST_CUT: render_cut(g); break;
    case ST_MAP: render_fullmap(g); break;
    default: render_play(g); break;
    }
}

// render between the last two logic steps (alpha 0..1) for smooth 60 fps
static void render_interp(Game* g, float alpha, float ppx, float ppy, float ppa, float pca, float ppz) {
    float cx = g->px, cy = g->py, ca = g->pa, cc = g->cam_a, cz = g->pz;
    if(alpha < 1.0f && distf(ppx, ppy, cx, cy) < 24) {
        g->px = ppx + (cx - ppx) * alpha;
        g->py = ppy + (cy - ppy) * alpha;
        g->pa = wrapf(ppa + wrapf(ca - ppa) * alpha);
        g->cam_a = wrapf(pca + wrapf(cc - pca) * alpha);
        g->pz = ppz + (cz - ppz) * alpha;
    }
    render_frame(g);
    g->px = cx;
    g->py = cy;
    g->pa = ca;
    g->cam_a = cc;
    g->pz = cz;
}

// ---------------------------------------------------------------- input / main

static void input_cb(InputEvent* ev, void* ctx) {
    FuriMessageQueue* q = ctx;
    Event e = {.type = EvKey, .input = *ev};
    furi_message_queue_put(q, &e, 0);
}

static void timer_cb(void* ctx) {
    FuriMessageQueue* q = ctx;
    Event e = {.type = EvTick};
    furi_message_queue_put(q, &e, 0);
}

static void cut_advance(Game* g) {
    const Line* l = &g->cs->lines[g->cs_line];
    int total = strlen(LA(l)) + strlen(LB(l));
    if(g->cs_t < total) {
        g->cs_t = total;
        return;
    }
    g->cs_line++;
    g->cs_t = 0;
    if(g->cs_line >= g->cs->n) end_scene(g);
}

static void handle_key(Game* g, InputEvent* in) {
    if(in->key < InputKeyMAX) {
        if(in->type == InputTypePress) g->held[in->key] = true;
        if(in->type == InputTypeRelease) g->held[in->key] = false;
    }
    if(in->type == InputTypeLong && in->key == InputKeyOk && g->state == ST_PLAY) {
        bool can_aim = !g->in_car && !g->swimming && g->pz == 0 && g->weapon != W_FIST;
        if(can_aim && !g->aiming) {
            g->aiming = true; // first person
            g->held[InputKeyOk] = false;
        } else {
            if(g->aiming) aim_exit(g);
            g->state = ST_MAP;
        }
        return;
    }
    // hold Back: weapon wheel; arrows pick, release Back to equip
    if(in->type == InputTypeLong && in->key == InputKeyBack && g->state == ST_PLAY && !g->in_car) {
        g->wheel_open = true;
        g->wheel_sel = g->weapon;
        return;
    }
    if(g->wheel_open) {
        if(in->type == InputTypePress) {
            if(in->key == InputKeyUp) g->wheel_sel = W_PISTOL;
            if(in->key == InputKeyRight) g->wheel_sel = W_SHOTGUN;
            if(in->key == InputKeyDown) g->wheel_sel = W_FIST;
            if(in->key == InputKeyLeft) g->wheel_sel = W_SMG;
        }
        if(in->key == InputKeyBack && in->type == InputTypeRelease) {
            g->wheel_open = false;
            g->weapon = g->wheel_sel;
            toast(g, WEAPON_NAME[g->weapon]);
        }
        return;
    }
    // SMG keeps firing while OK is held
    if(in->type == InputTypeRepeat && in->key == InputKeyOk && g->state == ST_PLAY && g->weapon == W_SMG &&
       !g->in_car) {
        attack(g);
        return;
    }
    // menus: Up/Down also auto-repeat
    bool nav = in->type == InputTypeShort || in->type == InputTypeRepeat;
    if(nav && g->state == ST_LANG && (in->key == InputKeyUp || in->key == InputKeyDown)) {
        g->menu_sel ^= 1;
        return;
    }
    if(nav && (g->state == ST_TITLE || g->state == ST_PAUSE || g->state == ST_HELP) &&
       (in->key == InputKeyUp || in->key == InputKeyDown)) {
        int dir = in->key == InputKeyUp ? -1 : 1;
        if(g->state == ST_HELP) {
            int sc = g->help_scroll + dir;
            if(sc >= 0 && sc <= N_HELP - HELP_ROWS) g->help_scroll = sc;
        } else {
            int n = g->state == ST_TITLE ? N_TITLE_ITEMS : 5;
            g->menu_sel = (g->menu_sel + n + dir) % n;
            if(g->state == ST_TITLE && g->menu_sel == 0 && !g->has_save) g->menu_sel = dir > 0 ? 1 : n - 1;
        }
        return;
    }
    if(in->type != InputTypeShort) return;
    switch(g->state) {
    case ST_TITLE:
        if(in->key == InputKeyOk) {
            switch(g->menu_sel) {
            case 0:
                if(!game_continue(g)) toast(g, TR("No save found", "Нет сохранения"));
                break;
            case 1: game_reset(g); break;
            case 2:
                g->help_back = ST_TITLE;
                g->help_scroll = 0;
                g->state = ST_HELP;
                break;
            case 3:
                g->state = ST_LANG;
                g->menu_sel = g_lang;
                break;
            default: g->want_exit = true; break;
            }
        } else if(in->key == InputKeyBack) {
            g->want_exit = true;
        }
        break;
    case ST_HELP:
        if(in->key == InputKeyOk || in->key == InputKeyBack) g->state = g->help_back;
        break;
    case ST_LANG:
        if(in->key == InputKeyOk || in->key == InputKeyBack) {
            if(in->key == InputKeyOk) {
                g_lang = g->menu_sel;
                settings_save();
            }
            g->state = ST_TITLE;
            g->menu_sel = g->has_save ? 0 : 1;
        }
        break;
    case ST_PLAY:
        if(in->key == InputKeyOk) {
            if(g->aiming || !try_enter_exit(g)) attack(g);
        } else if(in->key == InputKeyBack) {
            if(g->aiming)
                aim_exit(g);
            else if(g->in_car || g->swimming) {
                g->state = ST_PAUSE;
                g->menu_sel = 0;
            } else
                foot_jump(g);
        }
        break;
    case ST_PAUSE:
        if(in->key == InputKeyBack) {
            g->state = ST_PLAY;
        } else if(in->key == InputKeyOk) {
            switch(g->menu_sel) {
            case 0: g->state = ST_PLAY; break;
            case 1:
                toast(g, save_game(g) ? TR("Saved to SD card", "Сохранено на SD") : TR("Save failed!", "Ошибка сохранения!"));
                g->state = ST_PLAY;
                break;
            case 2: g->state = ST_MAP; break;
            case 3:
                g->help_back = ST_PAUSE;
                g->help_scroll = 0;
                g->state = ST_HELP;
                break;
            default:
                g->state = ST_TITLE;
                g->menu_sel = g->has_save ? 0 : 1;
                g->px = tile_c(26);
                g->py = tile_c(25);
                break;
            }
        }
        break;
    case ST_MAP:
        if(in->key == InputKeyOk)
            g->state = ST_PLAY;
        else if(in->key == InputKeyBack) {
            g->state = ST_PAUSE;
            g->menu_sel = 0;
        }
        break;
    case ST_CUT:
        if(in->key == InputKeyOk)
            cut_advance(g);
        else if(in->key == InputKeyBack)
            end_scene(g);
        break;
    default: break;
    }
}

int32_t street_chaos_app(void* p) {
    UNUSED(p);
    Game* g = malloc(sizeof(Game));
    memset(g, 0, sizeof(Game));
    g->rng = furi_hal_random_get() | 1;
    g->state = ST_TITLE;
    gen_map(g);
    respawn_player(g);
    g->px = tile_c(26);
    g->py = tile_c(25);
    new_marker(g);

    FuriMessageQueue* q = furi_message_queue_alloc(16, sizeof(Event));
    g->mutex = furi_mutex_alloc(FuriMutexTypeNormal);
    g->notif = furi_record_open(RECORD_NOTIFICATION);
    {
        SaveData d;
        g->has_save = save_read(&d);
        g->menu_sel = g->has_save ? 0 : 1;
        if(!settings_load()) { // first launch: pick a language before anything else
            g->state = ST_LANG;
            g->menu_sel = 0;
        }
    }

    ViewPort* vp = view_port_alloc();
    view_port_draw_callback_set(vp, draw_cb, g);
    view_port_input_callback_set(vp, input_cb, q);
    Gui* gui = furi_record_open(RECORD_GUI);
    gui_add_view_port(gui, vp, GuiLayerFullscreen);

    FuriTimer* timer = furi_timer_alloc(timer_cb, FuriTimerTypePeriodic, q);
    furi_timer_start(timer, furi_kernel_get_tick_frequency() / (FPS * 2)); // 60 Hz frames

    Event e;
    bool half = false; // logic runs on every other frame (30 Hz)
    float ppx = g->px, ppy = g->py, ppa = g->pa, pca = g->cam_a, ppz = g->pz;
    uint32_t sec_t0 = furi_get_tick(), frames = 0, ms_sum = 0;
    while(!g->want_exit) {
        if(furi_message_queue_get(q, &e, FuriWaitForever) != FuriStatusOk) continue;
        bool render = false;
        float alpha = 1.0f;
        furi_mutex_acquire(g->mutex, FuriWaitForever);
        if(e.type == EvKey) {
            handle_key(g, &e.input);
        } else {
            half = !half;
            if(half) {
                ppx = g->px;
                ppy = g->py;
                ppa = g->pa;
                pca = g->cam_a;
                ppz = g->pz;
                if(g->state == ST_TITLE || g->state == ST_LANG || g->state == ST_HELP) {
                    g->tick++;
                    g->pa = wrapf(g->pa + 0.01f);
                } else {
                    game_tick(g);
                }
                alpha = 0.5f;
            }
            // skip the frame if more ticks are already waiting (we are late)
            render = furi_message_queue_get_count(q) == 0;
        }
        furi_mutex_release(g->mutex);
        if(!render) continue;

        // render outside the lock: only this thread changes the game state
        uint32_t t0 = furi_get_tick();
        bool interp = g->state == ST_PLAY || g->state == ST_DEAD;
        if(interp)
            render_interp(g, alpha, ppx, ppy, ppa, pca, ppz);
        else
            render_frame(g);
        uint32_t dt = furi_get_tick() - t0;
        furi_mutex_acquire(g->mutex, FuriWaitForever);
        memcpy(g->front, g->fb, sizeof(g->front));
        furi_mutex_release(g->mutex);
        view_port_update(vp);
        frames++;
        ms_sum += dt;

        uint32_t now = furi_get_tick();
        if(now - sec_t0 >= 1000) {
            uint32_t avg = frames ? ms_sum / frames : 0;
            g->fps = frames;
            g->frame_ms = avg > 255 ? 255 : avg;
            // adapt detail to keep the frame rate up
            if(avg > 13 && g_lod > 0) g_lod--;
            else if(avg < 7 && g_lod < 2) g_lod++;
            frames = 0;
            ms_sum = 0;
            sec_t0 = now;
        }
    }

    furi_timer_stop(timer);
    furi_timer_free(timer);
    gui_remove_view_port(gui, vp);
    view_port_free(vp);
    furi_record_close(RECORD_GUI);
    furi_record_close(RECORD_NOTIFICATION);
    furi_message_queue_free(q);
    furi_mutex_free(g->mutex);
    free(g);
    return 0;
}
