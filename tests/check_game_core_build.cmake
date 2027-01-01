cmake_minimum_required(VERSION 3.24)

# Check the target's actual output, including platform-specific names and paths.
if(NOT TARGET_TYPE STREQUAL "STATIC_LIBRARY" OR
   NOT EXISTS "${ARCHIVE}" OR IS_DIRECTORY "${ARCHIVE}")
    message(FATAL_ERROR "Expected a game_core static archive at '${ARCHIVE}'")
endif()
file(SIZE "${ARCHIVE}" archive_bytes)
if(archive_bytes EQUAL 0)
    message(FATAL_ERROR "Empty game_core archive at '${ARCHIVE}'")
endif()

# Reject fallback dialects and extensions even on a compiler defaulting to C++17.
if(NOT STANDARD STREQUAL "17" OR NOT REQUIRED STREQUAL "ON" OR
   NOT EXTENSIONS STREQUAL "OFF")
    message(FATAL_ERROR "game_core must require ISO C++17 with extensions off")
endif()

# Fail before iterating over an empty or malformed compilation database.
file(READ "${DATABASE}" commands)
string(JSON kind TYPE "${commands}")
string(JSON count LENGTH "${commands}")
if(NOT kind STREQUAL "ARRAY" OR count EQUAL 0)
    message(FATAL_ERROR "Expected a nonempty compilation database at '${DATABASE}'")
endif()

# Match the full path so an unrelated world.cpp cannot satisfy the check.
file(REAL_PATH "${WORLD_SOURCE}" expected_source)
math(EXPR last "${count} - 1")
foreach(index RANGE 0 ${last})
    string(JSON source GET "${commands}" ${index} file)
    string(JSON directory GET "${commands}" ${index} directory)
    file(REAL_PATH "${source}" resolved BASE_DIRECTORY "${directory}")
    # Ignore other translation units in the project.
    if(NOT resolved STREQUAL expected_source)
        continue()
    endif()

    # A later language flag can override the dialect requested by the target.
    string(JSON command GET "${commands}" ${index} command)
    string(REGEX MATCHALL "(^|[ \t])(-std=|/std:)[^ \t]+" dialects "${command}")
    if(NOT dialects)
        message(FATAL_ERROR "Missing C++ dialect when compiling '${source}'")
    endif()
    list(GET dialects -1 effective_dialect)
    if(NOT effective_dialect MATCHES "(-std=|/std:)c[+][+]17$")
        message(FATAL_ERROR "Expected ISO C++17 when compiling '${source}'")
    endif()
    return()
endforeach()
message(FATAL_ERROR "No compile entry for '${expected_source}' in '${DATABASE}'")
