cmake_minimum_required(VERSION 3.20)  # ctest --test-dir needs 3.20
project(sahuji_cashier VERSION 2.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

find_package(OpenSSL REQUIRED COMPONENTS Crypto)

add_library(sahuji_core INTERFACE)
target_include_directories(sahuji_core INTERFACE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(sahuji_core INTERFACE OpenSSL::Crypto)
if(MSVC)
  target_compile_options(sahuji_core INTERFACE /W4 /permissive-)
else()
  target_compile_options(sahuji_core INTERFACE -Wall -Wextra -Wpedantic)
endif()

add_executable(sahuji sahuji.cpp)
target_link_libraries(sahuji PRIVATE sahuji_core)

option(SAHUJI_BUILD_TESTS "Build the test suite" ON)
if(SAHUJI_BUILD_TESTS)
  enable_testing()
  add_executable(sahuji_tests tests/test_main.cpp)
  target_link_libraries(sahuji_tests PRIVATE sahuji_core)
  add_test(NAME unit_and_scripted COMMAND sahuji_tests)

  # Drives the real binary through a pipe (POSIX shells only).
  find_program(BASH_EXECUTABLE bash)
  if(BASH_EXECUTABLE AND NOT WIN32)
    add_test(NAME cli_smoke COMMAND ${BASH_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/cli_smoke.sh $<TARGET_FILE:sahuji>)
  endif()
endif()
