cmake_minimum_required(VERSION 3.16)
project(MiniOS LANGUAGES CXX)

if(NOT CMAKE_SYSTEM_NAME STREQUAL "Linux")
    message(FATAL_ERROR "MiniOS targets Linux and WSL2")
endif()

option(MINIOS_SANITIZERS "Enable AddressSanitizer and UndefinedBehaviorSanitizer" OFF)

add_library(minios_core
    src/machine/cpu.cpp src/machine/assembler.cpp src/machine/host.cpp
    src/kernel/kernel.cpp src/kernel/config.cpp src/processes/process.cpp
    src/scheduler/scheduler.cpp src/interrupts/interrupts.cpp
    src/threads/thread.cpp src/synchronization/sync.cpp
    src/syscall/syscall.cpp src/syscall/user_io.cpp
    src/filesystem/disk.cpp src/filesystem/format.cpp src/filesystem/filesystem.cpp
    src/syscall/files.cpp src/memory/memory.cpp
    src/ipc/pipes.cpp src/ipc/channels.cpp src/synchronization/deadlocks.cpp)
target_include_directories(minios_core PUBLIC include)
target_compile_features(minios_core PUBLIC cxx_std_17)
set_target_properties(minios_core PROPERTIES CXX_EXTENSIONS OFF)
target_compile_definitions(minios_core PUBLIC MINIOS_PROJECT_ROOT="${CMAKE_CURRENT_SOURCE_DIR}")
target_compile_options(minios_core PUBLIC -Wall -Wextra -Wpedantic -Wconversion -Wshadow)
if(MINIOS_SANITIZERS)
    if(NOT CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
        message(FATAL_ERROR "MINIOS_SANITIZERS requires GCC or Clang on Linux/WSL2")
    endif()
    target_compile_options(minios_core PUBLIC -fsanitize=address,undefined -fno-omit-frame-pointer)
    target_link_options(minios_core PUBLIC -fsanitize=address,undefined)
endif()

add_executable(minios main.cpp src/shell/shell.cpp)
target_link_libraries(minios PRIVATE minios_core)

add_executable(minios_bench benchmarks/main.cpp)
target_link_libraries(minios_bench PRIVATE minios_core)

include(CTest)
if(BUILD_TESTING)
    function(add_minios_test suite target)
        add_executable(${target} tests/${suite}.cpp)
        target_link_libraries(${target} PRIVATE minios_core)
        add_test(NAME ${suite} COMMAND ${target})
    endfunction()

    add_minios_test(machine machine_tests)
    add_minios_test(scheduling scheduling_tests)
    add_minios_test(synchronization synchronization_tests)
    add_minios_test(syscalls syscall_tests)
    add_minios_test(memory memory_tests)
    add_minios_test(filesystem filesystem_tests)
    add_minios_test(isolation isolation_tests)
    add_minios_test(advanced advanced_tests)
    add_test(NAME shell COMMAND ${CMAKE_COMMAND}
        "-DMINIOS=$<TARGET_FILE:minios>" "-DWORK=${CMAKE_CURRENT_BINARY_DIR}"
        "-DPROJECT_ROOT=${CMAKE_CURRENT_SOURCE_DIR}" -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/shell.cmake")
endif()
