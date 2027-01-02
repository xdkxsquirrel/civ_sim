cmake_minimum_required(VERSION 3.24)

get_filename_component(root "${CMAKE_CURRENT_LIST_DIR}/.." ABSOLUTE)
set(scratch "${CMAKE_CURRENT_BINARY_DIR}/desktop-check")
file(MAKE_DIRECTORY "${scratch}")

# Verify both link edges and the evaluated include paths of a real consumer.
# The core's sole private dependency is a compile-options-only interface.
if(NOT "platform_sdl3" IN_LIST APP_LINKS OR
   NOT "game_core" IN_LIST PLATFORM_LINKS OR NOT "SDL3::SDL3" IN_LIST PLATFORM_LINKS)
    message(FATAL_ERROR "Expected civ_sim -> platform_sdl3 -> game_core and SDL3")
endif()
if(NOT CORE_LINKS STREQUAL "game_core_strict_options" OR
   NOT CORE_INTERFACE STREQUAL "$<LINK_ONLY:game_core_strict_options>" OR
   POLICY_LINKS OR NOT CORE_INCLUDES STREQUAL "${root}/src/game_core" OR
   NOT CONSUMER_INCLUDES STREQUAL "${root}/src/game_core")
    message(FATAL_ERROR "Unexpected game_core dependency or include path: "
        "${CORE_LINKS} / ${CORE_INTERFACE} / ${POLICY_LINKS} / ${CORE_INCLUDES} / ${CONSUMER_INCLUDES}")
endif()
if("${CORE_DEFINES};${CONSUMER_DEFINES}" MATCHES "(^|;)SDL")
    message(FATAL_ERROR "Unexpected SDL definitions: ${CORE_DEFINES} / ${CONSUMER_DEFINES}")
endif()

# No video driver is needed. A window loop must fail this short startup check.
# Ten seconds allows for slow process startup without hanging a headless runner.
execute_process(COMMAND "${CMAKE_COMMAND}" -E env SDL_VIDEO_DRIVER=unavailable
    "${APP}" --check-runtime TIMEOUT 10
    RESULT_VARIABLE status OUTPUT_VARIABLE output ERROR_VARIABLE error)
# The default world uses MT19937's standard seed. Require evidence of both checks.
string(STRIP "${output}" output)
if(NOT status STREQUAL "0" OR
   NOT output MATCHES "^SDL 3[.][0-9]+[.][0-9]+, Alder Valley ready with seed 5489$")
    message(FATAL_ERROR "Runtime check failed (${status}): ${output}${error}")
endif()

# A typo must never silently launch an interactive game or pass the smoke test.
execute_process(COMMAND "${APP}" --check-runtim TIMEOUT 10
    RESULT_VARIABLE status ERROR_VARIABLE error)
if(NOT status STREQUAL "1" OR NOT error MATCHES "Usage: civ_sim")
    message(FATAL_ERROR "Expected a usage error for an invalid option, got ${status}: ${error}")
endif()

# Start each probe from a fresh cache. No nested CTest invocation is needed.
file(WRITE "${scratch}/offline.cmake" [=[
set(FETCHCONTENT_FULLY_DISCONNECTED ON CACHE BOOL "No downloads in configuration probes")
]=])
set(configure "${CMAKE_COMMAND}" --fresh -S "${root}" -G "${GENERATOR}"
    -C "${scratch}/offline.cmake" "-DCMAKE_CXX_COMPILER=${CXX}")

# Inspect the final target graph directly, independent of Ninja's help format.
file(WRITE "${scratch}/headless.cmake" [=[
set(CMAKE_DISABLE_FIND_PACKAGE_SDL3 ON)
#[[ Reject SDL targets even if the explicit game_core build would ignore them. ]]
function(check_headless)
    if(CIV_SIM_BUILD_DESKTOP OR TARGET SDL3::SDL3 OR TARGET platform_sdl3 OR TARGET civ_sim)
        message(FATAL_ERROR "Default configuration must be headless")
    endif()
endfunction()
cmake_language(DEFER CALL check_headless)
]=])
foreach(testing IN ITEMS ON OFF)
    set(build "${scratch}/headless-${testing}")
    execute_process(COMMAND ${configure} -B "${build}" "-DBUILD_TESTING=${testing}"
        "-DCMAKE_PROJECT_INCLUDE=${scratch}/headless.cmake" COMMAND_ERROR_IS_FATAL ANY)
    execute_process(COMMAND "${CMAKE_COMMAND}" --build "${build}" --target game_core
        COMMAND_ERROR_IS_FATAL ANY)
endforeach()

# Exercise package discovery with the same real library but without any tests.
set(build "${scratch}/desktop-no-tests")
execute_process(COMMAND ${configure} -B "${build}" -DCIV_SIM_BUILD_DESKTOP=ON
    -DBUILD_TESTING=OFF "-DSDL3_DIR=${SDL_PACKAGE}" COMMAND_ERROR_IS_FATAL ANY)
execute_process(COMMAND "${CMAKE_COMMAND}" --build "${build}" --target civ_sim
    COMMAND_ERROR_IS_FATAL ANY)

# Reject an unavailable SDL package specifically, not an arbitrary configure error.
execute_process(COMMAND ${configure} -B "${scratch}/missing" -DCIV_SIM_BUILD_DESKTOP=ON
    -DCMAKE_DISABLE_FIND_PACKAGE_SDL3=ON RESULT_VARIABLE status ERROR_VARIABLE error)
if(NOT status STREQUAL "1" OR NOT error MATCHES "SDL3 unavailable offline")
    message(FATAL_ERROR "Expected the missing SDL3 diagnostic, got ${status}: ${error}")
endif()
