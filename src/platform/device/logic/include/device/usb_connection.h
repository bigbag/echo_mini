#pragma once

#include <stdbool.h>

typedef enum UsbConnectionState {
    USB_STATE_UNPLUGGED,
    USB_STATE_LISTENING,
    USB_STATE_ASKING,
    USB_STATE_HANDLED
} UsbConnectionState;

enum {
    USB_CHOICE_STORAGE,
    USB_CHOICE_DAC,
    USB_CHOICE_CHARGE_ONLY,
    USB_CHOICE_COUNT
};

typedef enum UsbConnectionAction {
    USB_CONNECTION_NONE,
    USB_CONNECTION_LISTEN,
    USB_CONNECTION_PROMPT,
    USB_CONNECTION_RUN_DEFAULT,
    USB_CONNECTION_RUN_CHOICE,
    USB_CONNECTION_STOP_LISTENING,
    USB_CONNECTION_CLOSE_PROMPT
} UsbConnectionAction;

UsbConnectionAction usb_connection_step(UsbConnectionState *state, bool plugged, bool host,
                                        bool ask, int choice);
