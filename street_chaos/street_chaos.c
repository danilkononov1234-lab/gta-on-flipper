// Street Chaos — an original open-world top-down crime sandbox for Flipper Zero.
// Steal cars, run missions, collect cash, escape the police.

#include <string.h>
#include <furi.h>
#include <furi_hal.h>
#include <gui/gui.h>
#include <input/input.h>
#include <notification/notification_messages.h>
#include <stdio.h>
#include <stdlib.h>
#include <math.h>

#define TILE    8
#define MAP_W   64
#define MAP_H   64
#define CITY_MAX 58 // last road column/row, beyond is sea
#define SCR_W   128
#define SCR_H   64
#define HUD_H   9
#define FPS     30

#define MAX_NPC    16
#define CIV_TARGET 10
#define MAX_COPS   4
#define MAX_CASH   5

enum { T_ROAD, T_BUILD, T_PARK, T_WATER, T_SPRAY };
enum { K_NONE, K_CIV, K_PARKED, K_COP, K_WRECK };
enum { ST_TITLE, ST_PLAY, ST_PAUSE, ST_DEAD };
enum { MS_NONE, MS_DELIVER, MS_ESCAPE, MS_RAMPAGE };

static const int8_t DX[4] = {0, 1, 0, -1};
static const int8_t DY[4] = {-1, 0, 1, 0};

typedef struct {
    int16_t x, y; // center, world px
    uint8_t dir;
    uint8_t kind;
    uint16_t timer; // wait / wreck lifetime
} Npc;

typedef struct {
    int16_t x, y;
    bool active;
} Cash;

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
    float px, py;
    bool in_car;
    uint8_t car_dir;
    float pa; // view / heading angle (rad)
    bool walking;
    bool map_view;
    float car_speed; // signed, px per tick
    int16_t car_hp;
    int16_t hp;
    int32_t money;
    uint8_t wanted;
    uint16_t cool;
    uint16_t spawn_cd;
    uint16_t shoot_cd;
    uint8_t hurt_flash;

    Npc npc[MAX_NPC];
    Cash cash[MAX_CASH];

    // tracer
    int16_t tr_x0, tr_y0, tr_x1, tr_y1;
    uint8_t tr_t;

    // mission
    uint8_t mission;
    int32_t m_timer;
    int16_t m_tx, m_ty; // target
    int16_t mk_x, mk_y; // next mission marker
    uint8_t m_count;
    int32_t m_reward;
    uint32_t missions_done;

    // toast
    char msg[40];
    uint16_t msg_t;

    // dead screen
    bool busted;
    uint16_t dead_t;

    NotificationApp* notif;
    FuriMutex* mutex;

    // 3D renderer buffers
    uint8_t fb[SCR_W * SCR_H / 8];
    float zbuf[SCR_W];
} Game;

#ifndef M_PI
#define M_PI 3.14159265f
#endif
#define PI_F ((float)M_PI)

static void render3d_view(Game* g);

static uint8_t dir_from_angle(float a) {
    int k = (int)lroundf(a / (PI_F / 2));
    k = ((k % 4) + 4) % 4; // 0 east, 1 south, 2 west, 3 north
    static const uint8_t m[4] = {1, 2, 3, 0};
    return m[k];
}

static float angle_from_dir(uint8_t d) {
    return ((int)d - 1) * (PI_F / 2);
}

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
    return t == T_ROAD || t == T_PARK || t == T_SPRAY;
}

static inline bool drivable(uint8_t t) {
    return t == T_ROAD || t == T_SPRAY;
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

// ---------------------------------------------------------------- map

static void gen_map(Game* g) {
    for(int y = 0; y < MAP_H; y++) {
        for(int x = 0; x < MAP_W; x++) {
            uint8_t t;
            if(x == 0 || y == 0 || x > CITY_MAX || y > CITY_MAX) {
                t = T_WATER;
            } else if(is_road_tile(x, y)) {
                t = T_ROAD;
            } else {
                int bx = (x - 3) / 8, by = (y - 3) / 8;
                int lx = (x - 3) % 8, ly = (y - 3) % 8;
                uint32_t h = hash2(bx, by) % 10;
                if(h < 2)
                    t = T_PARK;
                else if(h == 2)
                    t = (lx >= 2 && lx <= 3 && ly >= 2 && ly <= 3) ? T_BUILD : T_PARK;
                else if(h < 6)
                    t = T_BUILD;
                else if(h < 8)
                    t = (lx == 2 || lx == 3) ? T_PARK : T_BUILD;
                else
                    t = (ly == 2 || ly == 3) ? T_PARK : T_BUILD;
            }
            g->map[y][x] = t;
        }
    }
    // Spray garages: drive over to lose the heat
    g->map[9][4] = T_SPRAY;
    g->map[49][36] = T_SPRAY;
    g->map[25][52] = T_SPRAY;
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

// find random road tile far from player; returns false on failure
static bool find_spot(Game* g, float mind, float maxd, int16_t* ox, int16_t* oy, uint8_t* odir) {
    for(int i = 0; i < 60; i++) {
        int tx = 1 + rnd(g) % CITY_MAX;
        int ty = 1 + rnd(g) % CITY_MAX;
        if(g->map[ty][tx] != T_ROAD) continue;
        bool vert = (tx % 8 == 1 || tx % 8 == 2);
        bool horz = (ty % 8 == 1 || ty % 8 == 2);
        if(vert && horz) continue; // skip intersections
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

// ---------------------------------------------------------------- game setup

static void new_marker(Game* g) {
    int16_t x, y;
    if(!find_spot(g, 120, 400, &x, &y, NULL)) find_spot(g, 0, 9999, &x, &y, NULL);
    g->mk_x = x;
    g->mk_y = y;
}

static void respawn_player(Game* g) {
    g->px = 12 * TILE + 4;
    g->py = 9 * TILE + 4;
    g->in_car = false;
    g->car_speed = 0;
    g->pa = 0;
    g->car_dir = 1;
    g->hp = 100;
    g->wanted = 0;
    g->cool = 0;
    for(int i = 0; i < MAX_NPC; i++)
        if(g->npc[i].kind == K_COP) g->npc[i].kind = K_NONE;
}

static void game_reset(Game* g) {
    memset(g->npc, 0, sizeof(g->npc));
    memset(g->cash, 0, sizeof(g->cash));
    g->money = 100;
    g->mission = MS_NONE;
    g->missions_done = 0;
    g->msg_t = 0;
    respawn_player(g);
    new_marker(g);
    toast(g, "Find the M marker!");
}

// ---------------------------------------------------------------- crimes

static void add_wanted(Game* g, int n) {
    int w = g->wanted + n;
    if(w > 5) w = 5;
    if(w > g->wanted) notification_message(g->notif, &sequence_blink_red_10);
    g->wanted = w;
    g->cool = 0;
}

static void mission_fail(Game* g, const char* why) {
    if(g->mission == MS_NONE) return;
    g->mission = MS_NONE;
    toast(g, why);
    notification_message(g->notif, &sequence_error);
}

static void mission_pass(Game* g) {
    char b[40];
    g->money += g->m_reward;
    g->missions_done++;
    snprintf(b, sizeof(b), "PASSED! +$%ld", (long)g->m_reward);
    toast(g, b);
    g->mission = MS_NONE;
    notification_message(g->notif, &sequence_success);
    new_marker(g);
}

static void kill_player(Game* g, bool busted) {
    g->busted = busted;
    g->state = ST_DEAD;
    g->dead_t = FPS * 3;
    mission_fail(g, busted ? "Mission failed" : "Mission failed");
    notification_message(g->notif, &sequence_double_vibro);
}

static void hurt(Game* g, int dmg) {
    g->hp -= dmg;
    g->hurt_flash = 6;
    if(g->hp <= 0) kill_player(g, false);
}

static void wreck_player_car(Game* g) {
    for(int i = 0; i < MAX_NPC; i++) {
        if(g->npc[i].kind == K_NONE) {
            g->npc[i] = (Npc){(int16_t)g->px, (int16_t)g->py, g->car_dir, K_WRECK, FPS * 8};
            break;
        }
    }
    g->in_car = false;
    g->car_speed = 0;
    // throw player to the side
    for(int d = 0; d < 4; d++) {
        float nx = g->px + DX[d] * 9, ny = g->py + DY[d] * 9;
        if(box_free(g, nx, ny, 1.5f)) {
            g->px = nx;
            g->py = ny;
            break;
        }
    }
    toast(g, "Car destroyed!");
    notification_message(g->notif, &sequence_double_vibro);
    hurt(g, 30);
}

// ---------------------------------------------------------------- npc AI

static int count_kind(Game* g, uint8_t k) {
    int c = 0;
    for(int i = 0; i < MAX_NPC; i++)
        if(g->npc[i].kind == k) c++;
    return c;
}

static Npc* free_slot(Game* g) {
    for(int i = 0; i < MAX_NPC; i++)
        if(g->npc[i].kind == K_NONE) return &g->npc[i];
    return NULL;
}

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
        float dd = distf((tx + DX[d]) * TILE + 4, (ty + DY[d]) * TILE + 4, g->px, g->py);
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

// Is anything blocking right in front of a civilian car?
static bool civ_blocked(Game* g, Npc* n) {
    int ax = n->x + DX[n->dir] * 9, ay = n->y + DY[n->dir] * 9;
    for(int i = 0; i < MAX_NPC; i++) {
        Npc* o = &g->npc[i];
        if(o == n || o->kind == K_NONE) continue;
        if(abs(o->x - ax) < 6 && abs(o->y - ay) < 6) return true;
    }
    if(fabsf(g->px - ax) < 6 && fabsf(g->py - ay) < 6) return true;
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
            // stunned after a hit
            n->timer--;
            return;
        }
        if(civ_blocked(g, n)) {
            if(++n->timer >= 1000 + FPS * 2) n->timer = 0; // give up waiting & push on
            else if(n->timer < 1000) n->timer = 1000;
            if(n->timer >= 1000) return;
        } else {
            n->timer = 0;
        }
        if(g->tick & 1) return; // civs drive at half speed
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
    // recycle far-away cars
    for(int i = 0; i < MAX_NPC; i++) {
        Npc* n = &g->npc[i];
        if(n->kind == K_NONE) continue;
        float d = distf(n->x, n->y, g->px, g->py);
        if(n->kind == K_CIV && d > 260) n->kind = K_NONE;
        if(n->kind == K_COP) {
            if(d > 240) n->kind = K_NONE;
            else if(g->wanted == 0 && d > 80) n->kind = K_NONE;
        }
    }
    if(count_kind(g, K_CIV) < CIV_TARGET) {
        Npc* n = free_slot(g);
        int16_t x, y;
        uint8_t d;
        if(n && find_spot(g, 80, 200, &x, &y, &d)) *n = (Npc){x, y, d, K_CIV, 0};
    }
    int want_cops = g->wanted > MAX_COPS ? MAX_COPS : g->wanted;
    if(g->spawn_cd) g->spawn_cd--;
    if(count_kind(g, K_COP) < want_cops && !g->spawn_cd) {
        Npc* n = free_slot(g);
        int16_t x, y;
        uint8_t d;
        if(n && find_spot(g, 80, 170, &x, &y, &d)) {
            *n = (Npc){x, y, d, K_COP, 0};
            g->spawn_cd = FPS * 2;
        }
    }
    // cash pickups
    for(int i = 0; i < MAX_CASH; i++) {
        Cash* c = &g->cash[i];
        if(c->active && distf(c->x, c->y, g->px, g->py) > 320) c->active = false;
        if(!c->active) {
            int16_t x, y;
            if(find_spot(g, 70, 250, &x, &y, NULL)) {
                c->x = x;
                c->y = y;
                c->active = true;
            }
        }
    }
}

// ---------------------------------------------------------------- player

static void try_enter_exit(Game* g) {
    if(g->in_car) {
        if(fabsf(g->car_speed) > 1.0f) return;
        // park the car, step out to a side
        Npc* n = NULL;
        for(int i = 0; i < MAX_NPC; i++)
            if(g->npc[i].kind == K_PARKED) n = &g->npc[i];
        if(!n) n = free_slot(g);
        if(!n) return;
        for(int k = 0; k < 4; k++) {
            uint8_t d = (g->car_dir + 1 + k) & 3;
            float nx = g->px + DX[d] * 8, ny = g->py + DY[d] * 8;
            if(box_free(g, nx, ny, 1.5f)) {
                *n = (Npc){(int16_t)g->px, (int16_t)g->py, g->car_dir, K_PARKED, 0};
                g->px = nx;
                g->py = ny;
                g->in_car = false;
                g->car_speed = 0;
                return;
            }
        }
        return;
    }
    // find nearest car
    Npc* best = NULL;
    float bd = 13;
    for(int i = 0; i < MAX_NPC; i++) {
        Npc* n = &g->npc[i];
        if(n->kind != K_CIV && n->kind != K_PARKED && n->kind != K_COP) continue;
        float d = distf(n->x, n->y, g->px, g->py);
        if(d < bd) {
            bd = d;
            best = n;
        }
    }
    if(!best) return;
    if(best->kind == K_COP) {
        add_wanted(g, 2);
        toast(g, "Stole a police car!");
    } else if(best->kind == K_CIV) {
        if(rnd(g) % 100 < 35) {
            add_wanted(g, 1);
            toast(g, "Carjacking witnessed!");
        } else {
            toast(g, "Car stolen");
        }
    }
    g->px = best->x;
    g->py = best->y;
    g->car_dir = best->dir;
    g->pa = angle_from_dir(best->dir);
    g->car_speed = 0;
    g->car_hp = 100;
    g->in_car = true;
    best->kind = K_NONE;
    notification_message(g->notif, &sequence_single_vibro);
}

static void player_move(Game* g) {
    bool kl = g->held[InputKeyLeft], kr = g->held[InputKeyRight];
    bool ku = g->held[InputKeyUp], kd = g->held[InputKeyDown];
    if(!g->in_car) {
        if(kl) g->pa -= 0.075f;
        if(kr) g->pa += 0.075f;
        float sp = ku ? 1.0f : (kd ? -0.6f : 0.0f);
        g->walking = sp != 0;
        if(sp != 0) {
            float mx = cosf(g->pa) * sp, my = sinf(g->pa) * sp;
            if(box_free(g, g->px + mx, g->py, 1.5f)) g->px += mx;
            if(box_free(g, g->px, g->py + my, 1.5f)) g->py += my;
        }
    } else {
        int tx = (int)(g->px / TILE), ty = (int)(g->py / TILE);
        bool on_grass = tile_at(g, tx, ty) == T_PARK;
        float maxs = on_grass ? 1.3f : 2.8f;
        float sp = g->car_speed;
        if(ku) {
            sp += sp < 0 ? 0.2f : 0.09f;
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
        float steer = fminf(fabsf(sp) / 1.2f, 1.0f) * 0.065f * (sp < 0 ? -1.0f : 1.0f);
        if(kl) g->pa -= steer;
        if(kr) g->pa += steer;

        float c = cosf(g->pa), s_ = sinf(g->pa);
        int steps = (int)ceilf(fabsf(sp));
        for(int i = 0; i < steps; i++) {
            float st = sp / steps;
            float nx = g->px + c * st, ny = g->py + s_ * st;
            if(box_free(g, nx, ny, 3)) {
                g->px = nx;
                g->py = ny;
            } else if(box_free(g, nx, g->py, 3)) {
                g->px = nx;
                sp *= 0.85f;
            } else if(box_free(g, g->px, ny, 3)) {
                g->py = ny;
                sp *= 0.85f;
            } else {
                if(fabsf(sp) > 1.6f) {
                    g->car_hp -= (int)(fabsf(sp) * 6);
                    g->hurt_flash = 4;
                    notification_message(g->notif, &sequence_single_vibro);
                }
                sp = -sp * 0.2f;
                break;
            }
        }
        g->car_speed = sp;
    }
    while(g->pa > PI_F) g->pa -= 2 * PI_F;
    while(g->pa < -PI_F) g->pa += 2 * PI_F;
    g->car_dir = dir_from_angle(g->pa);
    if(g->in_car && g->car_hp <= 0) wreck_player_car(g);
}

static void collisions(Game* g) {
    for(int i = 0; i < MAX_NPC; i++) {
        Npc* n = &g->npc[i];
        if(n->kind == K_NONE || n->kind == K_WRECK) continue;
        float dx = fabsf(n->x - g->px), dy = fabsf(n->y - g->py);
        if(g->in_car) {
            if(dx >= 8 || dy >= 8) continue;
            if(n->kind == K_COP) {
                if(fabsf(g->car_speed) >= 2.0f) {
                    n->kind = K_WRECK;
                    n->timer = FPS * 8;
                    add_wanted(g, 1);
                    g->car_hp -= 15;
                    g->car_speed *= 0.3f;
                    toast(g, "Cop car wrecked!");
                } else {
                    if(g->tick % 3 == 0) g->car_hp -= 1; // getting rammed
                }
            } else if(fabsf(g->car_speed) >= 1.5f) {
                n->kind = K_WRECK;
                n->timer = FPS * 8;
                g->car_hp -= 8;
                g->car_speed *= 0.4f;
                notification_message(g->notif, &sequence_single_vibro);
                if(g->mission == MS_RAMPAGE) g->m_count++;
                else if(rnd(g) % 100 < 30) add_wanted(g, 1);
            } else if(fabsf(g->car_speed) > 0.3f) {
                float back = g->car_speed > 0 ? -2.0f : 2.0f;
                g->car_speed = 0;
                if(n->kind == K_CIV) n->timer = FPS;
                // push out
                float nx = g->px + cosf(g->pa) * back, ny = g->py + sinf(g->pa) * back;
                if(box_free(g, nx, ny, 3)) {
                    g->px = nx;
                    g->py = ny;
                }
            }
            if(g->car_hp <= 0) {
                wreck_player_car(g);
                return;
            }
        } else {
            if(n->kind == K_COP && dx < 7 && dy < 7) {
                kill_player(g, true);
                return;
            }
        }
    }
    // pickups
    for(int i = 0; i < MAX_CASH; i++) {
        Cash* c = &g->cash[i];
        if(c->active && fabsf(c->x - g->px) < 6 && fabsf(c->y - g->py) < 6) {
            c->active = false;
            int v = 25 + (rnd(g) % 8) * 25;
            g->money += v;
            char b[24];
            snprintf(b, sizeof(b), "+$%d", v);
            toast(g, b);
        }
    }
    // spray shop
    int tx = (int)(g->px / TILE), ty = (int)(g->py / TILE);
    if(g->in_car && tile_at(g, tx, ty) == T_SPRAY && g->wanted > 0 && fabsf(g->car_speed) < 1.5f) {
        if(g->mission == MS_ESCAPE) {
            if(g->msg_t == 0) toast(g, "No cheating! Lose them");
        } else if(g->money >= 250) {
            g->money -= 250;
            g->wanted = 0;
            g->car_hp = 100;
            toast(g, "Resprayed! -$250");
            notification_message(g->notif, &sequence_success);
        } else if(g->msg_t == 0) {
            toast(g, "Respray costs $250");
        }
    }
}

static void police_logic(Game* g) {
    // heat cooldown
    bool cop_near = false;
    for(int i = 0; i < MAX_NPC; i++) {
        Npc* n = &g->npc[i];
        if(n->kind != K_COP) continue;
        float d = distf(n->x, n->y, g->px, g->py);
        if(d < 90) cop_near = true;
        // shooting at high heat
        if(g->wanted >= 3 && d < 48 && !g->shoot_cd) {
            g->shoot_cd = FPS * 3 / 2 - g->wanted * 4;
            g->tr_x0 = n->x;
            g->tr_y0 = n->y;
            g->tr_x1 = (int16_t)g->px + (int16_t)(rnd(g) % 5) - 2;
            g->tr_y1 = (int16_t)g->py + (int16_t)(rnd(g) % 5) - 2;
            g->tr_t = 3;
            if(rnd(g) % 100 < 60) {
                if(g->in_car)
                    g->car_hp -= 6;
                else
                    hurt(g, 9);
            }
        }
    }
    if(g->shoot_cd) g->shoot_cd--;
    if(g->tr_t) g->tr_t--;
    if(g->wanted > 0) {
        if(cop_near)
            g->cool = 0;
        else if(++g->cool > FPS * 8) {
            g->wanted--;
            g->cool = 0;
            if(g->wanted == 0) toast(g, "Lost the cops");
        }
    } else if(g->tick % (FPS * 2) == 0 && g->hp < 100) {
        g->hp++;
    }
    if(g->in_car && g->car_hp <= 0) wreck_player_car(g);
}

static void mission_logic(Game* g) {
    if(g->mission == MS_NONE) {
        if(distf(g->px, g->py, g->mk_x, g->mk_y) < 9) {
            uint32_t r = rnd(g) % 3;
            int16_t x, y;
            if(r == 0) {
                if(!g->in_car) {
                    if(g->msg_t == 0) toast(g, "Job needs a car!");
                    return;
                }
                if(!find_spot(g, 220, 600, &x, &y, NULL)) return;
                float d = distf(x, y, g->px, g->py);
                g->mission = MS_DELIVER;
                g->m_tx = x;
                g->m_ty = y;
                g->m_timer = FPS * (15 + (int)(d / 14));
                g->m_reward = 200 + (int32_t)d;
                toast(g, "Deliver the car!");
            } else if(r == 1) {
                g->mission = MS_ESCAPE;
                g->m_timer = FPS * 80;
                g->m_reward = 700;
                add_wanted(g, 3);
                toast(g, "Shake off the cops!");
            } else {
                g->mission = MS_RAMPAGE;
                g->m_timer = FPS * 45;
                g->m_count = 0;
                g->m_reward = 500;
                toast(g, "Wreck 4 cars!");
            }
            notification_message(g->notif, &sequence_blink_blue_10);
        }
        return;
    }
    if(--g->m_timer <= 0) {
        mission_fail(g, "Time's up! Failed");
        return;
    }
    switch(g->mission) {
    case MS_DELIVER:
        if(g->in_car && distf(g->px, g->py, g->m_tx, g->m_ty) < 10) mission_pass(g);
        break;
    case MS_ESCAPE:
        if(g->wanted == 0) mission_pass(g);
        break;
    case MS_RAMPAGE:
        if(g->m_count >= 4) mission_pass(g);
        break;
    }
}

static void game_tick(Game* g) {
    g->tick++;
    if(g->msg_t) g->msg_t--;
    if(g->hurt_flash) g->hurt_flash--;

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

    player_move(g);
    if(g->state != ST_PLAY) return;
    for(int i = 0; i < MAX_NPC; i++)
        if(g->npc[i].kind != K_NONE) npc_update(g, &g->npc[i]);
    collisions(g);
    if(g->state != ST_PLAY) return;
    police_logic(g);
    if(g->state != ST_PLAY) return;
    mission_logic(g);
    manage_npcs(g);
}

// ---------------------------------------------------------------- drawing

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

static void vline(Canvas* c, int x, int y0, int y1) {
    if(y0 > y1) {
        int t = y0;
        y0 = y1;
        y1 = t;
    }
    box(c, x, y0, 1, y1 - y0 + 1);
}

static void frame(Canvas* c, int x, int y, int w, int h) {
    hline(c, x, x + w - 1, y);
    hline(c, x, x + w - 1, y + h - 1);
    vline(c, x, y, y + h - 1);
    vline(c, x + w - 1, y, y + h - 1);
}

static void line_clip(Canvas* c, int x0, int y0, int x1, int y1) {
    int dx = abs(x1 - x0), sx = x0 < x1 ? 1 : -1;
    int dy = -abs(y1 - y0), sy = y0 < y1 ? 1 : -1;
    int err = dx + dy;
    for(int i = 0; i < 300; i++) {
        dot(c, x0, y0);
        if(x0 == x1 && y0 == y1) break;
        int e2 = 2 * err;
        if(e2 >= dy) {
            err += dy;
            x0 += sx;
        }
        if(e2 <= dx) {
            err += dx;
            y0 += sy;
        }
    }
}

static void draw_tile(Canvas* c, Game* g, int tx, int ty, int sx, int sy) {
    uint8_t t = tile_at(g, tx, ty);
    switch(t) {
    case T_ROAD: {
        bool vert = (tx % 8 == 1 || tx % 8 == 2);
        bool horz = (ty % 8 == 1 || ty % 8 == 2);
        if(vert && !horz && tx % 8 == 1) vline(c, sx + 7, sy + 1, sy + 4);
        if(horz && !vert && ty % 8 == 1) hline(c, sx + 1, sx + 4, sy + 7);
        break;
    }
    case T_BUILD: {
        canvas_set_color(c, ColorBlack);
        box(c, sx, sy, 8, 8);
        canvas_set_color(c, ColorWhite);
        uint32_t h = hash2(tx, ty);
        if(h & 1) {
            dot(c, sx + 2, sy + 2);
            dot(c, sx + 5, sy + 2);
        }
        if(h & 2) {
            dot(c, sx + 2, sy + 5);
            dot(c, sx + 5, sy + 5);
        }
        canvas_set_color(c, ColorBlack);
        break;
    }
    case T_PARK: {
        uint32_t h = hash2(tx * 3, ty * 7);
        dot(c, sx + 1 + (h & 3), sy + 1);
        dot(c, sx + 5, sy + 3 + ((h >> 2) & 1));
        dot(c, sx + 2, sy + 6);
        if((h % 7) == 0) {
            // tree
            dot(c, sx + 4, sy + 2);
            hline(c, sx + 3, sx + 5, sy + 3);
            hline(c, sx + 2, sx + 6, sy + 4);
            dot(c, sx + 4, sy + 5);
            dot(c, sx + 4, sy + 6);
        }
        break;
    }
    case T_WATER: {
        int o = ((g->tick / 10) + tx + ty) & 3;
        hline(c, sx + o, sx + o + 2, sy + 2);
        hline(c, sx + ((o + 4) & 7), sx + ((o + 4) & 7) + 1, sy + 6);
        break;
    }
    case T_SPRAY: {
        frame(c, sx, sy, 8, 8);
        // tiny "$"
        hline(c, sx + 3, sx + 5, sy + 2);
        dot(c, sx + 3, sy + 3);
        hline(c, sx + 3, sx + 5, sy + 4);
        dot(c, sx + 5, sy + 5);
        hline(c, sx + 2, sx + 5, sy + 6);
        vline(c, sx + 4, sy + 1, sy + 7);
        break;
    }
    }
}

static void draw_car(Canvas* c, int sx, int sy, uint8_t dir, uint8_t style, uint32_t tick) {
    bool horiz = (dir == 1 || dir == 3);
    int w = horiz ? 9 : 5, h = horiz ? 5 : 9;
    int x = sx - w / 2, y = sy - h / 2;
    // windshield position (front)
    int fx = sx + DX[dir] * (horiz ? 2 : 0), fy = sy + DY[dir] * (horiz ? 0 : 2);
    canvas_set_color(c, ColorWhite);
    box(c, x - 1, y - 1, w + 2, h + 2);
    canvas_set_color(c, ColorBlack);
    switch(style) {
    case 0: // civilian
        frame(c, x, y, w, h);
        if(horiz) vline(c, fx, y + 1, y + h - 2);
        else hline(c, x + 1, x + w - 2, fy);
        break;
    case 1: // player
        box(c, x, y, w, h);
        canvas_set_color(c, ColorWhite);
        if(horiz) vline(c, fx, y + 1, y + h - 2);
        else hline(c, x + 1, x + w - 2, fy);
        canvas_set_color(c, ColorBlack);
        break;
    case 2: // cop
        frame(c, x, y, w, h);
        box(c, x + 1, y + 1, w - 2, h - 2);
        canvas_set_color(c, ColorWhite);
        if(tick & 4) dot(c, sx - (horiz ? 0 : 1), sy - (horiz ? 1 : 0));
        else dot(c, sx + (horiz ? 0 : 1), sy + (horiz ? 1 : 0));
        canvas_set_color(c, ColorBlack);
        break;
    case 3: // wreck
        frame(c, x, y, w, h);
        line_clip(c, x, y, x + w - 1, y + h - 1);
        line_clip(c, x + w - 1, y, x, y + h - 1);
        if(tick & 8) dot(c, sx + 1, y - 3);
        else dot(c, sx - 1, y - 4);
        break;
    }
}

static void draw_star(Canvas* c, int x, int y, bool on) {
    if(on) {
        dot(c, x + 2, y);
        hline(c, x, x + 4, y + 1);
        hline(c, x + 1, x + 3, y + 2);
        dot(c, x, y + 3);
        dot(c, x + 4, y + 3);
        dot(c, x + 1, y + 3);
        dot(c, x + 3, y + 3);
    } else {
        dot(c, x + 2, y + 1);
        dot(c, x + 1, y + 2);
        dot(c, x + 3, y + 2);
    }
}

static void draw_pointer(Canvas* c, Game* g, int cam_x, int cam_y, int wx, int wy, char label) {
    int sx = wx - cam_x, sy = wy - cam_y;
    bool blink = (g->tick / 6) & 1;
    if(sx >= 4 && sx < SCR_W - 4 && sy >= HUD_H + 4 && sy < SCR_H - 4) {
        canvas_set_color(c, ColorWhite);
        box(c, sx - 4, sy - 5, 9, 10);
        canvas_set_color(c, ColorBlack);
        if(blink) frame(c, sx - 4, sy - 5, 9, 10);
        char s[2] = {label, 0};
        canvas_set_font(c, FontSecondary);
        canvas_draw_str_aligned(c, sx + 1, sy, AlignCenter, AlignCenter, s);
    } else {
        int ex = sx < 3 ? 3 : (sx > SCR_W - 4 ? SCR_W - 4 : sx);
        int ey = sy < HUD_H + 3 ? HUD_H + 3 : (sy > SCR_H - 4 ? SCR_H - 4 : sy);
        canvas_set_color(c, ColorWhite);
        box(c, ex - 3, ey - 3, 7, 7);
        canvas_set_color(c, ColorBlack);
        if(blink) box(c, ex - 2, ey - 2, 5, 5);
        else frame(c, ex - 2, ey - 2, 5, 5);
    }
}

static void draw_world(Canvas* c, Game* g) {
    int cam_x = (int)g->px - SCR_W / 2;
    int cam_y = (int)g->py - (SCR_H + HUD_H) / 2;
    if(cam_x < 0) cam_x = 0;
    if(cam_x > MAP_W * TILE - SCR_W) cam_x = MAP_W * TILE - SCR_W;
    if(cam_y < -HUD_H) cam_y = -HUD_H;
    if(cam_y > MAP_H * TILE - SCR_H) cam_y = MAP_H * TILE - SCR_H;

    canvas_set_color(c, ColorBlack);
    int tx0 = (cam_x >= 0 ? cam_x : cam_x - 7) / TILE;
    int ty0 = (cam_y >= 0 ? cam_y : cam_y - 7) / TILE;
    for(int ty = ty0; ty <= ty0 + SCR_H / TILE + 1; ty++)
        for(int tx = tx0; tx <= tx0 + SCR_W / TILE + 1; tx++)
            draw_tile(c, g, tx, ty, tx * TILE - cam_x, ty * TILE - cam_y);

    // cash
    for(int i = 0; i < MAX_CASH; i++) {
        Cash* k = &g->cash[i];
        if(!k->active) continue;
        int sx = k->x - cam_x, sy = k->y - cam_y;
        if(sx < -6 || sx > SCR_W + 6 || sy < -6 || sy > SCR_H + 6) continue;
        int bob = ((g->tick / 8) & 1);
        frame(c, sx - 2, sy - 2 - bob, 5, 5);
        dot(c, sx, sy - bob);
    }

    // npcs
    for(int i = 0; i < MAX_NPC; i++) {
        Npc* n = &g->npc[i];
        if(n->kind == K_NONE) continue;
        int sx = n->x - cam_x, sy = n->y - cam_y;
        if(sx < -8 || sx > SCR_W + 8 || sy < -8 || sy > SCR_H + 8) continue;
        uint8_t st = n->kind == K_COP ? 2 : (n->kind == K_WRECK ? 3 : 0);
        draw_car(c, sx, sy, n->dir, st, g->tick);
    }

    // player
    int psx = (int)g->px - cam_x, psy = (int)g->py - cam_y;
    if(g->in_car) {
        draw_car(c, psx, psy, g->car_dir, 1, g->tick);
    } else if(!(g->hurt_flash & 2)) {
        canvas_set_color(c, ColorWhite);
        box(c, psx - 2, psy - 3, 5, 6);
        canvas_set_color(c, ColorBlack);
        dot(c, psx, psy - 2);
        hline(c, psx - 1, psx + 1, psy - 1);
        dot(c, psx, psy);
        int leg = (g->held[InputKeyUp] || g->held[InputKeyDown] || g->held[InputKeyLeft] ||
                   g->held[InputKeyRight]) &&
                  ((g->tick / 4) & 1);
        dot(c, psx - 1, psy + 1 + leg);
        dot(c, psx + 1, psy + 2 - leg);
    }

    // tracer
    if(g->tr_t) line_clip(c, g->tr_x0 - cam_x, g->tr_y0 - cam_y, g->tr_x1 - cam_x, g->tr_y1 - cam_y);

    // objective pointers
    if(g->mission == MS_NONE)
        draw_pointer(c, g, cam_x, cam_y, g->mk_x, g->mk_y, 'M');
    else if(g->mission == MS_DELIVER)
        draw_pointer(c, g, cam_x, cam_y, g->m_tx, g->m_ty, 'X');
}

static void draw_hud(Canvas* c, Game* g) {
    char b[24];
    canvas_set_color(c, ColorWhite);
    box(c, 0, 0, SCR_W, HUD_H);
    canvas_set_color(c, ColorBlack);
    hline(c, 0, SCR_W - 1, HUD_H - 1);
    canvas_set_font(c, FontSecondary);
    snprintf(b, sizeof(b), "$%ld", (long)g->money);
    canvas_draw_str(c, 1, 7, b);

    // health bar (car hp in car)
    int hp = g->in_car ? g->car_hp : g->hp;
    if(hp < 0) hp = 0;
    frame(c, 44, 1, 24, 6);
    box(c, 45, 2, hp * 22 / 100, 4);
    if(g->in_car) {
        // tiny car glyph
        box(c, 38, 3, 5, 3);
        dot(c, 39, 2);
        dot(c, 41, 2);
    } else {
        // heart
        dot(c, 39, 2);
        dot(c, 41, 2);
        hline(c, 38, 42, 3);
        hline(c, 39, 41, 4);
        dot(c, 40, 5);
    }

    if(g->mission != MS_NONE) {
        if(g->mission == MS_RAMPAGE)
            snprintf(b, sizeof(b), "%d/4 %lds", g->m_count, (long)(g->m_timer / FPS));
        else
            snprintf(b, sizeof(b), "%lds", (long)(g->m_timer / FPS));
        canvas_draw_str(c, 70, 7, b);
    }

    bool flash = g->wanted && g->cool == 0 && ((g->tick / 8) & 1);
    for(int i = 0; i < 5; i++) draw_star(c, 101 + i * 5, 2, i < g->wanted && !flash);

    if(g->msg_t) {
        canvas_set_font(c, FontSecondary);
        int w = canvas_string_width(c, g->msg) + 6;
        int x = (SCR_W - w) / 2;
        canvas_set_color(c, ColorWhite);
        box(c, x, SCR_H - 11, w, 11);
        canvas_set_color(c, ColorBlack);
        frame(c, x, SCR_H - 11, w, 11);
        canvas_draw_str_aligned(c, SCR_W / 2, SCR_H - 2, AlignCenter, AlignBottom, g->msg);
    }
}

static void draw_title(Canvas* c, Game* g) {
    // live 3D flyby of the city behind the logo
    render3d_view(g);
    canvas_draw_xbm(c, 0, 0, SCR_W, SCR_H, g->fb);
    canvas_set_color(c, ColorWhite);
    box(c, 14, 2, 100, 26);
    canvas_set_color(c, ColorBlack);
    frame(c, 14, 2, 100, 26);
    frame(c, 16, 4, 96, 22);
    canvas_set_font(c, FontPrimary);
    canvas_draw_str_aligned(c, 64, 12, AlignCenter, AlignCenter, "STREET CHAOS");
    canvas_set_font(c, FontSecondary);
    canvas_draw_str_aligned(c, 64, 21, AlignCenter, AlignCenter, "3D  open city");
    if((g->tick / 15) & 1) {
        canvas_set_color(c, ColorWhite);
        box(c, 40, 52, 48, 11);
        canvas_set_color(c, ColorBlack);
        frame(c, 40, 52, 48, 11);
        canvas_draw_str_aligned(c, 64, 61, AlignCenter, AlignBottom, "press OK");
    }
}

static void draw_pause(Canvas* c) {
    canvas_set_color(c, ColorWhite);
    box(c, 8, 10, 112, 50);
    canvas_set_color(c, ColorBlack);
    frame(c, 8, 10, 112, 50);
    canvas_set_font(c, FontPrimary);
    canvas_draw_str_aligned(c, 64, 18, AlignCenter, AlignCenter, "PAUSED");
    canvas_set_font(c, FontSecondary);
    canvas_draw_str(c, 12, 32, "Up/Dn: go  L/R: turn");
    canvas_draw_str(c, 12, 41, "OK: car  hold OK: map");
    canvas_draw_str(c, 12, 50, "M: job  $: respray");
    canvas_draw_str(c, 12, 58, "OK resume  Back quit");
}

static void draw_dead(Canvas* c, Game* g) {
    canvas_set_color(c, ColorWhite);
    box(c, 14, 20, 100, 28);
    canvas_set_color(c, ColorBlack);
    frame(c, 14, 20, 100, 28);
    frame(c, 16, 22, 96, 24);
    canvas_set_font(c, FontPrimary);
    canvas_draw_str_aligned(c, 64, 31, AlignCenter, AlignCenter, g->busted ? "BUSTED" : "WASTED");
    canvas_set_font(c, FontSecondary);
    canvas_draw_str_aligned(
        c, 64, 41, AlignCenter, AlignCenter, g->busted ? "cops took 30% cash" : "hospital bill $100");
}

// ---------------------------------------------------------------- 3D renderer
// Raycaster: buildings are walls, floor is cast per pixel, everything else is a
// billboard sprite. Draws into g->fb (1-bit XBM, LSB first), then blitted once.

#define FOV_K   0.66f
#define FOCAL   97.0f // (SCR_W/2) / FOV_K
#define HORIZON 27
#define VIEW_D  22.0f
#define SUN_A   (-1.25f)
#define MAX_SPR 40

typedef struct {
    uint8_t w, h;
    const char* const* rows;
} Bmp;

// Sprite art: '#' black, '.' white, ' ' transparent,
// 'L'/'R' alternating siren lights.
static const char* const CAR_REAR_R[] = {
    "    ########    ",
    "   #.#.#.#.##   ",
    "  #.#.#.#.#.##  ",
    " ############## ",
    "#..............#",
    "#.##........##.#",
    "#.##..####..##.#",
    "################",
    " ##          ## ",
    " ##          ## ",
};
static const char* const CAR_FRONT_R[] = {
    "    ########    ",
    "   #........#   ",
    "  #..........#  ",
    " ############## ",
    "#..............#",
    "##..########..##",
    "#..............#",
    "################",
    " ##          ## ",
    " ##          ## ",
};
static const char* const CAR_SIDE_R[] = {
    "       ##########       ",
    "      #.....#.....#     ",
    "     #......#......#    ",
    " ###################### ",
    "#.....................##",
    "#......................#",
    "########################",
    "#...####........####...#",
    "   #.###        #.###   ",
    "    ###          ###    ",
};
static const char* const COP_REAR_R[] = {
    "    LLL  RRR    ",
    "    ########    ",
    "   #.#.#.#.##   ",
    "  #.#.#.#.#.##  ",
    " ############## ",
    "#..............#",
    "#.##.######.##.#",
    "#.##........##.#",
    "################",
    " ##          ## ",
    " ##          ## ",
};
static const char* const COP_SIDE_R[] = {
    "         LLL RRR        ",
    "       ##########       ",
    "      #.....#.....#     ",
    "     #......#......#    ",
    " ###################### ",
    "#.....................##",
    "#....##############....#",
    "########################",
    "#...####........####...#",
    "   #.###        #.###   ",
    "    ###          ###    ",
};
static const char* const WRECK_R[] = {
    "  .  #  .  #    ",
    "    ##.###.#    ",
    "   #.##..#.##   ",
    " ##.###.####### ",
    "#.#.###..#.##.##",
    "##.#..#.###.#..#",
    "#.###.#.##..##.#",
    "################",
    " ##          ## ",
    " ##          ## ",
};
static const char* const PALM_R[] = {
    "    ##   ##    ",
    "  ##..# #..##  ",
    " #...#.#.#...# ",
    "#..##..#..##..#",
    "#.#  #.#.#  #.#",
    "##   ##.##   ##",
    "#     #.#     #",
    "      #.#      ",
    "      #.#      ",
    "       #.#     ",
    "       #.#     ",
    "       #.#     ",
    "      #.#      ",
    "      #.#      ",
    "      #.#      ",
    "      #.#      ",
    "     #...#     ",
};
static const char* const CASH_R[] = {
    "#######",
    "#.###.#",
    "#.#...#",
    "#.###.#",
    "#...#.#",
    "#.###.#",
    "#######",
};
#define BEACON(a, b, c, d, e)                                                           \
    {"#########", "#.......#", a, b, c, d, e, "#.......#", "#########", "    #    ",     \
     "    #    ", "    #    ", "    #    ", "    #    ", "    #    ", "    #    ",         \
     "    #    ", "    #    ", "    #    ", "    #    ", "    #    ", "   ###   "}
static const char* const BEACON_M_R[] =
    BEACON("#.#...#.#", "#.##.##.#", "#.#.#.#.#", "#.#...#.#", "#.#...#.#");
static const char* const BEACON_X_R[] =
    BEACON("#.#...#.#", "#..#.#..#", "#...#...#", "#..#.#..#", "#.#...#.#");
static const char* const BEACON_S_R[] =
    BEACON("#..####.#", "#.#.....#", "#..###..#", "#.....#.#", "#.####..#");
// player, seen from behind
static const char* const MAN_R[] = {
    "   #####   ",
    "  #######  ",
    "  #######  ",
    "   #####   ",
    "    #.#    ",
    " ######### ",
    "##.......##",
    "#.#.....#.#",
    "#.#.....#.#",
    "#.#.....#.#",
    "#.#.....#.#",
    "#.#######.#",
    "## ##### ##",
    "   ##.##   ",
    "   ##.##   ",
    "   ## ##   ",
    "   ## ##   ",
    "   ## ##   ",
    "   ## ##   ",
    "  ### ###  ",
};
static const char* const MAN2_R[] = {
    "   #####   ",
    "  #######  ",
    "  #######  ",
    "   #####   ",
    "    #.#    ",
    " ######### ",
    "##.......##",
    "#.#.....#.#",
    "#.#.....#.#",
    "#.#.....#.#",
    "#.#.....#.#",
    "#.#######.#",
    "## ##### ##",
    "   ##.##   ",
    "   ##.##   ",
    "   ## ##   ",
    "  ##   ##  ",
    "  ##   ##  ",
    " ###   ##  ",
    "       ### ",
};

#define BMP(name, w, h) static const Bmp name = {w, h, name##_R}
BMP(CAR_REAR, 16, 10);
BMP(CAR_FRONT, 16, 10);
BMP(CAR_SIDE, 24, 10);
BMP(COP_REAR, 16, 11);
BMP(COP_SIDE, 24, 11);
BMP(WRECK, 16, 10);
BMP(PALM, 15, 17);
BMP(CASH, 7, 7);
BMP(BEACON_M, 9, 22);
BMP(BEACON_X, 9, 22);
BMP(BEACON_S, 9, 22);
BMP(MAN, 11, 20);
BMP(MAN2, 11, 20);

enum { SP_CAR, SP_COP, SP_WRECK, SP_PALM, SP_CASH, SP_BM, SP_BX, SP_BS };

typedef struct {
    float x, y, d; // tile units, depth
    uint8_t type;
    uint8_t dir;
} Spr;

typedef struct {
    float cx, cy, camH;
    float dx, dy, plx, ply;
} Cam;

static inline void fbp(Game* g, int x, int y, bool black) {
    uint8_t* p = &g->fb[y * (SCR_W / 8) + (x >> 3)];
    uint8_t m = (uint8_t)(1u << (x & 7));
    if(black)
        *p |= m;
    else
        *p &= (uint8_t)~m;
}

static float block_h(int tx, int ty) {
    int bx = (tx - 3) / 8, by = (ty - 3) / 8;
    uint32_t h = hash2(bx, by);
    if(h % 10 == 2) return 1.2f; // plaza kiosk
    static const float hs[6] = {1.4f, 1.9f, 2.4f, 3.0f, 3.6f, 4.4f};
    return hs[(h >> 8) % 6];
}

static bool chr_px(char ch, uint32_t tick, bool* black) {
    switch(ch) {
    case '#': *black = true; return true;
    case '.': *black = false; return true;
    case 'L': *black = (tick & 4) != 0; return true;
    case 'R': *black = (tick & 4) == 0; return true;
    default: return false;
    }
}

// Blit a bitmap scaled to pw x ph at (x0,y0), depth-tested against zbuf.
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
            if(chr_px(b->rows[v][u], g->tick, &blk)) fbp(g, col, y0 + j, blk);
        }
    }
}

static void render_sky(Game* g, const Cam* c) {
    float a = g->pa;
    // retro striped sun
    float diff = SUN_A - a;
    while(diff > PI_F) diff -= 2 * PI_F;
    while(diff < -PI_F) diff += 2 * PI_F;
    if(fabsf(diff) < 0.9f) {
        int sx = 64 + (int)(FOCAL * tanf(diff)), sy = 13, r = 8;
        for(int yy = -r; yy <= r; yy++)
            for(int xx = -r; xx <= r; xx++) {
                int d2 = xx * xx + yy * yy;
                int x = sx + xx, y = sy + yy;
                if(x < 0 || x >= SCR_W || y < 0) continue;
                bool ring = d2 <= r * r && d2 > (r - 1) * (r - 1);
                bool stripe = d2 <= r * r && yy > 0 && (yy % 3 != 0);
                bool top = d2 <= r * r && yy <= 0 && ((x + y) & 1);
                if(ring || stripe || top) fbp(g, x, y, true);
            }
    }
    // distant skyline
    for(int x = 0; x < SCR_W; x++) {
        float ang = a + atanf((x - 64) / FOCAL);
        int idx = (int)floorf(ang * 12.0f) % 75;
        if(idx < 0) idx += 75;
        uint32_t h = hash2(idx, 7);
        int bh = 2 + (int)(h % 10);
        for(int y = HORIZON - bh; y < HORIZON; y++)
            if(((x + y) & 1) == 0 || y == HORIZON - bh) fbp(g, x, y, true);
        fbp(g, x, HORIZON, true);
    }
    UNUSED(c);
}

static bool floor_px(Game* g, float wx, float wy, bool detail) {
    int tx = (int)floorf(wx), ty = (int)floorf(wy);
    float u = wx - tx, v = wy - ty;
    uint8_t t = tile_at(g, tx, ty);
    switch(t) {
    case T_SPRAY: return (((int)(u * 4)) + ((int)(v * 4))) & 1;
    case T_ROAD: {
        if(!detail) return false;
        int mx = tx & 7, my = ty & 7;
        bool vert = (mx == 1 || mx == 2), horz = (my == 1 || my == 2);
        if(vert && !horz) {
            bool dash = ((int)(v * 2)) == 0;
            if(dash && ((mx == 1 && u > 0.95f) || (mx == 2 && u < 0.05f))) return true;
        }
        if(horz && !vert) {
            bool dash = ((int)(u * 2)) == 0;
            if(dash && ((my == 1 && v > 0.95f) || (my == 2 && v < 0.05f))) return true;
        }
        // crosswalk stripes at the entrance of intersections
        if(vert && !horz && (my == 3 || my == 0)) {
            bool near = (my == 3) ? v < 0.3f : v > 0.7f;
            if(near && ((int)(u * 6)) % 2 == 0) return true;
        }
        if(u < 0.05f && !drivable(tile_at(g, tx - 1, ty))) return true;
        if(u > 0.95f && !drivable(tile_at(g, tx + 1, ty))) return true;
        if(v < 0.05f && !drivable(tile_at(g, tx, ty - 1))) return true;
        if(v > 0.95f && !drivable(tile_at(g, tx, ty + 1))) return true;
        return false;
    }
    case T_PARK: return (hash2((int)(wx * 6), (int)(wy * 6)) & 7) == 0;
    case T_WATER: {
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
        if(rd > VIEW_D) continue;
        float fx = c->cx + rd * r0x, fy = c->cy + rd * r0y;
        float sx = rd * (r1x - r0x) / SCR_W, sy = rd * (r1y - r0y) / SCR_W;
        bool detail = rd < 10;
        for(int x = 0; x < SCR_W; x++) {
            if(floor_px(g, fx, fy, detail)) fbp(g, x, y, true);
            fx += sx;
            fy += sy;
        }
    }
}

static bool wall_px(bool dark, float u, float z, float H, float dist, int x, int y) {
    bool far = dist > 11;
    bool d50 = ((x + y) & 1) == 0;
    if(z < 0.04f) return true;
    if(z < 0.44f) { // shop level
        if(z > 0.37f) return true; // awning
        if(far) return dark ? d50 : false;
        bool glass = u > 0.12f && u < 0.88f && z > 0.07f;
        return glass ? d50 : dark;
    }
    if(z > H - 0.08f) return dark ? d50 : (y & 1); // roof parapet
    if(far) return dark ? d50 : false;
    float fz = (z - 0.44f) * 2.2f;
    fz -= floorf(fz);
    bool win = u > 0.25f && u < 0.75f && fz > 0.35f && fz < 0.8f;
    if(dark) return win ? false : d50;
    if(!win) return false;
    // lit side: outlined window with sparse glass
    bool border = u < 0.3f || u > 0.7f || fz < 0.42f || fz > 0.73f;
    return border || ((x & 1) && (y & 1));
}

static void render_walls(Game* g, const Cam* c) {
    for(int x = 0; x < SCR_W; x++) {
        g->zbuf[x] = VIEW_D + 10;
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
        bool hit = false;
        for(int i = 0; i < 64; i++) {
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
            if(g->map[my][mx] == T_BUILD) {
                hit = true;
                break;
            }
        }
        if(!hit) continue;
        float dist = side == 0 ? sdx - ddx : sdy - ddy;
        if(dist > VIEW_D) continue;
        if(dist < 0.05f) dist = 0.05f;
        g->zbuf[x] = dist;
        float wu = side == 0 ? c->cy + dist * rdy : c->cx + dist * rdx;
        wu -= floorf(wu);
        bool edge;
        if(side == 0)
            edge = (wu < 0.06f && tile_at(g, mx, my - 1) != T_BUILD) ||
                   (wu > 0.94f && tile_at(g, mx, my + 1) != T_BUILD);
        else
            edge = (wu < 0.06f && tile_at(g, mx - 1, my) != T_BUILD) ||
                   (wu > 0.94f && tile_at(g, mx + 1, my) != T_BUILD);
        float H = block_h(mx, my);
        float sc = FOCAL / dist;
        int top = HORIZON - (int)((H - c->camH) * sc);
        int bot = HORIZON + (int)(c->camH * sc);
        int y0 = top < 0 ? 0 : top, y1 = bot >= SCR_H ? SCR_H - 1 : bot;
        bool dark = side == 1;
        for(int y = y0; y <= y1; y++) {
            bool b;
            if(y == top || edge)
                b = true;
            else {
                float z = c->camH + (HORIZON - y) * dist / FOCAL;
                b = wall_px(dark, wu, z, H, dist, x, y);
            }
            fbp(g, x, y, b);
        }
    }
}

static void add_spr(Spr* s, int* n, float x, float y, uint8_t type, uint8_t dir) {
    if(*n >= MAX_SPR) return;
    s[*n] = (Spr){x, y, 0, type, dir};
    (*n)++;
}

static void render_sprites(Game* g, const Cam* c) {
    Spr spr[MAX_SPR];
    int n = 0;
    // beacons first so they are never dropped
    if(g->mission == MS_NONE)
        add_spr(spr, &n, g->mk_x / (float)TILE, g->mk_y / (float)TILE, SP_BM, 0);
    else if(g->mission == MS_DELIVER)
        add_spr(spr, &n, g->m_tx / (float)TILE, g->m_ty / (float)TILE, SP_BX, 0);
    static const int8_t sprays[3][2] = {{4, 9}, {36, 49}, {52, 25}};
    for(int i = 0; i < 3; i++)
        add_spr(spr, &n, sprays[i][0] + 0.5f, sprays[i][1] + 0.5f, SP_BS, 0);
    for(int i = 0; i < MAX_NPC; i++) {
        Npc* k = &g->npc[i];
        if(k->kind == K_NONE) continue;
        uint8_t t = k->kind == K_COP ? SP_COP : (k->kind == K_WRECK ? SP_WRECK : SP_CAR);
        add_spr(spr, &n, k->x / (float)TILE, k->y / (float)TILE, t, k->dir);
    }
    for(int i = 0; i < MAX_CASH; i++)
        if(g->cash[i].active)
            add_spr(spr, &n, g->cash[i].x / (float)TILE, g->cash[i].y / (float)TILE, SP_CASH, 0);
    // palms on park tiles that line a road
    int ctx = (int)c->cx, cty = (int)c->cy;
    for(int ty = cty - 12; ty <= cty + 12; ty++)
        for(int tx = ctx - 12; tx <= ctx + 12; tx++) {
            if(tile_at(g, tx, ty) != T_PARK) continue;
            if(hash2(tx * 5, ty * 3) % 3) continue;
            bool by_road = drivable(tile_at(g, tx + 1, ty)) || drivable(tile_at(g, tx - 1, ty)) ||
                           drivable(tile_at(g, tx, ty + 1)) || drivable(tile_at(g, tx, ty - 1));
            if(by_road) add_spr(spr, &n, tx + 0.5f, ty + 0.5f, SP_PALM, 0);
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
    // sort far -> near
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
        float unit; // world size of one bitmap pixel
        float elev = 0;
        bool flip = false;
        switch(s->type) {
        case SP_CAR:
        case SP_COP: {
            float hx = DX[s->dir], hy = DY[s->dir];
            float len = sqrtf(rx * rx + ry * ry) + 1e-3f;
            float dot = (hx * rx + hy * ry) / len;
            bool cop = s->type == SP_COP;
            if(fabsf(dot) > 0.6f)
                b = dot > 0 ? (cop ? &COP_REAR : &CAR_REAR) : (cop ? &COP_REAR : &CAR_FRONT);
            else {
                b = cop ? &COP_SIDE : &CAR_SIDE;
                // right-of-camera component of heading decides facing
                flip = (hx * (-c->dy) + hy * c->dx) > 0;
            }
            unit = 0.06f;
            break;
        }
        case SP_WRECK: b = &WRECK; unit = 0.06f; break;
        case SP_PALM: b = &PALM; unit = 0.13f; break;
        case SP_CASH:
            b = &CASH;
            unit = 0.05f;
            elev = 0.15f + 0.05f * ((g->tick / 8) & 1);
            break;
        case SP_BM: b = &BEACON_M; unit = 0.12f; break;
        case SP_BX: b = &BEACON_X; unit = 0.12f; break;
        default: b = &BEACON_S; unit = 0.08f; break;
        }
        int pw = (int)(b->w * unit * sc), ph = (int)(b->h * unit * sc);
        if(pw < 1) pw = 1;
        if(ph < 1) ph = 1;
        int base = HORIZON + (int)((c->camH - elev) * sc);
        blit_scaled(g, b, sx - pw / 2, base - ph, pw, ph, tY, flip);
    }
}

static void render_radar(Game* g, const Cam* c) {
    const int ox = 12, oy = 51, r = 11;
    float fx = c->dx, fy = c->dy; // forward
    float rx_ = -fy, ry_ = fx; // right
    float ux = g->px / TILE, uy = g->py / TILE;
    const float scale = 1.2f; // tiles per radar pixel
    for(int yy = -r; yy <= r; yy++)
        for(int xx = -r; xx <= r; xx++) {
            int d2 = xx * xx + yy * yy;
            if(d2 > r * r) continue;
            int x = ox + xx, y = oy + yy;
            if(d2 > (r - 1) * (r - 1)) {
                fbp(g, x, y, true);
                continue;
            }
            float wx = ux + (xx * rx_ - yy * fx) * scale;
            float wy = uy + (xx * ry_ - yy * fy) * scale;
            uint8_t t = tile_at(g, (int)floorf(wx), (int)floorf(wy));
            bool b = (t == T_BUILD) ? ((x + y) & 1) : (t == T_WATER ? ((x & 1) && (y & 1)) : false);
            fbp(g, x, y, b);
        }
    // blips
    for(int i = 0; i < MAX_NPC; i++) {
        Npc* k = &g->npc[i];
        if(k->kind != K_COP) continue;
        float dx = k->x / (float)TILE - ux, dy = k->y / (float)TILE - uy;
        float px_ = (dx * rx_ + dy * ry_) / scale, py_ = -(dx * fx + dy * fy) / scale;
        if(px_ * px_ + py_ * py_ > (r - 2) * (r - 2)) continue;
        if(g->tick & 4) {
            for(int a = 0; a < 2; a++)
                for(int b2 = 0; b2 < 2; b2++) fbp(g, ox + (int)px_ + a, oy + (int)py_ + b2, true);
        }
    }
    // objective
    float tx_, ty_;
    bool has = true;
    if(g->mission == MS_NONE) {
        tx_ = g->mk_x / (float)TILE;
        ty_ = g->mk_y / (float)TILE;
    } else if(g->mission == MS_DELIVER) {
        tx_ = g->m_tx / (float)TILE;
        ty_ = g->m_ty / (float)TILE;
    } else {
        has = false;
        tx_ = ty_ = 0;
    }
    if(has) {
        float dx = tx_ - ux, dy = ty_ - uy;
        float px_ = (dx * rx_ + dy * ry_) / scale, py_ = -(dx * fx + dy * fy) / scale;
        float l = sqrtf(px_ * px_ + py_ * py_);
        if(l > r - 3) {
            px_ = px_ / l * (r - 3);
            py_ = py_ / l * (r - 3);
        }
        int bx = ox + (int)lroundf(px_), by = oy + (int)lroundf(py_);
        bool on = (g->tick / 6) & 1;
        for(int a = -1; a <= 1; a++)
            for(int b2 = -1; b2 <= 1; b2++) fbp(g, bx + a, by + b2, on || (a == 0 && b2 == 0));
    }
    // player arrow
    fbp(g, ox, oy - 1, true);
    fbp(g, ox - 1, oy, true);
    fbp(g, ox, oy, true);
    fbp(g, ox + 1, oy, true);
    fbp(g, ox - 1, oy + 1, true);
    fbp(g, ox + 1, oy + 1, true);
}

static void render3d_cam(Game* g, Cam* c, bool with_player);

static void render3d_view(Game* g) {
    Cam c;
    render3d_cam(g, &c, false);
}

static void render3d(Game* g) {
    Cam c;
    render3d_cam(g, &c, true);
}

static void render3d_cam(Game* g, Cam* cp, bool with_player) {
    memset(g->fb, 0, sizeof(g->fb));
    Cam c;
    c.dx = cosf(g->pa);
    c.dy = sinf(g->pa);
    c.plx = -c.dy * FOV_K;
    c.ply = c.dx * FOV_K;
    float ux = g->px / TILE, uy = g->py / TILE;
    float back = g->in_car ? 2.0f : 1.4f;
    float cb = 0.3f;
    while(cb < back) {
        float tx = ux - c.dx * (cb + 0.15f), ty = uy - c.dy * (cb + 0.15f);
        if(tile_at(g, (int)floorf(tx), (int)floorf(ty)) == T_BUILD) break;
        cb += 0.1f;
    }
    c.cx = ux - c.dx * cb;
    c.cy = uy - c.dy * cb;
    c.camH = g->in_car ? 0.75f : 0.6f;

    render_sky(g, &c);
    render_floor(g, &c);
    render_walls(g, &c);
    render_sprites(g, &c);
    *cp = c;
    if(!with_player) return;

    // the player, fixed in front of the camera
    if(!(g->hurt_flash & 2)) {
        if(g->in_car) {
            int lean = 0;
            if(g->held[InputKeyLeft] && fabsf(g->car_speed) > 0.3f) lean = -2;
            if(g->held[InputKeyRight] && fabsf(g->car_speed) > 0.3f) lean = 2;
            float save[SCR_W];
            memcpy(save, g->zbuf, sizeof(save));
            for(int i = 0; i < SCR_W; i++) g->zbuf[i] = 1e9f;
            blit_scaled(g, &CAR_REAR, 48 + lean, 43, 32, 20, 0, false);
            memcpy(g->zbuf, save, sizeof(save));
        } else {
            for(int i = 0; i < SCR_W; i++) g->zbuf[i] = 1e9f;
            const Bmp* b = (g->walking && ((g->tick / 5) & 1)) ? &MAN2 : &MAN;
            blit_scaled(g, b, 58, 42, 11, 21, 0, false);
        }
    }
    render_radar(g, &c);
}

static void draw_hud3d(Canvas* cv, Game* g) {
    char b[24];
    canvas_set_font(cv, FontSecondary);
    snprintf(b, sizeof(b), "$%06ld", (long)g->money);
    int w = canvas_string_width(cv, b);
    canvas_set_color(cv, ColorWhite);
    box(cv, SCR_W - w - 4, 0, w + 4, 23);
    canvas_set_color(cv, ColorBlack);
    canvas_draw_str_aligned(cv, SCR_W - 1, 0, AlignRight, AlignTop, b);
    // health
    int hp = g->in_car ? g->car_hp : g->hp;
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
            snprintf(b, sizeof(b), "%d/4 %lds", g->m_count, (long)(g->m_timer / FPS));
        else
            snprintf(b, sizeof(b), "%lds", (long)(g->m_timer / FPS));
        int tw = canvas_string_width(cv, b);
        canvas_set_color(cv, ColorWhite);
        box(cv, 0, 0, tw + 4, 10);
        canvas_set_color(cv, ColorBlack);
        canvas_draw_str(cv, 1, 8, b);
    }
    if(g->msg_t) {
        int tw = canvas_string_width(cv, g->msg) + 6;
        int x = (SCR_W - tw) / 2;
        canvas_set_color(cv, ColorWhite);
        box(cv, x, 29, tw, 11);
        canvas_set_color(cv, ColorBlack);
        frame(cv, x, 29, tw, 11);
        canvas_draw_str_aligned(cv, SCR_W / 2, 38, AlignCenter, AlignBottom, g->msg);
    }
    if(g->hurt_flash) {
        frame(cv, 0, 0, SCR_W, SCR_H);
        frame(cv, 1, 1, SCR_W - 2, SCR_H - 2);
    }
}

static void draw_cb(Canvas* c, void* ctx) {
    Game* g = ctx;
    if(furi_mutex_acquire(g->mutex, 25) != FuriStatusOk) return;
    canvas_clear(c);
    canvas_set_color(c, ColorBlack);
    if(g->state == ST_TITLE) {
        draw_title(c, g);
    } else {
        if(g->map_view) {
            draw_world(c, g);
            draw_hud(c, g);
        } else {
            render3d(g);
            canvas_draw_xbm(c, 0, 0, SCR_W, SCR_H, g->fb);
            draw_hud3d(c, g);
        }
        if(g->state == ST_PAUSE) draw_pause(c);
        if(g->state == ST_DEAD) draw_dead(c, g);
    }
    furi_mutex_release(g->mutex);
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

static void handle_key(Game* g, InputEvent* in) {
    if(in->key < InputKeyMAX) {
        if(in->type == InputTypePress) g->held[in->key] = true;
        if(in->type == InputTypeRelease) g->held[in->key] = false;
    }
    if(in->type == InputTypeLong && in->key == InputKeyOk && g->state == ST_PLAY) {
        g->map_view = !g->map_view;
        return;
    }
    if(in->type != InputTypeShort) return;
    switch(g->state) {
    case ST_TITLE:
        if(in->key == InputKeyOk) {
            game_reset(g);
            g->state = ST_PLAY;
        } else if(in->key == InputKeyBack) {
            g->want_exit = true;
        }
        break;
    case ST_PLAY:
        if(in->key == InputKeyOk) try_enter_exit(g);
        else if(in->key == InputKeyBack) g->state = ST_PAUSE;
        break;
    case ST_PAUSE:
        if(in->key == InputKeyOk) g->state = ST_PLAY;
        else if(in->key == InputKeyBack) g->want_exit = true;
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
    g->px = 26 * TILE + 4;
    g->py = 25 * TILE + 4;
    new_marker(g);

    FuriMessageQueue* q = furi_message_queue_alloc(16, sizeof(Event));
    g->mutex = furi_mutex_alloc(FuriMutexTypeNormal);
    g->notif = furi_record_open(RECORD_NOTIFICATION);

    ViewPort* vp = view_port_alloc();
    view_port_draw_callback_set(vp, draw_cb, g);
    view_port_input_callback_set(vp, input_cb, q);
    Gui* gui = furi_record_open(RECORD_GUI);
    gui_add_view_port(gui, vp, GuiLayerFullscreen);

    FuriTimer* timer = furi_timer_alloc(timer_cb, FuriTimerTypePeriodic, q);
    furi_timer_start(timer, furi_kernel_get_tick_frequency() / FPS);

    Event e;
    while(!g->want_exit) {
        if(furi_message_queue_get(q, &e, FuriWaitForever) != FuriStatusOk) continue;
        furi_mutex_acquire(g->mutex, FuriWaitForever);
        if(e.type == EvKey) {
            handle_key(g, &e.input);
        } else {
            g->tick++;
            if(g->state == ST_TITLE) {
                g->pa += 0.01f;
                if(g->pa > PI_F) g->pa -= 2 * PI_F;
            } else {
                g->tick--;
                game_tick(g);
            }
        }
        furi_mutex_release(g->mutex);
        if(e.type == EvTick) view_port_update(vp);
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
