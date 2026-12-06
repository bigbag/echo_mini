#include "device/usb_connection.h"

UsbConnectionAction usb_connection_step(UsbConnectionState *state, bool plugged, bool host,
                                        bool ask, int choice)
{
    if (!plugged) {
        UsbConnectionState previous = *state;
        *state = USB_STATE_UNPLUGGED;
        return previous == USB_STATE_LISTENING ? USB_CONNECTION_STOP_LISTENING
               : previous == USB_STATE_ASKING  ? USB_CONNECTION_CLOSE_PROMPT
                                               : USB_CONNECTION_NONE;
    }
    if (*state == USB_STATE_UNPLUGGED) {
        *state = USB_STATE_LISTENING;
        return USB_CONNECTION_LISTEN;
    }
    if (*state == USB_STATE_LISTENING && host) {
        *state = ask ? USB_STATE_ASKING : USB_STATE_HANDLED;
        return ask ? USB_CONNECTION_PROMPT : USB_CONNECTION_RUN_DEFAULT;
    }
    if (*state == USB_STATE_ASKING && choice >= 0 && choice < USB_CHOICE_COUNT) {
        *state = USB_STATE_HANDLED;
        return USB_CONNECTION_RUN_CHOICE;
    }
    return USB_CONNECTION_NONE;
}
