from pathlib import Path
import subprocess as sp
header=Path('plugin/include/TunerDetector.h').read_text(encoding="utf-8")
header=header.replace('void prepare(double sampleRate);','void prepare(double sampleRate);\n  void expireForBenchmark() { lastAnalysisMs = -kAnalysisIntervalMs; }')
candidate=Path('plugin/src/TunerDetector.cpp').read_text(encoding='utf-8')
stock=sp.check_output(['git','show','HEAD^^:plugin/src/TunerDetector.cpp']).decode()
def variant(name, source, width, hp=False):
    decl=header.replace('vector<float> window','vector<double> window') if hp else header
    return source.replace('#include "TunerDetector.h"',decl).replace('kLagGroup = 16;',f'kLagGroup = {width};').replace('kLagGroup',name+'Width').replace("TunerDetector",name)
Path("timing/variants.h").write_text('\n'.join([variant('TunerDetector',stock,0),variant('Grouped',candidate,16),variant('Wide',candidate,32),variant('Narrow',candidate,8),variant('DoubleWindow',candidate,16,True)]),encoding='utf-8')
