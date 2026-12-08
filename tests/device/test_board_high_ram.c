#include <setjmp.h>
#include <string.h>

#include "../../src/platform/device/board/high_ram.c"
#include "check.h"

enum {
    TEXT_BASE = I18N_HEADER_BYTES + 2 * STRING_COUNT,
    PACK_BYTES = TEXT_BASE + sizeof "Recovered"
};

static uint8_t saved_pack[PACK_BYTES];
static uint8_t language_ram[PACK_BYTES];
static HalHighRamTest probe_result;
static bool resident_ready;
static bool pack_readable;
static bool pack_valid;
static bool returned;
static jmp_buf stopped;

void board_np_faces_forget(void)
{
}

void board_theme_assets_forget(void)
{
}

void board_audio_shut_down(void)
{
}

HalHighRamTest board_high_ram_probe(void)
{
    memset(language_ram, 0, sizeof language_ram);
    memcpy(language_ram + TEXT_BASE, "Wiped", sizeof "Wiped");
    CHECK(strcmp("On", i18n_text(STR_ON)) == 0);
    return probe_result;
}

bool board_glyphs_start(void)
{
    return resident_ready;
}

bool hal_language_pack(const uint8_t **pack, uint32_t *size)
{
    if (!pack_readable) {
        return false;
    }
    memcpy(language_ram, saved_pack, sizeof language_ram);
    if (!pack_valid) {
        language_ram[I18N_HEADER_BYTES + 2 * STR_ON] = 0xFF;
        language_ram[I18N_HEADER_BYTES + 2 * STR_ON + 1] = 0xFF;
    }
    *pack = language_ram;
    *size = sizeof language_ram;
    return true;
}

_Noreturn void board_fail_stop(void)
{
    longjmp(stopped, 1);
}

static void prepare_recovery(void)
{
    static const uint8_t header[I18N_HEADER_BYTES] = {'E',
                                                      'L',
                                                      'N',
                                                      'G',
                                                      1,
                                                      0,
                                                      STRING_COUNT & 0xFF,
                                                      STRING_COUNT >> 8,
                                                      PACK_BYTES & 0xFF,
                                                      PACK_BYTES >> 8,
                                                      0,
                                                      0};
    memset(saved_pack, 0, sizeof saved_pack);
    memcpy(saved_pack, header, sizeof header);
    memcpy(saved_pack + TEXT_BASE, "Recovered", sizeof "Recovered");
    memcpy(language_ram, saved_pack, sizeof language_ram);
    memcpy(language_ram + TEXT_BASE, "Previous", sizeof "Previous");
    CHECK(i18n_attach(language_ram, sizeof language_ram));
    CHECK(strcmp("Previous", i18n_text(STR_ON)) == 0);
    resident_ready = true;
    pack_readable = true;
    pack_valid = true;
    probe_result = (HalHighRamTest){.status = HAL_HIGH_RAM_OK, .size = 151552, .call_result = 22};
}

static void every_probe_outcome_restores_language_lookup(void)
{
    static const HalHighRamTest outcomes[] = {
        {.status = HAL_HIGH_RAM_OK, .size = 151552, .call_result = 22},
        {.status = HAL_HIGH_RAM_BAD_MEMORY, .bad_address = 0x0308F000},
        {.status = HAL_HIGH_RAM_BAD_CALL, .size = 151552, .call_result = 99},
    };
    for (size_t index = 0; index < sizeof outcomes / sizeof outcomes[0]; index++) {
        prepare_recovery();
        probe_result = outcomes[index];
        HalHighRamTest result = hal_system_high_ram_test();
        CHECK_EQUAL(outcomes[index].status, result.status);
        CHECK_EQUAL(outcomes[index].size, result.size);
        CHECK_EQUAL(outcomes[index].bad_address, result.bad_address);
        CHECK_EQUAL(outcomes[index].call_result, result.call_result);
        CHECK(strcmp("Recovered", i18n_text(STR_ON)) == 0);
        i18n_detach();
    }
}

static void expect_stopped(void)
{
    returned = false;
    if (setjmp(stopped) == 0) {
        (void)hal_system_high_ram_test();
        returned = true;
    }
    CHECK(!returned);
    CHECK(strcmp("On", i18n_text(STR_ON)) == 0);
    i18n_detach();
}

static void resident_reload_failure_cannot_return_to_ui(void)
{
    prepare_recovery();
    resident_ready = false;
    expect_stopped();
}

static void language_read_failure_cannot_return_to_ui(void)
{
    prepare_recovery();
    pack_readable = false;
    expect_stopped();
}

static void invalid_language_offsets_cannot_return_to_ui(void)
{
    prepare_recovery();
    pack_valid = false;
    expect_stopped();
}

int main(void)
{
    static const TestCase cases[] = {
        TEST_CASE(every_probe_outcome_restores_language_lookup),
        TEST_CASE(resident_reload_failure_cannot_return_to_ui),
        TEST_CASE(language_read_failure_cannot_return_to_ui),
        TEST_CASE(invalid_language_offsets_cannot_return_to_ui),
    };
    return test_run_all(cases, TEST_CASE_COUNT(cases));
}
