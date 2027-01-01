cmake_minimum_required(VERSION 3.24)

get_filename_component(root "${CMAKE_CURRENT_LIST_DIR}/.." ABSOLUTE)
find_program(clang_format NAMES clang-format REQUIRED)
find_program(clang_tidy NAMES clang-tidy REQUIRED)
set(format "${clang_format}" --dry-run --Werror)
set(tidy "${clang_tidy}" "--config-file=${root}/.clang-tidy" "--warnings-as-errors=*")

# Both scripts take the project root and the rules file as positional arguments.
set(rules "${root}/.ai/boundary-rules.json")
if(WIN32)
    find_program(shell NAMES powershell REQUIRED)
    set(boundary "${shell}" -NoProfile -ExecutionPolicy Bypass -File "${root}/scripts/check-boundary.ps1")
else()
    find_program(shell NAMES bash REQUIRED)
    set(boundary "${shell}" "${root}/scripts/check-boundary.sh")
endif()

# Discover files at test time so newly added code cannot evade the checks.
file(GLOB_RECURSE files LIST_DIRECTORIES false RELATIVE "${root}" "${root}/src/*" "${root}/tests/*")
list(FILTER files INCLUDE REGEX "[.](c|cc|cpp|cxx|C|CPP|c[+][+]|h|hh|hpp|hxx|inl|ipp)$")
set(core_sources ${files})
list(FILTER core_sources INCLUDE REGEX "^src/game_core/.*[.](cc|cpp|cxx|C|CPP|c[+][+])$")
if(NOT files OR NOT core_sources)
    message(FATAL_ERROR "Expected C++ files to format and core sources to analyze under src/game_core")
endif()

# clang-tidy can infer flags from a different file. Require explicit coverage
# for each translation unit before relying on its results.
file(READ "${BUILD_DIR}/compile_commands.json" commands)
string(JSON kind TYPE "${commands}")
string(JSON count LENGTH "${commands}")
if(NOT kind STREQUAL "ARRAY" OR count EQUAL 0)
    message(FATAL_ERROR "Expected a nonempty compilation database in ${BUILD_DIR}")
endif()
set(missing ${core_sources})
math(EXPR last "${count} - 1")
foreach(index RANGE 0 ${last})
    # One malformed Ninja entry can cause clang-tidy to run without any flags.
    string(JSON entry GET "${commands}" ${index})
    foreach(field IN ITEMS file directory command)
        string(JSON type TYPE "${entry}" ${field})
        string(JSON value GET "${entry}" ${field})
        if(NOT type STREQUAL "STRING" OR NOT value MATCHES "[^ \t\r\n]")
            message(FATAL_ERROR "Invalid ${field} in compile entry ${index}")
        endif()
        set(entry_${field} "${value}")
    endforeach()
    file(REAL_PATH "${entry_file}" absolute BASE_DIRECTORY "${entry_directory}")
    file(RELATIVE_PATH relative "${root}" "${absolute}")
    list(REMOVE_ITEM missing "${relative}")
endforeach()
if(missing)
    message(FATAL_ERROR "Missing compile entries for ${missing} in ${BUILD_DIR}")
endif()

# Propagate tool diagnostics and stop at the first failed check.
execute_process(COMMAND ${format} ${files} WORKING_DIRECTORY "${root}" COMMAND_ERROR_IS_FATAL ANY)
execute_process(COMMAND ${boundary} "${root}" "${rules}" COMMAND_ERROR_IS_FATAL ANY)
message(STATUS "Analyzing ${core_sources}")
execute_process(COMMAND ${tidy} -p "${BUILD_DIR}" ${core_sources}
    WORKING_DIRECTORY "${root}" COMMAND_ERROR_IS_FATAL ANY)

#[[
  Run the command following the expected diagnostic pattern against a bad fixture.
  Fail on success, process launch errors or any unrelated reason for rejection.
]]
function(expect_rejection pattern)
    execute_process(COMMAND ${ARGN} RESULT_VARIABLE status OUTPUT_VARIABLE log ERROR_VARIABLE log)
    # Require the exact violation so a broken tool cannot satisfy a negative test.
    if(NOT status STREQUAL "1" OR NOT log MATCHES "${pattern}")
        message(FATAL_ERROR "Expected '${pattern}', got exit ${status} from ${ARGN}\n${log}")
    endif()
    message(STATUS "Rejected fixture matching ${pattern}")
endfunction()

# Keep all probes outside the source tree and the real compilation database.
# Explicit compiler flags prevent clang-tidy from searching parent directories.
set(scratch "${BUILD_DIR}/quality-fixtures")
set(probe "${scratch}/sample/src/game_core/probe.cpp")
file(MAKE_DIRECTORY "${scratch}/sample/src/game_core" "${scratch}/empty/src/game_core" "${scratch}/missing")
file(WRITE "${probe}" "constexpr const int *pointer = nullptr;\n")
execute_process(COMMAND ${format} "${probe}" COMMAND_ERROR_IS_FATAL ANY)
execute_process(COMMAND ${tidy} "${probe}" -- -std=c++17 COMMAND_ERROR_IS_FATAL ANY)
execute_process(COMMAND ${boundary} "${scratch}/sample" "${rules}" COMMAND_ERROR_IS_FATAL ANY)

# Change one property at a time and check the diagnostic on the offending line.
file(WRITE "${probe}" "constexpr  const int *pointer=nullptr;\n")
expect_rejection("probe[.]cpp:1:.*clang-format" ${format} "${probe}")
file(WRITE "${probe}" "constexpr const int *pointer = 0;\n")
expect_rejection("probe[.]cpp:1:.*modernize-use-nullptr" ${tidy} "${probe}" -- -std=c++17)
file(WRITE "${probe}" "#include <SDL3/SDL.h>\n")
expect_rejection("probe[.]cpp:1 .*Keep SDL3" ${boundary} "${scratch}/sample" "${rules}")

# Missing and present-but-empty core directories must both fail isolation.
foreach(case IN ITEMS empty missing)
    expect_rejection("No matching files found under configured paths: src/game_core"
        ${boundary} "${scratch}/${case}" "${rules}")
endforeach()
