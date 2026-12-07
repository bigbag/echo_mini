#pragma once

#include "engine/player.h"
#include "ui/theme.h"

#ifdef __cplusplus
extern "C" {
#endif

PlayerStatus app_player_status(void);
const char *app_toast_text(void);
const char *app_now_playing_lyric(void);
bool app_now_playing_shows_lyrics_page(void);
const char *app_diagnostics_value(int index);
void app_forget_clock(void);
void app_now_playing_layout(ThemeLayout *out);

int app_home_selection(void);
int app_settings_selection(void);

#ifdef __cplusplus
}
#endif
