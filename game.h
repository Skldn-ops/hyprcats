#include <math.h>
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include <stdlib.h>

// Размеры поверхности в логических пикселях. Одна клетка рисунка занимает 5 × 5.
#define CAT_COUNT 2
#define PIXEL_SIZE 5
#define SPRITE_WIDTH 120
#define SPRITE_HEIGHT 140
#define COLS (SPRITE_WIDTH / PIXEL_SIZE)
#define ROWS (SPRITE_HEIGHT / PIXEL_SIZE)

// Колесо передаём как внутреннее событие, отдельно от кодов кнопок Linux.
enum { MOUSE_LEFT = 272, MOUSE_RIGHT = 273, WHEEL_EVENT = 1000 };

enum state { REST, WALK, HELD, AIR, PLAY, SLEEP, EXITING, ENTER };

typedef struct {
    double x, y;   // Левый верхний угол поверхности.
    double vx, vy; // Скорость в пикселях в секунду.
    double until;  // В ENTER это целевая координата X, в REST, WALK и PLAY — время окончания.
    double sleep_at, heart_until, flip_until, landing_until, blink_at;
    double pet_distance;
    int face; // +1 вправо, -1 влево.
    int id;
    enum state mode;
    uint32_t pixels[ROWS][COLS];
} Cat;

static Cat cats[CAT_COUNT];
static int width = 1280, height = 720;
static int held_index = -1; // -1, если ни одного кота не держат.
static double mouse_x, mouse_y;
static double grab_offset_x, grab_offset_y;
static double last_drag_time, next_play_time;
static bool leaving;

static double bound(double x, double lo, double hi) {
    return fmax(lo, fmin(x, hi));
}

static double floor_y(void) {
    return fmax(0, height - SPRITE_HEIGHT - 6);
}

static double max_x(void) {
    return fmax(0, width - SPRITE_WIDTH);
}

static void rest(Cat *c, double t) {
    c->mode = REST;
    c->vx = c->vy = 0;
    c->until = t + 3 + rand() % 7;
}

static void arrive(double t) {
    held_index = -1;
    leaving = false;
    next_play_time = t + 3;
    for (int i = 0; i < CAT_COUNT; i++) {
        Cat *c = cats + i;
        *c = (Cat){.x = -SPRITE_WIDTH - i * (SPRITE_WIDTH + 15),
                   .y = floor_y(),
                   .face = 1,
                   .mode = ENTER,
                   .id = i,
                   .sleep_at = t + 45 + 15 * i,
                   .blink_at = t + 2 + i,
                   .until = max_x() * (i ? 0.27 : 0.51)};
    }
}

static void escape(void) {
    held_index = -1;
    leaving = true;
    for (int i = 0; i < CAT_COUNT; i++) {
        Cat *c = cats + i;
        c->mode = EXITING;
        c->face = 1;
        c->flip_until = c->heart_until = 0;
    }
}

static int hit(double x, double y) {
    // При перекрытии первым проверяем верхнего кота.
    for (int i = CAT_COUNT - 1; i >= 0; i--) {
        Cat *c = cats + i;
        int col = floor((x - round(c->x)) / PIXEL_SIZE),
            row = floor((y - round(c->y)) / PIXEL_SIZE);
        if (col >= 0 && col < COLS && row >= 0 && row < ROWS && (c->pixels[row][col] >> 24)) {
            return i;
        }
    }
    return -1;
}

static void motion(double x, double y, double t) {
    double distance = hypot(mouse_x - x, mouse_y - y);
    mouse_x = x;
    mouse_y = y;
    if (leaving) {
        return;
    }
    if (held_index >= 0) {
        Cat *c = cats + held_index;
        double next_x = bound(x - grab_offset_x, 0, max_x()),
               next_y = bound(y - grab_offset_y, 0, floor_y());
        double dt = bound(t - last_drag_time, 0.005, 0.1);
        // Смешиваем старую и новую скорость, чтобы сгладить рывки мыши.
        c->vx = bound(0.55 * c->vx + 0.45 * (next_x - c->x) / dt, -1450, 1450);
        c->vy = bound(0.55 * c->vy + 0.45 * (next_y - c->y) / dt, -1050, 1050);
        c->x = next_x;
        c->y = next_y;
        last_drag_time = t;
    } else {
        int i = hit(x, y);
        if (i < 0) {
            return;
        }
        Cat *c = cats + i;
        if (c->mode != REST && c->mode != WALK && c->mode != SLEEP) {
            return;
        }
        c->pet_distance += fmin(12, distance);
        if (c->pet_distance > 54) {
            c->pet_distance = 0;
            rest(c, t);
            c->heart_until = t + 1.15;
            c->sleep_at = t + 55;
        }
    }
}

static void button(int key, bool down, double t) {
    if (leaving) {
        return;
    }
    if (key == MOUSE_LEFT && !down && held_index >= 0) {
        Cat *c = cats + held_index;
        held_index = -1;
        if (t - last_drag_time > 0.10) {
            c->vx = c->vy = 0;
        }
        c->mode = AIR;
        c->heart_until = t + 0.9;
        return;
    }
    int i = hit(mouse_x, mouse_y);
    if (!down || i < 0 || held_index >= 0) {
        return;
    }
    Cat *c = cats + i;
    c->sleep_at = t + 60;
    c->flip_until = 0;
    if (key == MOUSE_LEFT) {
        grab_offset_x = mouse_x - c->x;
        grab_offset_y = mouse_y - c->y;
        last_drag_time = t;
        held_index = i;
        c->vx = c->vy = 0;
        c->mode = HELD;
    } else if (c->mode != AIR && c->mode != ENTER) {
        if (key == MOUSE_RIGHT) {
            if (c->mode == SLEEP) {
                rest(c, t);
            } else {
                c->mode = SLEEP;
                c->heart_until = 0;
            }
        } else if (key == WHEEL_EVENT) {
            rest(c, t);
            c->flip_until = t + 1.7;
        }
    }
}

static bool advance(double t, double dt) {
    bool moving = false;
    for (int i = 0; i < CAT_COUNT; i++) {
        Cat *c = cats + i;
        if (t > c->blink_at + 0.14) {
            c->blink_at = t + 2 + rand() % 5;
        }
        if (c->mode != HELD && c->mode != AIR) {
            c->y = floor_y();
        }
        switch (c->mode) {
            case ENTER:
                c->x += 490 * dt;
                if (c->x >= fmin(max_x(), c->until)) {
                    c->x = fmin(max_x(), c->until);
                    rest(c, t);
                }
                break;
            case EXITING:
                c->x += dt * (width + 2 * SPRITE_WIDTH) * 2.8;
                break;
            case HELD:
                break;
            case AIR:
                c->vy += 2100 * dt;
                c->x += c->vx * dt;
                c->y += c->vy * dt;
                if (c->x < 0 || c->x > max_x()) {
                    c->vx *= -0.55;
                    c->x = bound(c->x, 0, max_x());
                }
                if (c->y < 0) {
                    c->y = 0;
                    c->vy = fabs(c->vy) * 0.45;
                }
                if (c->y >= floor_y()) {
                    c->y = floor_y();
                    c->landing_until = t + 0.16;
                    if (c->vy > 550) {
                        c->vy *= -0.25;
                        c->vx *= 0.65;
                    } else {
                        rest(c, t);
                    }
                }
                break;
            case PLAY:
                c->y -= fabs(sin((c->until - t) * 7)) * 37;
                if (t >= c->until) {
                    rest(c, t);
                }
                break;
            case WALK:
                c->x += c->face * 72 * dt;
                if (t >= c->until || c->x <= 0 || c->x >= max_x()) {
                    c->x = bound(c->x, 0, max_x());
                    c->face *= -1;
                    rest(c, t);
                }
                break;
            case REST:
                if (t >= c->sleep_at) {
                    c->mode = SLEEP;
                } else if (t >= c->until) {
                    c->mode = WALK;
                    c->until = t + 1.7;
                    c->face = rand() % 2 ? 1 : -1;
                }
                break;
            case SLEEP:
                break;
        }
        if (c->mode != ENTER && c->mode != EXITING) {
            c->x = bound(c->x, 0, max_x());
        }
        moving |= (c->mode != REST && c->mode != SLEEP) || c->heart_until > t ||
                  c->landing_until > t || c->flip_until > t;
    }

    // Совместная игра рассчитана на одну пару.
    Cat *a = cats, *b = cats + 1;
    if (t > next_play_time && a->mode <= WALK && b->mode <= WALK && fabs(a->x - b->x) < 105) {
        int dir = a->x < b->x ? 1 : -1;
        double mid = bound((a->x + b->x) / 2, 44, max_x() - 44);
        a->x = bound(mid - 44 * dir, 0, max_x());
        b->x = bound(mid + 44 * dir, 0, max_x());
        a->face = dir;
        b->face = -dir;
        a->mode = b->mode = PLAY;
        a->until = b->until = t + 1.8;
        a->heart_until = b->heart_until = t + 1.2;
        next_play_time = t + 12;
        moving = true;
    }
    return moving;
}

#define INK 0xff302336
#define CREAM 0xfffff1d0
#define PINK 0xffff8c98

static void box(Cat *c, int x, int y, int w, int h, uint32_t color) {
    for (int j = y; j < y + h; j++) {
        for (int i = x; i < x + w; i++) {
            int k = c->face > 0 ? i : COLS - 1 - i;
            if (k >= 0 && k < COLS && j >= 0 && j < ROWS) {
                c->pixels[j][k] = color;
            }
        }
    }
}

static void sprite(Cat *c, double t) {
    memset(c->pixels, 0, sizeof c->pixels);
    uint32_t fur = c->id ? 0xff94a6cc : 0xffffae50, stripe = c->id ? 0xff596993 : 0xffd87135;
    bool sleeping = c->mode == SLEEP, flipping = c->flip_until > t,
         running = c->mode == WALK || c->mode == ENTER || c->mode == EXITING;
    int step = running ? ((int)(t * 10) % 2) : 0;
    int sway = c->mode == HELD ? round(2 * sin(t * 9)) : 0;
    int y = 12 + step + (sleeping ? 5 : 0) + (c->landing_until > t ? 2 : 0) -
            (c->mode == HELD ? 3 : 0);
    int x = 9;

    // Хвост, туловище и лапы.
    for (int i = 0; i < 8; i++) {
        int a = 7 - i / 2 - sin(i * 0.45) * 2, b = 24 - i + (int)(sin(t * 4) * i / 4);
        if (sleeping) {
            a = 4 + i;
            b = 24 - i / 4;
        }
        box(c, a - 1, b - 1, 4, 4, INK);
        box(c, a, b, 2, 2, i > 5 ? CREAM : stripe);
    }
    if (sleeping) {
        box(c, 3, 19, 12, 8, INK);
        box(c, 4, 20, 10, 6, fur);
    }
    box(c, 4 + sway, y + 4, 13, 26 - y - 4, INK);
    box(c, 5 + sway, y + 5, 11, 20 - y, fur);
    box(c, 7 + sway, y + 6, 3, 2, stripe);
    box(c, 11 + sway, y + 6, 4, 19 - y, CREAM);
    for (int i = 0; i < 2; i++) {
        int a = 6 + i * 7 + sway, b = 24 + (i ? step : -step);
        if (flipping) {
            b = 21 + i;
        }
        if (c->mode == PLAY && i) {
            a += 4;
            b -= 4;
        }
        box(c, a, b, 5, 3, INK);
        box(c, a + 1, b + 1, 3, 1, CREAM);
    }
    if (flipping) {
        y = 15;
        x = 8;
    }

    // Уши, полоски на лбу и мордочка.
    for (int i = 0; i < 2; i++) {
        int a = x + i * 8;
        box(c, a + i, y - 3, 2, 4, INK);
        box(c, a, y - 2, 3, 3, INK);
        box(c, a - i, y - 1, 4, 2, INK);
        box(c, a + 1, y - 1, 1, 2, PINK);
    }
    box(c, x, y, 11, 9, INK);
    box(c, x - 1, y + 2, 13, 6, INK);
    box(c, x + 1, y + 1, 9, 7, fur);
    box(c, x, y + 2, 11, 5, fur);
    for (int i = 3; i < 8; i += 2) {
        box(c, x + i, y + 1, 1, 2, stripe);
    }
    bool closed = sleeping || c->heart_until > t || t >= c->blink_at;
    for (int i = 0; i < 2; i++) {
        box(c, x + 2 + 6 * i, y + 4, closed ? 2 : 1, closed ? 1 : 2, INK);
        box(c, x + 1 + 8 * i, y + 6, 1, 1, PINK);
    }
    box(c, x + 4, y + 6, 3, 2, CREAM);
    box(c, x + 5, y + 6, 1, 1, INK);
    if (sleeping) {
        box(c, 5, 24, 12, 3, INK);
        box(c, 6, 25, 10, 1, stripe);
        int h = 8 + ((int)t % 2);
        box(c, 17, h, 3, 1, CREAM);
        box(c, 18, h + 1, 1, 1, CREAM);
        box(c, 17, h + 2, 3, 1, CREAM);
    }
    if (flipping) {
        // Для каждой точки результата ищем источник обратным поворотом.
        uint32_t original[ROWS][COLS];
        memcpy(original, c->pixels, sizeof original);
        memset(c->pixels, 0, sizeof original);
        double angle = 3.14159265 * bound((1.7 - (c->flip_until - t)) / 0.28, 0, 1);
        if (c->flip_until - t < 0.28) {
            angle = 3.14159265 * (c->flip_until - t) / 0.28;
        }
        double cos_angle = cos(angle), sin_angle = sin(angle);
        for (int j = 0; j < ROWS; j++) {
            for (int i = 0; i < COLS; i++) {
                int u = round(11 + (i - 11) * cos_angle + (j - 19) * sin_angle),
                    v = round(19 - (i - 11) * sin_angle + (j - 19) * cos_angle);
                if (u >= 0 && u < COLS && v >= 0 && v < ROWS) {
                    c->pixels[j][i] = original[v][u];
                }
            }
        }
    }
    if (c->heart_until > t) {
        int h = round(3 * (c->heart_until - t));
        for (int j = 0; j < 4; j++) {
            for (int i = 0; i < 5; i++) {
                if ((j == 0 && (i == 1 || i == 3)) || (j && abs(i - 2) <= 3 - j)) {
                    box(c, 12 + i, h + j, 1, 1, 0xffff4068);
                }
            }
        }
    }
}
