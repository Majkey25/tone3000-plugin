# Opt-in only. Keep the toolchain and archive out of ordinary plugin builds.
cmake_minimum_required(VERSION 3.22)
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    project(BloodTunerBench LANGUAGES C CXX)
    set(JUCE_MODULES_ONLY ON)
    add_subdirectory("${JUCE_SOURCE_DIR}" juce EXCLUDE_FROM_ALL)
endif()
if(NOT CMAKE_SYSTEM_NAME STREQUAL "Linux" OR CMAKE_CROSSCOMPILING OR
   NOT CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|aarch64)$")
    message(FATAL_ERROR "The experimental Blood tuner requires native Linux x86-64 or arm64")
endif()

find_program(BLOOD_COMPILER blood REQUIRED)
set(archive "${CMAKE_CURRENT_BINARY_DIR}/libt3k_yin.a")
set(header "${CMAKE_CURRENT_BINARY_DIR}/tuner_ffi.h")
add_custom_command(
    OUTPUT "${archive}" "${header}"
    WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
    COMMAND "${BLOOD_COMPILER}" check
    COMMAND "${BLOOD_COMPILER}" lint
    COMMAND "${CMAKE_COMMAND}" -E env BLOOD_CPU=generic
            "${BLOOD_COMPILER}" build tuner --emit staticlib --emit-header "${header}"
            --rt-prefix t3k_tuner --release --opt 3 -o "${archive}"
    DEPENDS package.blood package.lock tuner.blood tuner_tests.blood
    VERBATIM)
add_custom_target(blood_yin DEPENDS "${archive}" "${header}")
add_library(blood_tuner INTERFACE)
add_dependencies(blood_tuner blood_yin)
target_include_directories(blood_tuner INTERFACE "${CMAKE_CURRENT_BINARY_DIR}")
target_link_libraries(blood_tuner INTERFACE "${archive}" m pthread ${CMAKE_DL_LIBS})

if(TARGET TONE3000)
    foreach(target IN ITEMS TONE3000 DspTests)
        target_compile_definitions(${target} PRIVATE T3K_BLOOD_TUNER=1)
        target_link_libraries(${target} PRIVATE blood_tuner)
    endforeach()
endif()

# Use the actual detector twice. Change only the class name, the backend
# switch and a test hook to force one fresh analysis per simulated UI tick.
set(root "${CMAKE_CURRENT_SOURCE_DIR}/../../../plugin")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
             "${root}/src/TunerDetector.cpp" "${root}/include/TunerDetector.h")
file(READ "${root}/include/TunerDetector.h" declaration)
file(READ "${root}/src/TunerDetector.cpp" implementation)
string(REPLACE "void prepare(double sampleRate);" [=[
  void prepare(double sampleRate);
  void expireForBenchmark() { lastAnalysisMs = -kAnalysisIntervalMs; }
]=] declaration "${declaration}")
string(REPLACE "#include \"TunerDetector.h\"" "${declaration}" reference "${implementation}")
string(REPLACE "TunerDetector" "BloodTunerDetector" candidate "${reference}")
file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/tuner_comparison.h"
     CONTENT "@reference@\n#define T3K_BLOOD_TUNER 1\n@candidate@" @ONLY)
add_executable(TunerBloodBench EXCLUDE_FROM_ALL bench.cpp)
target_compile_features(TunerBloodBench PRIVATE cxx_std_20)
target_compile_definitions(TunerBloodBench PRIVATE JUCE_GLOBAL_MODULE_SETTINGS_INCLUDED=1 JUCE_USE_CURL=0)
target_link_libraries(TunerBloodBench PRIVATE juce::juce_core blood_tuner)
