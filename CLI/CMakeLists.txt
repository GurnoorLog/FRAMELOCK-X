cmake_minimum_required(VERSION 3.20)
project(framelock_cli LANGUAGES C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

set(FRAMELOCK_CORE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../core")
set(FRAMELOCK_QNX_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../qnx")

set(FRAMELOCK_CLI_SOURCES
    src/main.c
    src/json.c
    src/jsonw.c
    src/recording.c
    src/render.c
    src/scenario.c
    src/live.c
    "${FRAMELOCK_CORE_DIR}/se2.c"
    "${FRAMELOCK_CORE_DIR}/verifier.c"
)

if(CMAKE_SYSTEM_NAME STREQUAL "QNX")
    list(APPEND FRAMELOCK_CLI_SOURCES "${FRAMELOCK_QNX_DIR}/ipc.c")
endif()

add_executable(framelock ${FRAMELOCK_CLI_SOURCES})
target_include_directories(framelock PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/include"
    "${FRAMELOCK_CORE_DIR}"
)

if(CMAKE_SYSTEM_NAME STREQUAL "QNX")
    target_include_directories(framelock PRIVATE "${FRAMELOCK_QNX_DIR}")
    target_compile_definitions(framelock PRIVATE _QNX_SOURCE)
endif()

if(NOT WIN32)
    target_link_libraries(framelock PRIVATE m)
endif()

if(MSVC)
    target_compile_options(framelock PRIVATE /W4 /WX /fp:strict)
    target_compile_definitions(framelock PRIVATE _CRT_SECURE_NO_WARNINGS)
elseif(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(framelock PRIVATE -Wall -Wextra -Wpedantic -Werror -fno-fast-math)
endif()

enable_testing()
find_package(Python3 COMPONENTS Interpreter)
if(Python3_Interpreter_FOUND)
    add_test(NAME framelock.cli
        COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_cli.py"
                --cli $<TARGET_FILE:framelock>)
endif()
