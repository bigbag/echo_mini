set(ECHO_IMAGE_SOURCES
    cover_grid.c
    cover_image.c
    image_arena.c
    image_reader.c
    inflate.c
    jpeg.c
    jpeg_blocks.c
    jpeg_entropy.c
    png.c
)
list(TRANSFORM ECHO_IMAGE_SOURCES PREPEND "${CMAKE_CURRENT_SOURCE_DIR}/")
set(ECHO_IMAGE_SOURCES ${ECHO_IMAGE_SOURCES} PARENT_SCOPE)
if(ECHO_BUILD_DEVICE)
    add_library(echo_image STATIC cover_grid.c)
else()
    add_library(echo_image STATIC ${ECHO_IMAGE_SOURCES})
endif()
target_include_directories(echo_image PUBLIC include)
target_link_libraries(echo_image
    PUBLIC echo_core
    PRIVATE echo_options
)
