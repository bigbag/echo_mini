#include "check.h"

#include "core/hash.h"
#include "engine/card_files.h"
#include "engine/equalizer_store.h"
#include "engine/player.h"
#include "engine/recent_store.h"
#include "engine/settings_store.h"
#include "fake_hal.h"
#include "hal/audio.h"
#include "hal/storage.h"
#include "hal/system.h"
#include <string.h>

enum {
    BRIGHT = 9,
    VERSION_FIELD = 4,
    ORIENTATION_FIELD = 17,
    CHECKSUM_FIELD = 20,
    V8_CHECKSUM_FIELD = 28,
};

static SettingsStore settings;
static EqualizerStore equalizer;

static void without_a_file_the_defaults_are_used(void)
{
    fake_hal_reset();
    settings_store_load(&settings);
    Settings defaults = settings_defaults();
    CHECK_EQUAL(defaults.brightness, settings.settings.brightness);
    CHECK_EQUAL(defaults.volume, settings.settings.volume);
}

static void saved_settings_are_loaded_again(void)
{
    fake_hal_reset();
    settings_store_load(&settings);
    settings.settings.brightness = BRIGHT;
    settings.settings.gain = GAIN_HIGH;
    CHECK(settings_store_save(&settings));
    settings_store_load(&settings);
    CHECK_EQUAL(BRIGHT, settings.settings.brightness);
    CHECK_EQUAL(GAIN_HIGH, settings.settings.gain);
}

static void unchanged_settings_are_not_written_again(void)
{
    fake_hal_reset();
    settings_store_load(&settings);
    CHECK(settings_store_save(&settings));
    int writes = fake_hal_write_count();
    CHECK(settings_store_save(&settings));
    CHECK_EQUAL(writes, fake_hal_write_count());
}

static void a_corrupted_settings_file_falls_back_to_the_defaults(void)
{
    static const uint8_t garbage[SETTINGS_FILE_SIZE] = {'E', 'M', 'S', 'T', 9};
    fake_hal_reset();
    fake_hal_add_file(SETTINGS_STORE_PATH, garbage, sizeof garbage);
    settings_store_load(&settings);
    CHECK_EQUAL(settings_defaults().brightness, settings.settings.brightness);
}

static void a_settings_file_from_before_orientation_loads_in_landscape(void)
{
    Settings older = settings_defaults();
    older.brightness = BRIGHT;
    uint8_t bytes[SETTINGS_FILE_SIZE];
    settings_encode(&older, bytes);
    bytes[VERSION_FIELD] = 4;
    bytes[ORIENTATION_FIELD] = 0;
    uint32_t checksum = hash_update(HASH_START, bytes, CHECKSUM_FIELD);
    for (int index = 0; index < 4; index++) {
        bytes[CHECKSUM_FIELD + index] = (uint8_t)(checksum >> (8 * index));
    }
    fake_hal_reset();
    fake_hal_add_file(SETTINGS_STORE_PATH, bytes, sizeof bytes);
    settings_store_load(&settings);
    CHECK_EQUAL(BRIGHT, settings.settings.brightness);
    CHECK_EQUAL(ORIENTATION_LANDSCAPE, settings.settings.orientation);
}

static void a_32_byte_version_8_settings_file_is_saved_at_the_current_size(void)
{
    Settings older = settings_defaults();
    older.brightness = BRIGHT;
    older.options[OPTION_ACCENT] = 3;
    uint8_t bytes[SETTINGS_FILE_SIZE];
    settings_encode(&older, bytes);
    bytes[VERSION_FIELD] = 8;
    uint32_t checksum = hash_update(HASH_START, bytes, V8_CHECKSUM_FIELD);
    for (int index = 0; index < 4; index++) {
        bytes[V8_CHECKSUM_FIELD + index] = (uint8_t)(checksum >> (8 * index));
    }
    fake_hal_reset();
    fake_hal_add_file(SETTINGS_STORE_PATH, bytes, SETTINGS_V8_FILE_SIZE);
    settings_store_load(&settings);
    CHECK_EQUAL(BRIGHT, settings.settings.brightness);
    CHECK_EQUAL(3, settings.settings.options[OPTION_ACCENT]);
    CHECK_EQUAL(0, settings.settings.options[OPTION_CLOCK]);
    int writes = fake_hal_write_count();
    CHECK(settings_store_save(&settings));
    CHECK_EQUAL(writes + 1, fake_hal_write_count());
    uint32_t size = 0;
    fake_hal_file_bytes(SETTINGS_STORE_PATH, &size);
    CHECK_EQUAL(SETTINGS_FILE_SIZE, size);
}

static void the_orientation_is_loaded_again(void)
{
    fake_hal_reset();
    settings_store_load(&settings);
    settings.settings.orientation = ORIENTATION_PORTRAIT_FLIPPED;
    CHECK(settings_store_save(&settings));
    settings_store_load(&settings);
    CHECK_EQUAL(ORIENTATION_PORTRAIT_FLIPPED, settings.settings.orientation);
}

static void hardware_settings_reach_the_hal(void)
{
    fake_hal_reset();
    Settings chosen = settings_defaults();
    chosen.brightness = BRIGHT;
    chosen.gain = GAIN_HIGH;
    chosen.output = OUTPUT_BALANCED;
    chosen.usb_mode = USB_MODE_DAC;
    chosen.options[OPTION_BLUETOOTH_LEVEL] = BLUETOOTH_LEVEL_LOUDER;
    chosen.options[OPTION_USB_PROMPT] = USB_PROMPT_ON;
    settings_store_apply_hardware(&chosen);
    CHECK_EQUAL(BRIGHT, fake_hal_display_brightness());
    CHECK_EQUAL(HAL_AUDIO_GAIN_HIGH, fake_hal_audio_gain());
    CHECK_EQUAL(HAL_AUDIO_OUTPUT_BALANCED, fake_hal_audio_output());
    CHECK_EQUAL(HAL_AUDIO_BLUETOOTH_LOUDER, fake_hal_audio_bluetooth_level());
    CHECK_EQUAL(HAL_USB_MODE_DAC, fake_hal_usb_mode());
    CHECK(fake_hal_usb_prompt());
    CHECK_EQUAL(SETTINGS_DEFAULT_DAC_VOLUME, fake_hal_dac_volume());
}

static void a_file_preset_is_loaded_and_applied(void)
{
    static const char TEXT[] = "Preamp: -1 dB\n"
                               "Filter 1: ON PK Fc 1000 Hz Gain 2 dB Q 1.5\n";
    EqualizerChoice choice = {.preset = EQUALIZER_PRESET_FILE, .preset_name = "test.txt"};
    uint8_t bytes[EQUALIZER_FILE_SIZE];
    equalizer_file_encode(&choice, bytes);
    fake_hal_reset();
    fake_hal_add_file(EQUALIZER_STORE_PATH, bytes, sizeof bytes);
    fake_hal_add_file("/EQ/test.txt", (const uint8_t *)TEXT, sizeof TEXT - 1);
    equalizer_store_load(&equalizer);
    CHECK(equalizer_store_apply(&equalizer));
    CHECK_EQUAL(EQUALIZER_PRESET_FILE, equalizer.choice.preset);
    CHECK_EQUAL(1, fake_hal_equalizer().band_count);
    CHECK_EQUAL(20, fake_hal_equalizer().bands[0].gain_tenths);
    CHECK_EQUAL(-10, fake_hal_equalizer().preamp_tenths);
}

static void a_missing_file_preset_falls_back_to_off(void)
{
    EqualizerChoice choice = {.preset = EQUALIZER_PRESET_FILE, .preset_name = "missing.txt"};
    uint8_t bytes[EQUALIZER_FILE_SIZE];
    equalizer_file_encode(&choice, bytes);
    fake_hal_reset();
    fake_hal_add_file(EQUALIZER_STORE_PATH, bytes, sizeof bytes);
    equalizer_store_load(&equalizer);
    CHECK(!equalizer_store_apply(&equalizer));
    CHECK_EQUAL(EQUALIZER_PRESET_OFF, equalizer.choice.preset);
    CHECK_EQUAL('\0', equalizer.choice.preset_name[0]);
    CHECK_EQUAL(0, fake_hal_equalizer().band_count);
}

static void preparing_card_files_grows_without_changing_legacy_data(void)
{
    uint8_t recent[4096] = {'E', 'R', 'C', 'T', 1};
    uint8_t resume[44] = {'E', 'M', 'R', 'S', 1};
    recent[2048] = 'E';
    recent[4095] = 0x5a;
    resume[43] = 0xa5;
    fake_hal_reset();
    fake_hal_add_file(RECENT_STORE_PATH, recent, sizeof recent);
    fake_hal_add_file(PLAYER_RESUME_PATH, resume, sizeof resume);
    CardFilesReport report = card_files_prepare(NULL);
    CHECK(!report.card_full);
    HalFile file;
    uint8_t actual[4096];
    CHECK(hal_file_open(&file, RECENT_STORE_PATH));
    CHECK_EQUAL(RECENT_FILE_BYTES, file.size);
    CHECK(hal_file_read(file, 0, actual, sizeof recent));
    CHECK(memcmp(actual, recent, sizeof recent) == 0);
    hal_file_close(&file);
    CHECK(hal_file_open(&file, PLAYER_RESUME_PATH));
    CHECK_EQUAL(CARD_FILE_SMALL_BYTES, file.size);
    CHECK(hal_file_read(file, 0, actual, sizeof resume));
    CHECK(memcmp(actual, resume, sizeof resume) == 0);
    hal_file_close(&file);
}

static void failed_card_growth_keeps_the_original_recent_data(void)
{
    uint8_t recent[4096] = {'E', 'R', 'C', 'T', 1};
    recent[4095] = 0x5a;
    fake_hal_reset();
    fake_hal_add_file(RECENT_STORE_PATH, recent, sizeof recent);
    fake_hal_set_grow_limit(sizeof recent);
    CardFilesReport report = card_files_prepare(NULL);
    CHECK(report.card_full);
    HalFile file;
    uint8_t actual[4096];
    CHECK(hal_file_open(&file, RECENT_STORE_PATH));
    CHECK_EQUAL(sizeof recent, file.size);
    CHECK(hal_file_read(file, 0, actual, sizeof actual));
    CHECK(memcmp(actual, recent, sizeof recent) == 0);
    hal_file_close(&file);
}

int main(void)
{
    static const TestCase cases[] = {
        TEST_CASE(preparing_card_files_grows_without_changing_legacy_data),
        TEST_CASE(failed_card_growth_keeps_the_original_recent_data),
        TEST_CASE(without_a_file_the_defaults_are_used),
        TEST_CASE(saved_settings_are_loaded_again),
        TEST_CASE(unchanged_settings_are_not_written_again),
        TEST_CASE(a_corrupted_settings_file_falls_back_to_the_defaults),
        TEST_CASE(a_settings_file_from_before_orientation_loads_in_landscape),
        TEST_CASE(a_32_byte_version_8_settings_file_is_saved_at_the_current_size),
        TEST_CASE(the_orientation_is_loaded_again),
        TEST_CASE(hardware_settings_reach_the_hal),
        TEST_CASE(a_file_preset_is_loaded_and_applied),
        TEST_CASE(a_missing_file_preset_falls_back_to_off),
    };
    return test_run_all(cases, TEST_CASE_COUNT(cases));
}
