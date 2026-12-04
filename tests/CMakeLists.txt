include(FetchContent)

FetchContent_Declare(
  googletest
  GIT_REPOSITORY https://github.com/google/googletest.git
  GIT_TAG v1.15.2)

set(gtest_force_shared_crt
    ON
    CACHE BOOL "" FORCE)
set(BUILD_GMOCK
    OFF
    CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(googletest)

# Unit tests

set(ANYHOW_TEST_SOURCES test_expected.cpp test_context.cpp test_fmt.cpp
                        test_scope_guard.cpp test_macros.cpp test_failure.cpp)

add_executable(anyhow-tests ${ANYHOW_TEST_SOURCES})

target_link_libraries(anyhow-tests PRIVATE anyhow::anyhow GTest::gtest_main)
set_target_properties(anyhow-tests PROPERTIES CXX_STANDARD 20
                                              CXX_STANDARD_REQUIRED ON)
target_compile_definitions(anyhow-tests PRIVATE ANYHOW_SHORT_MACROS)

target_include_directories(anyhow-tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})

include(GoogleTest)
gtest_discover_tests(anyhow-tests)
