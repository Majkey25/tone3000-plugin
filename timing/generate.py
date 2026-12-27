from pathlib import Path
import subprocess as sp
def instrument(header, source, name):
    decl=header.replace('void prepare(double sampleRate);','void prepare(double sampleRate);\n  void expireForBenchmark() { lastAnalysisMs = -kAnalysisIntervalMs; }')
    return source.replace('#include "TunerDetector.h"',decl).replace('TunerDetector',name)
def original(path):
    return sp.check_output(['git','show','HEAD^^:'+path]).decode()
h='plugin/include/TunerDetector.h'
cpp='plugin/src/TunerDetector.cpp'
stock=instrument(original(h),original(cpp),'TunerDetector')
candidate=instrument(Path(h).read_text(encoding="utf-8"),Path(cpp).read_text(encoding='utf-8'),'Grouped')
Path('timing/variants.h').write_text(stock+'\n'+candidate,encoding='utf-8')
