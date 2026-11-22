cmake_minimum_required(VERSION 3.20)
project(FRAMELOCK_X LANGUAGES C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)
option(FRAMELOCK_SANITIZERS "Enable AddressSanitizer and UndefinedBehaviorSanitizer" OFF)
option(FRAMELOCK_MSVC_ASAN "Enable AddressSanitizer with MSVC" OFF)

add_library(framelock_se2 STATIC core/se2.c)
target_include_directories(framelock_se2 PUBLIC core)

enable_testing()
add_executable(se2_tests tests/test_se2.c)
target_link_libraries(se2_tests PRIVATE framelock_se2)
add_library(framelock_verifier STATIC core/verifier.c)
target_link_libraries(framelock_verifier PUBLIC framelock_se2)
add_executable(verifier_tests tests/test_verifier.c)
target_link_libraries(verifier_tests PRIVATE framelock_verifier)
add_executable(framelock_replay tools/replay.c)
target_link_libraries(framelock_replay PRIVATE framelock_verifier)
if(MSVC)
    target_compile_definitions(framelock_replay PRIVATE _CRT_SECURE_NO_WARNINGS)
endif()

if(NOT WIN32)
    target_link_libraries(framelock_se2 PUBLIC m)
endif()

set(framelock_targets framelock_se2 framelock_verifier se2_tests verifier_tests framelock_replay)
set(framelock_executables se2_tests verifier_tests framelock_replay)
foreach(target IN LISTS framelock_targets)
    if(MSVC)
        target_compile_options(${target} PRIVATE /W4 /WX /fp:strict)
    elseif(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
        target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic -Werror -fno-fast-math)
    endif()
endforeach()

if(FRAMELOCK_SANITIZERS)
    if(MSVC OR NOT CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
        message(FATAL_ERROR "Select a GCC/Clang toolchain with ASan and UBSan runtimes")
    endif()
    foreach(target IN LISTS framelock_targets)
        target_compile_options(${target} PRIVATE
            -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer)
    endforeach()
    foreach(target IN LISTS framelock_executables)
        target_link_options(${target} PRIVATE -fsanitize=address,undefined)
    endforeach()
endif()

if(FRAMELOCK_MSVC_ASAN)
    if(NOT CMAKE_C_COMPILER_ID STREQUAL "MSVC")
        message(FATAL_ERROR "FRAMELOCK_MSVC_ASAN requires Microsoft Visual C")
    endif()
    foreach(target IN LISTS framelock_targets)
        target_compile_options(${target} PRIVATE /fsanitize=address /Z7)
    endforeach()
    foreach(target IN LISTS framelock_executables)
        target_link_options(${target} PRIVATE /DEBUG /INCREMENTAL:NO)
    endforeach()
endif()

foreach(case identity translation rotation composition inverse angles nonfinite overflow null_output)
    add_test(NAME se2.${case} COMMAND se2_tests ${case})
endforeach()

add_test(NAME verifier.core COMMAND verifier_tests)
foreach(case deterministic malformed)
    add_test(NAME replay.${case} COMMAND ${CMAKE_COMMAND}
        -DCASE=${case}
        -DCLI=$<TARGET_FILE:framelock_replay>
        -DCONFIG=${CMAKE_CURRENT_SOURCE_DIR}/core/verifier.defaults.toml
        -DFIXTURE=${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/recovery.flx
        -DWORK=${CMAKE_CURRENT_BINARY_DIR}/replay-${case}
        -P ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_replay.cmake)
endforeach()
