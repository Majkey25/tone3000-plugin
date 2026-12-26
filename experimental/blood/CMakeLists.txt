cmake_minimum_required(VERSION 3.22)
project(BloodDspBench LANGUAGES C CXX)

# Intentionally separate from the plugin build. Reuse its JUCE revision.
set(JUCE_SOURCE_DIR "" CACHE PATH "JUCE 9.0.7 source directory")
if(NOT EXISTS "${JUCE_SOURCE_DIR}/modules/juce_dsp/juce_dsp.h")
  message(FATAL_ERROR "Set JUCE_SOURCE_DIR to a JUCE 9.0.7 checkout")
endif()
set(JUCE_MODULES_ONLY ON)
add_subdirectory("${JUCE_SOURCE_DIR}" juce EXCLUDE_FROM_ALL)
find_program(BLOOD_COMPILER blood REQUIRED)
set(plugin "${CMAKE_CURRENT_SOURCE_DIR}/../../plugin")
if(NOT EXISTS "${plugin}/AudioDSPTools/dsp/ResamplingContainer/ResamplingContainer.h")
  message(FATAL_ERROR "Initialize the plugin/AudioDSPTools submodule")
endif()

if(NOT MSVC)
  # The pinned WDL headers require signed char on arm64 too.
  add_compile_options(-fsigned-char)
endif()

enable_testing()
foreach(unit IN ITEMS ir oversampling resampling)
  set(src "${CMAKE_CURRENT_SOURCE_DIR}/${unit}")
  set(lib "${CMAKE_CURRENT_BINARY_DIR}/${CMAKE_SHARED_LIBRARY_PREFIX}${unit}${CMAKE_SHARED_LIBRARY_SUFFIX}")
  set(header "${CMAKE_CURRENT_BINARY_DIR}/${unit}_ffi.h")
  if(WIN32)
    set(link "${CMAKE_CURRENT_BINARY_DIR}/${unit}.lib")
    set(outputs "${lib}" "${link}")
  else()
    set(link "${lib}")
    set(outputs "${lib}")
  endif()
  file(GLOB sources CONFIGURE_DEPENDS "${src}/*.blood")
  add_custom_command(
    OUTPUT ${outputs} "${header}"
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
    "${CMAKE_CURRENT_BINARY_DIR}" "${plugin}/include" "${plugin}/AudioDSPTools")
  target_link_libraries(${unit}_bench PRIVATE "${link}")
  add_test(NAME ${unit} COMMAND ${unit}_bench)
endforeach()

target_compile_definitions(ir_bench PRIVATE
  JUCE_GLOBAL_MODULE_SETTINGS_INCLUDED=1 JUCE_USE_CURL=0 JUCE_WEB_BROWSER=0)
target_link_libraries(ir_bench PRIVATE juce::juce_dsp)
