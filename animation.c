#include "animation.h"
#include <math.h>
#include <string.h>

double duration(const Pet *pet, enum ClipId id, double fallback) {
    const Clip *clip = &pet->art->clips[id];
    return clip->fps ? (double)clip->frames / clip->fps : fallback;
}

bool is_flying(const Pet *p) {
    return p->art->clips[FLY].png &&
           (p->mode == ENTER || p->mode == EXITING || (p->mode == WALK && p->flying));
}

static enum ClipId action(const Pet *p, double t) {
    if (is_flying(p)) {
        return FLY;
    }
    switch (p->mode) {
        case ENTER:
        case EXITING:
            return RUN;
        case AIR:
            if (p->art->air_offset) {
                if (p->low_drop) {
                    return DANGLE;
                }
                if (p->vy >= 0 && air_floor(p) - p->y <= flare_height(p)) {
                    return FLARE;
                }
            }
            return FALL;
        case HELD:
            return DANGLE;
        case SLEEP:
            return NAP;
        case WALK:
            return STRIDE;
        case PLAY:
            return BOUNCE;
        case REST:
            if (p->flip_until > t) {
                return ROLL;
            }
            if (p->landing_until > t) {
                return LAND;
            }
            if (p->hop_at > 0 && p->art->clips[HOP].png) {
                return HOP;
            }
            if (p->heart_until > t) {
                return HAPPY;
            }
            return IDLE;
    }
    return IDLE;
}

// Эффект поверх любого персонажа. Он остаётся вертикальным даже при перевороте.
static void heart(Pet *p, int step) {
    static const char *shape[] = {".##.##.", "#######", "#######",
                                  ".#####.", "..###..", "...#..."};
    int left = p->art->anchor_x - 3;
    // При захвате оставляем мордочку и уши открытыми.
    if (p->mode == HELD && p->art->grip_x && !p->art->air_offset) {
        left = p->face > 0 ? 5 : p->art->width - 12;
    } else if (p->art->air_offset && (p->mode == HELD || p->mode == AIR)) {
        left += p->face > 0 ? -12 : 12;
    }
    // Отступ от видимого рисунка с учётом прозрачного поля над головой.
    int d = p->art->density;
    int top = 0;
    for (int row = 0; row < p->art->height * d; row++) {
        int col = 0;
        while (col < p->art->width * d && !(p->pixels[row][col] >> 24)) {
            col++;
        }
        if (col < p->art->width * d) {
            top = (int)fmax(0, row / d - 15);
            break;
        }
    }
    top += step / 2;
    for (int y = 0; y < 6; y++) {
        for (int x = 0; x < 7; x++) {
            if (shape[y][x] != '#' || left + x < 0 || left + x >= p->art->width ||
                top + y >= p->art->height) {
                continue;
            }
            for (int j = 0; j < d; j++) {
                for (int i = 0; i < d; i++) {
                    p->pixels[(top + y) * d + j][(left + x) * d + i] =
                        (x == 1 && y == 1) ? 0xffffcbd5 : 0xffff4068;
                }
            }
        }
    }
}

void sprite(Pet *p, double t) {
    const Character *art = p->art;
    enum ClipId id = action(p, t);
    if (id == RUN && !art->clips[id].png) {
        id = STRIDE;
    }
    const Clip *clip = &art->clips[id];
    if (!clip->png) {
        clip = &art->clips[IDLE];
    }
    if (p->playing != clip) {
        if (!decode_clip(art, clip, p->sheet)) {
            return;
        }
        p->playing = clip;
        p->clip_start = t;
        p->last_frame = -1;
    }
    if (id == HOP) {
        p->clip_start = p->hop_at;
    }
    double heart_end = fmax(p->heart_until, p->click_heart_until);
    int step = heart_end > t ? (int)ceil((heart_end - t) * 8) : 0;
    double count = floor(fmax(0, t - p->clip_start) * clip->fps + 1e-7);
    int frame = (int)fmin(count, clip->frames - 1);
    if (clip->loop && count >= clip->frames) {
        int cycle = clip->frames - clip->loop_from;
        frame = clip->loop_from + (int)fmod(count - clip->frames, cycle);
    }
    if (art->air_offset && id == DANGLE && p->y > floor_y(p)) {
        // У пола вытягиваем туловище только настолько, насколько хватает высоты.
        double height_left = air_floor(p) - p->y;
        int limit = clip->loop_from * height_left / (art->air_offset * p->scale);
        frame = (int)fmin(frame, limit);
    } else if (art->air_offset && id == FALL && p->y > floor_y(p)) {
        // При броске вниз ускоряем раскрытие крыльев, чтобы хвост не задел пол.
        double range = air_floor(p) - floor_y(p) - flare_height(p);
        double unfolded = bound((p->y - floor_y(p)) / range, 0, 1);
        frame = (int)fmax(frame, ceil(unfolded * clip->loop_from));
    } else if (id == FLARE) {
        // Лапы распрямляются к моменту касания независимо от скорости снижения.
        double progress = 1 - (air_floor(p) - p->y) / flare_height(p);
        frame = (int)bound(progress * clip->frames, 0, clip->frames - 1);
    }
    if (p->last_frame == frame && p->last_face == p->face && p->last_heart == step) {
        return;
    }
    p->last_frame = frame;
    p->last_face = p->face;
    p->last_heart = step;
    int w = art->width * art->density;
    for (int y = 0; y < art->height * art->density; y++) {
        const uint32_t *src = p->sheet + (y * clip->frames + frame) * w;
        for (int x = 0; x < w; x++) {
            p->pixels[y][x] = src[p->face > 0 ? x : w - 1 - x];
        }
    }
    if (step) {
        heart(p, step);
    }
}

// В покое будим цикл ровно к следующему кадру любого из двух персонажей.
double frame_delay(double t, bool moving) {
    if (moving) {
        // Во время быстрого сальто будим цикл к границе очередного кадра.
        double delay = 1.0 / 30;
        for (int i = 0; i < PET_COUNT; i++) {
            const Pet *p = &pets[i];
            const Clip *flip = &p->art->clips[ROLL];
            if (p->playing == flip && flip->fps > 30 && p->flip_until > t) {
                double next = p->clip_start + (p->last_frame + 1.0) / flip->fps;
                delay = fmin(delay, fmin(next, p->flip_until) - t);
            }
        }
        return fmax(.001, delay);
    }
    double delay = 1;
    for (int i = 0; i < PET_COUNT; i++) {
        const Pet *p = &pets[i];
        const Clip *clip = p->playing;
        if (!clip) {
            continue;
        }
        double elapsed = fmax(0, t - p->clip_start);
        double frame = floor(elapsed * clip->fps + 1e-7);
        if (clip->frames > 1 && (clip->loop || frame < clip->frames - 1)) {
            delay = fmin(delay, (frame + 1) / clip->fps - elapsed);
        }
        if (p->mode == REST) {
            delay = fmin(delay, fmin(p->sleep_at, p->until) - t);
        }
    }
    return fmax(.001, delay);
}

bool visible_cell(const Pet *p, int col, int row) {
    int d = p->art->density;
    for (int y = 0; y < d; y++) {
        for (int x = 0; x < d; x++) {
            if (p->pixels[row * d + y][col * d + x] >> 24) {
                return true;
            }
        }
    }
    return false;
}

// Интерполяция уже умноженных на альфу каналов исключает тёмный ореол.
static uint32_t mix(uint32_t a, uint32_t b, unsigned f) {
    const uint32_t mask = 0x00ff00ff;
    unsigned inv = 256 - f;
    uint32_t rb = (((a & mask) * inv + (b & mask) * f) >> 8) & mask;
    uint32_t ag = (((a >> 8) & mask) * inv + ((b >> 8) & mask) * f) & ~mask;
    return ag | rb;
}

void scale_sprite(const Pet *p, uint32_t *dest) {
    const int d = p->art->density, w = p->art->width * d, h = p->art->height * d;
    if (d == 1) {
        for (int y = 0; y < p->h; y++) {
            for (int x = 0; x < p->w; x++) {
                dest[y * p->w + x] = p->pixels[y / p->scale][x / p->scale];
            }
        }
        return;
    }
    int xs[MAX_SURFACE_SIDE];
    for (int x = 0; x < p->w; x++) {
        xs[x] = bound((2 * x + 1) * 128 * d / p->scale - 128, 0, (w - 1) * 256);
    }
    for (int y = 0; y < p->h; y++) {
        int yf = bound((2 * y + 1) * 128 * d / p->scale - 128, 0, (h - 1) * 256);
        int y0 = yf >> 8, y1 = y0 + (y0 + 1 < h);
        for (int x = 0; x < p->w; x++) {
            int x0 = xs[x] >> 8, x1 = x0 + (x0 + 1 < w);
            unsigned f = xs[x] & 255;
            dest[y * p->w + x] = mix(mix(p->pixels[y0][x0], p->pixels[y0][x1], f),
                                     mix(p->pixels[y1][x0], p->pixels[y1][x1], f), yf & 255);
        }
    }
}
