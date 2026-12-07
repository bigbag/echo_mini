#pragma once

#include <stdbool.h>
#include <stdint.h>

typedef struct MarqueeTiming {
    uint32_t pause_ms;
    uint32_t speed_px_per_s;
    int gap_px;
} MarqueeTiming;

#ifdef __cplusplus
extern "C" {
#endif

int marquee_offset(MarqueeTiming timing, int text_width, int view_width, uint32_t elapsed_ms);
uint32_t marquee_wait_ms(MarqueeTiming timing, int text_width, int view_width, uint32_t elapsed_ms);
void marquee_frame_request(uint32_t wait_ms);
void marquee_frame_pace(uint32_t wait_ms);
bool marquee_frame_paced(void);
void marquee_frame_start(void);
uint32_t marquee_frame_wait_ms(void);

#ifdef __cplusplus
}
#endif
