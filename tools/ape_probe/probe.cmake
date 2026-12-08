function(echo_attach_ape_decode_probe)
    set(probe "${CMAKE_CURRENT_FUNCTION_LIST_DIR}")
    set(device "${PROJECT_SOURCE_DIR}/src/platform/device")
    target_sources(echo_core1 PRIVATE "${probe}/ape_decode_core1.c")
    target_sources(echo_device PRIVATE "${probe}/ape_decode_host.c")
    set_property(SOURCE "${device}/core1/main.c" DIRECTORY "${device}" APPEND
        PROPERTY COMPILE_DEFINITIONS core1_main=ape_decode_probe_continue)
    set_property(SOURCE "${device}/board/main.c" DIRECTORY "${device}" APPEND
        PROPERTY COMPILE_DEFINITIONS app_start=ape_decode_probe_app_start)
    set_property(SOURCE "${device}/board/core1.c" DIRECTORY "${device}" APPEND
        PROPERTY COMPILE_DEFINITIONS core1_stop=ape_decode_probe_stop core1_run=ape_decode_probe_run)
    set_property(SOURCE "${probe}/ape_decode_host.c" DIRECTORY "${device}" APPEND
        PROPERTY COMPILE_OPTIONS -Os -fstack-usage)
    set_property(SOURCE "${probe}/ape_decode_host.c" DIRECTORY "${device}" APPEND
        PROPERTY INCLUDE_DIRECTORIES "${device}/board")
    set_property(SOURCE "${probe}/ape_decode_core1.c" DIRECTORY "${device}" APPEND
        PROPERTY COMPILE_OPTIONS -fstack-usage)
endfunction()

cmake_language(DEFER CALL echo_attach_ape_decode_probe)
