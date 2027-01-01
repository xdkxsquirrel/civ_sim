cmake_minimum_required(VERSION 3.24)
project(civ_sim LANGUAGES CXX)

# Export the actual compiler invocations for clang-tidy and the build check.
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
include(CTest)

add_library(game_core STATIC src/game_core/world.cpp)
target_include_directories(game_core PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src/game_core")
target_compile_features(game_core PUBLIC cxx_std_17)
set_target_properties(game_core PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
    CXX_EXTENSIONS OFF
)

# Keep the library usable on its own without registering any test targets.
if(BUILD_TESTING)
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
