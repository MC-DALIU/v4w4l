// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 V4W4L contributors

#pragma once
// Shared EQ design/response helpers. Standard-library-only: the GUI must not
// include DspChain.h (and therefore FFTW/libsndfile) just to draw an EQ curve.

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstddef>

namespace v4w::eq {

inline constexpr std::size_t kBandCount = 18;
inline constexpr std::array<float, kBandCount> kCenterFrequenciesHz = {
    65, 93, 131, 185, 262, 370, 523, 740, 1000, 1500,
    2100, 3000, 4200, 6000, 8400, 11800, 16700, 20000};
inline constexpr double kDefaultSampleRate = 48000.0;
// Default EQ Q matches v4w::DebugTuning::eq_q (kept in sync; the baked tuning
// uses 6.0). Historically calibrated from the pink-noise band-8 capture.
inline constexpr double kDefaultQ = 6.0;
inline constexpr double kMinEffectiveGainDb = -60.0;
inline constexpr double kMaxEffectiveGainDb = 13.0;
inline constexpr double kPi = 3.141592653589793238462643383279502884;

using Gains = std::array<float, kBandCount>;

inline float linear_gain_from_db(double db) {
    return static_cast<float>(std::pow(10.0, db / 20.0));
}

// This is the existing DSP's conversion, not the UI control's raw range.
// In particular a -120 dB control value (linear 1e-6) still produces the
// actual -60 dB filter. Do not use this to overwrite the stored raw gain.
inline double effective_gain_db(float linear_gain) {
    const float gain = std::max(linear_gain, 1e-6f);
    return std::clamp(20.0 * std::log10(static_cast<double>(gain)),
                      kMinEffectiveGainDb, kMaxEffectiveGainDb);
}

// Normalized RBJ peaking-EQ coefficients, with denominator a0 == 1.
struct PeakingCoefficients {
    double b0 = 1.0, b1 = 0.0, b2 = 0.0;
    double a1 = 0.0, a2 = 0.0;
};

// fs, f0 and q have the same preconditions as the DSP filter designer:
// a positive sample rate/Q and center frequencies below Nyquist.
inline PeakingCoefficients peaking_coefficients(double fs, double f0,
                                                double q, double gain_db) {
    const double A = std::pow(10.0, gain_db / 40.0);
    const double w0 = 2.0 * kPi * f0 / fs;
    const double alpha = std::sin(w0) / (2.0 * q);
    const double cw = std::cos(w0);
    const double a0 = 1.0 + alpha / A;
    return {(1.0 + alpha * A) / a0, (-2.0 * cw) / a0,
            (1.0 - alpha * A) / a0, (-2.0 * cw) / a0,
            (1.0 - alpha / A) / a0};
}

using Coefficients = std::array<PeakingCoefficients, kBandCount>;

inline Coefficients coefficients_from_linear_gains(
        const Gains &linear_gains, double sample_rate = kDefaultSampleRate,
        double q = kDefaultQ) {
    Coefficients result{};
    for (std::size_t i = 0; i < kBandCount; ++i)
        result[i] = peaking_coefficients(sample_rate, kCenterFrequenciesHz[i],
                                         q, effective_gain_db(linear_gains[i]));
    return result;
}

// Evaluate the actual cascade, rather than interpolating slider positions.
// Precompute coefficients once for a plot with many frequency samples. The
// sample rate passed here must match the one used to construct coefficients.
inline double response_db(double frequency_hz, const Coefficients &coefficients,
                          double sample_rate = kDefaultSampleRate) {
    const double omega = 2.0 * kPi * frequency_hz / sample_rate;
    const std::complex<double> z1(std::cos(omega), -std::sin(omega));
    const std::complex<double> z2 = z1 * z1;
    double db = 0.0;
    for (const auto &c : coefficients) {
        const auto numerator = c.b0 + c.b1 * z1 + c.b2 * z2;
        const auto denominator = 1.0 + c.a1 * z1 + c.a2 * z2;
        db += 10.0 * std::log10(std::norm(numerator) / std::norm(denominator));
    }
    return db;
}

inline double response_db(double frequency_hz, const Gains &linear_gains,
                          double sample_rate = kDefaultSampleRate,
                          double q = kDefaultQ) {
    return response_db(frequency_hz,
                       coefficients_from_linear_gains(linear_gains, sample_rate, q),
                       sample_rate);
}

}  // namespace v4w::eq
