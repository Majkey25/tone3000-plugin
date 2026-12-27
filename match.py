from pathlib import Path
src=Path('plugin/src/TunerDetector.cpp').read_text(encoding="utf-8")
header=Path('plugin/include/TunerDetector.h').read_text(encoding="utf-8")
header=header.replace('void prepare(double sampleRate);','void prepare(double sampleRate);\n  void expireForBenchmark() { lastAnalysisMs = -kAnalysisIntervalMs; }')
candidate=src.replace('#include "TunerDetector.h"',header).replace('TunerDetector','Grouped')
root=Path('comparison/experimental/blood')
(root/'tuner/grouped.h').write_text(candidate, encoding='utf-8')
p=root/'tuner/bench.cpp'
text=p.read_text(encoding='utf-8')
assert text.count('TunerDetector ref;') == 2
p.write_text(text.replace('TunerDetector ref;', 'Grouped ref;').replace('#undef t3k_yin','#undef t3k_yin\n#include "grouped.h"'),encoding='utf-8')
p=root/'benchmark.h'
text=p.read_text(encoding='utf-8')
assert 'blocks = 256;' in text
p.write_text(text.replace('blocks = 256;', 'blocks = 288;'),encoding='utf-8')
