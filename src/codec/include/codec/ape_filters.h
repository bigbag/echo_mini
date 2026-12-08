#pragma once

#include <stdbool.h>
#include <stdint.h>

typedef struct {
    int16_t *coeff, *hist, *delay, *adapt;
    int32_t avg;
} ApeFilterState;

typedef struct {
    ApeFilterState levels[3][2];
    int16_t storage[12384];
    uint16_t compression;
} ApeFilters;

void ape_filters_init(ApeFilters *filters, uint16_t compression);
void ape_filters_apply(ApeFilters *filters, unsigned channel, int32_t *samples, unsigned count,
                       bool interim);
