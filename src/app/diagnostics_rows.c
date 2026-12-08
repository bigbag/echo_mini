#include "diagnostics_rows.h"

#include <stddef.h>

#include "app/update_record.h"
#include "diagnostics_values.h"
#include "hal/audio.h"
#include "hal/display.h"
#include "hal/power.h"
#include "hal/system.h"
#include "hal/time.h"

const char *diagnostics_row_firmware(const void *context)
{
    (void)context;
    return hal_system_version();
}

static char detail_text[DIAGNOSTICS_VALUE_CAPACITY];

const char *diagnostics_row_battery(const void *context)
{
    (void)context;
    diagnostics_battery_text(hal_power_battery(), detail_text, sizeof detail_text);
    return detail_text;
}

const char *diagnostics_row_jack_single_ended(const void *context)
{
    (void)context;
    diagnostics_jack_pin_text(hal_audio_jack_pins().single_ended, detail_text, sizeof detail_text);
    return detail_text;
}

const char *diagnostics_row_jack_balanced(const void *context)
{
    (void)context;
    diagnostics_jack_pin_text(hal_audio_jack_pins().balanced, detail_text, sizeof detail_text);
    return detail_text;
}

const char *diagnostics_row_start(const void *context)
{
    (void)context;
    diagnostics_start_text(hal_system_start_info(), detail_text, sizeof detail_text);
    return detail_text;
}

const char *diagnostics_row_last_step(const void *context)
{
    (void)context;
    diagnostics_last_step_text(hal_system_start_info(), detail_text, sizeof detail_text);
    return detail_text;
}

const char *diagnostics_row_last_battery(const void *context)
{
    (void)context;
    diagnostics_last_battery_text(hal_system_start_info(), detail_text, sizeof detail_text);
    return detail_text;
}

const char *diagnostics_row_usb_last(const void *context)
{
    (void)context;
    diagnostics_usb_last_text(hal_system_usb_last(), detail_text, sizeof detail_text);
    return detail_text;
}

const char *diagnostics_row_usb_errors(const void *context)
{
    (void)context;
    diagnostics_usb_errors_text(hal_system_usb_last(), detail_text, sizeof detail_text);
    return detail_text;
}

const char *diagnostics_row_panel(const void *context)
{
    (void)context;
    diagnostics_panel_text(hal_display_panel_id(), detail_text, sizeof detail_text);
    return detail_text;
}

static HalTime clock_time;
static bool clock_read;

ScreenAction diagnostics_row_clock_read(void *context)
{
    (void)context;
    hal_time_read(&clock_time);
    clock_read = true;
    return screen_action_none();
}

const char *diagnostics_row_clock(const void *context)
{
    (void)context;
    if (!clock_read) {
        diagnostics_row_clock_read(NULL);
    }
    diagnostics_time_text(clock_time, detail_text, sizeof detail_text);
    return detail_text;
}

const char *diagnostics_row_last_update(const void *context)
{
    (void)context;
    HalUpdateRecord update;
    if (!update_record_read(&update)) {
        update = hal_system_start_info().last_update;
    }
    diagnostics_update_text(update, detail_text, sizeof detail_text);
    return detail_text;
}

const char *diagnostics_row_last_stack(const void *context)
{
    (void)context;
    diagnostics_last_stack_text(hal_system_start_info(), detail_text, sizeof detail_text);
    return detail_text;
}

const char *diagnostics_row_stack(const void *context)
{
    (void)context;
    diagnostics_stack_text(hal_system_stack_usage(), hal_system_start_info(), detail_text,
                           sizeof detail_text);
    return detail_text;
}

const char *diagnostics_row_power(const void *context)
{
    (void)context;
    diagnostics_power_text(hal_system_power_info(), detail_text, sizeof detail_text);
    return detail_text;
}

ScreenAction diagnostics_row_savings_next(void *context)
{
    (void)context;
    hal_system_set_power_savings(diagnostics_next_savings(hal_system_power_savings()));
    return screen_action_none();
}

const char *diagnostics_row_savings(const void *context)
{
    (void)context;
    diagnostics_savings_text(hal_system_power_savings(), detail_text, sizeof detail_text);
    return detail_text;
}
