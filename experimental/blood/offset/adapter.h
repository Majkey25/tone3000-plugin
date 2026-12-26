#pragma once

#include "StereoOffset.h"
#include <offset_ffi.h>
#include <algorithm>
#include <stdexcept>
#include <vector>

// The C++ host owns configuration, channel transitions and the UI meter.
// The entire per-sample loop, including bypassed filters, runs in Blood.
class BloodOffset {
public:
    void prepare(double rate, int) {
        sampleRate = rate > 0.0 ? rate : 48000.0;
        state = {};
        state.scale = static_cast<float>(sampleRate * 0.001);
        const auto span = StereoOffsetParams::kMaxOffsetMs + kDeckWobbleMaxMs;
        line.resize(static_cast<std::size_t>(std::ceil(span * 0.001 * sampleRate)) + 10);
        ramp = static_cast<unsigned>(0.040 * sampleRate);
        fade = static_cast<unsigned>(kDeckFadeSeconds * sampleRate);
        DeckDiffuser diffuser;
        diffuser.prepare(sampleRate);
        for (int i = 0; i < DeckDiffuser::kNumStages; ++i)
            state.coeff[i] = diffuser.stages[i].a;
        DeckWobble wobble;
        wobble.prepare(sampleRate);
        state.wobble_k = wobble.coeff;
        state.wobble_norm = wobble.norm;
        state.seed = static_cast<uint64_t>(wobble.random.getSeed());
        cutoff = 0;
        meter.prepare(sampleRate);
        forceIdle();
    }

    void forceIdle() {
        running = false;
        engaged = false;
        meter.reset();
    }

    bool isRunning() const { return running; }
    float correlation() const { return meter.value(); }

    void setTarget(const StereoOffsetParams& p, bool on) {
        if (!running) {
            if (!on)
                return;
            clearSide(p.targetChannel);
            std::fill_n(state.filter, 8, 0.0f);
            state.walk1 = state.walk2 = 0;
            state.delay = state.depth = state.diffuse = state.split = {};
            running = true;
        }
        params = p;
        engaged = on;
        if (p.crossoverHz != cutoff) {
            cutoff = p.crossoverHz;
            state.g = static_cast<float>(std::tan(juce::MathConstants<double>::pi * cutoff / sampleRate));
            const float r = static_cast<float>(std::sqrt(2.0));
            state.h = static_cast<float>(1.0 / (1.0 + r * state.g + state.g * state.g));
        }
        retarget();
    }

    void process(juce::AudioBuffer<float>& audio) {
        if (!running || audio.getNumChannels() < 2 || audio.getNumSamples() == 0)
            return;
        const int n = audio.getNumSamples();
        if (offset_process(&state, line.data(), line.size(), audio.getWritePointer(side), n,
                           audio.getWritePointer(1 - side), n, side) != 1)
            throw std::runtime_error("Blood offset process failed");
        meter.update(state.cross, side ? state.other : state.delayed,
                     side ? state.delayed : state.other, n);
        const auto landed = [](const offset_Ramp& r) { return !r.left && r.value <= 0.0f; };
        if (landed(state.delay) && landed(state.depth) && landed(state.diffuse)) {
            if (!engaged) {
                if (landed(state.split))
                    forceIdle();
            } else if (params.targetChannel != side) {
                clearSide(params.targetChannel);
                retarget();
            }
        }
    }

private:
    void clearSide(int newSide) {
        side = newSide;
        state.position = state.fresh = 0;
        std::fill(line.begin(), line.end(), 0.0f);
        std::fill_n(state.memory, 6, 0.0f);
    }

    static void set(offset_Ramp& r, float to, unsigned count) {
        if (juce::approximatelyEqual(to, r.target))
            return;
        if (count == 0) {
            r = {to, to, 0, 0};
            return;
        }
        r.target = to;
        r.left = count;
        r.step = (to - r.value) / static_cast<float>(count);
    }

    void retarget() {
        const bool active = engaged && side == params.targetChannel;
        const auto ms = juce::jlimit(0.0f, StereoOffsetParams::kMaxOffsetMs, params.offsetMs);
        set(state.delay, active ? ms * state.scale : 0.0f, ramp);
        set(state.depth, active ? params.wobbleDepth : 0.0f, fade);
        set(state.diffuse, active && params.diffuseOn ? 1.0f : 0.0f, fade);
        set(state.split, engaged && params.crossoverOn ? 1.0f : 0.0f, fade);
    }

    offset_State state{};
    std::vector<float> line;
    StereoOffsetParams params;
    DeckCorrelation meter;
    double sampleRate{};
    float cutoff{};
    unsigned ramp{}, fade{};
    int side{};
    bool running{}, engaged{};
};
