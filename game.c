#include "game.h"
#include "animation.h"
#include <math.h>
#include <stdlib.h>

Pet pets[PET_COUNT];
int width = 1280, height = 720;
int held_index = -1; // -1, если ни одного кота не держат.
double mouse_x, mouse_y;
static double grab_offset_x, grab_offset_y;
static double last_drag_time, next_play_time;
bool leaving;

static const double double_click_time = 0.35;
static const double hop_duration = 14.0 / 30; // Лапы касаются пола на кадре 14.
static struct {
    int index;
    double x, y, deadline;
    bool released;
} first_click = {.index = -1};

double bound(double x, double lo, double hi) {
    return fmax(lo, fmin(x, hi));
}

double floor_y(const Pet *c) {
    return fmax(0, height - c->art->anchor_y * c->scale - 6);
}

// В воздухе плечи находятся выше в кадре. Нижнее прозрачное поле
// может заходить за край экрана, пока лапы опускаются до пола.
double air_floor(const Pet *c) {
    return floor_y(c) + c->art->air_offset * c->scale;
}

double flare_height(const Pet *c) {
    return fmin(42, c->art->air_offset * c->scale * 0.5);
}

static double max_x(const Pet *c) {
    return fmax(0, width - c->w);
}

static void rest(Pet *c, double t) {
    c->mode = REST;
    c->flying = false;
    c->vx = c->vy = 0;
    c->until = t + 3 + rand() % 7;
}

void arrive(double t) {
    held_index = -1;
    first_click.index = -1;
    leaving = false;
    next_play_time = t + 3;
    for (int i = 0; i < PET_COUNT; i++) {
        Pet *c = pets + i;
        const Character *art = slots[i].character;
        int scale = slots[i].scale;
        *c = (Pet){.art = art,
                   .sheet = slots[i].buffer,
                   .scale = scale,
                   .w = art->width * scale,
                   .h = art->height * scale,
                   .mode = ENTER,
                   .face = 1,
                   .sleep_at = t + 45 + 15 * i,
                   .flight_started = t};
        c->x = -c->w - (i ? pets[0].w + 15 : 0);
        c->y = floor_y(c);
        c->until = max_x(c) * (i ? 0.27 : 0.51);
    }
}

void escape(void) {
    held_index = -1;
    first_click.index = -1;
    leaving = true;
    for (int i = 0; i < PET_COUNT; i++) {
        Pet *c = pets + i;
        c->mode = EXITING;
        c->face = 1;
        c->flip_until = c->heart_until = c->click_heart_until = c->hop_at = 0;
    }
}

int hit(double x, double y) {
    // При перекрытии первым проверяем верхнего кота.
    for (int i = PET_COUNT - 1; i >= 0; i--) {
        Pet *c = pets + i;
        int col = floor((x - round(c->x)) / c->scale),
            row = floor((y - round(c->y)) / c->scale);
        if (col >= 0 && col < c->art->width && row >= 0 && row < c->art->height &&
            visible_cell(c, col, row)) {
            return i;
        }
    }
    return -1;
}

void motion(double x, double y, double t) {
    double distance = hypot(mouse_x - x, mouse_y - y);
    mouse_x = x;
    mouse_y = y;
    if (first_click.index >= 0 &&
        (t > first_click.deadline || hypot(x - first_click.x, y - first_click.y) > CLICK_RADIUS)) {
        first_click.index = -1;
    }
    if (leaving) {
        return;
    }
    if (held_index >= 0) {
        Pet *c = pets + held_index;
        double next_x = bound(x - grab_offset_x, 0, max_x(c)),
               next_y = bound(y - grab_offset_y, 0, air_floor(c));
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
        Pet *c = pets + i;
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

bool hop_target(double t, int *x, int *y) {
    if (first_click.index < 0 || t > first_click.deadline ||
        pets[first_click.index].hop_at <= 0) {
        return false;
    }
    *x = floor(first_click.x);
    *y = floor(first_click.y);
    return true;
}

void button(int key, bool down, double t) {
    if (leaving || (key != MOUSE_LEFT && key != MOUSE_RIGHT && key != WHEEL_EVENT)) {
        return;
    }
    if (key == MOUSE_LEFT && !down && held_index < 0) {
        first_click.released = true;
        return;
    }
    if (key == MOUSE_LEFT && !down && held_index >= 0) {
        Pet *c = pets + held_index;
        held_index = -1;
        if (t - last_drag_time > 0.10) {
            c->vx = c->vy = 0;
        }
        if (c->art->air_offset) {
            c->low_drop = c->y > floor_y(c);
            c->vy = bound(c->vy, -600, 205);
        }
        c->mode = AIR;
        c->heart_until = t + 0.9;
        return;
    }
    if (!down || held_index >= 0) {
        return;
    }
    int i = hit(mouse_x, mouse_y);
    bool repeat = key == MOUSE_LEFT && first_click.index >= 0 && first_click.released &&
                  t <= first_click.deadline &&
                  hypot(mouse_x - first_click.x, mouse_y - first_click.y) <= CLICK_RADIUS;
    // Если дракон выпрыгнул из-под курсора, сохраняем исходную точку захвата.
    // Видимый питомец под курсором всегда имеет приоритет.
    if (repeat && i < 0 && pets[first_click.index].hop_at > 0) {
        i = first_click.index;
    }
    bool second_click = repeat && first_click.index == i;
    first_click.index = -1;
    if (i < 0) {
        return;
    }
    Pet *c = pets + i;
    c->sleep_at = t + 60;
    // Отзываемся сразу. Только второе нажатие запускает захват за плечи.
    if (key == MOUSE_LEFT && c->art->air_offset && !second_click) {
        first_click.index = i;
        first_click.x = mouse_x;
        first_click.y = mouse_y;
        first_click.deadline = t + double_click_time;
        first_click.released = false;
        c->click_heart_until = t + 0.9;
        // Начинаем прыжок сразу, не прерывая полёт или переворот.
        if ((c->mode == REST || (c->mode == WALK && !c->flying)) &&
            c->flip_until <= t && c->landing_until <= t) {
            if (c->mode == WALK) {
                rest(c, t);
            }
            c->hop_at = t;
            c->until = fmax(c->until, c->click_heart_until);
        }
        return;
    }
    // Несколько импульсов колеса за одно движение не перезапускают сальто.
    if (key == WHEEL_EVENT && c->art->turn_after_flip && c->flip_until > t) {
        return;
    }
    c->hop_at = 0;
    c->flip_until = 0;
    if (key == MOUSE_LEFT) {
        if (c->art->air_offset) {
            int grip = c->face > 0 ? c->art->grip_x : c->art->width - c->art->grip_x;
            grab_offset_x = grip * c->scale;
            grab_offset_y = c->art->grip_y * c->scale;
            c->x = bound(mouse_x - grab_offset_x, 0, max_x(c));
            c->y = bound(mouse_y - grab_offset_y, 0, air_floor(c));
        } else {
            grab_offset_x = mouse_x - c->x;
            grab_offset_y = mouse_y - c->y;
        }
        last_drag_time = t;
        held_index = i;
        c->vx = c->vy = 0;
        c->mode = HELD;
        c->heart_until = t + 0.9;
    } else if (c->mode != AIR && c->mode != ENTER) {
        if (key == MOUSE_RIGHT) {
            if (c->mode == SLEEP) {
                rest(c, t);
            } else {
                c->mode = SLEEP;
                c->heart_until = c->click_heart_until = 0;
            }
        } else if (key == WHEEL_EVENT) {
            rest(c, t);
            c->flip_until = t + duration(c, ROLL, 1.7);
        }
    }
}

bool advance(double t, double dt) {
    bool moving = false;
    for (int i = 0; i < PET_COUNT; i++) {
        Pet *c = pets + i;
        if (c->mode != HELD && c->mode != AIR) {
            c->y = floor_y(c);
        }
        switch (c->mode) {
            case ENTER:
                c->x += 490 * dt;
                if (c->x >= fmin(max_x(c), c->until)) {
                    c->x = fmin(max_x(c), c->until);
                    rest(c, t);
                }
                break;
            case EXITING:
                c->x += dt * (width + 2 * c->w) * 2.8;
                break;
            case HELD:
                break;
            case AIR:
                if (c->art->air_offset) {
                    // При раскрытии крыльев скорость плавно выходит на 205 пикселей/с.
                    if (c->vy < 0) {
                        c->vy = fmin(0, c->vy + 2100 * dt);
                    } else {
                        c->vy += (205 - c->vy) * (1 - exp(-dt / 0.23));
                    }
                    c->vx *= exp(-3 * dt);
                } else {
                    c->vy += 2100 * dt;
                }
                c->x += c->vx * dt;
                c->y += c->vy * dt;
                if (c->low_drop && c->y <= floor_y(c)) {
                    c->low_drop = false;
                }
                if (c->x < 0 || c->x > max_x(c)) {
                    c->vx *= -0.55;
                    c->x = bound(c->x, 0, max_x(c));
                }
                if (c->y < 0) {
                    c->y = 0;
                    c->vy = fabs(c->vy) * 0.45;
                }
                if (c->y >= air_floor(c)) {
                    c->y = floor_y(c);
                    c->landing_until = t + duration(c, LAND, 0.16);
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
                if (t >= c->until || c->x <= 0 || c->x >= max_x(c)) {
                    c->x = bound(c->x, 0, max_x(c));
                    c->face *= -1;
                    rest(c, t);
                }
                break;
            case REST:
                if (c->flip_until > 0 && t >= c->flip_until) {
                    // Вращение нарисовано в PNG. Следующую позу показываем уже зеркально.
                    if (c->art->turn_after_flip && c->art->clips[ROLL].png) {
                        c->face *= -1;
                    }
                    c->flip_until = 0;
                }
                if (c->hop_at > 0 && t >= c->hop_at) {
                    double u = (t - c->hop_at) / hop_duration;
                    if (u < 1) {
                        // Небольшая дуга без переходов в HELD, AIR и LAND.
                        double peak = 12 * c->scale;
                        double lift = peak * 4 * u * (1 - u);
                        c->y = fmax(0, floor_y(c) - lift);
                        c->heart_until = fmax(c->heart_until, c->click_heart_until);
                    } else if (t >= c->click_heart_until) {
                        c->hop_at = 0;
                    }
                }
                if (t >= c->sleep_at) {
                    c->mode = SLEEP;
                } else if (t >= c->until) {
                    c->mode = WALK;
                    c->flying = c->art->clips[FLY].png && rand() % 2;
                    c->flight_started = t;
                    c->until = t + 1.7;
                    c->face = rand() % 2 ? 1 : -1;
                }
                break;
            case SLEEP:
                break;
        }
        if (c->mode != ENTER && c->mode != EXITING) {
            c->x = bound(c->x, 0, max_x(c));
        }
        // Высота полёта вычисляется независимо от частоты взмахов крыльев.
        if (is_flying(c)) {
            double elapsed = t - c->flight_started;
            double ramp = bound(elapsed * 4, 0, 1);
            if (c->mode == WALK) {
                ramp *= bound((c->until - t) * 4, 0, 1);
            }
            if (c->mode == ENTER) {
                ramp *= bound((c->until - c->x) / 110, 0, 1);
            }
            c->y = fmax(0, floor_y(c) - ramp * (26 + 6 * sin(elapsed * 5)));
        }
        moving |= (c->mode != REST && c->mode != SLEEP) || c->heart_until > t ||
                  c->click_heart_until > t || c->landing_until > t || c->flip_until > t;
    }

    // Совместная игра рассчитана на одну пару.
    Pet *a = pets, *b = pets + 1;
    double ax = a->x + a->art->anchor_x * a->scale;
    double bx = b->x + b->art->anchor_x * b->scale;
    // Морда дракона выступает дальше от центра кадра, чем нос кота.
    double gap = a->w * (a->art->clips[FLY].png ? 0.44 : 0.28) +
                 b->w * (b->art->clips[FLY].png ? 0.44 : 0.28);
    if (t > next_play_time && a->mode <= WALK && b->mode <= WALK && a->flip_until <= t &&
        b->flip_until <= t && !a->hop_at && !b->hop_at && fabs(ax - bx) < gap * 1.14) {
        int dir = ax < bx ? 1 : -1;
        double mid = bound((ax + bx) / 2, gap / 2, width - gap / 2);
        a->face = dir;
        b->face = -dir;
        a->x = bound(mid - gap * dir / 2 - a->art->anchor_x * a->scale, 0, max_x(a));
        b->x = bound(mid + gap * dir / 2 - b->art->anchor_x * b->scale, 0, max_x(b));
        a->mode = b->mode = PLAY;
        a->until = b->until = t + 1.8;
        a->heart_until = b->heart_until = t + 1.2;
        next_play_time = t + 12;
        moving = true;
    }
    return moving;
}
