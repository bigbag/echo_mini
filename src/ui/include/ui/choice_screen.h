#pragma once

#include <stdint.h>

#include "core/i18n.h"
#include "ui/list_view.h"
#include "ui/screen.h"
#include "ui/theme.h"

typedef struct ChoiceConfig {
    const char *title;
    const char *const *options;
    const StringId *option_ids;
    int option_count;
    int (*current)(const void *context);
    void (*choose)(void *context, int index);
    void *context;
    const Theme *theme;
} ChoiceConfig;

typedef struct ChoiceScreen {
    Screen screen;
    ChoiceConfig config;
    ListModel model;
    ListView list;
    uint32_t now_ms;
} ChoiceScreen;

#ifdef __cplusplus
extern "C" {
#endif

Screen *choice_screen_init(ChoiceScreen *choice, ChoiceConfig config);

#ifdef __cplusplus
}
#endif
