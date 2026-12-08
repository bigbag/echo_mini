#include "image/cover_grid.h"

#include <stddef.h>

enum {
    CELLS = COVER_GRID_SIZE,
    HALF = COVER_GRID_HALF,
    Q8_ONE = 256,
    BYTE_MAX = 255,
    CHROMA_CENTER_Q8 = 128 * Q8_ONE,
    CR_TO_R = 91881,
    CB_TO_G = 22554,
    CR_TO_G = 46802,
    CB_TO_B = 116130,
    COEFFICIENT_SHIFT = 16
};

typedef struct CoverSpan {
    uint32_t first;
    uint32_t count;
    uint16_t weights[CELLS];
} CoverSpan;

static bool init_grid(CoverGrid *grid, uint32_t width, uint32_t height)
{
    if (width == 0 || height == 0 || width > COVER_GRID_LIMIT || height > COVER_GRID_LIMIT) {
        return false;
    }
    grid->span = width < height ? width : height;
    grid->start_x = (width - grid->span) / 2;
    grid->start_y = (height - grid->span) / 2;
    grid->failed = false;
    if (grid->samples != NULL) {
        uint32_t count = COVER_GRID_CELLS * (grid->direct ? 1 : COVER_GRID_CHANNELS);
        int16_t *samples = grid->samples;
        for (uint32_t index = 0; index < count; index++) {
            samples[index] = 0;
        }
        return true;
    }
    for (uint32_t channel = 0; channel < COVER_GRID_CHANNELS; channel++) {
        grid->sample_width[channel] = 1;
        grid->sample_height[channel] = 1;
        for (uint32_t cell = 0; cell < COVER_GRID_CELLS; cell++) {
            grid->accum->sums[channel][cell] = 0;
        }
    }
    return true;
}

bool cover_grid_init(CoverGrid *grid, uint32_t width, uint32_t height)
{
    grid->samples = NULL;
    return init_grid(grid, width, height);
}

bool cover_grid_init_samples(CoverGrid *grid, uint32_t width, uint32_t height, void *samples,
                             bool direct)
{
    grid->samples = samples;
    grid->direct = direct;
    return init_grid(grid, width, height);
}

void cover_grid_set_sampling(CoverGrid *grid, uint32_t channel, uint32_t width, uint32_t height)
{
    grid->sample_width[channel] = width;
    grid->sample_height[channel] = height;
}

static void axis_span(uint32_t start, uint32_t span, uint32_t position, uint32_t length,
                      CoverSpan *out)
{
    uint32_t window_low = start * CELLS;
    uint32_t window_high = window_low + span * CELLS;
    uint32_t low = position * CELLS;
    uint32_t high = (position + length) * CELLS;
    low = low > window_low ? low : window_low;
    high = high < window_high ? high : window_high;
    out->count = 0;
    if (low >= high) {
        return;
    }
    out->first = (low - window_low) / span;
    uint32_t last = (high - window_low - 1) / span;
    for (uint32_t cell = out->first; cell <= last; cell++) {
        uint32_t cell_low = window_low + cell * span;
        uint32_t cell_high = cell_low + span;
        uint32_t from = low > cell_low ? low : cell_low;
        uint32_t to = high < cell_high ? high : cell_high;
        out->weights[out->count++] = (uint16_t)((to - from) * COVER_GRID_WEIGHT_ONE / span);
    }
}

bool cover_grid_touches(const CoverGrid *grid, CoverRect rect)
{
    uint32_t end_x = grid->start_x + grid->span;
    uint32_t end_y = grid->start_y + grid->span;
    return rect.x < end_x && rect.x + rect.width > grid->start_x && rect.y < end_y &&
           rect.y + rect.height > grid->start_y;
}

static void add_spans(CoverGrid *grid, uint32_t channel, const CoverSpan *x, const CoverSpan *y,
                      int32_t value)
{
    for (uint32_t row = 0; row < y->count; row++) {
        int32_t *sums = grid->accum->sums[channel] + (y->first + row) * CELLS + x->first;
        int32_t row_value = value * (int32_t)y->weights[row];
        for (uint32_t column = 0; column < x->count; column++) {
            int32_t product = row_value * (int32_t)x->weights[column];
            sums[column] = (int32_t)((uint32_t)sums[column] + (uint32_t)product);
        }
    }
}

static uint32_t first_sample(uint32_t start, uint32_t span, uint32_t position)
{
    if (position <= start) {
        return 0;
    }
    uint32_t distance = position - start;
    if (distance >= span) {
        return CELLS;
    }
    int32_t numerator = (int32_t)(2 * distance * CELLS) - (int32_t)span;
    if (numerator <= 0) {
        return 0;
    }
    return ((uint32_t)numerator + 2 * span - 1) / (2 * span);
}

static void sample_add(CoverGrid *grid, uint32_t channel, CoverRect rect, int32_t value)
{
    uint32_t x0 = first_sample(grid->start_x, grid->span, rect.x);
    uint32_t x1 = first_sample(grid->start_x, grid->span, rect.x + rect.width);
    uint32_t y0 = first_sample(grid->start_y, grid->span, rect.y);
    uint32_t y1 = first_sample(grid->start_y, grid->span, rect.y + rect.height);
    for (uint32_t y = y0; y < y1; y++) {
        for (uint32_t x = x0; x < x1; x++) {
            int16_t *sample =
                (int16_t *)grid->samples + (y * CELLS + x) * COVER_GRID_CHANNELS + channel;
            int32_t sum = *sample + value;
            if (sum < INT16_MIN || sum > INT16_MAX) {
                grid->failed = true;
                return;
            }
            *sample = (int16_t)sum;
        }
    }
}

void cover_grid_add(CoverGrid *grid, uint32_t channel, CoverRect rect, int32_t value)
{
    if (grid->samples != NULL) {
        sample_add(grid, channel, rect, value);
        return;
    }
    CoverSpan x;
    CoverSpan y;
    axis_span(grid->start_y, grid->span, rect.y, rect.height, &y);
    if (y.count == 0) {
        return;
    }
    axis_span(grid->start_x, grid->span, rect.x, rect.width, &x);
    add_spans(grid, channel, &x, &y, value);
}

void cover_grid_add_color(CoverGrid *grid, CoverRect rect, const int32_t *values, uint32_t channels)
{
    CoverSpan x;
    CoverSpan y;
    axis_span(grid->start_y, grid->span, rect.y, rect.height, &y);
    if (y.count == 0) {
        return;
    }
    axis_span(grid->start_x, grid->span, rect.x, rect.width, &x);
    for (uint32_t channel = 0; channel < channels; channel++) {
        add_spans(grid, channel, &x, &y, values[channel]);
    }
}

void cover_grid_row_start(CoverGrid *grid)
{
    if (grid->samples != NULL) {
        for (uint32_t cell = 0; cell < CELLS; cell++) {
            grid->row[0][cell] = -1;
        }
        return;
    }
    for (uint32_t channel = 0; channel < COVER_GRID_CHANNELS; channel++) {
        for (uint32_t cell = 0; cell < CELLS; cell++) {
            grid->row[channel][cell] = 0;
        }
    }
}

static void row_add(CoverGrid *grid, uint32_t cell, uint32_t weight, const int32_t *values,
                    uint32_t channels)
{
    for (uint32_t channel = 0; channel < channels; channel++) {
        grid->row[channel][cell] += values[channel] * (int32_t)weight;
    }
}

static void row_add_span(CoverGrid *grid, const CoverSpan *span, const int32_t *values,
                         uint32_t channels)
{
    for (uint32_t cell = 0; cell < span->count; cell++) {
        row_add(grid, span->first + cell, span->weights[cell], values, channels);
    }
}

void cover_grid_row_pixel(CoverGrid *grid, uint32_t x, const int32_t *values, uint32_t channels)
{
    if (grid->samples != NULL) {
        uint32_t first = first_sample(grid->start_x, grid->span, x);
        uint32_t last = first_sample(grid->start_x, grid->span, x + 1);
        for (uint32_t cell = first; cell < last; cell++) {
            for (uint32_t channel = 0; channel < channels; channel++) {
                grid->row[channel][cell] = values[channel];
            }
        }
        return;
    }
    uint32_t span = grid->span;
    if (span < CELLS) {
        CoverSpan cells;
        axis_span(grid->start_x, span, x, 1, &cells);
        row_add_span(grid, &cells, values, channels);
        return;
    }
    uint32_t low = (x - grid->start_x) * CELLS;
    uint32_t cell = low / span;
    uint32_t boundary = (cell + 1) * span;
    uint32_t high = low + CELLS;
    if (high <= boundary) {
        row_add(grid, cell, CELLS * COVER_GRID_WEIGHT_ONE / span, values, channels);
        return;
    }
    row_add(grid, cell, (boundary - low) * COVER_GRID_WEIGHT_ONE / span, values, channels);
    row_add(grid, cell + 1, (high - boundary) * COVER_GRID_WEIGHT_ONE / span, values, channels);
}

void cover_grid_row_finish(CoverGrid *grid, uint32_t y, uint32_t channels)
{
    if (grid->samples != NULL) {
        uint32_t first = first_sample(grid->start_y, grid->span, y);
        uint32_t last = first_sample(grid->start_y, grid->span, y + 1);
        for (uint32_t row = first; row < last; row++) {
            for (uint32_t cell = 0; cell < CELLS; cell++) {
                if (grid->row[0][cell] < 0) {
                    continue;
                }
                uint32_t red = (uint32_t)grid->row[0][cell];
                uint32_t green = channels == 1 ? red : (uint32_t)grid->row[1][cell];
                uint32_t blue = channels == 1 ? red : (uint32_t)grid->row[2][cell];
                uint16_t *pixels = grid->samples;
                pixels[row * CELLS + cell] =
                    (uint16_t)((red >> 3) << 11 | (green >> 2) << 5 | (blue >> 3));
            }
        }
        return;
    }
    CoverSpan rows;
    axis_span(grid->start_y, grid->span, y, 1, &rows);
    for (uint32_t row = 0; row < rows.count; row++) {
        for (uint32_t channel = 0; channel < channels; channel++) {
            int32_t *sums = grid->accum->sums[channel] + (rows.first + row) * CELLS;
            const int32_t *values = grid->row[channel];
            for (uint32_t cell = 0; cell < CELLS; cell++) {
                int32_t product = values[cell] * (int32_t)rows.weights[row];
                sums[cell] = (int32_t)((uint32_t)sums[cell] + (uint32_t)product);
            }
        }
    }
}

static void axis_totals(uint32_t start, uint32_t span, uint32_t sample, uint32_t *totals)
{
    CoverSpan cells;
    for (uint32_t cell = 0; cell < CELLS; cell++) {
        totals[cell] = 0;
    }
    for (uint32_t index = start / sample; index * sample < start + span; index++) {
        axis_span(start, span, index * sample, sample, &cells);
        for (uint32_t cell = 0; cell < cells.count; cell++) {
            totals[cells.first + cell] += cells.weights[cell];
        }
    }
}

static int32_t mean_q8(int64_t sum, uint64_t weight)
{
    if (weight == 0) {
        return 0;
    }
    int64_t scaled = sum * Q8_ONE;
    int64_t half = (int64_t)(weight / 2);
    return (int32_t)(scaled >= 0 ? (scaled + half) / (int64_t)weight
                                 : -((-scaled + half) / (int64_t)weight));
}

static uint8_t to_byte(int32_t q8)
{
    int32_t value = (q8 + Q8_ONE / 2) / Q8_ONE;
    if (q8 < 0) {
        return 0;
    }
    return (uint8_t)(value > BYTE_MAX ? BYTE_MAX : value);
}

static int32_t scaled(int32_t value, int32_t coefficient)
{
    int64_t product = (int64_t)value * coefficient;
    return (int32_t)(product / (1 << COEFFICIENT_SHIFT));
}

static uint16_t rgb565(uint8_t red, uint8_t green, uint8_t blue)
{
    return (uint16_t)((red >> 3) << 11 | (green >> 2) << 5 | (blue >> 3));
}

static uint16_t pixel(CoverColor color, const int32_t *q8)
{
    if (color == COVER_COLOR_GRAY) {
        uint8_t gray = to_byte(q8[0]);
        return rgb565(gray, gray, gray);
    }
    if (color == COVER_COLOR_RGB) {
        return rgb565(to_byte(q8[0]), to_byte(q8[1]), to_byte(q8[2]));
    }
    int32_t cb = q8[1] - CHROMA_CENTER_Q8;
    int32_t cr = q8[2] - CHROMA_CENTER_Q8;
    int32_t red = q8[0] + scaled(cr, CR_TO_R);
    int32_t green = q8[0] - scaled(cb, CB_TO_G) - scaled(cr, CR_TO_G);
    int32_t blue = q8[0] + scaled(cb, CB_TO_B);
    return rgb565(to_byte(red), to_byte(green), to_byte(blue));
}

static uint32_t used_channels(CoverColor color)
{
    return color == COVER_COLOR_GRAY ? 1 : COVER_GRID_CHANNELS;
}

static void render_full(const CoverGrid *grid, CoverColor color, uint16_t *full)
{
    int32_t q8[COVER_GRID_CHANNELS] = {0, 0, 0};
    for (uint32_t cell = 0; cell < COVER_GRID_CELLS; cell++) {
        for (uint32_t channel = 0; channel < used_channels(color); channel++) {
            uint64_t weight = (uint64_t)grid->accum->totals_x[channel][cell % CELLS] *
                              grid->accum->totals_y[channel][cell / CELLS];
            q8[channel] = mean_q8(grid->accum->sums[channel][cell], weight);
        }
        full[cell] = pixel(color, q8);
    }
}

static int64_t half_sum(const int32_t *sums, uint32_t x, uint32_t y)
{
    uint32_t cell = 2 * y * CELLS + 2 * x;
    return (int64_t)sums[cell] + sums[cell + 1] + sums[cell + CELLS] + sums[cell + CELLS + 1];
}

static uint64_t half_weight(const CoverGrid *grid, uint32_t channel, uint32_t x, uint32_t y)
{
    const uint32_t *across = grid->accum->totals_x[channel];
    const uint32_t *down = grid->accum->totals_y[channel];
    return (uint64_t)(across[2 * x] + across[2 * x + 1]) * (down[2 * y] + down[2 * y + 1]);
}

static void render_half(const CoverGrid *grid, CoverColor color, uint16_t *half)
{
    int32_t q8[COVER_GRID_CHANNELS] = {0, 0, 0};
    for (uint32_t y = 0; y < HALF; y++) {
        for (uint32_t x = 0; x < HALF; x++) {
            for (uint32_t channel = 0; channel < used_channels(color); channel++) {
                q8[channel] = mean_q8(half_sum(grid->accum->sums[channel], x, y),
                                      half_weight(grid, channel, x, y));
            }
            half[y * HALF + x] = pixel(color, q8);
        }
    }
}

void cover_grid_render(CoverGrid *grid, CoverColor color, uint16_t *full, uint16_t *half)
{
    if (grid->samples != NULL) {
        if (!grid->direct) {
            const int16_t *samples = grid->samples;
            for (uint32_t cell = 0; cell < COVER_GRID_CELLS; cell++) {
                int32_t q8[COVER_GRID_CHANNELS];
                for (uint32_t channel = 0; channel < COVER_GRID_CHANNELS; channel++) {
                    q8[channel] = (int32_t)samples[cell * COVER_GRID_CHANNELS + channel] * 256;
                }
                full[cell] = pixel(color, q8);
            }
        }
        return;
    }
    for (uint32_t channel = 0; channel < used_channels(color); channel++) {
        axis_totals(grid->start_x, grid->span, grid->sample_width[channel],
                    grid->accum->totals_x[channel]);
        axis_totals(grid->start_y, grid->span, grid->sample_height[channel],
                    grid->accum->totals_y[channel]);
    }
    render_full(grid, color, full);
    render_half(grid, color, half);
}
