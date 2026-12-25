#pragma once
#include "game.h"

double duration(const Pet *pet, enum ClipId id, double fallback);
bool is_flying(const Pet *pet);
void sprite(Pet *pet, double t);
double frame_delay(double t, bool moving);
bool visible_cell(const Pet *p, int col, int row);
void scale_sprite(const Pet *p, uint32_t *dest);
