#include "config.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *const names[CLIP_COUNT] = {
    "idle", "walk", "run", "held", "fall", "sleep", "play", "happy",
    "landing", "flip", "fly", "flare", "hop"};

static char *trim(char *s) {
    while (isspace((unsigned char)*s)) {
        s++;
    }
    size_t len = strlen(s);
    while (len && isspace((unsigned char)s[len - 1])) {
        s[--len] = 0;
    }
    return s;
}

static bool integer(const char *s, int *out, int low, int high) {
    char *end;
    long v = strtol(s, &end, 10);
    if (end == s || *end || v < low || v > high) {
        return false;
    }
    *out = (int)v;
    return true;
}

static bool identifier(char *dest, size_t size, const char *s) {
    if (!*s || strlen(s) >= size || *s == '.' || strchr(s, '/')) {
        return false;
    }
    strcpy(dest, s);
    return true;
}

static bool option(void *data, const char *section, const char *key, const char *value) {
    Slot *list = data;
    int i = !strcmp(section, "character0") ? 0 : !strcmp(section, "character1") ? 1 : -1;
    if (i < 0) {
        return false;
    }
    if (!strcmp(key, "name")) {
        return identifier(list[i].name, sizeof list[i].name, value);
    }
    return !strcmp(key, "scale") && integer(value, &list[i].scale, 1, 6);
}

static bool manifest(void *data, const char *section, const char *key, const char *value) {
    Character *c = data;
    if (!strcmp(section, "character")) {
        if (!strcmp(key, "density")) {
            return integer(value, &c->density, 1, 2);
        }
        if (!strcmp(key, "width")) {
            return integer(value, &c->width, 8, MAX_SIDE);
        }
        if (!strcmp(key, "height")) {
            return integer(value, &c->height, 8, MAX_SIDE);
        }
    }
    if (!strcmp(section, "anchor")) {
        if (!strcmp(key, "grip_x")) {
            return integer(value, &c->grip_x, 1, MAX_SIDE);
        }
        if (!strcmp(key, "grip_y")) {
            return integer(value, &c->grip_y, 1, MAX_SIDE);
        }
        if (!strcmp(key, "air_offset")) {
            return integer(value, &c->air_offset, 1, MAX_SIDE);
        }
        if (!strcmp(key, "x")) {
            return integer(value, &c->anchor_x, 0, MAX_SIDE);
        }
        if (!strcmp(key, "y")) {
            return integer(value, &c->anchor_y, 1, MAX_SIDE);
        }
    }
    for (int i = 0; i < CLIP_COUNT; i++) {
        if (strcmp(section, names[i])) {
            continue;
        }
        Clip *clip = &c->clips[i];
        if (!strcmp(key, "file")) {
            return identifier(clip->file, sizeof clip->file, value);
        }
        if (!strcmp(key, "frames")) {
            return integer(value, &clip->frames, 1, 128);
        }
        if (!strcmp(key, "loop_from")) {
            return integer(value, &clip->loop_from, 0, 127);
        }
        if (!strcmp(key, "fps")) {
            return integer(value, &clip->fps, 1, i == ROLL ? 60 : 30);
        }
        if (i == ROLL && !strcmp(key, "turn") &&
            (!strcmp(value, "true") || !strcmp(value, "false"))) {
            c->turn_after_flip = !strcmp(value, "true");
            return true;
        }
        if (!strcmp(key, "loop") && (!strcmp(value, "true") || !strcmp(value, "false"))) {
            clip->loop = !strcmp(value, "true");
            return true;
        }
    }
    return false;
}

typedef bool (*Setting)(void *, const char *, const char *, const char *);

static bool parse(const char *path, void *data, Setting set) {
    FILE *f = fopen(path, "r");
    if (!f) {
        perror(path);
        return false;
    }
    char line[512], section[64] = "";
    int n = 0;
    bool ok = true;
    while (fgets(line, sizeof line, f)) {
        n++;
        if (!strchr(line, '\n') && !feof(f)) {
            ok = false;
            break;
        }
        char *s = trim(line);
        if (!*s || *s == '#' || *s == ';') {
            continue;
        }
        size_t len = strlen(s);
        if (*s == '[' && s[len - 1] == ']' && len > 2 && len - 2 < sizeof section) {
            s[len - 1] = 0;
            strcpy(section, trim(s + 1));
            continue;
        }
        char *eq = strchr(s, '=');
        if (!eq) {
            ok = false;
            break;
        }
        *eq = 0;
        if (!set(data, section, trim(s), trim(eq + 1))) {
            ok = false;
            break;
        }
    }
    if (ferror(f)) {
        ok = false;
    }
    fclose(f);
    if (!ok) {
        fprintf(stderr, "%s:%d: некорректная настройка\n", path, n);
    }
    return ok;
}

bool read_config(const char *path, Slot *options) {
    return parse(path, options, option);
}

bool read_manifest(const char *path, Character *c) {
    c->density = 1;
    c->anchor_x = -1;
    if (!parse(path, c, manifest)) {
        return false;
    }
    if (c->anchor_x < 0) {
        c->anchor_x = c->width / 2;
    }
    if (!c->anchor_y) {
        c->anchor_y = c->height;
    }
    if (c->width * c->density > MAX_IMAGE_SIDE || c->height * c->density > MAX_IMAGE_SIDE ||
        !c->width || !c->height || c->anchor_x >= c->width || c->anchor_y > c->height ||
        !c->clips[IDLE].file[0]) {
        fprintf(stderr, "%s: проверьте размеры, anchor и idle\n", path);
        return false;
    }
    // Захват за плечи доступен и без планирования.
    if ((c->grip_x || c->grip_y || c->air_offset) &&
        (!c->grip_x || c->grip_x >= c->width || !c->grip_y ||
         c->grip_y + c->air_offset >= c->height)) {
        fprintf(stderr, "%s: проверьте grip_x и grip_y в [anchor]\n", path);
        return false;
    }
    if (c->air_offset &&
        (!c->clips[DANGLE].loop_from || !c->clips[FALL].frames || !c->clips[FLARE].frames)) {
        fprintf(stderr, "%s: проверьте anchor, held, fall и flare\n", path);
        return false;
    }
    for (int i = 0; i < CLIP_COUNT; i++) {
        Clip *a = &c->clips[i];
        if (a->loop_from && (!a->loop || a->loop_from >= a->frames)) {
            fprintf(stderr, "%s: неверный loop_from в [%s]\n", path, names[i]);
            return false;
        }
        if ((a->file[0] || a->frames || a->fps) && (!a->frames || !a->fps || !a->file[0])) {
            fprintf(stderr, "%s: неполная секция [%s]\n", path, names[i]);
            return false;
        }
    }
    return true;
}
