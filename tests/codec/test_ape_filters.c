#include "codec/ape_filters.h"

#include <assert.h>
#include <string.h>

int main(void)
{
    ApeFilters whole, chunked;
    int32_t expected[256], actual[256];
    for (unsigned interim = 0; interim < 2; interim++) {
        for (unsigned level = 2000; level <= 5000; level += 1000) {
            uint32_t rng = 0x12345678u;
            for (unsigned frame = 0; frame < 2; frame++) {
                ape_filters_init(&whole, (uint16_t)level);
                ape_filters_init(&chunked, (uint16_t)level);
                unsigned jobs = frame == 0 ? 8 : 2;
                for (unsigned job = 0; job < jobs; job++) {
                    unsigned count = frame == 0 ? 256 : job == 0 ? 200 : 56;
                    for (unsigned channel = 0; channel < 2; channel++) {
                        for (unsigned i = 0; i < count; i++) {
                            rng = rng * 1664525u + 1013904223u;
                            expected[i] = actual[i] = (int32_t)(rng & 0x7FFFFu) - 0x40000;
                        }
                        ape_filters_apply(&whole, channel, expected, count, interim != 0);
                        for (unsigned offset = 0; offset < count; offset += 64) {
                            unsigned length = count - offset;
                            if (length > 64) {
                                length = 64;
                            }
                            ape_filters_apply(&chunked, channel, actual + offset, length,
                                              interim != 0);
                        }
                        assert(memcmp(expected, actual, count * sizeof(*actual)) == 0);
                    }
                }
            }
        }
    }
    return 0;
}
