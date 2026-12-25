#pragma once
#include "character.h"

bool read_config(const char *path, Slot *options);
bool read_manifest(const char *path, Character *character);
