#include <stdint.h>

#include "../../src/platform/device/board/glyphs.c"
#include "check.h"

static bool resident_ready;
static bool glyphs_ready;

bool board_resident_load(void)
{
    return resident_ready;
}

bool emmc_start(EmmcInfo *info)
{
    *info = (EmmcInfo){.sector_count = 65536, .layout = {.slot_1 = 32}};
    return true;
}

bool emmc_read(void *context, uint32_t lba, uint32_t count, void *buffer)
{
    (void)context;
    if (!glyphs_ready || lba != 5664 || count != 1) {
        return false;
    }
    __builtin_memset(buffer, 0, 512);
    uint32_t *words = buffer;
    words[0] = 0x54504745;
    words[1] = 1;
    words[2] = 4096;
    words[3] = 64;
    return true;
}

bool hal_system_restart_pending(void)
{
    return false;
}

static void required_resident_failure_is_reported(void)
{
    resident_ready = false;
    glyphs_ready = true;
    CHECK(!board_glyphs_start());
    uint32_t offset;
    uint32_t size;
    CHECK(!board_glyphs_entry(0, &offset, &size));
}

static void valid_resident_load_publishes_bounded_glyph_entries(void)
{
    resident_ready = true;
    glyphs_ready = true;
    CHECK(board_glyphs_start());
    uint32_t offset;
    uint32_t size;
    CHECK(board_glyphs_entry(0, &offset, &size));
    CHECK_EQUAL(4096u, offset);
    CHECK_EQUAL(64u, size);
    CHECK(!board_glyphs_entry(1, &offset, &size));
}

static void missing_optional_glyphs_do_not_fail_resident_start(void)
{
    resident_ready = true;
    glyphs_ready = false;
    CHECK(board_glyphs_start());
    uint32_t offset;
    uint32_t size;
    CHECK(!board_glyphs_entry(0, &offset, &size));
}

static void failed_reload_invalidates_cached_entries(void)
{
    resident_ready = true;
    glyphs_ready = true;
    CHECK(board_glyphs_start());
    uint32_t offset;
    uint32_t size;
    CHECK(board_glyphs_entry(0, &offset, &size));
    resident_ready = false;
    CHECK(!board_glyphs_start());
    CHECK(!board_glyphs_entry(0, &offset, &size));
}

int main(void)
{
    static const TestCase cases[] = {
        TEST_CASE(required_resident_failure_is_reported),
        TEST_CASE(valid_resident_load_publishes_bounded_glyph_entries),
        TEST_CASE(missing_optional_glyphs_do_not_fail_resident_start),
        TEST_CASE(failed_reload_invalidates_cached_entries),
    };
    return test_run_all(cases, TEST_CASE_COUNT(cases));
}
