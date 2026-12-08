set(ECHO_METADATA_SOURCES
    cue_reader.c
    mp4_chapters.c
    playlist_reader.c
    tags_ape.c
    tags_asf.c
    tags_genres.c
    tags_id3.c
    tags_mp4.c
    tags_mpeg.c
    tags_qoa.c
    tags_riff.c
    tags_vorbis.c
    track_fields.c
    track_tags.c
)
set(ECHO_METADATA_FUNCTIONS
    cue_reader_open cue_reader_next playlist_reader_open playlist_reader_next
    mp4_chapters_read
    track_fields_number track_fields_year track_fields_gain track_fields_from_tags
    track_tags_read tags_open_picture
)
list(TRANSFORM ECHO_METADATA_SOURCES PREPEND "${CMAKE_CURRENT_SOURCE_DIR}/")
set(ECHO_METADATA_SOURCES ${ECHO_METADATA_SOURCES} PARENT_SCOPE)
set(ECHO_METADATA_FUNCTIONS ${ECHO_METADATA_FUNCTIONS} PARENT_SCOPE)
add_library(echo_library STATIC
    chapter_lookup.c
    sort_fold_table.c
    sort_initial.c
    sort_key.c
    spoken_path.c
    track_format.c
)
if(ECHO_BUILD_DEVICE)
    target_sources(echo_library PRIVATE metadata_dispatch.c)
    target_include_directories(echo_library PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    target_link_libraries(echo_library PRIVATE echo_hal)
else()
    target_sources(echo_library PRIVATE ${ECHO_METADATA_SOURCES})
endif()
target_include_directories(echo_library PUBLIC include)
if(ECHO_BUILD_DEVICE)
    target_compile_definitions(echo_library PRIVATE ECHO_RESIDENT_TABLES)
endif()
target_link_libraries(echo_library
    PUBLIC echo_core echo_image
    PRIVATE echo_options echo_compact echo_lto
)
