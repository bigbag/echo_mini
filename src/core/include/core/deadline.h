#pragma once

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

bool deadline_reached(uint32_t now_ms, uint32_t deadline_ms);

#ifdef __cplusplus
}
#endif
