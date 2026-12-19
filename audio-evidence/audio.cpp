#include "NAM/get_dsp.h"
#include "NAM/slimmable.h"
#include <iostream>
#include <fstream>
#include <cmath>
#include <random>
#include <vector>
#include <filesystem>
#include <limits>
#include <cstring>

void require(bool ok) {
  if (!ok) throw std::runtime_error("Mismatch");
}

using Sample=NAM_SAMPLE;
std::vector<Sample> render(nam::DSP& dsp)
{
  const auto sr=dsp.GetExpectedSampleRate()>0?dsp.GetExpectedSampleRate():48000;
  constexpr int length = 4096;
  std::mt19937 rnd(72);
  auto* slim = dynamic_cast<nam::SlimmableModel*>(&dsp);
  std::vector<Sample> out;
  std::vector<double> sizes{1.};
  if (slim) {
    sizes.push_back(0.);
    for (double threshold : slim->GetSlimmableSizeBreakpoints())
      sizes.push_back(threshold);
  }
  std::vector<std::vector<Sample>> input(dsp.NumInputChannels(),std::vector<Sample>(257));
  std::vector<std::vector<Sample>> output(dsp.NumOutputChannels(),std::vector<Sample>(257));
  std::vector<Sample*> ins,outs;
  for (auto& ch:input) ins.push_back(ch.data());
  for (auto& ch:output) outs.push_back(ch.data());
  for (double size:sizes) {
    if (slim) slim->SetSlimmableSize(size);
    dsp.Reset(sr,257);
    for (int n=0;n<length;) {
      const int frames=std::min(length-n,1+static_cast<int>(rnd()%257));
      for(auto& ch:input) for(int j=0;j<frames;++j)
        ch[j]=n+j==0?1.:((n+j)<1024?0.:(double(rnd())/rnd.max()-.5)*.24);
      for(auto& ch:output) std::fill_n(ch.data(),frames,std::numeric_limits<Sample>::quiet_NaN());
      dsp.process(ins.data(),outs.data(),frames);
      for(auto& ch:output) for(int j=0;j<frames;++j) {
        require(std::isfinite(ch[j]));
        out.push_back(ch[j]);
      }
      n+=frames;
    }
  }
  return out;
}

int main(int argc,char** argv) try {
  std::ofstream file(argv[1],std::ios::binary);
  file.exceptions(std::ios::badbit|std::ios::failbit);
  size_t total=0;
  for(int i=2;i<argc;++i) {
    const std::filesystem::path path(argv[i]);
    std::cout << path << std::flush;
    auto model=nam::validate_nam_file(path);
    auto original=model;
    nam::dspData extracted;
    auto a=nam::get_dsp(model);
    auto b=nam::get_dsp(path,extracted);
    require(model==original && extracted.config==original["config"] && extracted.metadata==original.value("metadata",nlohmann::json()));
    require(extracted.version==original["version"].get<std::string>() && extracted.architecture==original["architecture"].get<std::string>() && extracted.weights==original["weights"].get<std::vector<float>>());
    require(extracted.expected_sample_rate==original.value("sample_rate",-1.));
    auto c=nam::get_dsp(extracted);
    auto d=nam::get_dsp(model,extracted);
    auto e=nam::get_dsp(path);
    require(model==original && extracted.config==original["config"] && extracted.weights==original["weights"].get<std::vector<float>>());
    model.clear(); original.clear(); extracted={};
    const auto reference=render(*a);
    for(auto* inst:{b.get(),c.get(),d.get(),e.get()}) {
      auto actual=render(*inst);
      require(reference.size()==actual.size() && std::memcmp(reference.data(),actual.data(),reference.size()*sizeof(Sample))==0);
    }
    file.write(reinterpret_cast<const char*>(reference.data()),reference.size()*sizeof(Sample));
    total+=reference.size();
    std::cout << " " << reference.size() << std::endl;
  }
  std::cout << total << " samples per load path" << std::endl;
} catch(const std::exception& e) {std::cerr << e.what() << std::endl; return 1;}
