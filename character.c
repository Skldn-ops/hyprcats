#include "config.h"
#include <limits.h>
#include <png.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

Slot slots[PET_COUNT];
static Character loaded[PET_COUNT];

// Храним сжатые PNG. При смене позы переиспользуем память предыдущего листа.
static bool read_png(const char *path, Clip *clip, size_t *remaining) {
    FILE *f = fopen(path, "rb");
    if (!f) {
        perror(path);
        return false;
    }
    long len;
    if (fseek(f, 0, SEEK_END) || (len = ftell(f)) <= 0 || (size_t)len > *remaining ||
        fseek(f, 0, SEEK_SET)) {
        fprintf(stderr, "%s: пустой файл, ошибка чтения или превышен бюджет памяти\n", path);
        fclose(f);
        return false;
    }
    clip->bytes = len;
    clip->png = malloc(clip->bytes);
    bool ok = clip->png && fread(clip->png, 1, clip->bytes, f) == clip->bytes;
    fclose(f);
    *remaining -= clip->bytes;
    return ok;
}

bool decode_clip(const Character *art, const Clip *clip, uint32_t *buffer) {
    int w = art->width * art->density * clip->frames, h = art->height * art->density;
    png_image img = {.version = PNG_IMAGE_VERSION};
    if (!png_image_begin_read_from_memory(&img, clip->png, clip->bytes) ||
        img.width != (unsigned)w || img.height != (unsigned)h) {
        fprintf(stderr, "%s: требуется PNG %d × %d (%s)\n", clip->file, w, h, img.message);
        png_image_free(&img);
        return false;
    }
    img.format = PNG_FORMAT_RGBA;
    if (!png_image_finish_read(&img, NULL, buffer, 0, NULL)) {
        fprintf(stderr, "%s: %s\n", clip->file, img.message);
        png_image_free(&img);
        return false;
    }
    png_image_free(&img);
    // Wayland ARGB8888 хранит RGB, умноженные на альфа-канал.
    for (int i = 0; i < w * h; i++) {
        const unsigned char *p = (unsigned char *)&buffer[i];
        uint32_t a = p[3];
        buffer[i] = (a << 24) | (((p[0] * a + 127) / 255) << 16) |
                    (((p[1] * a + 127) / 255) << 8) | ((p[2] * a + 127) / 255);
    }
    return true;
}

void unload_characters(void) {
    for (int i = 0; i < PET_COUNT; i++) {
        free(slots[i].buffer);
        for (int j = 0; j < CLIP_COUNT; j++) {
            free(loaded[i].clips[j].png);
        }
    }
    memset(loaded, 0, sizeof loaded);
    memset(slots, 0, sizeof slots);
}

static bool load(const char *config, const char *root) {
    slots[0] = (Slot){.name = "orange-cat", .scale = 3};
    slots[1] = (Slot){.name = "black-dragon", .scale = 3};
    if (config && !read_config(config, slots)) {
        return false;
    }
    size_t remaining = 12 * 1024 * 1024;
    for (int i = 0; i < PET_COUNT; i++) {
        Slot *s = &slots[i];
        // Имена из патча 0002. Старые config.ini продолжают работать.
        if (!strcmp(s->name, "mint-dragon")) {
            strcpy(s->name, "black-dragon");
        }
        if (!strcmp(s->name, "star-dragon")) {
            strcpy(s->name, "white-dragon");
        }
        if (i && !strcmp(slots[0].name, s->name)) {
            s->character = slots[0].character;
        } else {
            Character *c = &loaded[i];
            char path[PATH_MAX];
            if (snprintf(path, sizeof path, "%s/%s/character.ini", root, s->name) >=
                    (int)sizeof path ||
                !read_manifest(path, c)) {
                return false;
            }
            for (int j = 0; j < CLIP_COUNT; j++) {
                Clip *clip = &c->clips[j];
                if (!clip->frames) {
                    continue;
                }
                if (snprintf(path, sizeof path, "%s/%s/%s", root, s->name, clip->file) >=
                        (int)sizeof path ||
                    !read_png(path, clip, &remaining)) {
                    return false;
                }
            }
            s->character = c;
        }
        const Character *art = s->character;
        size_t capacity = 0;
        for (int j = 0; j < CLIP_COUNT; j++) {
            size_t bytes = (size_t)art->width * art->height * art->density * art->density * 4 *
                           art->clips[j].frames;
            if (bytes > capacity) {
                capacity = bytes;
            }
        }
        if (capacity > remaining || !(s->buffer = malloc(capacity))) {
            fprintf(stderr, "Превышен бюджет PNG и рабочих буферов (12 МиБ)\n");
            return false;
        }
        remaining -= capacity;
        // Проверяем все листы до подтверждения запуска.
        if (!i || art != slots[0].character) {
            for (int j = 0; j < CLIP_COUNT; j++) {
                const Clip *clip = &art->clips[j];
                if (clip->png && !decode_clip(art, clip, s->buffer)) {
                    return false;
                }
            }
        }
        if (s->scale * s->character->width > MAX_SURFACE_SIDE ||
            s->scale * s->character->height > MAX_SURFACE_SIDE) {
            fprintf(stderr, "%s: уменьшите scale (максимум %d пикселей на сторону)\n", s->name,
                    MAX_SURFACE_SIDE);
            return false;
        }
    }
    return true;
}

bool load_characters(const char *config, const char *root) {
    unload_characters();
    if (load(config, root)) {
        return true;
    }
    unload_characters();
    return false;
}
