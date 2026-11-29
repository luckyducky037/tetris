cmake_minimum_required(VERSION 3.20)
project(TetrisAI LANGUAGES CXX)

option(TETRIS_BUILD_TESTS "Build unit tests" ON)
option(TETRIS_BUILD_BENCH "Build the benchmark CLI" ON)
option(TETRIS_BUILD_V1_APP "Build the v1 SFML game in src/ (needs SFML 2)" ON)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

# ---- v2: engine + AI (no dependencies beyond the C++20 standard library; WebAssembly-safe) ----
add_library(tetris_core STATIC
  core/piece.cpp
  core/board.cpp
  core/rules.cpp
  core/generator.cpp
  core/game.cpp
  ai/movement.cpp
  ai/search.cpp
  ai/features.cpp
  ai/evaluator.cpp
  ai/policy.cpp
  ai/weights_io.cpp
)
target_include_directories(tetris_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_features(tetris_core PUBLIC cxx_std_20)
if(MSVC)
  target_compile_options(tetris_core PRIVATE /W4 /permissive-)
else()
  target_compile_options(tetris_core PRIVATE -Wall -Wextra -Wpedantic)
  # No fused multiply-add contraction: evaluator scores must be bit-identical across platforms
  # (and to v1), so that the same seed gives the same game natively and in WebAssembly.
  target_compile_options(tetris_core PUBLIC -ffp-contract=off)
endif()

# Training plumbing and the benchmark protocol (use std::thread, so not part of the web build).
find_package(Threads REQUIRED)
add_library(tetris_train STATIC
  bench/protocol.cpp
  train/trainer.cpp
)
target_link_libraries(tetris_train PUBLIC tetris_core Threads::Threads)

if(TETRIS_BUILD_BENCH)
  add_executable(tetris_bench bench/bench_main.cpp)
  target_link_libraries(tetris_bench PRIVATE tetris_train)
endif()

if(TETRIS_BUILD_TESTS)
  enable_testing()
  add_executable(tetris_tests
    tests/test_main.cpp
    tests/test_piece.cpp
    tests/test_board.cpp
    tests/test_rules.cpp
    tests/test_game.cpp
    tests/test_search.cpp
    tests/test_features.cpp
    tests/test_evaluator.cpp
    tests/test_policy.cpp
    tests/test_train.cpp
    tests/test_nes.cpp
  )
  target_link_libraries(tetris_tests PRIVATE tetris_train)
  add_test(NAME tetris_tests COMMAND tetris_tests)

  # Checks v2 against the v1 code itself (src/tetris_movement.h, bench/legacy/ai_switchable.h).
  add_executable(tetris_legacy_tests tests/test_main.cpp tests/legacy_equivalence.cpp)
  target_link_libraries(tetris_legacy_tests PRIVATE tetris_train)
  target_compile_definitions(tetris_legacy_tests PRIVATE TETRIS_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
  if(NOT MSVC)
    set_source_files_properties(tests/legacy_equivalence.cpp PROPERTIES COMPILE_OPTIONS "-w")
  endif()
  add_test(NAME tetris_legacy_tests COMMAND tetris_legacy_tests WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
endif()

# ---- v1 game (unchanged sources in src/) ----
if(TETRIS_BUILD_V1_APP)
  if(APPLE AND NOT DEFINED SFML_DIR AND NOT DEFINED ENV{SFML_DIR}
     AND EXISTS "/opt/homebrew/Cellar/sfml@2/2.6.2/lib/cmake/SFML")
    set(SFML_DIR "/opt/homebrew/Cellar/sfml@2/2.6.2/lib/cmake/SFML")
  endif()
  find_package(SFML 2 COMPONENTS graphics window system QUIET)
  if(SFML_FOUND)
    add_executable(Tetris src/main.cpp)
    set_target_properties(Tetris PROPERTIES CXX_STANDARD 17 CXX_STANDARD_REQUIRED ON)
    if(APPLE)
      set_target_properties(Tetris PROPERTIES OSX_ARCHITECTURES arm64)
      target_include_directories(Tetris PRIVATE /opt/homebrew/include)
    endif()
    target_link_libraries(Tetris sfml-graphics sfml-window sfml-system)
  else()
    message(STATUS "SFML 2 not found: skipping the v1 game (set TETRIS_BUILD_V1_APP=OFF to silence)")
  endif()
endif()
