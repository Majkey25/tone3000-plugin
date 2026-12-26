#include "../benchmark.h"

// The RBJ setup helper is private to this translation unit. Include the
// original once so both paths use its coefficients and the reference is
// the actual responseDb implementation. Do not separately link EqMath.cpp.
#include "core/EqMath.cpp"

#include "gui_ffi.h"

#if GUI_BENCH_RASTER
#include <juce_graphics/juce_graphics.h>
#endif

#include <array>
#include <span>

namespace {
using namespace t3k::ui;
using Bands = std::vector<EqBand>;
using Kind = EqBandType;
using Values = std::span<const double>;
constexpr int width = eq::kGraphW;
static_assert(kEqNumBands == 6);

std::vector<double> frequencies() {
    std::vector<double> f(width);
    for (int i = 0; i < width; ++i)
        f[i] = eq::normToFreq(i / static_cast<double>(width - 1));
    return f;
}

// One instance per graph. Rebuild on sample rate change. No caching of
// band settings, even when the exact same curve is requested twice.
struct Curve {
    std::array<double, width> c1, c2, db;
    double rate;

    Curve(double sampleRate, Values grid) : rate(sampleRate) {
        for (int i = 0; i < width; ++i) {
            const double w = 2.0 * juce::MathConstants<double>::pi * grid[i] / rate;
            c1[i] = std::cos(w);
            c2[i] = std::cos(2 * w);
        }
    }

    // C++ control with the same cache, one logarithm per column and no transient allocation.
    Values cached(const Bands& bands) {
        db.fill(1);
        bool active = false;
        for (const auto& band : bands) {
            if (!band.isActive())
                continue;
            active = true;
            const auto c = eq::coeffs(band, rate);
            const double u = c.b0 * c.b0 + c.b1 * c.b1 + c.b2 * c.b2;
            const double v = 2 * (c.b0 * c.b1 + c.b1 * c.b2);
            const double w = 2 * c.b0 * c.b2;
            const double x = 1 + c.a1 * c.a1 + c.a2 * c.a2;
            const double y = 2 * (c.a1 + c.a1 * c.a2);
            const double z = 2 * c.a2;
            for (int i = 0; i < width; ++i) {
                const double num = u + v * c1[i] + w * c2[i];
                const double den = x + y * c1[i] + z * c2[i];
                db[i] *= std::max(num / std::max(den, 1.e-24), 1.e-24);
            }
        }
        if (active) {
            for (auto& value : db)
                value = 10.0 * std::log10(value);
        } else {
            db.fill(0);
        }
        return db;
    }

    Values evaluate(const Bands& bands) {
        std::array<double, 5 * kEqNumBands> packed;
        std::size_t n = 0;
        for (const auto& band : bands) {
            if (!band.isActive())
                continue;
            if (n == packed.size())
                std::abort();
            const auto c = eq::coeffs(band, rate);
            packed[n++] = c.b0;
            packed[n++] = c.b1;
            packed[n++] = c.b2;
            packed[n++] = c.a1;
            packed[n++] = c.a2;
        }
        if (!t3k_eq_response(packed.data(), n, c1.data(), width, c2.data(), width, db.data(), width)) {
            std::fprintf(stderr, "Blood EQ response failed (trap %d)\n", blood_last_trap_code());
            std::abort();
        }
        return db;
    }
};

float graphY(double db) {
    return static_cast<float>(juce::jlimit(-8.0, eq::kGraphH + 8.0, eq::gainToY(db)));
}

#if GUI_BENCH_RASTER
// Same fill and stroke as BlockEqView::Graph::paintSvg, into the buffered
// layer's logical size. Excludes controls, dots, spectrum and the host.
struct Layer {
    juce::Image image{juce::Image::ARGB, width, eq::kBodyH, true, juce::SoftwareImageType{}};

    void draw(Values response) {
        image.clear(image.getBounds());
        juce::Graphics g(image);
        g.addTransform(juce::AffineTransform::scale(1.f, eq::kSvgStretch));
        juce::Path line;
        for (int i = 0; i < width; ++i) {
            const float x = static_cast<float>(i) / (width - 1) * width;
            const float y = graphY(response[i]);
            if (i == 0)
                line.startNewSubPath(x, y);
            else
                line.lineTo(x, y);
        }
        auto area = line;
        const float zeroY = graphY(0);
        area.lineTo(width, zeroY);
        area.lineTo(0, zeroY);
        area.closeSubPath();
        const juce::Colour colour{0xff8e8e93};
        g.setColour(colour.withAlpha(0.1f));
        g.fillPath(area);
        g.setColour(colour);
        g.strokePath(line, juce::PathStrokeType(1.25f));
    }
};

bool compareLayers(Values reference, Values candidate, int rate) {
    Layer a, b;
    a.draw(reference);
    b.draw(candidate);
    juce::Image::BitmapData x(a.image, juce::Image::BitmapData::readOnly);
    juce::Image::BitmapData y(b.image, juce::Image::BitmapData::readOnly);
    int changed = 0, visible = 0, maxAlpha = 0;
    for (int row = 0; row < eq::kBodyH; ++row)
        for (int col = 0; col < width; ++col) {
            const auto first = x.getPixelColour(col, row);
            const auto second = y.getPixelColour(col, row);
            visible += first.getAlpha() != 0;
            changed += first != second;
            maxAlpha = std::max(maxAlpha, std::abs(first.getAlpha() - second.getAlpha()));
        }
    std::printf("CHECK,gui/layer,%d,width=%d,height=%d,visible=%d,changed=%d,max_alpha=%d\n",
                rate, width, eq::kBodyH, visible, changed, maxAlpha);
    return visible > width && maxAlpha <= 1;
}
#endif

Bands settings(int active, int frame) {
    const double t = (frame % 128) / 128.0;
    const double move = 1.0 - std::abs(2.0 * t - 1.0);
    const bool full = active == 6;
    return {{Kind::lowshelf, 70, full ? 3.0 : 0.0, 0.71},
            {Kind::bell, 210, full ? -3.0 : 0.0, 1.5},
            {Kind::bell, 330 + 480 * move, active ? 2 + 7 * move : 0, 3.75},
            {Kind::bell, 1600, full ? -6.5 : 0.0, 4.5},
            {Kind::bell, 4100, full ? 2.0 : 0.0, 1.25},
            {Kind::highshelf, 10800, full ? -1.5 : 0.0, 0.71}};
}

bool check(const std::vector<double>& grid, int rate) {
    Curve curve(rate, grid);
    Curve cpp(rate, grid);
    double maxDb = 0, maxPx = 0;
    int checked = 0;
    auto compare = [&](const Bands& bands) {
        const auto ref = eq::responseDb(bands, rate, grid);
        const auto test = curve.evaluate(bands);
        const auto control = cpp.cached(bands);
        for (int i = 0; i < width; ++i) {
            const double delta = std::abs(ref[i] - test[i]);
            if (!std::isfinite(delta) || !std::isfinite(control[i]) || std::abs(ref[i] - control[i]) > 0.001)
                return false;
            maxDb = std::max(maxDb, delta);
            maxPx = std::max(maxPx, static_cast<double>(std::abs(graphY(ref[i]) - graphY(test[i])) * eq::kSvgStretch));
        }
        ++checked;
        return true;
    };
    if (!compare({}) || !compare(settings(0, 0)))
        return false;
    for (int i = 0; i < 128; ++i)
        if (!compare(settings(6, i)) || !compare(settings(1, i)))
            return false;
    auto edge = settings(6, 32);
    edge.front() = {Kind::lowcut, kEqMinFreqHz, 0, kEqMaxQ};
    edge.back() = {Kind::highcut, kEqMaxFreqHz, 0, kEqMinQ};
    edge[1].gainDb = 0.049;
    edge[2].gainDb = -0.05;
    edge[3].gainDb = kEqMaxAbsGainDb;
    edge[4].gainDb = -kEqMaxAbsGainDb;
    edge[4].q = kEqMaxQ;
    if (!compare(edge))
        return false;
#if GUI_BENCH_RASTER
    const auto drag = settings(6, 42);
    if (!compareLayers(eq::responseDb(drag, rate, grid), curve.evaluate(drag), rate))
        return false;
#endif
    std::printf("CHECK,gui/eq,%d,width=%d,curves=%d,max_db=%.9g,max_px=%.9g\n", rate, width, checked, maxDb, maxPx);
    // The frequency grid and JUCE surface are common. Report the extra
    // persistent cache versus the reference's transient result payload.
    std::printf("RESOURCE,gui/eq,%d,cpp_result_bytes=%zu,blood_cache_and_result_bytes=%zu,blood_pack_bytes=%zu\n",
                rate, width * sizeof(double), sizeof(curve), 5 * kEqNumBands * sizeof(double));
    return maxDb < 0.001 && maxPx < 0.01;
}

void measure(const std::vector<double>& grid, int rate, int active, bool moving, bool raster) {
    std::vector<Bands> frames;
    for (int i = 0; i < (moving ? 128 : 1); ++i)
        frames.push_back(settings(active, i));
    Curve curve(rate, grid);
#if GUI_BENCH_RASTER
    Layer layer;
#endif
    auto consume = [&](Values values, int index) {
#if GUI_BENCH_RASTER
        if (raster)
            layer.draw(values);
#endif
        return static_cast<float>(values[(index * 173) % width]);
    };
    const auto name = std::string(raster ? "gui/layer-" : "gui/math-") + (moving ? "drag" : "static")
        + std::to_string(active);
    Curve cpp(rate, grid);
    bench::compare(name + "-cached", width, rate, [] {}, [] {},
        [&](int i) { return consume(cpp.cached(frames[i % frames.size()]), i); },
        [&](int i) { return consume(curve.evaluate(frames[i % frames.size()]), i); });
    bench::compare(name, width, rate, [] {}, [] {},
        [&](int i) { return consume(eq::responseDb(frames[i % frames.size()], rate, grid), i); },
        [&](int i) { return consume(curve.evaluate(frames[i % frames.size()]), i); });
}
} // namespace

int main() {
    const auto grid = frequencies();
    for (int rate : {44100, 48000, 88200, 96000, 176400, 192000})
        if (!check(grid, rate)) {
            std::fprintf(stderr, "GUI response check failed at %d Hz\n", rate);
            return 1;
        }
    measure(grid, 48000, 0, false, false);
    measure(grid, 48000, 6, false, false);
    measure(grid, 48000, 1, true, false);
    for (int rate : {44100, 48000, 96000, 192000})
        measure(grid, rate, 6, true, false);
#if GUI_BENCH_RASTER
    measure(grid, 48000, 6, true, true);
#endif
}
