cmake_minimum_required(VERSION 3.22)
project(BloodReverbTrial LANGUAGES C CXX)

find_program(BLOOD_COMPILER blood REQUIRED)
set(plugin "${CMAKE_CURRENT_SOURCE_DIR}/../../../plugin" CACHE PATH "TONE3000 source directory")
set(JUCE_SOURCE_DIR "" CACHE PATH "JUCE 9.0.7 checkout")
set(JUCE_MODULES_ONLY ON)
add_subdirectory("${JUCE_SOURCE_DIR}" juce EXCLUDE_FROM_ALL)
add_compile_definitions(JUCE_GLOBAL_MODULE_SETTINGS_INCLUDED=1 JUCE_USE_CURL=0 JUCE_WEB_BROWSER=0)
if(NOT MSVC)
  add_compile_options(-ffp-contract=off -fsigned-char)
endif()
enable_testing()
set(unit reverb)
set(src "${CMAKE_CURRENT_SOURCE_DIR}")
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
  "${CMAKE_CURRENT_BINARY_DIR}" "${plugin}/include")
target_link_libraries(${unit}_bench PRIVATE "${link}" juce::juce_dsp)
add_test(NAME ${unit} COMMAND ${unit}_bench)


# Parameterise only the convolver type. Keep the actual ring buffers, worker
# wakeup, fallback, mixing and reset code in both test paths.
set(worker "${plugin}/include/IrTail.h")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${worker}")
file(READ "${worker}" code)
string(REPLACE "class IrTail :" "template<typename TailProcessor>\nclass IrTail :" code "${code}")
string(REPLACE "juce::dsp::Convolution" "TailProcessor" code "${code}")
file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/TrialTail.h" CONTENT "@code@" @ONLY)
