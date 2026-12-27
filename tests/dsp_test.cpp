// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 V4W4L contributors

// Minimal regression tests for DspChain (no audio device needed).
#include "core/DspChain.h"
#include <cmath>
#include <cstdio>
#include <vector>

static double rms(const std::vector<float> &x) {
    double s = 0;
    for (float v : x) s += static_cast<double>(v) * v;
    return std::sqrt(s / static_cast<double>(x.size()));
}

static std::vector<float> sine(double amp, double freq, int sr, int n) {
    std::vector<float> x(n);
    for (int i = 0; i < n; ++i)
        x[i] = static_cast<float>(amp * std::sin(2.0 * M_PI * freq * i / sr));
    return x;
}

int main() {
    const int sr = 48000;
    const int n = sr * 2;
    int failures = 0;

    // 1) bypass retains samples exactly after the agreed 4 ms output delay.
    {
        v4w::Params p;
        p.bypass = true;
        auto l = sine(0.2, 1000, sr, n), r = l;
        auto in = l;
        v4w::DspChain c;
        c.set_sample_rate(sr);
        c.process(p, l.data(), r.data(), n);
        bool same = true;
        const int delay = static_cast<int>(std::lround(sr * 0.004));
        for (int i = 0; i < n; ++i) same = same && (l[i] == (i < delay ? 0.0f : in[i-delay]));
        std::printf("bypass: %s\n", same ? "PASS" : "FAIL");
        if (!same) ++failures;
    }

    // 2) +6 dB EQ at 1 kHz should roughly double the amplitude.
    {
        v4w::Params p;
        p.eq_enabled = true;
        for (int i = 0; i < 18; ++i) p.eq_gain[i] = 1.0f;
        p.eq_gain[8] = 2.0f;
        auto l = sine(0.1, 1000, sr, n), r = l;
        v4w::DspChain c;
        c.set_sample_rate(sr);
        c.process(p, l.data(), r.data(), n);
        const double ratio = rms(l) / rms(sine(0.1, 1000, sr, n));
        std::printf("eq +6dB ratio: %.3f %s\n", ratio,
                    (ratio > 1.85 && ratio < 2.15) ? "PASS" : "FAIL");
        if (!(ratio > 1.85 && ratio < 2.15)) ++failures;
    }

    // 3) compressor should attenuate a 0.5 amplitude sine.
    {
        v4w::Params p;
        p.comp_enabled = true;
        p.comp_threshold = -20.0f;
        p.comp_ratio = 4.0f;
        auto l = sine(0.5, 1000, sr, n), r = l;
        v4w::DspChain c;
        c.set_sample_rate(sr);
        c.process(p, l.data(), r.data(), n);
        const double out = rms(l);
        std::printf("compressor rms: %.4f %s\n", out, out < 0.30 ? "PASS" : "FAIL");
        if (!(out < 0.30)) ++failures;
    }

    // 4) smart volume should attenuate a loud signal toward target.
    {
        v4w::Params p;
        p.sv_enabled = true;
        p.sv_target = -18.0f;
        p.sv_max_gain = 4.0f;
        p.sv_strength = 0.8f;
        auto l = sine(0.5, 1000, sr, n), r = l;
        v4w::DspChain c;
        c.set_sample_rate(sr);
        c.process(p, l.data(), r.data(), n);
        const double out = rms(l);
        std::printf("smart volume rms: %.4f %s\n", out, out < 0.30 ? "PASS" : "FAIL");
        if (!(out < 0.30)) ++failures;
    }

    // 5) bass low-shelf should boost 60 Hz.
    {
        v4w::Params p;
        // Use the reference bass calibration so the test verifies the
        // low-shelf path regardless of the tuned defaults.
        p.debug.bass_f0_base = 72.4f;
        p.debug.bass_shelf_gain_db = 9.7f;
        p.debug.bass_q_natural = 1.75f;
        p.debug.bass_pure_gain_mul = 1.3f;
        p.bass_enabled = true;
        p.bass_mode = 0;
        p.bass_spk = 40;
        p.bass_gain = 7.0f;
        auto l = sine(0.1, 60, sr, n), r = l;
        v4w::DspChain c;
        c.set_sample_rate(sr);
        c.process(p, l.data(), r.data(), n);
        const double ratio = rms(l) / rms(sine(0.1, 60, sr, n));
        std::printf("bass 60Hz ratio: %.3f %s\n", ratio, ratio > 1.5 ? "PASS" : "FAIL");
        if (!(ratio > 1.5)) ++failures;
    }

    // 6) clarity high-shelf should boost 8 kHz.
    {
        v4w::Params p;
        p.clarity_enabled = true;
        p.clarity_mode = 2;
        p.clarity_gain = 2.0f;
        auto l = sine(0.05, 8000, sr, n), r = l;
        v4w::DspChain c;
        c.set_sample_rate(sr);
        c.process(p, l.data(), r.data(), n);
        const double ratio = rms(l) / rms(sine(0.05, 8000, sr, n));
        std::printf("clarity 8k ratio: %.3f %s\n", ratio, ratio > 1.5 ? "PASS" : "FAIL");
        if (!(ratio > 1.5)) ++failures;
    }

    // 7) tube should change the waveform (nonlinear).
    {
        v4w::Params p;
        p.tube_enabled = true;
        auto l = sine(0.5, 1000, sr, n), r = l;
        auto in = l;
        v4w::DspChain c;
        c.set_sample_rate(sr);
        c.process(p, l.data(), r.data(), n);
        double diff = 0;
        for (int i = 0; i < n; ++i) diff += std::abs(l[i] - in[i]);
        std::printf("tube diff: %.3f %s\n", diff, diff > 1.0 ? "PASS" : "FAIL");
        if (!(diff > 1.0)) ++failures;
    }

    // 8) reverb should produce a tail after an impulse.
    {
        v4w::Params p;
        p.reverb_enabled = true;
        p.reverb_room = 0.9f;
        p.reverb_damp = 0.3f;
        p.reverb_wet = 0.6f;
        std::vector<float> l(n, 0.0f), r(n, 0.0f);
        l[0] = r[0] = 0.5f;
        v4w::DspChain c;
        c.set_sample_rate(sr);
        c.process(p, l.data(), r.data(), n);
        double tail = 0;
        for (int i = 4800; i < n; ++i) tail += static_cast<double>(l[i]) * l[i];
        std::printf("reverb tail: %.6f %s\n", tail, tail > 1e-6 ? "PASS" : "FAIL");
        if (!(tail > 1e-6)) ++failures;
    }

    // 9) 3D width should widen an out-of-phase stereo signal.
    {
        v4w::Params p;
        p.spatial_enabled = true;
        p.spatial_width = 3.0f;
        auto l = sine(0.1, 1000, sr, n);
        std::vector<float> r(n);
        for (int i = 0; i < n; ++i) r[i] = -l[i];
        auto in = l;
        v4w::DspChain c;
        c.set_sample_rate(sr);
        c.process(p, l.data(), r.data(), n);
        const double ratio = rms(l) / rms(in);
        std::printf("3d width ratio: %.3f %s\n", ratio, ratio > 1.1 ? "PASS" : "FAIL");
        if (!(ratio > 1.1)) ++failures;
    }

    // 10) Cure crossfeed should reduce out-of-phase side energy.
    {
        v4w::Params p;
        p.cure_enabled = true;
        p.cure_level = 0;
        auto l = sine(0.2, 1000, sr, n);
        std::vector<float> r(n);
        for (int i = 0; i < n; ++i) r[i] = -l[i];
        auto in_l = l;
        v4w::DspChain c;
        c.set_sample_rate(sr);
        c.process(p, l.data(), r.data(), n);
        double side_in = 0, side_out = 0;
        for (int i = 0; i < n; ++i) {
            side_in += std::pow(in_l[i] - (-in_l[i]), 2);
            side_out += std::pow(l[i] - r[i], 2);
        }
        std::printf("cure side ratio: %.3f %s\n", side_out / side_in,
                    side_out < side_in ? "PASS" : "FAIL");
        if (!(side_out < side_in)) ++failures;
    }

    // 11) Pure Bass must not be audibly identical to Natural.
    {
        v4w::Params nat;
        nat.bass_enabled = true; nat.bass_mode = 0; nat.bass_spk = 50; nat.bass_gain = 3.0f;
        v4w::Params pure = nat; pure.bass_mode = 1;
        auto l1 = sine(0.1, 80, sr, n), r1 = l1;
        auto l2 = l1, r2 = r1;
        v4w::DspChain c1, c2;
        c1.set_sample_rate(sr); c2.set_sample_rate(sr);
        c1.process(nat, l1.data(), r1.data(), n);
        c2.process(pure, l2.data(), r2.data(), n);
        double diff = 0;
        for (int i = 0; i < n; ++i) diff += std::abs(l1[i] - l2[i]);
        std::printf("pure/natural diff: %.3f %s\n", diff, diff > 1.0 ? "PASS" : "FAIL");
        if (!(diff > 1.0)) ++failures;
    }

    // 12) pan -1 must put signal only on left; swap corrects it.
    {
        v4w::Params p;
        p.pan = -1.0f;
        auto l = sine(0.2, 1000, sr, n), r = l;
        v4w::DspChain c;
        c.set_sample_rate(sr);
        c.process(p, l.data(), r.data(), n);  // ramp pan to -1
        l = sine(0.2, 1000, sr, n); r = l;
        c.process(p, l.data(), r.data(), n);
        const double left = rms(l), right = rms(r);
        std::printf("pan left: L=%.4f R=%.4f %s\n", left, right,
                    (left > 0.1 && right < 1e-4) ? "PASS" : "FAIL");
        if (!(left > 0.1 && right < 1e-4)) ++failures;

        p.swap_channels = true;
        auto l2 = sine(0.2, 1000, sr, n), r2 = l2;
        v4w::DspChain c2;
        c2.set_sample_rate(sr);
        c2.process(p, l2.data(), r2.data(), n);
        l2 = sine(0.2, 1000, sr, n); r2 = l2;
        c2.process(p, l2.data(), r2.data(), n);
        const double left2 = rms(l2), right2 = rms(r2);
        std::printf("pan left + swap: L=%.4f R=%.4f %s\n", left2, right2,
                    (left2 < 1e-4 && right2 > 0.1) ? "PASS" : "FAIL");
        if (!(left2 < 1e-4 && right2 > 0.1)) ++failures;
    }

    std::printf("%s (%d failure(s))\n", failures ? "FAILED" : "ALL PASS", failures);
    return failures ? 1 : 0;
}
