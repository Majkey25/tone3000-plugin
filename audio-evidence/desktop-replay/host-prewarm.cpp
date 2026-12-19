// Compare the shipping desktop A2 SIMD prewarm with explicit silence.
// Timings exclude loading and processing the verification signal.
#include "nam_a2full.h"
#include "nam_a2lite.h"
#include "namb_reader.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>
#include <vector>

using Clock = std::chrono::steady_clock;
constexpr int frames = 8192;
static float signal[frames];
static void check(bool result) {
    if (!result) throw std::runtime_error("invalid input or output");
}
template <typename Engine, typename State, typename Weights, typename Init,
          typename Load, typename Process, typename Prewarm>
void measure(const char* name, const namb_model_t& model, int prewarmFrames,
             Init init, Load load, Process process, Prewarm prewarm) {
    static Weights weights;
    static State state[2];
    static Engine engine[2];
    check(load(&weights, model.weights, model.weight_count) == 0);
    for (int i = 0; i != 2; ++i) init(&engine[i], &weights, &state[i]);
    float zeros[64]{}, scratch[64], audio[2][frames];
    std::vector<double> elapsed[2];
    double peak = 0;
    int changed = 0;
    for (int trial = -3; trial < 21; ++trial) {
        for (int step = 0; step < 2; ++step) {
            int fast = (trial + 4 + step) % 2;
            auto* e = &engine[fast];
            const auto start = Clock::now();
            if (fast)
                prewarm(e);
            else
                for (int left = prewarmFrames; left > 0; left -= 64) {
                    const float* in = zeros;
                    float* out = scratch;
                    process(e, &in, &out, std::min(left, 64));
                }
            const auto end = Clock::now();
            if (trial >= 0)
                elapsed[fast].push_back(std::chrono::duration<double, std::micro>(end-start).count());
            for (int pos = 0; pos < frames; pos += 64) {
                const float* in = signal + pos;
                float* out = audio[fast] + pos;
                process(e, &in, &out, 64);
            }
        }
        changed = 0;
        for (int f = 0; f < frames; ++f) {
            check(std::isfinite(audio[0][f]) && std::isfinite(audio[1][f]));
            changed += std::memcmp(&audio[0][f], &audio[1][f], sizeof(float)) != 0;
            peak = std::max(peak, std::abs(double(audio[0][f]) - audio[1][f]));
        }
    }
    for (auto& times : elapsed) std::sort(times.begin(), times.end());
    std::cout << name << ',' << elapsed[0][10] << ',' << elapsed[1][10] << ','
              << elapsed[0][19] << ',' << elapsed[1][19] << ',' << changed << ',' << peak << '\n';
    check(peak < 5e-5);
}
int main(int argc, char** argv) {
    check(argc > 2);
    std::ifstream input(argv[1], std::ios::binary);
    check(bool(input.read(reinterpret_cast<char*>(signal), sizeof(signal))));
    signal[0] = 0.25f;
    std::cerr << nam_a2lite_instruction_set() << " / " << nam_a2full_instruction_set() << '\n';
    std::cout << "file,silence_us,direct_us,silence_p95,direct_p95,last_diff,peak_error\n";
    for (int i = 2; i < argc; ++i) {
        std::ifstream f(argv[i], std::ios::binary);
        std::vector<char> bytes(std::istreambuf_iterator<char>{f}, {});
        namb_model_t m;
        check(namb_parse(bytes.data(), bytes.size(), &m) == NAMB_OK &&
              namb_verify_crc(bytes.data(), bytes.size()) == NAMB_OK);
        if (namb_check_a2lite(&m) == NAMB_OK) {
            measure<nam_a2lite_t,nam_a2lite_state_t,nam_a2lite_weights_t>(argv[i],m,
                NAM_A2LITE_PREWARM_SAMPLES,nam_a2lite_init,nam_a2lite_load_weights,
                nam_a2lite_process,nam_a2lite_prewarm);
        } else {
            check(namb_check_a2full(&m) == NAMB_OK);
            measure<nam_a2full_t,nam_a2full_state_t,nam_a2full_weights_t>(argv[i],m,
                NAM_A2FULL_PREWARM_SAMPLES,nam_a2full_init,nam_a2full_load_weights,
                nam_a2full_process,nam_a2full_prewarm);
        }
    }
}
