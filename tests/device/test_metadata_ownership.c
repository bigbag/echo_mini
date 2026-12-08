#include "../../src/platform/device/board/metadata_ownership.c"
#include "check.h"

static bool load_ok;
static unsigned loads;

bool board_overlay_load(const BoardOverlay *overlay)
{
    CHECK_EQUAL(METADATA_IMAGE_OFFSET, overlay->image_offset);
    loads++;
    return load_ok;
}

static void a_nested_lease_keeps_metadata_until_every_borrower_releases(void)
{
    load_ok = true;
    loads = 0;
    CHECK(hal_system_metadata_acquire());
    CHECK(hal_system_metadata_acquire());
    CHECK_EQUAL(1u, loads);
    CHECK_EQUAL(-1, board_metadata_forget());
    hal_system_metadata_release();
    CHECK_EQUAL(-1, board_metadata_forget());
    hal_system_metadata_release();
    CHECK_EQUAL(1, board_metadata_forget());
    CHECK_EQUAL(1, board_metadata_forget());
    CHECK(board_metadata_recovery_begin());
    CHECK(!hal_system_metadata_acquire());
    board_metadata_recovery_end(false);
    CHECK_EQUAL(1, board_metadata_forget());
    CHECK(board_metadata_recovery_begin());
    board_metadata_recovery_end(true);
    CHECK_EQUAL(0, board_metadata_forget());
    CHECK(hal_system_metadata_acquire());
    CHECK_EQUAL(2u, loads);
    hal_system_metadata_release();
    CHECK_EQUAL(1, board_metadata_forget());
    CHECK(board_metadata_recovery_begin());
    board_metadata_recovery_end(true);
}

static void failed_load_still_requires_glyph_recovery(void)
{
    load_ok = false;
    CHECK(!hal_system_metadata_acquire());
    CHECK_EQUAL(1, board_metadata_forget());
    CHECK_EQUAL(1, board_metadata_forget());
    CHECK(board_metadata_recovery_begin());
    board_metadata_recovery_end(true);
    CHECK_EQUAL(0, board_metadata_forget());
}

int main(void)
{
    static const TestCase cases[] = {
        TEST_CASE(a_nested_lease_keeps_metadata_until_every_borrower_releases),
        TEST_CASE(failed_load_still_requires_glyph_recovery),
    };
    return test_run_all(cases, TEST_CASE_COUNT(cases));
}
