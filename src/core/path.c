#include "core/path.h"

size_t path_length(const char *path)
{
    size_t length = 0;
    while (path[length] != '\0') {
        length++;
    }
    return length;
}

const char *path_name(const char *path)
{
    const char *name = path;
    for (const char *cursor = path; *cursor != '\0'; cursor++) {
        if (*cursor == '/') {
            name = cursor + 1;
        }
    }
    return name;
}

bool path_equal(const char *left, const char *right)
{
    while (*left != '\0' && *left == *right) {
        left++;
        right++;
    }
    return *left == *right;
}
