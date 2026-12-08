#include <stdint.h>
#include <string.h>

void *memchr(const void *memory, int value, size_t count)
{
    const unsigned char *bytes = memory;
    for (size_t index = 0; index < count; index++) {
        if (bytes[index] == (unsigned char)value) {
            return (void *)(uintptr_t)(bytes + index);
        }
    }
    return NULL;
}

size_t strlen(const char *text)
{
    size_t length = 0;
    while (text[length] != '\0') {
        length++;
    }
    return length;
}

int strcmp(const char *left, const char *right)
{
    while (*left != '\0' && *left == *right) {
        left++;
        right++;
    }
    return (unsigned char)*left - (unsigned char)*right;
}

int strncmp(const char *left, const char *right, size_t count)
{
    for (size_t index = 0; index < count; index++) {
        unsigned char first = (unsigned char)left[index];
        unsigned char second = (unsigned char)right[index];
        if (first != second || first == 0) {
            return first - second;
        }
    }
    return 0;
}

char *strrchr(const char *text, int value)
{
    const char *found = NULL;
    do {
        if ((unsigned char)*text == (unsigned char)value) {
            found = text;
        }
    } while (*text++ != '\0');
    return (char *)(uintptr_t)found;
}

char *strcpy(char *restrict target, const char *restrict source)
{
    char *start = target;
    do {
        *target++ = *source;
    } while (*source++ != '\0');
    return start;
}
