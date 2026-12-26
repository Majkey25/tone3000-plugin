cmake_minimum_required(VERSION 3.22)
project(BloodResamplingBench LANGUAGES CXX)

find_program(BLOOD_COMPILER blood REQUIRED)
set(plugin "${CMAKE_CURRENT_SOURCE_DIR}/../../plugin")
if(NOT EXISTS "${plugin}/AudioDSPTools/dsp/ResamplingContainer/ResamplingContainer.h")
  message(FATAL_ERROR "Initialize the plugin/AudioDSPTools submodule")
endif()

set(lib "${CMAKE_CURRENT_BINARY_DIR}/${CMAKE_SHARED_LIBRARY_PREFIX}resampling${CMAKE_SHARED_LIBRARY_SUFFIX}")
set(header "${CMAKE_CURRENT_BINARY_DIR}/resampling_ffi.h")
set(link "${lib}")
if(WIN32)
  set(link "${CMAKE_CURRENT_BINARY_DIR}/resampling.lib")
  set(importlib "${link}")
endif()
add_custom_command(
  OUTPUT "${lib}" ${importlib} "${header}"
  WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/resampling"
  COMMAND "${BLOOD_COMPILER}" check
  COMMAND "${BLOOD_COMPILER}" lint
  COMMAND "${BLOOD_COMPILER}" build resampling --emit cdylib --emit-header "${header}"
          --release --opt 3 -o "${lib}"
  DEPENDS resampling/package.blood resampling/package.lock
          resampling/resampling.blood resampling/resampling_tests.blood
  VERBATIM)
add_executable(resampling_bench resampling/bench.cpp "${header}")
target_compile_features(resampling_bench PRIVATE cxx_std_20)
target_include_directories(resampling_bench PRIVATE
  "${CMAKE_CURRENT_BINARY_DIR}" "${plugin}/include" "${plugin}/AudioDSPTools")
if(NOT MSVC)
  # As in the project root, WDL needs signed char on arm64.
  target_compile_options(resampling_bench PRIVATE -fsigned-char)
endif()
target_link_libraries(resampling_bench PRIVATE "${link}")
enable_testing()
add_test(NAME resampling COMMAND resampling_bench)
