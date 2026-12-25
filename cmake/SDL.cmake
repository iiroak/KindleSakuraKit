# SPDX-License-Identifier: GPL-3.0-only
option(SK_SDL "Build the optional SDL3 desktop emulator" OFF)
if(SK_SDL)
    set(SK_SDL_INCLUDE_DIR "" CACHE PATH "Optional root containing SDL3/SDL.h")
    set(SK_SDL_LIBRARY "" CACHE FILEPATH "Optional path to the matching SDL3 shared library")
    if(SK_SDL_INCLUDE_DIR OR SK_SDL_LIBRARY)
        if(NOT EXISTS "${SK_SDL_INCLUDE_DIR}/SDL3/SDL.h" OR NOT EXISTS "${SK_SDL_LIBRARY}")
            message(FATAL_ERROR "Provide both SK_SDL_INCLUDE_DIR and SK_SDL_LIBRARY, or use an installed SDL3 package")
        endif()
        add_library(SDL3::SDL3 SHARED IMPORTED)
        set_target_properties(SDL3::SDL3 PROPERTIES
            IMPORTED_LOCATION "${SK_SDL_LIBRARY}"
            INTERFACE_INCLUDE_DIRECTORIES "${SK_SDL_INCLUDE_DIR}")
    else()
        find_package(SDL3 3.2 REQUIRED CONFIG)
    endif()

    add_executable(sakura-emu tools/emulator.c)
    target_link_libraries(sakura-emu PRIVATE sakurakit SDL3::SDL3)
    install(TARGETS sakura-emu)
    if(BUILD_TESTING)
        add_test(NAME sdl-offscreen COMMAND sakura-emu --self-test --size 1272x1696 --ghost 20
            --capture "${CMAKE_CURRENT_BINARY_DIR}/sdl-offscreen.pgm")
        # Include a leading whitespace pixel and a '#' pixel after the P5 header.
        set(pgm "${CMAKE_CURRENT_BINARY_DIR}/sdl-page")
        string(REPEAT " #AZ" 4096 pattern)
        file(WRITE "${pgm}.pgm" "P5\n128 128\n255\n${pattern}")
        file(WRITE "${pgm}-short.pgm" "P5\n128 128\n255\ntruncated")
        add_test(NAME sdl-pgm COMMAND sakura-emu --size 128x128 --pgm "${pgm}.pgm"
            --snapshot "${pgm}-copy.pgm")
        add_test(NAME sdl-pgm-check COMMAND "${CMAKE_COMMAND}" -E compare_files
            "${pgm}.pgm" "${pgm}-copy.pgm")
        set_tests_properties(sdl-pgm PROPERTIES FIXTURES_SETUP pgm_copy)
        set_tests_properties(sdl-pgm-check PROPERTIES FIXTURES_REQUIRED pgm_copy)
        add_test(NAME sdl-pgm-truncated COMMAND sakura-emu --pgm "${pgm}-short.pgm"
            --snapshot "${pgm}-invalid.pgm")
        set_tests_properties(sdl-pgm-truncated PROPERTIES WILL_FAIL TRUE)
        set_tests_properties(sdl-offscreen sdl-pgm sdl-pgm-truncated PROPERTIES TIMEOUT 15
            ENVIRONMENT "SDL_VIDEO_DRIVER=offscreen;SDL_RENDER_DRIVER=software")
        add_test(NAME sdl-invalid-size COMMAND sakura-emu --size 1272x1696x)
        set_tests_properties(sdl-invalid-size PROPERTIES TIMEOUT 5 WILL_FAIL TRUE)
        add_test(NAME sdl-profile-invalid COMMAND sakura-emu --profile desconocido)
        set_tests_properties(sdl-profile-invalid PROPERTIES TIMEOUT 5 WILL_FAIL TRUE)
        set(replay_trace "${CMAKE_CURRENT_BINARY_DIR}/sdl-replay.txt")
        file(WRITE "${replay_trace}"
            "# Deterministic tap, UI toggle, hold and overlay check\n"
            "DOWN 1 450 400 10\n"
            "UP 1 450 400 60\n"
            "KEY M\n"
            "KEY O\n"
            "DOWN 2 100 100 100\n"
            "TICK 650\n"
            "UP 2 100 100 700\n")
        add_test(NAME sdl-replay-a COMMAND sakura-emu --profile small --ghost 20
            --replay "${replay_trace}" --capture "${CMAKE_CURRENT_BINARY_DIR}/sdl-replay-a.pgm")
        add_test(NAME sdl-replay-b COMMAND sakura-emu --profile small --ghost 20
            --replay "${replay_trace}" --capture "${CMAKE_CURRENT_BINARY_DIR}/sdl-replay-b.pgm")
        add_test(NAME sdl-replay-check COMMAND "${CMAKE_COMMAND}" -E compare_files
            "${CMAKE_CURRENT_BINARY_DIR}/sdl-replay-a.pgm"
            "${CMAKE_CURRENT_BINARY_DIR}/sdl-replay-b.pgm")
        set_tests_properties(sdl-replay-a sdl-replay-b PROPERTIES TIMEOUT 15
            ENVIRONMENT "SDL_VIDEO_DRIVER=offscreen;SDL_RENDER_DRIVER=software"
            FIXTURES_SETUP replay_out)
        set_tests_properties(sdl-replay-check PROPERTIES FIXTURES_REQUIRED replay_out)
    endif()
endif()
