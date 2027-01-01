cmake_minimum_required(VERSION 3.24)

# Pin the policy independently so deleting a flag from the target fails this test.
set(required_options
    -fno-exceptions -fno-rtti -Wall -Wextra -Wpedantic -Werror
    -Wconversion -Wsign-conversion -Wdouble-promotion -Wshadow
    -Wold-style-cast -Wnull-dereference -Wformat=2 -Wundef -Wswitch-enum
)

#[[
  Check a compiler command for a core source or the public consumer.
  Return an empty diagnostic on success or identify the first policy violation.
]]
function(check_command command role diagnostic)
    separate_arguments(tokens NATIVE_COMMAND "${command}")
    set(problem "")

    # An empty consumer entry cannot establish that the options stayed private.
    if(NOT tokens)
        set(${diagnostic} "empty compile command" PARENT_SCOPE)
        return()
    endif()

    # Compare complete tokens so -Werror=... cannot satisfy -Werror.
    foreach(option IN LISTS required_options)
        if(role STREQUAL "core" AND NOT option IN_LIST tokens)
            set(problem "missing ${option}")
            break()
        elseif(role STREQUAL "consumer" AND option IN_LIST tokens)
            set(problem "leaked ${option}")
            break()
        endif()
    endforeach()

    # Reject contradictory switches even when all the required tokens remain.
    if(role STREQUAL "core" AND NOT problem)
        foreach(token IN LISTS tokens)
            if(token MATCHES "^(-fexceptions|-frtti|-fpermissive|-w|-Wformat=[01])$"
               OR token MATCHES "^-Wno-")
                set(problem "conflicting ${token}")
                break()
            endif()
        endforeach()
    endif()
    set(${diagnostic} "${problem}" PARENT_SCOPE)
endfunction()

#[[
  Check all declared core translation units and the consumer in a Ninja
  compilation database. Missing entries and malformed inputs fail the test.
]]
function(check_database database)
    # Derive the expected files from the target, independently of the database.
    set(sources "")
    foreach(source IN LISTS CORE_SOURCES)
        # Public headers can also appear in SOURCES but have no compile command.
        if(source MATCHES "[.](cpp|cxx|cc|C|c[+][+]|CPP)$")
            file(REAL_PATH "${source}" path BASE_DIRECTORY "${CORE_ROOT}")
            list(APPEND sources "${path}")
        endif()
    endforeach()
    if(NOT sources OR NOT CONSUMER)
        message(FATAL_ERROR "Expected game_core sources and a consumer probe")
    endif()
    file(REAL_PATH "${CONSUMER}" probe)
    set(missing ${sources} "${probe}")

    # Validate the shape before calculating an inclusive range of entries.
    string(JSON kind TYPE "${database}")
    string(JSON count LENGTH "${database}")
    if(NOT kind STREQUAL "ARRAY" OR count EQUAL 0)
        message(FATAL_ERROR "Expected a nonempty compilation database")
    endif()
    math(EXPR last "${count} - 1")
    foreach(index RANGE 0 ${last})
        string(JSON source GET "${database}" ${index} file)
        string(JSON directory GET "${database}" ${index} directory)
        file(REAL_PATH "${source}" path BASE_DIRECTORY "${directory}")

        # Check every matching entry, including repeated compilations of a file.
        if(path IN_LIST sources)
            set(role core)
        elseif(path STREQUAL probe)
            set(role consumer)
        else()
            continue()
        endif()
        string(JSON command GET "${database}" ${index} command)
        check_command("${command}" "${role}" problem)
        # Fail on the offending file before marking it as covered.
        if(problem)
            message(FATAL_ERROR "${path}: ${problem}")
        endif()
        list(REMOVE_ITEM missing "${path}")
    endforeach()
    # A removed compile entry must not shrink the set of expected sources.
    if(missing)
        message(FATAL_ERROR "Missing compile entries for ${missing}")
    endif()
endfunction()

#[[
  Check an isolated command fixture against the expected diagnostic.
  Fail if the command passes unexpectedly or fails for a different reason.
]]
function(expect_rejection command role expected)
    check_command("${command}" "${role}" problem)
    # Require the intended error so an unrelated failure cannot pass the fixture.
    if(NOT problem STREQUAL expected)
        message(FATAL_ERROR "Expected '${expected}', got '${problem}' for ${command}")
    endif()
endfunction()

file(READ "${DATABASE}" commands)
check_database("${commands}")

# Exercise failure paths without modifying the exported database.
string(JOIN " " valid c++ ${required_options})
string(REPLACE "-Werror" "-Werror=conversion" partial "${valid}")
expect_rejection("${partial}" core "missing -Werror")
expect_rejection("c++ -fno-rtti" consumer "leaked -fno-rtti")
expect_rejection("" consumer "empty compile command")
# Keep each override isolated so none can mask another.
foreach(override IN ITEMS -fexceptions -frtti -Wno-error -Wno-switch-enum -Wformat=1 -w)
    expect_rejection("${valid} ${override}" core "conflicting ${override}")
endforeach()
