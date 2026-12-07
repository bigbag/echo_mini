#include "engine/playback_session.hpp"

#include "core/resident.h"
#include "hal/audio.h"

namespace echo
{

ECHO_STARTUP_CODE void PlaybackSession::reopen(const Library &library,
                                               const SettingsStore &settings,
                                               const WallClock &clock, uint32_t seed,
                                               SessionControls controls) noexcept
{
    controls_ = controls;
    history_.clock = &clock;
    player_init(&player_, &library);
    settings_store_restore_playback(&settings, &player_, seed);
    player_restore(&player_);
    spoken_store_load(&spoken_, &library);
    recent_store_load(&recent_, &library);
    if (!player_status(&player_).has_track && recent_.count > 0) {
        const RecentEntry &last = recent_.entries[0];
        player_restore_path(&player_, last.path, last.position_ms, seed);
    }
    player_set_resume(&player_, spoken_store_resume(&spoken_));
}

PlayerStatus PlaybackSession::step(uint32_t now_ms, bool history_enabled) noexcept
{
    player_update(&player_, now_ms);
    if (controls_.after_player_update != nullptr) {
        controls_.after_player_update(controls_.context, &player_, now_ms);
    }
    PlayerStatus snapshot = player_status(&player_);
    spoken_store_follow(&spoken_, snapshot, now_ms);
    recent_store_follow(&recent_, snapshot, now_ms);
    if (history_enabled) {
        listen_history_follow(&history_, player_.library, &snapshot, now_ms);
    } else {
        listen_history_close(&history_, now_ms);
    }
    return snapshot;
}

PlayerStatus PlaybackSession::status() const noexcept
{
    return player_status(&player_);
}

CheckpointStatus PlaybackSession::checkpoint(CheckpointReason reason, uint32_t now_ms,
                                             bool history_enabled) noexcept
{
    PlayerStatus snapshot = player_status(&player_);
    if (reason == CheckpointReason::Usb) {
        bool recent_saved = recent_store_flush(&recent_, snapshot, now_ms);
        if (history_enabled) {
            listen_history_note_computer(&history_, now_ms);
        } else {
            listen_history_close(&history_, now_ms);
        }
        spoken_store_flush(&spoken_, snapshot, now_ms);
        bool resume_saved = !player_.loaded || player_save(&player_);
        if (!recent_saved) {
            return CheckpointStatus::RecentSaveFailed;
        }
        if (spoken_.dirty) {
            return CheckpointStatus::SpokenSaveFailed;
        }
        return resume_saved ? CheckpointStatus::Ready : CheckpointStatus::ResumeSaveFailed;
    }
    if (reason == CheckpointReason::Shutdown) {
        listen_history_close(&history_, now_ms);
    }
    spoken_store_flush(&spoken_, snapshot, now_ms);
    CheckpointStatus result =
        spoken_.dirty ? CheckpointStatus::SpokenSaveFailed : CheckpointStatus::Ready;
    if (reason == CheckpointReason::Rescan && result != CheckpointStatus::Ready) {
        return result;
    }
    bool recent_saved = recent_store_flush(&recent_, snapshot, now_ms);
    if (!recent_saved && result == CheckpointStatus::Ready) {
        result = CheckpointStatus::RecentSaveFailed;
    }
    if (reason == CheckpointReason::Rescan && result != CheckpointStatus::Ready) {
        return result;
    }
    if (snapshot.has_track && !player_save(&player_) && result == CheckpointStatus::Ready) {
        result = CheckpointStatus::ResumeSaveFailed;
    }
    if (reason == CheckpointReason::Rescan && result == CheckpointStatus::Ready) {
        listen_history_close(&history_, now_ms);
    }
    return result;
}

void PlaybackSession::invalidate_library() noexcept
{
    const Library *library = player_.library;
    uint8_t volume = player_.volume;
    RepeatMode repeat = player_.repeat;
    ShuffleMode shuffle = player_.shuffle;
    player_ = {};
    player_.library = library;
    player_.queue.library = library;
    player_.volume = volume;
    player_.repeat = repeat;
    player_.shuffle = shuffle;
    player_.state = PLAYER_IDLE;
    player_set_resume(&player_, spoken_store_resume(&spoken_));
    spoken_.follow = {};
    spoken_.last_state = PLAYER_IDLE;
    spoken_.dirty = false;
    spoken_.save_failed = false;
    recent_.track = 0;
    recent_.count = 0;
    recent_.following = false;
    recent_.dirty = false;
    recent_.failed = false;
    recent_.last_state = PLAYER_IDLE;
    history_.open = false;
    history_.playing = false;
    history_.track = 0;
    history_.position_ms = 0;
}

void PlaybackSession::flush_resume(bool writes_permitted) noexcept
{
    if (writes_permitted && player_.save_pending) {
        hal_audio_service();
        player_flush_save(&player_);
    }
}

Player &PlaybackSession::player() noexcept
{
    return player_;
}

const SpokenStore &PlaybackSession::spoken() const noexcept
{
    return spoken_;
}

const RecentStore &PlaybackSession::recent() const noexcept
{
    return recent_;
}

ListenHistory &PlaybackSession::history_for_export(uint32_t now_ms) noexcept
{
    listen_history_close(&history_, now_ms);
    return history_;
}

}
