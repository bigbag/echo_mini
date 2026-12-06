#include "check.h"
#include "device/usb_connection.h"

static UsbConnectionState state;

static UsbConnectionAction step(bool plugged, bool host, bool ask, int choice)
{
    return usb_connection_step(&state, plugged, host, ask, choice);
}

static void connect_to_host(void)
{
    state = USB_STATE_UNPLUGGED;
    CHECK_EQUAL(USB_CONNECTION_LISTEN, step(true, false, true, -1));
    CHECK_EQUAL(USB_CONNECTION_PROMPT, step(true, true, true, -1));
}

static void a_charger_never_exports_storage_and_a_late_host_is_detected(void)
{
    state = USB_STATE_UNPLUGGED;
    CHECK_EQUAL(USB_CONNECTION_NONE, step(false, false, true, -1));
    CHECK_EQUAL(USB_CONNECTION_LISTEN, step(true, false, true, -1));
    for (int poll = 0; poll < 100000; poll++) {
        CHECK_EQUAL(USB_CONNECTION_NONE, step(true, false, true, -1));
    }
    CHECK_EQUAL(USB_STATE_LISTENING, state);
    CHECK_EQUAL(USB_CONNECTION_PROMPT, step(true, true, true, -1));
}

static void the_prompt_waits_for_an_explicit_valid_choice(void)
{
    connect_to_host();
    for (int poll = 0; poll < 100000; poll++) {
        CHECK_EQUAL(USB_CONNECTION_NONE, step(true, true, true, -1));
    }
    CHECK_EQUAL(USB_CONNECTION_NONE, step(true, true, true, USB_CHOICE_COUNT));
    CHECK_EQUAL(USB_STATE_ASKING, state);
    CHECK_EQUAL(USB_CONNECTION_RUN_CHOICE, step(true, true, true, USB_CHOICE_STORAGE));
    CHECK_EQUAL(USB_STATE_HANDLED, state);
    CHECK_EQUAL(USB_CONNECTION_NONE, step(true, true, true, USB_CHOICE_STORAGE));
}

static void each_choice_is_consumed_once(void)
{
    for (int choice = 0; choice < USB_CHOICE_COUNT; choice++) {
        connect_to_host();
        CHECK_EQUAL(USB_CONNECTION_RUN_CHOICE, step(true, true, true, choice));
        CHECK_EQUAL(USB_CONNECTION_NONE, step(true, true, true, choice));
    }
}

static void unplugging_wins_over_a_pending_selection(void)
{
    connect_to_host();
    CHECK_EQUAL(USB_CONNECTION_CLOSE_PROMPT, step(false, true, true, USB_CHOICE_STORAGE));
    CHECK_EQUAL(USB_STATE_UNPLUGGED, state);
    CHECK_EQUAL(USB_CONNECTION_NONE, step(false, false, true, -1));
    CHECK_EQUAL(USB_CONNECTION_LISTEN, step(true, false, true, -1));
    CHECK_EQUAL(USB_CONNECTION_STOP_LISTENING, step(false, false, true, -1));
}

static void disabling_the_prompt_runs_the_configured_session(void)
{
    state = USB_STATE_UNPLUGGED;
    CHECK_EQUAL(USB_CONNECTION_LISTEN, step(true, false, false, -1));
    CHECK_EQUAL(USB_CONNECTION_RUN_DEFAULT, step(true, true, false, -1));
    CHECK_EQUAL(USB_CONNECTION_NONE, step(true, true, false, -1));
}

static void charge_only_waits_for_a_new_cable_connection(void)
{
    connect_to_host();
    CHECK_EQUAL(USB_CONNECTION_RUN_CHOICE, step(true, true, true, USB_CHOICE_CHARGE_ONLY));
    CHECK_EQUAL(USB_CONNECTION_NONE, step(true, true, true, -1));
    CHECK_EQUAL(USB_CONNECTION_NONE, step(false, false, true, -1));
    CHECK_EQUAL(USB_CONNECTION_LISTEN, step(true, false, true, -1));
    CHECK_EQUAL(USB_CONNECTION_PROMPT, step(true, true, true, -1));
}

int main(void)
{
    static const TestCase cases[] = {
        TEST_CASE(a_charger_never_exports_storage_and_a_late_host_is_detected),
        TEST_CASE(the_prompt_waits_for_an_explicit_valid_choice),
        TEST_CASE(each_choice_is_consumed_once),
        TEST_CASE(unplugging_wins_over_a_pending_selection),
        TEST_CASE(disabling_the_prompt_runs_the_configured_session),
        TEST_CASE(charge_only_waits_for_a_new_cable_connection),
    };
    return test_run_all(cases, TEST_CASE_COUNT(cases));
}
