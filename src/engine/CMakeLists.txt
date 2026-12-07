add_library(echo_engine STATIC
    bluetooth_store.c
    card_files.c
    clock_store.c
    cover_cache.c
    equalizer_files.c
    equalizer_store.c
    favorites_store.c
    folders_store.c
    library_rescan.c
    library_store.c
    listen_history.c
    music_check.c
    playback_session.cpp
    player.c
    recent_store.c
    $<$<NOT:$<BOOL:${ECHO_BUILD_DEVICE}>>:scrobbler_log.c>
    settings_store.c
    spoken_store.c
    update_record.c
)
target_include_directories(echo_engine PUBLIC include)
if(ECHO_BUILD_DEVICE)
    target_compile_definitions(echo_engine PRIVATE ECHO_RESIDENT_TABLES ECHO_STARTUP_SECTIONS)
endif()
target_link_libraries(echo_engine
    PUBLIC echo_core echo_gfx echo_ui echo_library echo_playback echo_settings echo_sound echo_hal
    PRIVATE echo_options echo_compact echo_lto
)
