#pragma once

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

bool hal_language_pack(uint32_t language, const uint8_t **pack, uint32_t *size);

#ifdef __cplusplus
}
#endif
