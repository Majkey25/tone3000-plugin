# Compile the production detector twice in one test translation unit. Expose a
# cache expiry hook on both so wall time never decides whether a tick runs YIN.
set(tuner_header "${plugin}/include/TunerDetector.h")
set(tuner_source "${plugin}/src/TunerDetector.cpp")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${tuner_header}" "${tuner_source}")
file(READ "${tuner_header}" declaration)
file(READ "${tuner_source}" implementation)
string(REPLACE "void prepare(double sampleRate);" [=[
  void prepare(double sampleRate);
  void expireForBenchmark() { lastAnalysisMs = -kAnalysisIntervalMs; }
]=] declaration "${declaration}")
string(REPLACE "#include \"TunerDetector.h\"" "${declaration}" reference "${implementation}")

# Preserve the original ring, decimation, level gate, interpolation and result.
string(FIND "${reference}" "// YIN difference function" first)
string(FIND "${reference}" "// Parabolic interpolation" last)
if(first LESS 0 OR last LESS_EQUAL first)
  message(FATAL_ERROR "TunerDetector changed. Check the Blood YIN substitution.")
endif()
string(SUBSTRING "${reference}" 0 ${first} before)
string(SUBSTRING "${reference}" ${last} -1 after)
set(replacement [=[
const int bestTau = tuner::bestLag(window, yin, tauMin, tauMax, kYinThreshold);
  if (bestTau < 0) {
    lastFrequency = 0.0;
    lastConfidence = 0.0;
    return;
  }
]=])
string(REPLACE "TunerDetector" "BloodTunerDetector" candidate "${before}${replacement}${after}")
file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/tuner_comparison.h"
     CONTENT "@reference@\n@candidate@" @ONLY)
