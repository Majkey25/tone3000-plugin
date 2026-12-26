"""Build two temporary PitchShift controls from the same pinned source."""

from hashlib import sha256
from pathlib import Path
import sys


def read_checked(path, expected):
    # read_text normalizes CRLF before the hash and the substitutions.
    text = path.read_text(encoding="utf-8")
    if sha256(text.encode()).hexdigest() != expected:
        raise SystemExit(f"Unexpected revision of {path}. Review the substitutions first.")
    return text


def replace_region(text, begin, end, replacement):
    start = text.index(begin)
    stop = text.index(end, start)
    return text[:start] + replacement + text[stop:]


# Scan only after committing a history cell. A restart or an attack replaces
# every cell with the same values and can update the cached extrema directly.
def cache_detector(source, use_blood):
    start = source.index("    double recentMin =")
    stop = source.index("    return eHf >", start)
    original_scan = source[start:stop]
    source = source[:start] + source[stop:]
    if use_blood:
        scan = """    pitch_Extrema bounds{};
    if (!pitch_extrema(minHist.data(), minHist.size(), maxHist.data(), maxHist.size(),
                       static_cast<uint64_t>(cellNow % kHistoryCells), kHistorySkipCells, &bounds))
      std::abort();
    recentMin = bounds.low;
    recentMax = bounds.high;
"""
    else:
        scan = original_scan.replace("double recentMin = 1e9, recentMax", "recentMin = 1e9;\n    recentMax")
    source = source.replace("  // Runs the detector", f"""  double recentMin = 1e9, recentMax = 0.0;
  void updateExtrema(int64_t cellNow) {{
{scan}  }}

  // Runs the detector""")
    source = source.replace("    maxHist.fill(0.0f);", """    maxHist.fill(0.0f);
    recentMin = 1e9;
    recentMax = 0.0;""")
    source = source.replace("      minAcc = 1e9;", """      updateExtrema(cellNow);
      minAcc = 1e9;""")
    return source.replace("        s.minAcc = s.maxAcc = s.eHf;", """        s.recentMin = std::min<double>(1e9, s.minHist[0]);
        s.recentMax = std::max<double>(0.0, s.maxHist[0]);
        s.minAcc = s.maxAcc = s.eHf;""")


def blood_search(source):
    source = replace_region(source, "  // Normalised cross-correlation", "  // Start scoring", "")
    return replace_region(source, "  void consider(int d)", "      search.resultJump =", """  void stepSearch(int count) {
    pitch_Best best{search.bestScore, search.bestNcc, search.bestDelay, search.next};
    if (!t3k_pitch_search(ref.data(), static_cast<size_t>(corrLen), control.buf.data(), control.buf.size(),
                      refXX, static_cast<uint64_t>(search.now0), static_cast<double>(search.now0 - search.a0),
                      search.lo, search.hi, coarseStep, count, &best))
      std::abort();
    search.bestScore = best.score;
    search.bestNcc = best.ncc;
    search.bestDelay = best.delay;
    search.next = best.next;
    if (search.next > search.hi) {
""")


def main(root, output):
    header = read_checked(root / "include/PitchShift.h",
                          "7e30412aad2be52a14a350cb7998b88a43c6abbaee70e3544061689c3b464cad")
    source = read_checked(root / "src/PitchShift.cpp",
                          "cae58546f2dad33b57a34de657df0163e442a76605a3fa89084c1828594800cb")
    # Keep both controls in one translation unit, with separate constants.
    cached_header = header[header.index("/**"):]
    cached_source = cache_detector(source[source.index("// Tuning,") :], False)
    candidate = blood_search(cache_detector(source, True)).replace("PitchShift", "BloodPitchShift")
    candidate = '#include "pitch_ffi.h"\n#include <cstdlib>\n' + candidate
    output.mkdir(parents=True, exist_ok=True)
    for name, body, control in (
        ("BloodPitchShift.h", header.replace("PitchShift", "BloodPitchShift"), cached_header),
        ("BloodPitchShift.cpp", candidate, cached_source),
    ):
        (output / name).write_text(
            body + "\nnamespace cached {\n" + control + "\n} // namespace cached\n", encoding="utf-8")


if __name__ == "__main__":
    if len(sys.argv) != 3:
        raise SystemExit("usage: generate.py PATH_TO_PLUGIN_SUBDIRECTORY BUILD_DIRECTORY")
    main(Path(sys.argv[1]), Path(sys.argv[2]))
