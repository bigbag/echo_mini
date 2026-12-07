#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "core/key.h"
#include "settings/settings.h"

#ifdef __cplusplus
extern "C" {
#endif

bool rocker_swapped_in(Orientation orientation);
Key rocker_key(Key key, bool swapped);
bool rocker_swaps_lists(uint8_t volume_keys);
bool rocker_turns_volume(uint8_t volume_keys);

#ifdef __cplusplus
}
#endif
