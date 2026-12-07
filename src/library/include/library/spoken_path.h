#pragma once

#include <stddef.h>

typedef enum SpokenKind {
    SPOKEN_NONE,
    SPOKEN_AUDIOBOOK,
    SPOKEN_PODCAST
} SpokenKind;

#ifdef __cplusplus
extern "C" {
#endif

SpokenKind spoken_kind_of(const char *path);
SpokenKind spoken_kind_of_name(const char *name, size_t length);

#ifdef __cplusplus
}
#endif
