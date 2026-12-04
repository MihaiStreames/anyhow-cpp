cmake_minimum_required(VERSION 3.22)
project(
  anyhow-cpp
  VERSION 0.2.1
  DESCRIPTION "Rust's anyhow, ported to C++20."
  LANGUAGES CXX)

set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# Must precede any use of CMAKE_INSTALL_* (e.g. the install include dir below)
include(GNUInstallDirs)
include(CMakePackageConfigHelpers)

# Library target

add_library(anyhow INTERFACE)
add_library(anyhow::anyhow ALIAS anyhow)

target_include_directories(
  anyhow INTERFACE $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/src>
                   $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>)

target_compile_features(anyhow INTERFACE cxx_std_20)

# __VA_OPT__ (used by ANYHOW_ENSURE / ANYHOW_BAIL) needs the conforming
# preprocessor on MSVC
target_compile_options(anyhow
                       INTERFACE $<$<CXX_COMPILER_ID:MSVC>:/Zc:preprocessor>)

# Install rules

install(DIRECTORY src/ DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})

install(TARGETS anyhow EXPORT anyhow-targets)

install(
  EXPORT anyhow-targets
  FILE anyhow-targets.cmake
  NAMESPACE anyhow::
  DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/anyhow)

configure_package_config_file(
  cmake/anyhow-config.cmake.in ${CMAKE_CURRENT_BINARY_DIR}/anyhow-config.cmake
  INSTALL_DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/anyhow)

write_basic_package_version_file(
  ${CMAKE_CURRENT_BINARY_DIR}/anyhow-config-version.cmake
  VERSION ${PROJECT_VERSION}
  COMPATIBILITY SameMajorVersion ARCH_INDEPENDENT)

install(FILES ${CMAKE_CURRENT_BINARY_DIR}/anyhow-config.cmake
              ${CMAKE_CURRENT_BINARY_DIR}/anyhow-config-version.cmake
        DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/anyhow)

# Tests and fuzz targets (opt-in)

option(ANYHOW_BUILD_TESTS "Build anyhow-cpp tests" OFF)
option(ANYHOW_BUILD_FUZZ
       "Build libFuzzer fuzz targets (requires clang + -fsanitize=fuzzer)" OFF)

if(ANYHOW_BUILD_TESTS OR ANYHOW_BUILD_FUZZ)
  enable_testing()
endif()

if(ANYHOW_BUILD_TESTS)
  add_subdirectory(tests)
endif()

if(ANYHOW_BUILD_FUZZ)
  add_subdirectory(tests/fuzz)
endif()
