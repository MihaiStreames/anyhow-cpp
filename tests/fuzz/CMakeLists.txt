# libFuzzer targets

if(NOT CMAKE_CXX_COMPILER_ID MATCHES "Clang")
  message(
    FATAL_ERROR
      "ANYHOW_BUILD_FUZZ requires clang (libFuzzer), got ${CMAKE_CXX_COMPILER_ID}"
  )
endif()

set(ANYHOW_FUZZ_SANITIZERS
    "fuzzer,address,undefined"
    CACHE STRING "-fsanitize= list for the fuzz targets (must include fuzzer)")
set(ANYHOW_FUZZ_FRAME_DEPTHS
    1 16 300
    CACHE STRING "ANYHOW_MAX_FRAMES values to build a fuzz target for")

set(ANYHOW_FUZZ_CORPUS ${CMAKE_CURRENT_SOURCE_DIR}/corpus)

set(fuzz_flags -fsanitize=${ANYHOW_FUZZ_SANITIZERS} -fno-sanitize-recover=all
               -fno-omit-frame-pointer -g -O1)
set(fuzz_link_flags -fsanitize=${ANYHOW_FUZZ_SANITIZERS})

set(fuzz_targets)

foreach(depth IN LISTS ANYHOW_FUZZ_FRAME_DEPTHS)
  set(target anyhow-fuzz-${depth})

  add_executable(${target} fuzz_anyhow.cpp)
  target_link_libraries(${target} PRIVATE anyhow::anyhow)
  target_compile_features(${target} PRIVATE cxx_std_20)
  target_compile_definitions(${target} PRIVATE ANYHOW_MAX_FRAMES=${depth})
  target_compile_options(${target} PRIVATE ${fuzz_flags})
  target_link_options(${target} PRIVATE ${fuzz_link_flags})

  # replay the committed corpus once (no mutation)
  add_test(NAME fuzz-corpus-${depth} COMMAND ${target} -runs=0
                                             ${ANYHOW_FUZZ_CORPUS})

  list(APPEND fuzz_targets ${target})
endforeach()

add_custom_target(anyhow-fuzz DEPENDS ${fuzz_targets})
