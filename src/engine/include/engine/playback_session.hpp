#pragma once

#include "engine/listen_history.h"
#include "engine/player.h"
#include "engine/recent_store.h"
#include "engine/settings_store.h"
#include "engine/spoken_store.h"

namespace echo
{

struct SessionControls {
    void (*after_player_update)(void *context, Player *player, uint32_t now_ms);
    void *context;
};

enum class CheckpointReason {
    Rescan,
    Usb,
    Shutdown
};
enum class CheckpointStatus {
    Ready,
    SpokenSaveFailed,
    RecentSaveFailed,
    ResumeSaveFailed
};

class PlaybackSession
{
  public:
    constexpr PlaybackSession() noexcept = default;
    PlaybackSession(const PlaybackSession &) = delete;
    PlaybackSession &operator=(const PlaybackSession &) = delete;
    PlaybackSession(PlaybackSession &&) = delete;
    PlaybackSession &operator=(PlaybackSession &&) = delete;

    void reopen(const Library &library, const SettingsStore &settings, const WallClock &clock,
                uint32_t seed, SessionControls controls) noexcept;
    PlayerStatus step(uint32_t now_ms, bool history_enabled) noexcept;
    PlayerStatus status() const noexcept;
    CheckpointStatus checkpoint(CheckpointReason reason, uint32_t now_ms,
                                bool history_enabled) noexcept;
    void invalidate_library() noexcept;
    void flush_resume(bool writes_permitted) noexcept;
    Player &player() noexcept;
    const SpokenStore &spoken() const noexcept;
    const RecentStore &recent() const noexcept;
    ListenHistory &history_for_export(uint32_t now_ms) noexcept;

  private:
    Player player_{};
    SpokenStore spoken_{};
    RecentStore recent_{};
    ListenHistory history_{};
    SessionControls controls_{};
};

}
