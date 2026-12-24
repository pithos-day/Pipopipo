cmake_minimum_required(VERSION 3.25)
project(pipopipo VERSION 0.1.0 LANGUAGES C CXX)

if(NOT CMAKE_SYSTEM_NAME STREQUAL "Linux")
  message(FATAL_ERROR "Pipopipo は Linux 専用です")
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

include(CTest)
find_package(X11 REQUIRED)
include(cmake/Dependencies.cmake)

add_library(pipopipo_warnings INTERFACE)
target_compile_options(pipopipo_warnings INTERFACE -Wall -Wextra -Wpedantic -Wshadow)

# JUCE に依存しない部分。単体テストの対象
add_library(pipopipo_core STATIC
  src/core/analysis.cpp
  src/core/curve.cpp
  src/core/ending.cpp
  src/core/file.cpp
  src/core/filter.cpp
  src/core/instrument.cpp
  src/core/layer.cpp
  src/core/loudness.cpp
  src/core/master.cpp
  src/core/midi.cpp
  src/core/pitch.cpp
  src/core/reverb.cpp
  src/core/score.cpp
  src/core/score_reader.cpp
  src/core/sfizz_preset.cpp
  src/core/signal.cpp
  src/core/tempo.cpp)
target_include_directories(pipopipo_core PUBLIC src)
target_link_libraries(pipopipo_core PRIVATE pipopipo_warnings nlohmann_json::nlohmann_json)

# JUCE のモジュールは独立したライブラリにまとめ、自分のコードにだけ警告を効かせる
add_library(pipopipo_juce STATIC)
target_link_libraries(pipopipo_juce PRIVATE juce::juce_audio_utils juce::juce_recommended_config_flags)
target_compile_options(pipopipo_juce PRIVATE -w)
target_compile_definitions(
  pipopipo_juce
  PUBLIC JUCE_GLOBAL_MODULE_SETTINGS_INCLUDED=1
         JUCE_STANDALONE_APPLICATION=1
         JUCE_PLUGINHOST_VST3=1
         # 読み込みやレンダリングの合間に、プラグインからの要求を処理するため
         JUCE_MODAL_LOOPS_PERMITTED=1
         JUCE_WEB_BROWSER=0
         JUCE_USE_CURL=0
  INTERFACE $<TARGET_PROPERTY:pipopipo_juce,COMPILE_DEFINITIONS>)
target_include_directories(pipopipo_juce SYSTEM
                           INTERFACE $<TARGET_PROPERTY:pipopipo_juce,INCLUDE_DIRECTORIES>)

add_library(pipopipo_host STATIC
  src/host/audio_file.cpp
  src/host/checker.cpp
  src/host/editor.cpp
  src/host/environment.cpp
  src/host/plugin_host.cpp
  src/host/renderer.cpp
  src/host/worker_pool.cpp
  src/host/x11_window.cpp)
target_link_libraries(pipopipo_host PRIVATE pipopipo_warnings X11::X11 PUBLIC pipopipo_core pipopipo_juce)

add_executable(pipopipo src/main.cpp)
target_compile_definitions(pipopipo PRIVATE PIPOPIPO_VERSION="${PROJECT_VERSION}")
target_link_libraries(pipopipo PRIVATE pipopipo_warnings pipopipo_host CLI11::CLI11)

if(BUILD_TESTING)
  add_executable(unit_tests
    tests/analysis_test.cpp
    tests/audio_file_test.cpp
    tests/checker_test.cpp
    tests/ending_test.cpp
    tests/instrument_test.cpp
    tests/layer_test.cpp
    tests/master_test.cpp
    tests/pitch_test.cpp
    tests/reverb_test.cpp
    tests/score_test.cpp
    tests/tempo_test.cpp
    tests/worker_pool_test.cpp)
  target_link_libraries(unit_tests PRIVATE pipopipo_warnings pipopipo_host Catch2::Catch2WithMain)
  include(Catch)
  catch_discover_tests(unit_tests)

  add_test(NAME cli.version COMMAND pipopipo --version)
endif()
