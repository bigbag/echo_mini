#include "gfx/rect.h"

#include <stdint.h>

static int max_of(int first, int second)
{
    return first > second ? first : second;
}

static int64_t min_of(int64_t first, int64_t second)
{
    return first < second ? first : second;
}

bool rect_is_empty(Rect rect)
{
    return rect.width <= 0 || rect.height <= 0;
}

Rect rect_intersection(Rect first, Rect second)
{
    int left = max_of(first.x, second.x);
    int top = max_of(first.y, second.y);
    int64_t right = min_of((int64_t)first.x + first.width, (int64_t)second.x + second.width);
    int64_t bottom = min_of((int64_t)first.y + first.height, (int64_t)second.y + second.height);
    return (Rect){left, top, right > left ? (int)(right - left) : 0,
                  bottom > top ? (int)(bottom - top) : 0};
}
