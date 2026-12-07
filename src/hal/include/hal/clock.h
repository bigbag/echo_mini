#pragma once

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

uint32_t hal_clock_milliseconds(void);
uint32_t hal_clock_microseconds(void);

#ifdef __cplusplus
}
#endif
