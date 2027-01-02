cmake_minimum_required(VERSION 3.24)
project(civ_sim LANGUAGES CXX)

# Export the actual compiler invocations for clang-tidy and the build check.
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
include(CTest)
option(CIV_SIM_BUILD_DESKTOP "Build the SDL3 desktop game" OFF)

# Probe the complete policy together so a compiler that ignores a warning flag
# cannot silently produce a less strict core.
if(NOT CMAKE_CXX_COMPILER_ID MATCHES "^(GNU|Clang|AppleClang)$" OR
   CMAKE_CXX_COMPILER_FRONTEND_VARIANT STREQUAL "MSVC")
    message(FATAL_ERROR "game_core requires GCC or Clang with a GNU-style driver")
endif()

set(core_options
    -fno-exceptions -fno-rtti
    -Wall -Wextra -Wpedantic -Werror
    -Wconversion -Wsign-conversion -Wdouble-promotion -Wshadow
    -Wold-style-cast -Wnull-dereference -Wundef -Wswitch-enum
    -Wformat=2 # Also diagnose unsafe or nonliteral format strings.
)
include(CheckCXXCompilerFlag)
# CMake caches this probe by result name, even if the requested flags change.
if(NOT "${GAME_CORE_CHECKED_OPTIONS}" STREQUAL "${core_options}")
    unset(GAME_CORE_SUPPORTS_STRICT_OPTIONS CACHE)
    set(GAME_CORE_CHECKED_OPTIONS "${core_options}" CACHE INTERNAL "Last probed core flags")
endif()
check_cxx_compiler_flag("${core_options}" GAME_CORE_SUPPORTS_STRICT_OPTIONS)
if(NOT GAME_CORE_SUPPORTS_STRICT_OPTIONS)
    message(FATAL_ERROR
        "Cannot enforce game_core options with ${CMAKE_CXX_COMPILER}: ${core_options}")
endif()

add_library(game_core_strict_options INTERFACE)
target_compile_options(game_core_strict_options INTERFACE ${core_options})

add_library(game_core STATIC
    src/game_core/world.cpp
    src/game_core/commands.cpp
    src/game_core/season.cpp
    src/game_core/alder_valley.cpp
    src/game_core/winter_inputs.cpp
    src/game_core/grain_shipment.cpp
    src/game_core/winter_session.cpp
)
target_link_libraries(game_core PRIVATE game_core_strict_options)
target_include_directories(game_core PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src/game_core")
target_compile_features(game_core PUBLIC cxx_std_17)
set_target_properties(game_core PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    CXX_EXTENSIONS OFF
)

# Keep the library usable on its own without registering any test targets.
if(BUILD_TESTING)
    # Exercise the public factory through the same library a game client links.
    add_executable(test_world_initial_state tests/test_world_initial_state.cpp)
    target_link_libraries(test_world_initial_state PRIVATE game_core)
    target_compile_options(test_world_initial_state PRIVATE -Wall -Wextra -Wpedantic -Werror)
    add_test(NAME world_initial_state COMMAND test_world_initial_state)

    # Verify the shared calendar independently of the platform clock.
    add_executable(test_season_calendar tests/test_season_calendar.cpp)
    target_link_libraries(test_season_calendar PRIVATE game_core)
    target_compile_options(test_season_calendar PRIVATE -Wall -Wextra -Wpedantic -Werror)
    add_test(NAME season_calendar COMMAND test_season_calendar)

    # Pin raw draws and the independence of each world's random stream.
    add_executable(test_world_random tests/test_world_random.cpp)
    target_link_libraries(test_world_random PRIVATE game_core)
    target_compile_options(test_world_random PRIVATE -Wall -Wextra -Wpedantic -Werror)
    add_test(NAME world_random COMMAND test_world_random)

    # Exercise chronological ordering and rejection through the core API.
    add_executable(test_dated_commands tests/test_dated_commands.cpp)
    target_link_libraries(test_dated_commands PRIVATE game_core)
    target_compile_options(test_dated_commands PRIVATE -Wall -Wextra -Wpedantic -Werror)
    add_test(NAME dated_commands COMMAND test_dated_commands)

    # Exercise the complete seasonal transition without a display or frame clock.
    add_executable(test_season_update tests/test_season_update.cpp)
    target_link_libraries(test_season_update PRIVATE game_core)
    target_compile_options(test_season_update PRIVATE -Wall -Wextra -Wpedantic -Werror)
    add_test(NAME season_update COMMAND test_season_update)

    # Check committed history through the same season transition as gameplay.
    add_executable(test_season_events tests/test_season_events.cpp)
    target_link_libraries(test_season_events PRIVATE game_core)
    target_compile_options(test_season_events PRIVATE -Wall -Wextra -Wpedantic -Werror)
    add_test(NAME season_events COMMAND test_season_events)

    # Verify stable identities and independent storage across world copies.
    add_executable(test_world_records tests/test_world_records.cpp)
    target_link_libraries(test_world_records PRIVATE game_core)
    target_compile_options(test_world_records PRIVATE -Wall -Wextra -Wpedantic -Werror)
    add_test(NAME world_records COMMAND test_world_records)

    # Check ownership, site occupancy and rejection through the real core.
    add_executable(test_settlement_placement tests/test_settlement_placement.cpp)
    target_link_libraries(test_settlement_placement PRIVATE game_core)
    target_compile_options(test_settlement_placement PRIVATE -Wall -Wextra -Wpedantic -Werror)
    add_test(NAME settlement_placement COMMAND test_settlement_placement)

    # Build the canonical valley and exercise its records without a display.
    add_executable(test_alder_valley tests/test_alder_valley.cpp)
    target_link_libraries(test_alder_valley PRIVATE game_core)
    target_compile_options(test_alder_valley PRIVATE -Wall -Wextra -Wpedantic -Werror)
    add_test(NAME alder_valley COMMAND test_alder_valley)

    # Check the editable winter inputs against a fresh copy of the valley.
    add_executable(test_winter_inputs tests/test_winter_inputs.cpp)
    target_link_libraries(test_winter_inputs PRIVATE game_core)
    target_compile_options(test_winter_inputs PRIVATE -Wall -Wextra -Wpedantic -Werror)
    add_test(NAME winter_inputs COMMAND test_winter_inputs)

    # Verify how Reedbank divides its harvest before any shipment.
    add_executable(test_local_allocation tests/test_local_allocation.cpp)
    target_link_libraries(test_local_allocation PRIVATE game_core)
    target_compile_options(test_local_allocation PRIVATE -Wall -Wextra -Wpedantic -Werror)
    add_test(NAME local_allocation COMMAND test_local_allocation)

    # Check the single ferry route against surplus and import demand.
    add_executable(test_export_limit tests/test_export_limit.cpp)
    target_link_libraries(test_export_limit PRIVATE game_core)
    target_compile_options(test_export_limit PRIVATE -Wall -Wextra -Wpedantic -Werror)
    add_test(NAME export_limit COMMAND test_export_limit)

    # Account for the same cargo at both ends of the ferry route.
    add_executable(test_delivery_ledger tests/test_delivery_ledger.cpp)
    target_link_libraries(test_delivery_ledger PRIVATE game_core)
    target_compile_options(test_delivery_ledger PRIVATE -Wall -Wextra -Wpedantic -Werror)
    add_test(NAME delivery_ledger COMMAND test_delivery_ledger)

    # Replay the README winters from editable drafts through the final ledger.
    add_executable(test_winter_shipments tests/test_winter_shipments.cpp)
    target_link_libraries(test_winter_shipments PRIVATE game_core)
    target_compile_options(test_winter_shipments PRIVATE -Wall -Wextra -Wpedantic -Werror)
    add_test(NAME winter_shipments COMMAND test_winter_shipments)

    # Verify paused winter input editing and phase locking without SDL3.
    add_executable(test_winter_session_controls tests/test_winter_session_controls.cpp)
    target_link_libraries(test_winter_session_controls PRIVATE game_core)
    target_compile_options(test_winter_session_controls PRIVATE -Wall -Wextra -Wpedantic -Werror)
    add_test(NAME winter_session_controls COMMAND test_winter_session_controls)

    # Verify one-winter submission, grain settlement and season rollover headlessly.
    add_executable(test_run_one_winter tests/test_run_one_winter.cpp)
    target_link_libraries(test_run_one_winter PRIVATE game_core)
    target_compile_options(test_run_one_winter PRIVATE -Wall -Wextra -Wpedantic -Werror)
    add_test(NAME run_one_winter COMMAND test_run_one_winter)

    # Verify per-town winter summaries and fail-closed checks without SDL3.
    add_executable(test_winter_results_summary tests/test_winter_results_summary.cpp)
    target_link_libraries(test_winter_results_summary PRIVATE game_core)
    target_compile_options(test_winter_results_summary PRIVATE -Wall -Wextra -Wpedantic -Werror)
    add_test(NAME winter_results_summary COMMAND test_winter_results_summary)

    # Verify atomic pre-harvest winter reset without carryover headlessly.
    add_executable(test_winter_reset tests/test_winter_reset.cpp)
    target_link_libraries(test_winter_reset PRIVATE game_core)
    target_compile_options(test_winter_reset PRIVATE -Wall -Wextra -Wpedantic -Werror)
    add_test(NAME winter_reset COMMAND test_winter_reset)

    # Run the same source checks locally and in headless CI.
    add_test(NAME game_core_quality
        COMMAND "${CMAKE_COMMAND}" "-DBUILD_DIR=${CMAKE_BINARY_DIR}"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/check_game_core_quality.cmake"
    )

    # Compile a consumer against the public API to catch leaked usage requirements.
    set(consumer_source "${CMAKE_CURRENT_BINARY_DIR}/core_consumer.cpp")
    file(GENERATE OUTPUT "${consumer_source}" CONTENT "#include \"world.hpp\"\n")
    add_library(game_core_consumer OBJECT "${consumer_source}")
    target_link_libraries(game_core_consumer PRIVATE game_core)

    add_test(NAME game_core_strict_options
        COMMAND "${CMAKE_COMMAND}"
            "-DDATABASE=${CMAKE_BINARY_DIR}/compile_commands.json"
            "-DCORE_ROOT=${CMAKE_CURRENT_SOURCE_DIR}"
            "-DCORE_SOURCES=$<TARGET_PROPERTY:game_core,SOURCES>"
            "-DCONSUMER=${consumer_source}"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/check_game_core_options.cmake"
    )

    add_test(NAME game_core_build
        COMMAND "${CMAKE_COMMAND}"
            "-DARCHIVE=$<TARGET_FILE:game_core>"
            "-DTARGET_TYPE=$<TARGET_PROPERTY:game_core,TYPE>"
            "-DSTANDARD=$<TARGET_PROPERTY:game_core,CXX_STANDARD>"
            "-DREQUIRED=$<TARGET_PROPERTY:game_core,CXX_STANDARD_REQUIRED>"
            "-DEXTENSIONS=$<TARGET_PROPERTY:game_core,CXX_EXTENSIONS>"
            "-DDATABASE=${CMAKE_BINARY_DIR}/compile_commands.json"
            "-DWORLD_SOURCE=${CMAKE_CURRENT_SOURCE_DIR}/src/game_core/world.cpp"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/check_game_core_build.cmake"
    )

    # A separate cache prevents the library-only build from disabling this suite.
    add_test(NAME game_core_build_without_tests
        COMMAND "${CMAKE_CTEST_COMMAND}" --build-and-test
            "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_CURRENT_BINARY_DIR}/library-only"
            --build-generator "${CMAKE_GENERATOR}"
            --build-target game_core
            --build-options -DBUILD_TESTING=OFF "-DCMAKE_CXX_COMPILER=${CMAKE_CXX_COMPILER}"
    )
endif()

# Headless builds must work without SDL, a C compiler or network access.
if(CIV_SIM_BUILD_DESKTOP)
    find_package(SDL3 3...<4 CONFIG QUIET)
    if(NOT SDL3_FOUND)
        include(FetchContent)
        # Report the missing dependency consistently across CMake versions.
        if(FETCHCONTENT_FULLY_DISCONNECTED AND NOT FETCHCONTENT_SOURCE_DIR_SDL3
           AND NOT EXISTS "${FETCHCONTENT_BASE_DIR}/sdl3-src/CMakeLists.txt")
            message(FATAL_ERROR
                "SDL3 unavailable offline. Set SDL3_DIR or FETCHCONTENT_SOURCE_DIR_SDL3.")
        endif()

        # Match fant_game's SDL release and keep its C sources out of the
        # project's compilation database and core static analysis.
        set(SDL_TESTS OFF)
        set(SDL_TEST_LIBRARY OFF)
        set(SDL_EXAMPLES OFF)
        set(SDL_SHARED OFF)
        set(SDL_STATIC ON)
        FetchContent_Declare(SDL3
            GIT_REPOSITORY https://github.com/libsdl-org/SDL.git
            GIT_TAG release-3.4.22
            GIT_SHALLOW TRUE
            UPDATE_DISCONNECTED TRUE
        )
        set(CMAKE_EXPORT_COMPILE_COMMANDS OFF)
        FetchContent_MakeAvailable(SDL3)
        set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
    endif()
    if(NOT TARGET SDL3::SDL3)
        message(FATAL_ERROR "SDL3 did not provide the required SDL3::SDL3 target.")
    endif()

    add_library(platform_sdl3 STATIC
        src/platform_sdl3/desktop.cpp
        src/platform_sdl3/valley_labels.cpp
        src/platform_sdl3/valley_view.cpp
        src/platform_sdl3/winter_hud.cpp
        src/platform_sdl3/winter_results.cpp
    )
    target_include_directories(platform_sdl3 PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src/platform_sdl3")
    # Public platform headers expose game_core types and SDL renderer handles.
    target_link_libraries(platform_sdl3 PUBLIC game_core SDL3::SDL3)
    add_executable(civ_sim src/platform_sdl3/main.cpp)
    target_link_libraries(civ_sim PRIVATE platform_sdl3)
    foreach(target IN ITEMS platform_sdl3 civ_sim)
        set_target_properties(${target} PROPERTIES
            CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON CXX_EXTENSIONS OFF)
        target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic -Werror)
    endforeach()

    # Installed shared packages can put SDL3.dll outside the process search path.
    get_target_property(sdl_type SDL3::SDL3 TYPE)
    if(WIN32 AND sdl_type STREQUAL "SHARED_LIBRARY")
        add_custom_command(TARGET civ_sim POST_BUILD
            COMMAND "${CMAKE_COMMAND}" -E copy_if_different
                "$<TARGET_FILE:SDL3::SDL3>" "$<TARGET_FILE_DIR:civ_sim>"
            VERBATIM)
    endif()

    if(BUILD_TESTING)
        # Reuse the installed or freshly built package for an offline second build.
        set(sdl_package "${SDL3_DIR}")
        if(NOT SDL3_FOUND)
            set(sdl_package "${sdl3_BINARY_DIR}")
        endif()
        add_test(NAME desktop_target
            COMMAND "${CMAKE_COMMAND}"
                "-DAPP=$<TARGET_FILE:civ_sim>"
                "-DAPP_LINKS=$<TARGET_PROPERTY:civ_sim,LINK_LIBRARIES>"
                "-DPLATFORM_LINKS=$<TARGET_PROPERTY:platform_sdl3,LINK_LIBRARIES>"
                "-DCORE_LINKS=$<TARGET_PROPERTY:game_core,LINK_LIBRARIES>"
                "-DCORE_INTERFACE=$<TARGET_PROPERTY:game_core,INTERFACE_LINK_LIBRARIES>"
                "-DPOLICY_LINKS=$<TARGET_PROPERTY:game_core_strict_options,INTERFACE_LINK_LIBRARIES>"
                "-DCORE_INCLUDES=$<TARGET_PROPERTY:game_core,INCLUDE_DIRECTORIES>"
                "-DCONSUMER_INCLUDES=$<TARGET_PROPERTY:game_core_consumer,INCLUDE_DIRECTORIES>"
                "-DCORE_DEFINES=$<TARGET_PROPERTY:game_core,COMPILE_DEFINITIONS>"
                "-DCONSUMER_DEFINES=$<TARGET_PROPERTY:game_core_consumer,COMPILE_DEFINITIONS>"
                "-DSDL_PACKAGE=${sdl_package}"
                "-DGENERATOR=${CMAKE_GENERATOR}"
                "-DCXX=${CMAKE_CXX_COMPILER}"
                -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/check_desktop_target.cmake")

        add_executable(test_window_lifecycle tests/test_window_lifecycle.cpp)
        target_link_libraries(test_window_lifecycle PRIVATE platform_sdl3 game_core)
        target_compile_options(test_window_lifecycle PRIVATE -Wall -Wextra -Wpedantic -Werror)
        # A focused build needs the same staged DLL as the game.
        if(WIN32 AND sdl_type STREQUAL "SHARED_LIBRARY")
            add_dependencies(test_window_lifecycle civ_sim)
        endif()
        # Keep the dummy driver's presented frames separate from user files.
        file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/window-lifecycle")
        add_test(NAME window_lifecycle COMMAND test_window_lifecycle)
        set_tests_properties(window_lifecycle PROPERTIES
            WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/window-lifecycle"
            ENVIRONMENT "SDL_VIDEO_DRIVER=dummy;SDL_RENDER_DRIVER=software;SDL_VIDEO_DUMMY_SAVE_FRAMES=1"
            # Allow slow CI startup but fail a pump that blocks waiting for input.
            TIMEOUT 15)

        # Exercise the map independently of a video driver or native window.
        add_executable(test_valley_map tests/test_valley_map.cpp)
        target_link_libraries(test_valley_map PRIVATE platform_sdl3 game_core)
        target_compile_options(test_valley_map PRIVATE -Wall -Wextra -Wpedantic -Werror)
        if(WIN32 AND sdl_type STREQUAL "SHARED_LIBRARY")
            add_dependencies(test_valley_map civ_sim)
        endif()
        add_test(NAME valley_map COMMAND test_valley_map)

        # Compose the map and bitmap labels on an offscreen SDL surface.
        add_executable(test_town_labels tests/test_town_labels.cpp)
        target_link_libraries(test_town_labels PRIVATE platform_sdl3 game_core)
        target_compile_options(test_town_labels PRIVATE -Wall -Wextra -Wpedantic -Werror)
        if(WIN32 AND sdl_type STREQUAL "SHARED_LIBRARY")
            add_dependencies(test_town_labels civ_sim)
        endif()
        add_test(NAME town_labels COMMAND test_town_labels)

        # Exercise click picking across starting, resized and scaled layouts.
        add_executable(test_location_picker tests/test_location_picker.cpp)
        target_link_libraries(test_location_picker PRIVATE platform_sdl3 game_core)
        target_compile_options(test_location_picker PRIVATE -Wall -Wextra -Wpedantic -Werror)
        if(WIN32 AND sdl_type STREQUAL "SHARED_LIBRARY")
            add_dependencies(test_location_picker civ_sim)
        endif()
        # Keep the dummy driver's presented frames isolated per test.
        file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/location-picker")
        add_test(NAME location_picker COMMAND test_location_picker)
        set_tests_properties(location_picker PROPERTIES
            WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/location-picker"
            ENVIRONMENT "SDL_VIDEO_DRIVER=dummy;SDL_RENDER_DRIVER=software;SDL_VIDEO_DUMMY_SAVE_FRAMES=1"
            # Allow slow CI startup while failing any blocked event pump.
            TIMEOUT 15)

        # Exercise paused harvest and reserve controls through real SDL events.
        add_executable(test_winter_controls tests/test_winter_controls.cpp)
        target_link_libraries(test_winter_controls PRIVATE platform_sdl3 game_core)
        target_compile_options(test_winter_controls PRIVATE -Wall -Wextra -Wpedantic -Werror)
        if(WIN32 AND sdl_type STREQUAL "SHARED_LIBRARY")
            add_dependencies(test_winter_controls civ_sim)
        endif()
        file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/winter-controls")
        add_test(NAME winter_controls COMMAND test_winter_controls)
        set_tests_properties(winter_controls PROPERTIES
            WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/winter-controls"
            ENVIRONMENT "SDL_VIDEO_DRIVER=dummy;SDL_RENDER_DRIVER=software;SDL_VIDEO_DUMMY_SAVE_FRAMES=1"
            # Allow slow CI startup while failing any blocked event pump.
            TIMEOUT 15)

        # Exercise submitting edits and running one winter via the Run Winter button.
        add_executable(test_winter_run_button tests/test_winter_run_button.cpp)
        target_link_libraries(test_winter_run_button PRIVATE platform_sdl3 game_core)
        target_compile_options(test_winter_run_button PRIVATE -Wall -Wextra -Wpedantic -Werror)
        if(WIN32 AND sdl_type STREQUAL "SHARED_LIBRARY")
            add_dependencies(test_winter_run_button civ_sim)
        endif()
        file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/winter-run-button")
        add_test(NAME winter_run_button COMMAND test_winter_run_button)
        set_tests_properties(winter_run_button PROPERTIES
            WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/winter-run-button"
            ENVIRONMENT "SDL_VIDEO_DRIVER=dummy;SDL_RENDER_DRIVER=software;SDL_VIDEO_DUMMY_SAVE_FRAMES=1"
            # Allow slow CI startup while failing any blocked event pump.
            TIMEOUT 15)

        # Verify rendered per-town winter results panels beside each selected site.
        add_executable(test_results_panel tests/test_results_panel.cpp)
        target_link_libraries(test_results_panel PRIVATE platform_sdl3 game_core)
        target_compile_options(test_results_panel PRIVATE -Wall -Wextra -Wpedantic -Werror)
        if(WIN32 AND sdl_type STREQUAL "SHARED_LIBRARY")
            add_dependencies(test_results_panel civ_sim)
        endif()
        file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/results-panel")
        add_test(NAME results_panel COMMAND test_results_panel)
        set_tests_properties(results_panel PROPERTIES
            WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/results-panel"
            ENVIRONMENT "SDL_VIDEO_DRIVER=dummy;SDL_RENDER_DRIVER=software;SDL_VIDEO_DUMMY_SAVE_FRAMES=1"
            # Allow slow CI startup while failing any blocked event pump.
            TIMEOUT 15)

        # Exercise Try Again pre-harvest reset and results-panel teardown.
        add_executable(test_winter_try_again tests/test_winter_try_again.cpp)
        target_link_libraries(test_winter_try_again PRIVATE platform_sdl3 game_core)
        target_compile_options(test_winter_try_again PRIVATE -Wall -Wextra -Wpedantic -Werror)
        if(WIN32 AND sdl_type STREQUAL "SHARED_LIBRARY")
            add_dependencies(test_winter_try_again civ_sim)
        endif()
        file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/winter-try-again")
        add_test(NAME winter_try_again COMMAND test_winter_try_again)
        set_tests_properties(winter_try_again PROPERTIES
            WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/winter-try-again"
            ENVIRONMENT "SDL_VIDEO_DRIVER=dummy;SDL_RENDER_DRIVER=software;SDL_VIDEO_DUMMY_SAVE_FRAMES=1"
            # Allow slow CI startup while failing any blocked event pump.
            TIMEOUT 15)
    endif()
endif()
