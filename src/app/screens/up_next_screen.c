#include "up_next_screen.h"

#include <stdbool.h>

#include "core/format.h"
#include "core/i18n.h"
#include "core/string_builder.h"
#include "ui/backdrop.h"
#include "ui/header.h"
#include "ui/label.h"
#include "ui/list_navigation.h"

enum {
    DETAIL_MAX_WIDTH = 110,
    CHAPTER_NUMBER_CAPACITY = 8
};

static int min_of(int first, int second)
{
    return first < second ? first : second;
}

static void count_rows(UpNextScreen *up_next)
{
    const Player *player = up_next->config.player;
    PlayerStatus status = player_status(player);
    up_next->chapters = player->has_track && player->chapters.count > 0;
    up_next->chapter_track = status.track;
    up_next->queue_position = player->queue.cursor.position;
    up_next->queue_count = player->queue.count;
    up_next->queue_seed = player->queue.seed;
    up_next->repeat = player->repeat;
    up_next->shuffle = player->shuffle;
    up_next->state = player->state;
    if (up_next->chapters) {
        up_next->count = player->chapters.count;
    } else if (!player->has_track || player->queue.count == 0) {
        up_next->count = 0;
    } else {
        up_next->count = player->repeat == REPEAT_ALL
                             ? player->queue.count
                             : player->queue.count - player->queue.cursor.position;
    }
    up_next->rows_first = -1;
}

static bool chapters_changed(const UpNextScreen *up_next)
{
    const Player *player = up_next->config.player;
    PlayerStatus status = player_status(player);
    bool chapters = player->has_track && player->chapters.count > 0;
    return chapters != up_next->chapters || status.track != up_next->chapter_track ||
           (chapters && player->chapters.count != up_next->count) ||
           player->queue.cursor.position != up_next->queue_position ||
           player->queue.count != up_next->queue_count ||
           player->queue.seed != up_next->queue_seed || player->repeat != up_next->repeat ||
           player->shuffle != up_next->shuffle || player->state != up_next->state;
}

static PlayQueueCursor cursor_at(const UpNextScreen *up_next, int index)
{
    const PlayQueue *queue = &up_next->config.player->queue;
    return (PlayQueueCursor){.position =
                                 (uint16_t)((queue->cursor.position + index) % queue->count)};
}

static const char *state_text(const Player *player)
{
    return i18n_text(player->state == PLAYER_PLAYING ? STR_BT_PLAYING : STR_MENU_PAUSED);
}

static bool lyrics_ready(const UpNextScreen *up_next)
{
    return up_next->config.now_playing != NULL &&
           now_playing_has_lyrics(up_next->config.now_playing);
}

static void load_chapter_row(UpNextScreen *up_next, int row, int index)
{
    const Player *player = up_next->config.player;
    char number[CHAPTER_NUMBER_CAPACITY];
    char total[CHAPTER_NUMBER_CAPACITY];
    StringBuilder number_digits = string_builder_make(number, sizeof number);
    StringBuilder total_digits = string_builder_make(total, sizeof total);
    string_builder_append_unsigned(&number_digits, (uint32_t)index + 1u);
    string_builder_append_unsigned(&total_digits, player->chapters.count);
    const char *arguments[] = {number, total};
    StringBuilder builder = string_builder_make(up_next->labels[row], UP_NEXT_LABEL_CAPACITY);
    i18n_format(&builder, STR_MENU_CHAPTER_PROGRESS, arguments, 2);
    format_duration(mp4_chapter_start_ms(&player->chapters, (uint16_t)index), up_next->details[row],
                    UP_NEXT_DETAIL_CAPACITY);
}

static void load_row(UpNextScreen *up_next, int row, int index)
{
    if (up_next->chapters) {
        load_chapter_row(up_next, row, index);
        return;
    }
    char *label = up_next->labels[row];
    char *detail = up_next->details[row];
    label[0] = '\0';
    detail[0] = '\0';
    const Player *player = up_next->config.player;
    FileTrack track;
    const FileTrack *file = index == 0 ? play_queue_current(&player->queue) : &track;
    if (file == NULL ||
        (index != 0 && !play_queue_track_at(&player->queue, cursor_at(up_next, index), &track))) {
        return;
    }
    StringBuilder title = string_builder_make(label, UP_NEXT_LABEL_CAPACITY);
    string_builder_append(&title, file->title);
    StringBuilder text = string_builder_make(detail, UP_NEXT_DETAIL_CAPACITY);
    string_builder_append(
        &text, index == 0
                   ? (lyrics_ready(up_next) ? i18n_text(STR_SETTINGS_LYRICS) : state_text(player))
                   : file->artist);
}

static void refresh_rows(UpNextScreen *up_next)
{
    int top = list_view_top(&up_next->list);
    int count = min_of(min_of(list_view_rows(&up_next->list), UP_NEXT_ROWS), up_next->count - top);
    if (up_next->rows_first == top && up_next->rows_count >= count) {
        return;
    }
    for (int row = 0; row < count; row++) {
        load_row(up_next, row, top + row);
    }
    up_next->rows_first = top;
    up_next->rows_count = count;
}

static const char *cached_text(const UpNextScreen *up_next, int index, bool detail)
{
    int row = index - up_next->rows_first;
    if (up_next->rows_first < 0 || row < 0 || row >= up_next->rows_count) {
        return "";
    }
    return detail ? up_next->details[row] : up_next->labels[row];
}

static int row_count(const void *context)
{
    const UpNextScreen *up_next = context;
    return up_next->count;
}

static const char *row_label(const void *context, int index)
{
    return cached_text(context, index, false);
}

static const char *row_detail(const void *context, int index)
{
    const char *detail = cached_text(context, index, true);
    return detail[0] != '\0' ? detail : NULL;
}

static ScreenAction select_row(void *context, int index)
{
    UpNextScreen *up_next = context;
    Player *player = up_next->config.player;
    if (index < 0 || index >= up_next->count || chapters_changed(up_next)) {
        return screen_action_pop();
    }
    if (up_next->chapters) {
        player_seek(player, mp4_chapter_start_ms(&player->chapters, (uint16_t)index));
        return screen_action_pop();
    }
    if (index == 0) {
        if (lyrics_ready(up_next)) {
            now_playing_toggle_lyrics(up_next->config.now_playing);
        }
    } else {
        player_jump_to_queue(player, cursor_at(up_next, index));
    }
    return screen_action_pop();
}

static ScreenAction handle_key(void *context, KeyEvent event, uint32_t now_ms)
{
    UpNextScreen *up_next = context;
    up_next->now_ms = now_ms;
    ListSelection selection = {.select = select_row, .hold = NULL, .context = up_next};
    ScreenAction action = list_navigation_handle(&up_next->list, event, now_ms, selection);
    refresh_rows(up_next);
    return action;
}

static void enter(void *context, uint32_t now_ms)
{
    UpNextScreen *up_next = context;
    up_next->now_ms = now_ms;
    count_rows(up_next);
    list_view_init(&up_next->list, &up_next->model, up_next->config.theme, now_ms);
    if (up_next->chapters) {
        list_view_select(&up_next->list, player_status(up_next->config.player).chapter, now_ms);
    }
    refresh_rows(up_next);
}

static void update(void *context, uint32_t now_ms)
{
    UpNextScreen *up_next = context;
    if (chapters_changed(up_next)) {
        enter(up_next, now_ms);
        return;
    }
    up_next->now_ms = now_ms;
    refresh_rows(up_next);
}

static void draw(void *context, Canvas *canvas)
{
    const UpNextScreen *up_next = context;
    const Theme *theme = up_next->config.theme;
    Rect content = theme_content_area(theme);
    header_draw(canvas, theme, i18n_text(up_next->chapters ? STR_MENU_CHAPTERS : STR_MENU_UP_NEXT));
    if (up_next->count == 0) {
        TextStyle style = {.font = theme->fonts.body, .color = theme->colors->text_secondary};
        backdrop_paint(canvas, theme, content);
        const char *message = i18n_text(STR_MENU_NOTHING_IS_PLAYING);
        Rect area = label_centered_area(style.font, content, message);
        label_draw(canvas, style, (Label){.area = area, .text = message});
        return;
    }
    list_view_draw(&up_next->list, canvas, content, up_next->now_ms);
}

Screen *up_next_screen_init(UpNextScreen *up_next, UpNextConfig config)
{
    up_next->config = config;
    up_next->count = 0;
    up_next->chapters = false;
    up_next->rows_first = -1;
    up_next->rows_count = 0;
    up_next->now_ms = 0;
    up_next->model = (ListModel){.context = up_next,
                                 .count = row_count,
                                 .label = row_label,
                                 .detail = row_detail,
                                 .detail_max_width = DETAIL_MAX_WIDTH};
    list_view_init(&up_next->list, &up_next->model, config.theme, 0);
    up_next->screen = (Screen){
        .title = i18n_text(STR_MENU_UP_NEXT),
        .context = up_next,
        .enter = enter,
        .handle_key = handle_key,
        .update = update,
        .draw = draw,
    };
    return &up_next->screen;
}
