cmake_minimum_required(VERSION 3.24)
project(civ_sim LANGUAGES CXX)

# Export the actual compiler invocations for clang-tidy and the build check.
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
include(CTest)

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
