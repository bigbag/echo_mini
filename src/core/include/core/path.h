#pragma once

#include <stdbool.h>
#include <stddef.h>

enum {
    PLAYER_PATH_CAPACITY = 260
};

#ifdef __cplusplus
extern "C" {
#endif

size_t path_length(const char *path);
const char *path_name(const char *path);
bool path_equal(const char *left, const char *right);

#ifdef __cplusplus
}
#endif
