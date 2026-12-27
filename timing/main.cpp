#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "benchmark.h"
#include "variants.h"
#include <array>
#include <cstdint>
#include <numbers>

namespace {
constexpr std::array rates{44100, 48000, 88200, 96000, 176400, 192000};
constexpr int ticksPerSecond = 30; // UiClock::kHz
constexpr int ticksPerSegment = 12;
constexpr std::array tones{28.0, 30.8677063285, 41.2034446141, 110.0, 440.0, 1174.65907167};
constexpr int toneCount = static_cast<int>(tones.size());
constexpr int ticks = (toneCount + 6) * ticksPerSegment;

std::vector<float> signal(int rate) {
    constexpr double turn = 2.0 * std::numbers::pi;
    const int length = ticksPerSegment * rate / ticksPerSecond;
    std::vector<float> samples(ticks * rate / ticksPerSecond);
    std::uint32_t seed = 127;
    for (int i = 0; i < static_cast<int>(samples.size()); ++i) {
        const int segment = i / length;
        const double t = (i % length) / static_cast<double>(rate);
        seed = seed * 1664525u + 1013904223u;
        const double noise = (seed >> 8) / 8388608.0 - 1.0;
        double x = 0;
        if (segment < toneCount)
            x = 0.3 * std::sin(turn * tones[segment] * t);
        else switch (segment - toneCount) {
            case 0: x = 0.3 * std::sin(turn * (45.0 * t + 750.0 * t * t)); break;
            case 1: x = 0.3 * std::sin(turn * 82.4 * t) + 0.2 * std::sin(turn * 164.8 * t); break;
            case 2: x = 0.3 * noise; break;
            case 3: x = 0.1; break; // Audible level with zero YIN denominator.
            case 4: x = 0.001 * std::sin(turn * 440.0 * t); break;
            case 5: break; // Silence.
        }
        samples[i] = static_cast<float>(x);
    }
    return samples;
}

struct Reading {
    double hz, confidence, db;
};

// Feed one UI interval, then query the detector. Include the ring write,
// snapshot, decimation, gate, analysis and JUCE object round trip. No UI draw.
Reading update(auto& detector, const std::vector<float>& input, int frames, int tick) {
    detector.pushSamples(input.data() + (tick % ticks) * frames, frames);
    detector.expireForBenchmark();
    const auto reading = detector.getReading();
    return {static_cast<double>(reading["frequency"]), static_cast<double>(reading["confidence"]),
            static_cast<double>(reading["level"])};
}

template <typename Candidate> bool check(int rate, const std::vector<float>& input) {
    TunerDetector ref;
    Candidate candidate;
    ref.prepare(rate);
    candidate.prepare(rate);
    double hz = 0, confidence = 0, db = 0;
    for (int i = 0; i < ticks; ++i) {
        const auto a = update(ref, input, rate / ticksPerSecond, i);
        const auto b = update(candidate, input, rate / ticksPerSecond, i);
        if (!std::isfinite(a.hz + a.confidence + a.db + b.hz + b.confidence + b.db))
            return false;
        hz = std::max(hz, std::abs(a.hz - b.hz));
        confidence = std::max(confidence, std::abs(a.confidence - b.confidence));
        db = std::max(db, std::abs(a.db - b.db));

        // Independently sanity-check stationary tones and no-pitch cases
        // once an entire detector window lies inside the segment.
        if ((i + 1) % ticksPerSegment == 0) {
            const int segment = i / ticksPerSegment;
            if (segment < toneCount && (std::abs(a.hz / tones[segment] - 1.0) > 0.01 || a.confidence < 0.95))
                return false;
            if (segment >= toneCount + 2 && (a.hz != 0 || a.confidence != 0))
                return false;
            if (i == ticks - 1 && a.db != -120)
                return false;
        }
    }
    std::printf("CHECK,tuner/%s,%d,ticks=%d,max_hz=%.9g,max_confidence=%.9g,max_db=%.9g\n",
                "reading", rate, ticks, hz, confidence, db);
    return hz == 0 && confidence == 0 && db == 0;
}

template <typename Candidate> void measure(int rate, const std::vector<float>& input, const char* label) {
    TunerDetector ref;
    Candidate candidate;
    const int frames = rate / ticksPerSecond;
    auto run = [&](auto& detector, int i) {
        const auto r = update(detector, input, frames, i);
        return static_cast<float>(r.hz + r.confidence + r.db);
    };
    bench::compare(label, frames, rate,
                   [&] { ref.prepare(rate); }, [&] { candidate.prepare(rate); },
                   [&](int i) { return run(ref, i); }, [&](int i) { return run(candidate, i); });
}
} // namespace

template<class Candidate> bool stress() {
    TunerDetector ref;
    Candidate cand;
    unsigned seed=329;
    for (int rate : {8000, 11025, 22050, 44100, 48000, 88200, 96000, 176400, 192000, 384000}) {
        ref.prepare(rate);
        cand.prepare(rate);
        const int n=rate/4;
        std::vector<float> signal(n);
        for(int k=0;k<100;k++) {
            double hz = k < 10 ? (12000.0 / (32+(k-5)*0.1)) : 28.0 + (k*491%1470);
            for (int i=0;i<n;++i) {
                seed=1664525u*seed+1013904223u;
                double noise=(seed>>8)/8388608.0-1;
                signal[i] = static_cast<float>(0.31*std::sin(2*std::numbers::pi*hz*i/rate)+noise*(k%6)*0.042);
            }
            auto a=update(ref,signal,n,0),b=update(cand,signal,n,0);
            if(a.hz!=b.hz || a.confidence!=b.confidence || a.db!=b.db) {
                std::fprintf(stderr,"mismatch at %d/%d %.12g %.12g %.12g %.12g\n",rate,k,a.hz,b.hz,a.confidence,b.confidence);
                return false;
            }
        }
    }
    puts("STRESS,1000,exact");
    return true;
}
int main() {
    const int rate=48000;
    const auto full=signal(rate);
    if (!stress<Grouped>() || !check<Grouped>(rate,full)) return 1;
    auto run=[&](int segment,const char* label){
        const int length=ticksPerSegment*rate/ticksPerSecond;
        std::vector<float> x;
        for(int i=0;i<ticks/ticksPerSegment;++i)
            x.insert(x.end(),full.begin()+segment*length,full.begin()+(segment+1)*length);
        TunerDetector ref;
        Grouped cand;
        ref.prepare(rate);cand.prepare(rate);
        for(int i=0;i<ticks;++i){
            auto a=update(ref,x,rate/ticksPerSecond,i),b=update(cand,x,rate/ticksPerSecond,i);
            if(a.hz!=b.hz || a.confidence!=b.confidence || a.db!=b.db) std::abort();
        }
        measure<Grouped>(rate,x,label);
    };
    run(0,"minimum");
    run(1,"low-B");
    run(toneCount+2,"noise");
    run(toneCount+3,"constant");
    run(4,"A4");
}
