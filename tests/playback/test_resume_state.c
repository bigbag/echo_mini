#include <assert.h>
#include <string.h>

#include "core/hash.h"
#include "playback/resume_state.h"

int main(void)
{
    ResumeState input = {0};
    strcpy(input.location.path, "/books/audio.m4b");
    strcpy(input.location.source, "/books/list.m3u");
    input.location.position_ms = 12345;
    input.location.entry = 7;
    input.sequence = 42;
    uint8_t bytes[RESUME_STATE_SIZE];
    resume_state_encode(&input, bytes);
    ResumeState output = {0};
    assert(resume_state_decode(bytes, sizeof bytes, &output));
    assert(strcmp(output.location.path, "/books/audio.m4b") == 0);
    assert(strcmp(output.location.source, "/books/list.m3u") == 0);
    assert(output.location.position_ms == 12345 && output.location.entry == 7);
    assert(output.sequence == 42);
    bytes[20] ^= 1;
    assert(!resume_state_decode(bytes, sizeof bytes, &output));
    assert(!resume_state_decode(bytes, 44, &output));
    uint8_t legacy[RESUME_STATE_SIZE] = {'E', 'M', 'R', 'S', 1};
    uint32_t checksum = hash_update(HASH_START, legacy, 40);
    for (unsigned i = 0; i < 4; i++) {
        legacy[40 + i] = (uint8_t)(checksum >> (8 * i));
    }
    assert(!resume_state_decode(legacy, 44, &output));
    assert(!resume_state_decode(legacy, sizeof legacy, &output));
    return 0;
}
