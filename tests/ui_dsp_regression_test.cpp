// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 V4W4L contributors

// Standalone regression executable; no audio device or Qt event loop required.
#include "core/EqResponse.h"
#include "core/DspChain.h"

#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <vector>

#include <unistd.h>

namespace {
int failures = 0;

void check(bool passed, const char *label) {
    std::printf("%s: %s\n", label, passed ? "PASS" : "FAIL");
    if (!passed) ++failures;
}

v4w::Params eq_params() {
    v4w::Params p;
    p.eq_enabled = true;
    p.anti_clip = false;  // Measure the linear EQ, not the output limiter.
    return p;
}

// A phase-continuous input, including when a control changes between blocks.
void fill_sine(std::vector<float> &samples, double frequency, double fs,
               std::size_t offset = 0, double amplitude = 0.001) {
    for (std::size_t i = 0; i < samples.size(); ++i)
        samples[i] = static_cast<float>(amplitude * std::sin(
            2.0 * v4w::eq::kPi * frequency * (i + offset) / fs));
}

// Settle for one second, then compare RMS over a whole second. All tested
// frequencies are integral Hz, so the measurement window contains full cycles.
double measure_db(v4w::DspChain &chain, const v4w::Params &p,
                  double frequency, int sample_rate = 48000) {
    // Also align the complete call to the convolver's 512-frame partitions,
    // keeping this test independent of its existing partial-block FIFO policy.
    std::vector<float> left(((sample_rate * 2 + 511) / 512) * 512), right;
    fill_sine(left, frequency, sample_rate);
    right = left;
    const auto input = left;
    chain.process(p, left.data(), right.data(), static_cast<uint32_t>(left.size()));
    double in_power = 0.0, out_power = 0.0;
    for (std::size_t i = sample_rate; i < static_cast<std::size_t>(sample_rate * 2); ++i) {
        in_power += static_cast<double>(input[i]) * input[i];
        out_power += static_cast<double>(left[i]) * left[i];
    }
    return 10.0 * std::log10(out_power / in_power);
}

// Explicit reference cascade updates coefficients while retaining delay state.
struct ReferenceEq {
    std::array<v4w::Biquad, v4w::eq::kBandCount> bands{};
    void configure(const v4w::Params &p) {
        for (std::size_t i = 0; i < bands.size(); ++i)
            bands[i].set_peaking(48000, v4w::eq::kCenterFrequenciesHz[i],
                                 v4w::eq::kDefaultQ,
                                 v4w::eq::effective_gain_db(p.eq_gain[i]));
    }
    float process(float x) {
        for (auto &band : bands) x = band.process(x);
        return x;
    }
};
}  // namespace

int main() {
    using namespace v4w::eq;
    static_assert(kBandCount == 18);
    static_assert(kDefaultSampleRate == 48000.0);
    static_assert(kDefaultQ == 4.0);
    static_assert(v4w::kEqFreqs == kCenterFrequenciesHz);

    {
        Gains flat{};
        flat.fill(1.0f);
        const auto coefficients = coefficients_from_linear_gains(flat);
        bool correct = true;
        for (double frequency : {0.0, 20.0, 65.0, 1000.0, 16700.0, 20000.0, 24000.0}) {
            correct &= std::abs(response_db(frequency, flat)) < 1e-10;
            correct &= std::abs(response_db(frequency, coefficients)) < 1e-10;
        }
        check(correct, "flat response / precomputed coefficients");
    }

    {
        auto p = eq_params();
        p.eq_gain[8] = linear_gain_from_db(-120.0);
        const auto raw = p.eq_gain;
        bool correct = effective_gain_db(p.eq_gain[8]) == -60.0;
        correct &= effective_gain_db(0.0f) == -60.0;
        correct &= effective_gain_db(-1.0f) == -60.0;
        correct &= effective_gain_db(linear_gain_from_db(30.0)) == 13.0;
        correct &= std::abs(response_db(1000.0, p.eq_gain) + 60.0) < 1e-7;
        p.eq_gain[8] = linear_gain_from_db(-60.0);
        const auto clamped = coefficients_from_linear_gains(p.eq_gain);
        const auto raw_coefficients = coefficients_from_linear_gains(raw);
        for (std::size_t i = 0; i < kBandCount; ++i) {
            // -60 dB -> float linear -> dB is about -59.99999959;
            // retain that existing conversion rather than rounding DSP gains.
            correct &= std::abs(clamped[i].b0 - raw_coefficients[i].b0) < 2e-8;
            correct &= std::abs(clamped[i].a2 - raw_coefficients[i].a2) < 2e-8;
        }
        check(correct, "raw -120 dB previews actual -60 dB, without rewriting raw gain");
    }

    {
        auto p = eq_params();
        v4w::DspChain chain;
        chain.set_sample_rate(48000);
        const double flat = measure_db(chain, p, 1000);
        p.eq_gain[8] = linear_gain_from_db(9.0);
        const double boosted = measure_db(chain, p, 1000);
        p.eq_gain[8] = linear_gain_from_db(-12.0);
        const double reduced = measure_db(chain, p, 1000);
        check(std::abs(flat) < 0.01 && std::abs(boosted - 9.0) < 0.01 &&
                  std::abs(reduced + 12.0) < 0.01,
              "live gain edits refresh coefficients, without set_sample_rate");
        std::printf("  measured flat/boost/cut: %.6f / %.6f / %.6f dB\n",
                    flat, boosted, reduced);
    }

    {
        auto p = eq_params();
        p.eq_gain[0] = linear_gain_from_db(7.0);
        p.eq_gain[8] = linear_gain_from_db(-4.0);
        v4w::DspChain chain;
        chain.set_sample_rate(48000);
        ReferenceEq reference;
        double max_error = 0.0;
        bool has_tail = false;
        std::vector<float> reference_history(192,0.0f);
        std::size_t output_offset = 0;
        // Deliberately short, uneven blocks retain a meaningful filter tail;
        // compare after the fixed 192-frame output-protection delay.
        for (int block = 0; block < 12; ++block) {
            if (block == 2) p.eq_gain[0] = linear_gain_from_db(-7.0);
            if (block == 4) p.eq_gain[8] = linear_gain_from_db(6.0);
            reference.configure(p);
            std::vector<float> left(17 + block * 3, 0.0f), right;
            if (block == 0) left[0] = 0.01f;
            right = left;
            auto expected = left;
            for (float &x : expected) x = reference.process(x);
            reference_history.insert(reference_history.end(),expected.begin(),expected.end());
            chain.process(p, left.data(), right.data(), static_cast<uint32_t>(left.size()));
            for (std::size_t i = 0; i < left.size(); ++i) {
                max_error = std::max(max_error, std::abs(static_cast<double>(left[i]) - reference_history[output_offset+i]));
                max_error = std::max(max_error, std::abs(static_cast<double>(right[i]) - reference_history[output_offset+i]));
                if (block >= 2 && std::abs(expected[i]) > 1e-8f) has_tail = true;
            }
            output_offset += left.size();
        }
        check(has_tail && max_error < 1e-9,
              "changed/unchanged bands and both channels preserve filter delay state");
        std::printf("  reference max sample error: %.12g\n", max_error);
    }

    {
        auto p = eq_params();
        v4w::DspChain chain;
        chain.set_sample_rate(48000);
        measure_db(chain, p, 1000);
        p.eq_enabled = false;
        p.eq_gain[8] = linear_gain_from_db(8.0);
        const double disabled = measure_db(chain, p, 1000);
        p.eq_enabled = true;
        const double enabled = measure_db(chain, p, 1000);
        p.bypass = true;
        p.eq_gain[8] = linear_gain_from_db(-8.0);
        const double bypassed = measure_db(chain, p, 1000);
        p.bypass = false;
        const double unbypassed = measure_db(chain, p, 1000);
        check(std::abs(disabled) < 0.01 && std::abs(enabled - 8.0) < 0.01 &&
                  std::abs(bypassed) < 0.01 && std::abs(unbypassed + 8.0) < 0.01,
              "edits while EQ disabled / master bypass apply when re-enabled");
    }

    {
        auto p = eq_params();
        const std::array<double, kBandCount> db = {
            3, -5, 2, -3, 6, -2, 4, -7, 9, -4, 2, -8, 5, -3, 6, -2, 3, -4};
        for (std::size_t i = 0; i < kBandCount; ++i)
            p.eq_gain[i] = linear_gain_from_db(db[i]);
        double max_error = 0.0;
        for (double frequency : kCenterFrequenciesHz) {
            v4w::DspChain chain;
            chain.set_sample_rate(48000);
            const double expected = response_db(frequency, p.eq_gain);
            const double measured = measure_db(chain, p, frequency);
            max_error = std::max(max_error, std::abs(measured - expected));
        }
        for (double frequency : {30.0, 111.0, 880.0, 2750.0, 12000.0, 22000.0}) {
            v4w::DspChain chain;
            chain.set_sample_rate(48000);
            max_error = std::max(max_error,
                std::abs(measure_db(chain, p, frequency) - response_db(frequency, p.eq_gain)));
        }
        check(max_error < 0.02, "shared response matches processed sines at 18 centers and between bands");
        std::printf("  maximum response discrepancy: %.9f dB\n", max_error);

        // Construction alone has the same 48 kHz/Q4 defaults as the preview.
        v4w::DspChain default_chain;
        const double default_error = std::abs(measure_db(default_chain, p, 880) -
                                               response_db(880, p.eq_gain));
        check(default_error < 0.02, "constructed DSP defaults match 48 kHz / Q4 preview");

        v4w::DspChain resampled;
        resampled.set_sample_rate(48000);
        measure_db(resampled, p, 1000);
        resampled.set_sample_rate(44100);
        const double rate_error = std::abs(measure_db(resampled, p, 1000, 44100) -
                                            response_db(1000, p.eq_gain, 44100));
        check(rate_error < 0.02, "sample-rate change invalidates all EQ coefficients");
    }

    {
        auto p = eq_params();
        p.eq_gain[8] = linear_gain_from_db(-120.0);
        const auto raw = p.eq_gain;
        v4w::DspChain chain;
        chain.set_sample_rate(48000);
        const double measured = measure_db(chain, p, 1000);
        check(std::abs(measured + 60.0) < 0.05 && p.eq_gain == raw,
              "DSP retains raw -120 dB but audio honors existing -60 dB floor");
        std::printf("  raw -120 dB measured: %.6f dB\n", measured);
        p.eq_gain[8] = linear_gain_from_db(30.0);
        const double ceiling = measure_db(chain, p, 1000);
        check(std::abs(ceiling - 13.0) < 0.02,
              "DSP / preview retain existing +13 dB ceiling");
    }

    {
        // Anonymous temporary WAV avoids changing repository fixtures. Closing
        // the descriptor and unlinking its verified mkstemps path removes only
        // the fixture created by this test.
        char path[] = "/tmp/v4w-ui-dsp-ir-XXXXXX.wav";
        const int fd = mkstemps(path, 4);
        bool ready = fd >= 0;
        if (ready) close(fd);
        SF_INFO info{};
        info.samplerate = 48000;
        info.channels = 1;
        info.format = SF_FORMAT_WAV | SF_FORMAT_FLOAT;
        SNDFILE *wav = ready ? sf_open(path, SFM_WRITE, &info) : nullptr;
        ready &= wav != nullptr;
        if (wav) {
            const float delta = 1.0f;
            ready &= sf_writef_float(wav, &delta, 1) == 1;
            sf_close(wav);
        }
        v4w::StereoConvolver convolver;
        ready &= ready && convolver.load_wav(path, 48000, 1.0f);
        if (fd >= 0) unlink(path);
        check(ready, "convolution gain identity-IR fixture loads");
        if (ready) {
            v4w::Params p;
            p.convolver = &convolver;
            p.conv_enabled = true;
            p.anti_clip = false;
            v4w::DspChain chain;
            chain.set_sample_rate(48000);
            const double unity = measure_db(chain, p, 1000);
            p.conv_gain = 0.25f;
            const double quarter = measure_db(chain, p, 1000);
            p.conv_enabled = false;
            const double disabled = measure_db(chain, p, 1000);
            p.conv_enabled = true;
            p.bypass = true;
            const double bypassed = measure_db(chain, p, 1000);
            p.bypass = false;
            p.convolver = nullptr;
            const double missing_ir = measure_db(chain, p, 1000);
            check(std::abs(unity) < 0.01 &&
                      std::abs(quarter - 20.0 * std::log10(0.25)) < 0.01 &&
                      std::abs(disabled) < 0.01 && std::abs(bypassed) < 0.01 &&
                      std::abs(missing_ir) < 0.01,
                  "live convolution gain applies only to enabled IR; bypass stays exact");
            std::printf("  convolution unity/quarter/off/bypass/no-IR: "
                        "%.6f / %.6f / %.6f / %.6f / %.6f dB\n",
                        unity, quarter, disabled, bypassed, missing_ir);
        }
    }

    std::printf("%s (%d failure(s))\n", failures ? "FAILED" : "ALL PASS", failures);
    return failures ? 1 : 0;
}
