add_library(echo_playback STATIC
    bookmarks.c
    file_track.c
    lyrics.c
    play_queue.c
    resume_state.c
    spoken.c
)
target_include_directories(echo_playback PUBLIC include)
target_link_libraries(echo_playback
    PUBLIC echo_core echo_library echo_hal
    PRIVATE echo_options echo_compact echo_lto
)
