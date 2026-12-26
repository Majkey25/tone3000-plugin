cmake_minimum_required(VERSION 3.22)
project(BloodDspTrials LANGUAGES C CXX)

find_program(BLOOD_COMPILER blood REQUIRED)
set(plugin "${CMAKE_CURRENT_SOURCE_DIR}/../../plugin" CACHE PATH "TONE3000 source directory")
set(JUCE_SOURCE_DIR "" CACHE PATH "JUCE 9.0.7 checkout")
set(JUCE_MODULES_ONLY ON)
add_subdirectory("${JUCE_SOURCE_DIR}" juce EXCLUDE_FROM_ALL)
add_compile_definitions(JUCE_GLOBAL_MODULE_SETTINGS_INCLUDED=1 JUCE_USE_CURL=0 JUCE_WEB_BROWSER=0)
if(NOT MSVC)
  add_compile_options(-ffp-contract=off -fsigned-char)
endif()
add_library(modules STATIC)
target_link_libraries(modules PRIVATE juce::juce_dsp juce::juce_graphics juce::juce_data_structures)
target_compile_features(modules PRIVATE cxx_std_20)
enable_testing()
set(TRIALS "pitch;eq;gate;compressor;gui;reverb;tuner;offset;merge" CACHE STRING "Experiments to build")
foreach(unit IN LISTS TRIALS)
  set(src "${CMAKE_CURRENT_SOURCE_DIR}/${unit}")
  set(lib "${CMAKE_CURRENT_BINARY_DIR}/${CMAKE_SHARED_LIBRARY_PREFIX}${unit}${CMAKE_SHARED_LIBRARY_SUFFIX}")
  set(header "${CMAKE_CURRENT_BINARY_DIR}/${unit}_ffi.h")
  set(link "${lib}")
  if(WIN32)
    set(link "${CMAKE_CURRENT_BINARY_DIR}/${unit}.lib")
    set(importlib "${link}")
  endif()
  file(GLOB sources CONFIGURE_DEPENDS "${src}/*.blood")
  add_custom_command(
    OUTPUT "${lib}" ${importlib} "${header}"
    WORKING_DIRECTORY "${src}"
    COMMAND "${BLOOD_COMPILER}" check
    COMMAND "${BLOOD_COMPILER}" lint
    COMMAND "${BLOOD_COMPILER}" build "${unit}" --emit cdylib --emit-header "${header}"
            --release --opt 3 -o "${lib}"
    DEPENDS ${sources}
    VERBATIM)
  add_executable(${unit}_bench "${src}/bench.cpp" "${header}")
  target_compile_features(${unit}_bench PRIVATE cxx_std_20)
  target_include_directories(${unit}_bench PRIVATE
    "${CMAKE_CURRENT_BINARY_DIR}" "${plugin}/include" "${plugin}/ui" "${plugin}/src" "${JUCE_SOURCE_DIR}/modules")
  target_link_libraries(${unit}_bench PRIVATE "${link}" modules)
  add_test(NAME ${unit} COMMAND ${unit}_bench)
endforeach()

if(TARGET eq_bench)
  target_sources(eq_bench PRIVATE "${plugin}/src/BlockEq.cpp")
endif()
if(TARGET gui_bench)
  target_sources(gui_bench PRIVATE "${plugin}/ui/model/ChainState.cpp")
  target_compile_definitions(gui_bench PRIVATE GUI_BENCH_RASTER=1)
endif()
if(TARGET pitch_bench)
  find_package(Python3 REQUIRED COMPONENTS Interpreter)
  add_custom_command(
    OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/BloodPitchShift.h" "${CMAKE_CURRENT_BINARY_DIR}/BloodPitchShift.cpp"
    COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/pitch/generate.py" "${plugin}" "${CMAKE_CURRENT_BINARY_DIR}"
    DEPENDS pitch/generate.py "${plugin}/src/PitchShift.cpp" "${plugin}/include/PitchShift.h"
    VERBATIM)
  target_sources(pitch_bench PRIVATE "${plugin}/src/PitchShift.cpp" "${CMAKE_CURRENT_BINARY_DIR}/BloodPitchShift.cpp")
endif()
if(TARGET tuner_bench)
  include("${CMAKE_CURRENT_SOURCE_DIR}/tuner/bind.cmake")
endif()
foreach(unit IN ITEMS offset merge)
  if(TARGET ${unit}_bench)
    target_sources(${unit}_bench PRIVATE "${plugin}/src/StereoOffset.cpp")
  endif()
endforeach()
