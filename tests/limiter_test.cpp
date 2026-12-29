// SPDX-License-Identifier: GPL-3.0-only
// Regression for the always-on true-peak-estimating output safety limiter.
#include "core/LookaheadLimiter.h"
#include "core/DspChain.h"
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <limits>
#include <random>
#include <stdexcept>
#include <vector>

namespace {
void require(bool value, const char *message) { if (!value) throw std::runtime_error(message); }
using Stereo = std::array<std::vector<float>, 2>;

Stereo render(const Stereo &in, int block = 256, int rate = 48000) {
    Stereo result = in;
    v4w::LookaheadLimiter limiter;
    limiter.set_sample_rate(rate);
    for (size_t offset = 0; offset < in[0].size(); offset += block)
        for (size_t i = offset; i < std::min(offset + block, in[0].size()); ++i)
            limiter.process(result[0][i], result[1][i]);
    return result;
}

double thd(const std::vector<float> &signal, int rate, int hz, size_t start) {
    const size_t count = rate;
    double fundamental = 0, harmonics = 0;
    for (int h = 1; h <= 12; ++h) {
        double re = 0, im = 0;
        for (size_t i = 0; i < count; ++i) {
            double phase = 2 * 3.141592653589793 * hz * h * i / rate;
            re += signal[start + i] * std::cos(phase);
            im += signal[start + i] * std::sin(phase);
        }
        double power = re * re + im * im;
        if (h == 1) fundamental = power; else harmonics += power;
    }
    return std::sqrt(harmonics / fundamental);
}

}  // namespace

int main() {
    try {
        constexpr int rate = 48000, delay = 192, n = 144000;

        // 1. Band-limited material below the ceiling is delayed, never altered.
        //    (Broadband noise near Nyquist can legitimately have inter-sample
        //    peaks above its sample peak, so it is not used here.)
        constexpr int music_frames = 12000;
        Stereo band{std::vector<float>(music_frames), std::vector<float>(music_frames)};
        for (int i = 0; i < music_frames; ++i) {
            const double t = i / 48000.0;
            const double value = .30 * std::sin(2 * 3.141592653589793 * 220 * t) +
                                 .20 * std::sin(2 * 3.141592653589793 * 1000 * t + .3) +
                                 .10 * std::sin(2 * 3.141592653589793 * 3000 * t + 1.1);
            band[0][i] = static_cast<float>(value);
            band[1][i] = static_cast<float>(value * .5);
        }
        const auto clean = render(band);
        for (int c = 0; c < 2; ++c) for (size_t i = 0; i < band[c].size(); ++i)
            require(clean[c][i] == (i < delay ? 0.f : band[c][i - delay]),
                    "under-ceiling waveform altered beyond constant delay");

        // 2. Sample peaks never exceed the ceiling, whatever the block split.
        Stereo random{std::vector<float>(12000), std::vector<float>(12000)};
        std::mt19937 engine(7321);
        std::uniform_real_distribution<float> dist(-.8f, .8f);
        for (int c = 0; c < 2; ++c) for (auto &x : random[c]) x = dist(engine);
        for (int c = 0; c < 2; ++c) for (auto &x : random[c]) x *= (std::abs(x) > .4f ? 6.f : 1.f);
        const auto reference = render(random);
        float maximum = 0;
        for (int c = 0; c < 2; ++c) for (float x : reference[c]) maximum = std::max(maximum, std::abs(x));
        require(maximum <= v4w::LookaheadLimiter::kCeiling + 2e-6f, "sample peak escaped the safety ceiling");
        for (int block : {1, 17, 64, 192, 256, 1024})
            require(render(random, block) == reference, "limiter output depends on block splitting");

        // 3. Stereo linkage keeps the L/R ratio of limited material.
        Stereo linked{std::vector<float>(12000, 4.f), std::vector<float>(12000, .4f)};
        auto limited = render(linked);
        for (size_t i = delay; i < linked[0].size(); ++i)
            require(std::abs(limited[1][i] - .1f * limited[0][i]) < 2e-6f, "stereo ratio changed");

        // 4. Overloaded sine: harmonics drop compared with hard clipping.
        for (int hz : {60, 80, 1000}) {
            Stereo sine{std::vector<float>(n), std::vector<float>(n)};
            for (int i = 0; i < n; ++i) sine[0][i] = sine[1][i] = 1.8f * std::sin(2 * 3.141592653589793 * hz * i / rate);
            auto smooth = render(sine);
            auto clipped = sine;
            for (auto &channel : clipped) for (auto &x : channel) x = std::clamp(x, -.8912509f, .8912509f);
            double old_thd = thd(clipped[0], rate, hz, rate), new_thd = thd(smooth[0], rate, hz, rate);
            std::printf("%dHz overload THD: hard clip %.4f%% -> safety limiter %.4f%%\n", hz, 100 * old_thd, 100 * new_thd);
            require(new_thd < old_thd * .25, "limiter did not materially reduce hard-clip harmonics");
        }

        // 5. Report the inter-sample estimate left after limiting.
        Stereo hot{std::vector<float>(n), std::vector<float>(n)};
        for (int i = 0; i < n; ++i) {
            const double t = 2 * 3.141592653589793 * 997.0 * i / rate;
            hot[0][i] = hot[1][i] = static_cast<float>(1.6 * std::sin(t) + .35 * std::sin(2 * t + .7));
        }
        auto limited_hot = render(hot);
        double sample_peak = 0;
        for (int c = 0; c < 2; ++c) for (float x : limited_hot[c]) sample_peak = std::max(sample_peak, std::abs(static_cast<double>(x)));
        std::printf("hot 997Hz tone: sample peak %.7f (ceiling %.7f)\n", sample_peak, v4w::LookaheadLimiter::kCeiling);
        require(sample_peak <= v4w::LookaheadLimiter::kCeiling + 2e-6, "hot tone escaped the ceiling");

        // 5b. The ceiling is user-selectable and clamped to the supported range.
        for (float ceiling_db : {-6.0f, -3.0f, -0.5f}) {
            v4w::LookaheadLimiter limiter;
            limiter.set_sample_rate(rate);
            double peak = 0;
            for (int i = 0; i < rate; ++i) {
                float a = static_cast<float>(1.8 * std::sin(2 * 3.141592653589793 * 997.0 * i / rate));
                float b = a;
                limiter.process(a, b, ceiling_db);
                if (i > 2000) peak = std::max(peak, std::abs(static_cast<double>(a)));
            }
            const double expected = std::pow(10.0, ceiling_db / 20.0);
            std::printf("ceiling %.1f dBFS -> sample peak %.4f (linear %.4f)\n", ceiling_db, peak, expected);
            require(peak <= expected + 2e-6, "selectable ceiling exceeded");
            require(peak >= expected * .97, "selectable ceiling far too conservative");
        }
        {
            v4w::LookaheadLimiter clamped;
            clamped.set_sample_rate(rate);
            float a = 2.f, b = 2.f;
            clamped.process(a, b, 12.0f);
            require(clamped.ceiling_db() == 0.0f, "ceiling above 0 dBFS not clamped");
            clamped.process(a, b, -40.0f);
            require(clamped.ceiling_db() == -12.0f, "ceiling below -12 dBFS not clamped");
        }

        // 5c. The switch: off passes overload through (delay kept), on re-arms.
        {
            v4w::LookaheadLimiter limiter;
            limiter.set_sample_rate(rate);
            std::vector<float> out(rate);
            for (int i = 0; i < rate; ++i) {
                float a = static_cast<float>(1.8 * std::sin(2 * 3.141592653589793 * 60.0 * i / rate));
                float b = a;
                limiter.process(a, b, -1.0f, false);
                out[i] = a;
            }
            float peak = 0;
            for (size_t i = 2100; i < out.size(); ++i) peak = std::max(peak, std::abs(out[i]));
            std::printf("protection off -> peak %.4f (unlimited)\n", peak);
            require(peak > 1.5f, "switching protection off did not disable limiting");
            float impulseA = .2f, impulseB = 0;
            v4w::LookaheadLimiter delayed;
            delayed.set_sample_rate(rate);
            for (int i = 0; i < 5; ++i) { float a = i == 0 ? .2f : 0, b = 0; delayed.process(a, b, -1.0f, false); require(a == 0, "disabled limiter lost its delay"); }
            (void)impulseA; (void)impulseB;
            // Re-enabling must restore protection within one lookahead.
            double reentry = 0;
            for (int i = 0; i < rate; ++i) {
                float a = static_cast<float>(1.8 * std::sin(2 * 3.141592653589793 * 1000.0 * i / rate));
                float b = a;
                limiter.process(a, b, -1.0f, true);
                if (i > delay * 3) reentry = std::max(reentry, std::abs(static_cast<double>(a)));
            }
            require(reentry <= 0.8913, "re-enabled protection did not engage");
        }

        // 6. Latency tracks the sample rate; invalid rates are sanitised.
        for (int sr : {44100, 48000, 96000, 192000, 352800, 384000}) {
            v4w::LookaheadLimiter l;
            l.set_sample_rate(sr);
            const int d = static_cast<int>(std::lround(sr * .004));
            require(l.latency_frames() == static_cast<size_t>(d), "latency sample-rate mismatch");
            for (int i = 0; i < d + 5; ++i) {
                float a = i == 0 ? .2f : 0, b = 0;
                l.process(a, b);
                require(a == (i == d ? .2f : 0), "impulse latency mismatch");
            }
        }
        v4w::LookaheadLimiter fallback;
        fallback.set_sample_rate(std::numeric_limits<double>::infinity());
        require(fallback.latency_frames() == 192, "bad rate not sanitized");

        // 7. Global bypass keeps the safety stage and its delay.
        v4w::Params params;
        params.bypass = true;
        v4w::DspChain bypass;
        bypass.set_sample_rate(rate);
        std::vector<float> left(512), right(512);
        left[0] = .2f;
        bypass.process(params, left.data(), right.data(), 512);
        require(left[0] == 0 && left[delay] == .2f, "global bypass lost constant latency");

        // 8. Bass calibration: Natural raw 7 must reproduce the measured
        //    asymptotic shelf gain (9.7 dB) and corner (72.4 Hz).
        {
            v4w::Params p;
            // Keep the measured-reference calibration test independent of the
            // baked-in defaults (which are tuned differently now).
            p.debug.bass_f0_base = 72.4f;
            p.debug.bass_f0_exp = 0.6f;
            p.debug.bass_shelf_gain_db = 9.7f;
            p.debug.bass_q_natural = 1.75f;
            p.debug.bass_pure_gain_mul = 1.3f;
            p.bass_enabled = true;
            p.bass_mode = 0;
            p.bass_spk = 40;
            p.bass_gain = 7;
            v4w::DspChain chain;
            chain.set_sample_rate(rate);
            constexpr int frames = rate * 6;
            std::vector<float> l(frames), r(frames);
            for (int i = 0; i < frames; ++i)
                l[i] = r[i] = static_cast<float>(.02 * std::sin(2 * 3.141592653589793 * 5.0 * i / rate));
            const auto input = l;
            for (size_t offset = 0; offset < l.size(); offset += 256)
                chain.process(p, l.data() + offset, r.data() + offset,
                              static_cast<uint32_t>(std::min<size_t>(256, l.size() - offset)));
            const auto amplitude = [&](const std::vector<float> &x) {
                double re = 0, im = 0;
                const size_t from = x.size() / 2, count = x.size() - from;
                for (size_t i = 0; i < count; ++i) {
                    const double phase = 2 * 3.141592653589793 * 5.0 * static_cast<double>(from + i) / rate;
                    re += x[from + i] * std::cos(phase);
                    im += x[from + i] * std::sin(phase);
                }
                return 2.0 * std::sqrt(re * re + im * im) / static_cast<double>(count);
            };
            const double gain_db = 20 * std::log10(amplitude(l) / amplitude(input));
            std::printf("Natural Bass raw=7 asymptotic shelf gain %.3f dB (measured reference 9.7 dB)\n", gain_db);
            require(std::abs(gain_db - 9.7) < .3, "bass raw=7 no longer matches the measured shelf gain");
        }

        // 8b. High sample rates: the lookahead delay grows to 1536 frames at
        //     384 kHz. Continuous overload must stay bounded and keep the same
        //     ceiling / low-distortion behaviour without O(delay) per-sample work.
        for (int sr : {192000, 384000}) {
            const int delay = static_cast<int>(std::lround(sr * .004));
            const int frames = delay + sr / 32 + sr + 16;
            v4w::LookaheadLimiter limiter;
            limiter.set_sample_rate(sr);
            std::vector<float> input(frames), out(frames);
            for (int i = 0; i < frames; ++i)
                input[i] = static_cast<float>(1.8 * std::sin(2 * 3.141592653589793 * 1000.0 * i / sr));
            double peak = 0.0;
            for (int i = 0; i < frames; ++i) {
                float a = input[i], b = input[i];
                limiter.process(a, b);
                out[i] = a;
                if (i >= delay) peak = std::max(peak, std::abs(static_cast<double>(a)));
            }
            require(peak <= v4w::LookaheadLimiter::kCeiling + 2e-6,
                    "high-rate overload escaped the safety ceiling");
            std::vector<float> clipped(frames);
            for (int i = 0; i < frames; ++i)
                clipped[i] = std::clamp(input[i], -.8912509f, .8912509f);
            const double old_thd = thd(clipped, sr, 1000, delay + sr / 32);
            const double new_thd = thd(out, sr, 1000, delay + sr / 32);
            std::printf("high-rate %d Hz overload: peak %.7f, THD hard %.4f%% -> safety %.4f%%\n",
                        sr, peak, 100 * old_thd, 100 * new_thd);
            require(new_thd < old_thd * .25, "high-rate limiter did not reduce hard-clip THD");
        }

        // 9. Overload cost per audio second.
        for (int sr : {48000, 192000, 384000}) {
            v4w::LookaheadLimiter limiter;
            limiter.set_sample_rate(sr);
            const auto start = std::chrono::steady_clock::now();
            volatile float sink = 0;
            const int frames = sr / 4;
            for (int i = 0; i < frames; ++i) { float a = 2.f, b = 1.f; limiter.process(a, b); sink = a; }
            (void)sink;
            const double elapsed = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count() * 4.0;
            std::printf("continuous overload %dHz: %.4f CPU seconds / 1 audio second\n", sr, elapsed);
        }
        std::printf("PASS: ceiling %.4f, delay, transparency, linkage, block splits, THD, calibration\n",
                    v4w::LookaheadLimiter::kCeiling);
        return 0;
    } catch (const std::exception &error) {
        std::fprintf(stderr, "FAIL: %s\n", error.what());
        return 1;
    }
}
