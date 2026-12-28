#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>

#define PET_COUNT 2
#define MAX_SIDE 96
#define MAX_SURFACE_SIDE 352
#define MAX_IMAGE_SIDE 128

enum ClipId {
    IDLE,
    STRIDE,
    RUN,
    DANGLE,
    FALL,
    NAP,
    BOUNCE,
    HAPPY,
    LAND,
    ROLL,
    FLY,
    FLARE,
    HOP,
    CLIP_COUNT
};

typedef struct {
    char file[96];
    int frames, fps, loop_from;
    bool loop;
    unsigned char *png;
    size_t bytes;
} Clip;

typedef struct {
    int width, height, anchor_x, anchor_y, density;
    int grip_x, grip_y, air_offset;
    bool turn_after_flip;
    Clip clips[CLIP_COUNT];
} Character;

typedef struct {
    char name[64];
    int scale;
    const Character *character;
    uint32_t *buffer; // Один повторно используемый буфер декодирования на питомца.
} Slot;

extern Slot slots[PET_COUNT];
bool load_characters(const char *config, const char *root);
void unload_characters(void);
bool decode_clip(const Character *art, const Clip *clip, uint32_t *buffer);
