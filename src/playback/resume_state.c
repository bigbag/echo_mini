#include "playback/resume_state.h"

#include "core/hash.h"

enum {
    PATH_AT = 12,
    SOURCE_AT = PATH_AT + PLAYER_PATH_CAPACITY,
    POSITION_AT = SOURCE_AT + PLAYER_PATH_CAPACITY,
    ENTRY_AT = POSITION_AT + 4,
    CHECK_AT = ENTRY_AT + 2
};

static void put_u32(uint8_t *bytes, uint32_t value)
{
    for (unsigned i = 0; i < 4; i++) {
        bytes[i] = (uint8_t)(value >> (8 * i));
    }
}

static uint32_t get_u32(const uint8_t *bytes)
{
    return (uint32_t)bytes[0] | (uint32_t)bytes[1] << 8 | (uint32_t)bytes[2] << 16 |
           (uint32_t)bytes[3] << 24;
}

void resume_state_encode(const ResumeState *state, uint8_t *bytes)
{
    __builtin_memset(bytes, 0, RESUME_STATE_SIZE);
    __builtin_memcpy(bytes, "EMRS", 4);
    put_u32(bytes + 4, 2);
    put_u32(bytes + 8, state->sequence);
    __builtin_memcpy(bytes + PATH_AT, state->location.path, PLAYER_PATH_CAPACITY);
    __builtin_memcpy(bytes + SOURCE_AT, state->location.source, PLAYER_PATH_CAPACITY);
    put_u32(bytes + POSITION_AT, state->location.position_ms);
    bytes[ENTRY_AT] = (uint8_t)state->location.entry;
    bytes[ENTRY_AT + 1] = (uint8_t)(state->location.entry >> 8);
    put_u32(bytes + CHECK_AT, hash_update(HASH_START, bytes, CHECK_AT));
}

bool resume_state_decode(const uint8_t *bytes, uint32_t length, ResumeState *state)
{
    if (length < RESUME_STATE_SIZE || __builtin_memcmp(bytes, "EMRS", 4) != 0 ||
        get_u32(bytes + 4) != 2 ||
        get_u32(bytes + CHECK_AT) != hash_update(HASH_START, bytes, CHECK_AT) ||
        bytes[PATH_AT] != '/' ||
        __builtin_memchr(bytes + PATH_AT, 0, PLAYER_PATH_CAPACITY) == NULL ||
        __builtin_memchr(bytes + SOURCE_AT, 0, PLAYER_PATH_CAPACITY) == NULL) {
        return false;
    }
    *state = (ResumeState){0};
    state->sequence = get_u32(bytes + 8);
    __builtin_memcpy(state->location.path, bytes + PATH_AT, PLAYER_PATH_CAPACITY);
    __builtin_memcpy(state->location.source, bytes + SOURCE_AT, PLAYER_PATH_CAPACITY);
    state->location.position_ms = get_u32(bytes + POSITION_AT);
    state->location.entry = (uint16_t)(bytes[ENTRY_AT] | bytes[ENTRY_AT + 1] << 8);
    return true;
}
