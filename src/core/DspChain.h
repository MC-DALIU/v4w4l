// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 V4W4L contributors

#pragma once
// Minimal V4W4L DSP chain for M2: pre/post gain, pan, 18-band EQ,
// a simple stereo-linked compressor, and a smart-volume/AGC stage.
// Header-only so the daemon and test harness can share it.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

#include "Convolver.h"
#include "DebugParams.h"
#include "EqResponse.h"
#include "LookaheadLimiter.h"

namespace v4w {

// Preserve the existing public name while sharing the GUI/DSP frequency grid.
inline constexpr auto kEqFreqs = eq::kCenterFrequenciesHz;

struct Params {
    StereoConvolver *convolver = nullptr;  // not owned; RT only
    bool conv_enabled = false;
    float conv_gain = 1.0f;  // linear gain of the convolution output

    float pre = 1.0f;
    float post = 1.0f;
    float pan = 0.0f;  // -1 left .. +1 right
    bool swap_channels = false;  // correct reversed hardware routing
    bool bypass = false;

    bool eq_enabled = false;
    std::array<float, 18> eq_gain = [] {
        std::array<float, 18> a{};
        a.fill(1.0f);
        return a;
    }();  // linear, 1.0 = 0 dB

    bool comp_enabled = false;
    // Deprecated: the output safety limiter is always on. Kept so old
    // presets/states still parse; it no longer changes processing.
    bool anti_clip = true;
    // User-selectable safety ceiling in dBFS (clamped to -12..0) and switch.
    float limiter_ceiling_db = -1.0f;
    bool output_safety = true;
    float comp_threshold = -20.0f;  // dBFS
    float comp_ratio = 4.0f;
    float comp_attack = 10.0f;     // ms
    float comp_release = 100.0f;   // ms
    float comp_makeup = 0.0f;      // dB

    bool sv_enabled = false;
    float sv_target = -18.0f;      // dBFS
    float sv_max_gain = 4.0f;      // linear
    float sv_strength = 0.5f;      // 0..1

    bool bass_enabled = false;
    int bass_mode = 0;             // 0 natural, 1 pure
    int bass_spk = 60;             // 40..125
    float bass_gain = 0.0f;        // V4W raw 0..7

    bool clarity_enabled = false;
    int clarity_mode = 0;          // 0 natural, 1 ozone, 2 xhifi
    float clarity_gain = 0.0f;     // V4W raw 0..2

    bool cure_enabled = false;
    int cure_level = 0;            // 0..2

    bool tube_enabled = false;

    bool reverb_enabled = false;
    float reverb_room = 0.5f;     // 0..1
    float reverb_damp = 0.5f;     // 0..1
    float reverb_wet = 0.3f;      // 0..1
    float reverb_width = 0.7f;    // 0..1

    bool spatial_enabled = false;
    float spatial_width = 1.0f;    // V4W raw 1..3
    bool vhe_enabled = false;
    int vhe_room = 0;              // 0..4

    // Internal algorithm constants, exposed only through the debug console.
    // Defaults are the tuned behaviour; presets never carry these.
    DebugTuning debug;
};

class Biquad {
public:
    void set_peaking(double fs, double f0, double q, double gain_db) {
        const auto c = eq::peaking_coefficients(fs, f0, q, gain_db);
        b0_ = c.b0; b1_ = c.b1; b2_ = c.b2;
        a1_ = c.a1; a2_ = c.a2;
    }

    void set_low_shelf(double fs, double f0, double q, double gain_db) {
        const double A = std::pow(10.0, gain_db / 40.0);
        const double w0 = 2.0 * M_PI * f0 / fs;
        const double cw = std::cos(w0), sw = std::sin(w0);
        const double alpha = sw / (2.0 * q);
        const double beta = 2.0 * std::sqrt(A) * alpha;
        const double b0 = A * ((A + 1) - (A - 1) * cw + beta);
        const double b1 = 2 * A * ((A - 1) - (A + 1) * cw);
        const double b2 = A * ((A + 1) - (A - 1) * cw - beta);
        const double a0 = (A + 1) + (A - 1) * cw + beta;
        const double a1 = -2 * ((A - 1) + (A + 1) * cw);
        const double a2 = (A + 1) + (A - 1) * cw - beta;
        set_coeff(b0, b1, b2, a0, a1, a2);
    }

    void set_high_shelf(double fs, double f0, double q, double gain_db) {
        const double A = std::pow(10.0, gain_db / 40.0);
        const double w0 = 2.0 * M_PI * f0 / fs;
        const double cw = std::cos(w0), sw = std::sin(w0);
        const double alpha = sw / (2.0 * q);
        const double beta = 2.0 * std::sqrt(A) * alpha;
        const double b0 = A * ((A + 1) + (A - 1) * cw + beta);
        const double b1 = -2 * A * ((A - 1) + (A + 1) * cw);
        const double b2 = A * ((A + 1) + (A - 1) * cw - beta);
        const double a0 = (A + 1) - (A - 1) * cw + beta;
        const double a1 = 2 * ((A - 1) - (A + 1) * cw);
        const double a2 = (A + 1) - (A - 1) * cw - beta;
        set_coeff(b0, b1, b2, a0, a1, a2);
    }

    void set_highpass(double fs, double f0, double q) {
        const double w0 = 2.0 * M_PI * f0 / fs;
        const double cw = std::cos(w0), alpha = std::sin(w0) / (2.0 * q);
        const double b0 = (1 + cw) / 2, b1 = -(1 + cw), b2 = (1 + cw) / 2;
        const double a0 = 1 + alpha, a1 = -2 * cw, a2 = 1 - alpha;
        set_coeff(b0, b1, b2, a0, a1, a2);
    }

    void set_lowpass(double fs, double f0, double q) {
        const double w0 = 2.0 * M_PI * f0 / fs;
        const double cw = std::cos(w0), alpha = std::sin(w0) / (2.0 * q);
        const double b0 = (1 - cw) / 2, b1 = 1 - cw, b2 = (1 - cw) / 2;
        const double a0 = 1 + alpha, a1 = -2 * cw, a2 = 1 - alpha;
        set_coeff(b0, b1, b2, a0, a1, a2);
    }

    float process(float x) {
        const double y = b0_ * x + z1_;
        z1_ = b1_ * x - a1_ * y + z2_;
        z2_ = b2_ * x - a2_ * y;
        return static_cast<float>(y);
    }

    void reset() { z1_ = z2_ = 0.0; }

private:
    void set_coeff(double b0, double b1, double b2, double a0, double a1, double a2) {
        b0_ = b0 / a0; b1_ = b1 / a0; b2_ = b2 / a0;
        a1_ = a1 / a0; a2_ = a2 / a0;
    }

    double b0_ = 1.0, b1_ = 0.0, b2_ = 0.0, a1_ = 0.0, a2_ = 0.0;
    double z1_ = 0.0, z2_ = 0.0;
};

class Reverb {
public:
    void set_sample_rate(double fs) {
        const double scale = fs / 44100.0;
        static const int comb_tune[8] = {1116, 1188, 1277, 1356, 1422, 1491, 1557, 1617};
        static const int ap_tune[4] = {556, 441, 341, 225};
        for (int i = 0; i < 8; ++i) {
            comb_l_[i].assign(std::max(1, static_cast<int>(comb_tune[i] * scale)), 0.0f);
            comb_r_[i].assign(std::max(1, static_cast<int>(comb_tune[i] * scale + 23)), 0.0f);
            idx_l_[i] = idx_r_[i] = 0;
            filt_l_[i] = filt_r_[i] = 0.0f;
        }
        for (int i = 0; i < 4; ++i) {
            ap_l_[i].assign(std::max(1, static_cast<int>(ap_tune[i] * scale)), 0.0f);
            ap_r_[i].assign(std::max(1, static_cast<int>(ap_tune[i] * scale + 23)), 0.0f);
            ap_idx_l_[i] = ap_idx_r_[i] = 0;
        }
    }

    void process(float &l, float &r, const Params &p) {
        const auto &dbg = p.debug;
        const float input = (l + r) * dbg.reverb_input_gain;
        const float feedback = std::clamp(dbg.reverb_feedback_base +
                                          dbg.reverb_feedback_span * std::clamp(p.reverb_room, 0.0f, 1.0f),
                                          0.0f, 0.98f);
        const float damp = std::clamp(p.reverb_damp, 0.0f, 0.95f);
        float out_l = 0.0f, out_r = 0.0f;
        for (int i = 0; i < 8; ++i) {
            float &bl = comb_l_[i][idx_l_[i]];
            float &br = comb_r_[i][idx_r_[i]];
            out_l += bl;
            out_r += br;
            filt_l_[i] = bl * (1.0f - damp) + filt_l_[i] * damp;
            filt_r_[i] = br * (1.0f - damp) + filt_r_[i] * damp;
            bl = input + filt_l_[i] * feedback;
            br = input + filt_r_[i] * feedback;
            if (++idx_l_[i] >= static_cast<int>(comb_l_[i].size())) idx_l_[i] = 0;
            if (++idx_r_[i] >= static_cast<int>(comb_r_[i].size())) idx_r_[i] = 0;
        }
        for (int i = 0; i < 4; ++i) {
            float &al = ap_l_[i][ap_idx_l_[i]];
            float &ar = ap_r_[i][ap_idx_r_[i]];
            const float in_l = out_l, in_r = out_r;
            out_l = -in_l + al;
            out_r = -in_r + ar;
            al = in_l + al * dbg.reverb_ap_feedback;
            ar = in_r + ar * dbg.reverb_ap_feedback;
            if (++ap_idx_l_[i] >= static_cast<int>(ap_l_[i].size())) ap_idx_l_[i] = 0;
            if (++ap_idx_r_[i] >= static_cast<int>(ap_r_[i].size())) ap_idx_r_[i] = 0;
        }
        const float wet = std::clamp(p.reverb_wet, 0.0f, 1.0f);
        const float w1 = wet * (std::clamp(p.reverb_width, 0.0f, 1.0f) / 2.0f + 0.5f);
        const float w2 = wet * ((1.0f - std::clamp(p.reverb_width, 0.0f, 1.0f)) / 2.0f);
        l = l * (1.0f - wet) + out_l * w1 + out_r * w2;
        r = r * (1.0f - wet) + out_r * w1 + out_l * w2;
    }

private:
    std::array<std::vector<float>, 8> comb_l_, comb_r_;
    std::array<std::vector<float>, 4> ap_l_, ap_r_;
    std::array<int, 8> idx_l_{}, idx_r_{};
    std::array<int, 4> ap_idx_l_{}, ap_idx_r_{};
    std::array<float, 8> filt_l_{}, filt_r_{};
};

class Spatial {
public:
    void set_sample_rate(double fs) {
        fs_ = fs;
        static constexpr double kCombMs[4] = {7.1, 9.3, 11.7, 14.9};
        static constexpr double kApMs[2] = {1.7, 0.9};
        for (int i = 0; i < 4; ++i) {
            comb_l_[i].assign(std::max(1, static_cast<int>(fs * kCombMs[i] / 1000.0)), 0.0f);
            comb_r_[i].assign(std::max(1, static_cast<int>(fs * kCombMs[i] * 1.07 / 1000.0)), 0.0f);
            comb_idx_l_[i] = comb_idx_r_[i] = 0;
            comb_filt_l_[i] = comb_filt_r_[i] = 0.0f;
        }
        for (int i = 0; i < 2; ++i) {
            ap_l_[i].assign(std::max(1, static_cast<int>(fs * kApMs[i] / 1000.0)), 0.0f);
            ap_r_[i].assign(std::max(1, static_cast<int>(fs * kApMs[i] * 1.11 / 1000.0)), 0.0f);
            ap_idx_l_[i] = ap_idx_r_[i] = 0;
        }
    }

    void process(float &l, float &r, const Params &p) {
        const auto &dbg = p.debug;
        if (p.spatial_enabled) {
            // Width 1.0 is neutral; up to 3.0 widens the side signal by ~7 dB.
            const float width = std::clamp(p.spatial_width, 1.0f, 3.0f);
            const float gain = 1.0f + dbg.spatial_width_gain * (width - 1.0f);
            const float mid = 0.5f * (l + r);
            const float side = 0.5f * (l - r);
            const float trim = 1.0f / (1.0f + dbg.spatial_trim * (gain - 1.0f));
            l = (mid + side * gain) * trim;
            r = (mid - side * gain) * trim;
        }
        if (p.vhe_enabled) {
            // Headphone "room": cross-fed input through a compact Schroeder
            // network (four damped combs + two all-passes). Room size scales
            // the reflection spacing, the tail length and the wet amount.
            const double room = std::clamp(p.vhe_room, 0, 4);
            const float wet = std::clamp(dbg.vhe_wet_base + dbg.vhe_wet_step * static_cast<float>(room),
                                         0.0f, 1.0f);
            const float feedback = std::clamp(dbg.vhe_feedback_base + dbg.vhe_feedback_step *
                                                  static_cast<float>(room), 0.0f, 0.95f);
            const float damping = std::clamp(dbg.vhe_damping, 0.0f, 0.95f);
            const float in_l = l + dbg.vhe_crossfeed * r;
            const float in_r = r + dbg.vhe_crossfeed * l;
            float tail_l = 0.0f, tail_r = 0.0f;
            for (int i = 0; i < 4; ++i) {
                float &bl = comb_l_[i][static_cast<size_t>(comb_idx_l_[i])];
                float &br = comb_r_[i][static_cast<size_t>(comb_idx_r_[i])];
                tail_l += bl;
                tail_r += br;
                comb_filt_l_[i] = bl * (1.0f - damping) + comb_filt_l_[i] * damping;
                comb_filt_r_[i] = br * (1.0f - damping) + comb_filt_r_[i] * damping;
                bl = in_l + comb_filt_l_[i] * feedback;
                br = in_r + comb_filt_r_[i] * feedback;
                if (++comb_idx_l_[i] >= static_cast<int>(comb_l_[i].size())) comb_idx_l_[i] = 0;
                if (++comb_idx_r_[i] >= static_cast<int>(comb_r_[i].size())) comb_idx_r_[i] = 0;
            }
            tail_l *= dbg.vhe_tail_gain;
            tail_r *= dbg.vhe_tail_gain;
            for (int i = 0; i < 2; ++i) {
                float &al = ap_l_[i][static_cast<size_t>(ap_idx_l_[i])];
                float &ar = ap_r_[i][static_cast<size_t>(ap_idx_r_[i])];
                const float inl = tail_l, inr = tail_r;
                tail_l = -inl + al;
                tail_r = -inr + ar;
                al = inl + al * 0.5f;
                ar = inr + ar * 0.5f;
                if (++ap_idx_l_[i] >= static_cast<int>(ap_l_[i].size())) ap_idx_l_[i] = 0;
                if (++ap_idx_r_[i] >= static_cast<int>(ap_r_[i].size())) ap_idx_r_[i] = 0;
            }
            l = l * (1.0f - dbg.vhe_wet_mix * wet) + tail_l * wet;
            r = r * (1.0f - dbg.vhe_wet_mix * wet) + tail_r * wet;
        }
    }

private:
    double fs_ = 48000.0;
    std::array<std::vector<float>, 4> comb_l_, comb_r_;
    std::array<std::vector<float>, 2> ap_l_, ap_r_;
    std::array<int, 4> comb_idx_l_{}, comb_idx_r_{};
    std::array<float, 4> comb_filt_l_{}, comb_filt_r_{};
    std::array<int, 2> ap_idx_l_{}, ap_idx_r_{};
};

class DspChain {
public:
    void set_sample_rate(double fs) {
        fs_ = fs;
        q_ = eq::kDefaultQ;
        for (int i = 0; i < 18; ++i) eq_l_[i].reset(), eq_r_[i].reset();
        reverb_.set_sample_rate(fs);
        spatial_.set_sample_rate(fs);
        tube_.set_sample_rate(fs);
        limiter_.set_sample_rate(fs);
        coeff_dirty_ = true;
    }

    void process(const Params &p, float *l, float *r, uint32_t n) {
        if (p.bypass) {
            // No effects, but the always-on safety stage still runs so bypass
            // cannot emit samples above FS and keeps the same 4 ms timeline.
            limiter_.configure(p.debug.limiter_release_ms, p.debug.limiter_margin);
            for (uint32_t i = 0; i < n; ++i) limiter_.process(l[i], r[i], p.limiter_ceiling_db, p.output_safety);
            return;
        }

        if (p.conv_enabled && p.convolver) {
            p.convolver->process(l, r, n);
            for (uint32_t i = 0; i < n; ++i) {
                l[i] *= p.conv_gain;
                r[i] *= p.conv_gain;
            }
        }

        // Smooth pre/post/pan per block.
        const float pre0 = smooth_pre_, pre1 = p.pre;
        const float post0 = smooth_post_, post1 = p.post;
        const float pan0 = smooth_pan_, pan1 = std::clamp(p.pan, -1.0f, 1.0f);

        if (p.eq_enabled) rebuild_eq(p);

        if (p.bass_enabled) {
            // Calibration: 05_bass_max (Natural, raw 7, 40 mm) was fitted as
            // f0=72.4 Hz, Q=1.74, ~9.7 dB shelving gain. Keep the fitted shape
            // and scale the raw parameter onto that measured ceiling.
            const auto &dbg = p.debug;
            const double spk = std::clamp(p.bass_spk, 40, 125);
            const double f = dbg.bass_f0_base * std::pow(40.0 / spk, dbg.bass_f0_exp);
            const bool pure = p.bass_mode == 1;
            const double raw = std::clamp<double>(p.bass_gain, 0.0, 7.0);
            const double gain_db = dbg.bass_shelf_gain_db * (raw / 7.0) *
                                   (pure ? dbg.bass_pure_gain_mul : 1.0);
            const double q = pure ? dbg.bass_q_pure : dbg.bass_q_natural;
            const double ff = pure ? f * dbg.bass_pure_freq_mul : f;
            bass_l_.set_low_shelf(fs_, ff, q, gain_db);
            bass_r_.set_low_shelf(fs_, ff, q, gain_db);
            if (pure) {
                pure_lp_l_.set_lowpass(fs_, dbg.bass_pure_lp_hz, 0.707);
                pure_lp_r_.set_lowpass(fs_, dbg.bass_pure_lp_hz, 0.707);
                // Pure Bass in V4W also darkens the top end.
                pure_hf_l_.set_high_shelf(fs_, dbg.bass_pure_hf_hz, 0.7, dbg.bass_pure_hf_gain_db);
                pure_hf_r_.set_high_shelf(fs_, dbg.bass_pure_hf_hz, 0.7, dbg.bass_pure_hf_gain_db);
            }
        }
        // Clarity has three genuinely different shapes; previously all modes
        // shared one shelf and only moved its corner by a few hundred Hz, which
        // was inaudible.
        const auto &cdbg = p.debug;
        const double clarity_db = 20.0 * std::log10(1.0 + std::max(p.clarity_gain, 0.0f) *
                                                         cdbg.clarity_gain_scale);
        bool clarity_bell = false;
        if (p.clarity_enabled) {
            if (p.clarity_mode == 0) {
                // Natural: gentle air shelf, no mid presence.
                clarity_l_.set_high_shelf(fs_, cdbg.clarity_nat_hz, cdbg.clarity_nat_q,
                                          clarity_db * cdbg.clarity_nat_gain_mul);
                clarity_r_.set_high_shelf(fs_, cdbg.clarity_nat_hz, cdbg.clarity_nat_q,
                                          clarity_db * cdbg.clarity_nat_gain_mul);
            } else if (p.clarity_mode == 1) {
                // OZone+: mid presence plus a little air.
                clarity_l_.set_peaking(fs_, cdbg.clarity_oz_hz, cdbg.clarity_oz_q,
                                       clarity_db * cdbg.clarity_oz_gain_mul);
                clarity_r_.set_peaking(fs_, cdbg.clarity_oz_hz, cdbg.clarity_oz_q,
                                       clarity_db * cdbg.clarity_oz_gain_mul);
                clarity2_l_.set_high_shelf(fs_, cdbg.clarity_oz_air_hz, cdbg.clarity_oz_air_q,
                                           clarity_db * cdbg.clarity_oz_air_gain_mul);
                clarity2_r_.set_high_shelf(fs_, cdbg.clarity_oz_air_hz, cdbg.clarity_oz_air_q,
                                           clarity_db * cdbg.clarity_oz_air_gain_mul);
                clarity_bell = true;
            } else {
                // X-HiFi: stronger top-end shelf plus an air band lift.
                clarity_l_.set_high_shelf(fs_, cdbg.clarity_xh_hz, cdbg.clarity_xh_q,
                                          clarity_db * cdbg.clarity_xh_gain_mul);
                clarity_r_.set_high_shelf(fs_, cdbg.clarity_xh_hz, cdbg.clarity_xh_q,
                                          clarity_db * cdbg.clarity_xh_gain_mul);
                clarity2_l_.set_peaking(fs_, cdbg.clarity_xh_bell_hz, cdbg.clarity_xh_bell_q,
                                        clarity_db * cdbg.clarity_xh_bell_gain_mul);
                clarity2_r_.set_peaking(fs_, cdbg.clarity_xh_bell_hz, cdbg.clarity_xh_bell_q,
                                        clarity_db * cdbg.clarity_xh_bell_gain_mul);
                clarity_bell = true;
            }
        }
        for (uint32_t i = 0; i < n; ++i) {
            const float t = n > 1 ? static_cast<float>(i) / static_cast<float>(n - 1) : 1.0f;
            const float pre = pre0 + (pre1 - pre0) * t;
            const float post = post0 + (post1 - post0) * t;
            const float pan = pan0 + (pan1 - pan0) * t;
            float gl = 1.0f, gr = 1.0f;
            if (pan < 0.0f) { gl = 1.0f; gr = 1.0f + pan; }
            else { gl = 1.0f - pan; gr = 1.0f; }
            float xl = l[i] * pre * gl;
            float xr = r[i] * pre * gr;

            // Order follows the ViPERDSP reference chain (behavioural reference
            // only): EQ -> spatial -> leveling -> compressor -> tube -> bass ->
            // clarity -> cure -> reverb.
            if (p.eq_enabled) {
                for (int b = 0; b < 18; ++b) {
                    xl = eq_l_[b].process(xl);
                    xr = eq_r_[b].process(xr);
                }
            }
            if (p.spatial_enabled || p.vhe_enabled) {
                spatial_.process(xl, xr, p);
            }
            if (p.sv_enabled) {
                const float gain = sv_.process(xl, xr, p, fs_);
                xl *= gain; xr *= gain;
            }
            if (p.comp_enabled) {
                const float gain = comp_.process(xl, xr, p, fs_);
                xl *= gain; xr *= gain;
            }
            if (p.tube_enabled) {
                tube_.process(xl, xr, p.debug);
            }
            if (p.bass_enabled) {
                xl = bass_l_.process(xl);
                xr = bass_r_.process(xr);
                if (p.bass_mode == 1) {
                    // Pure Bass: add low-frequency harmonics, not just a shelf.
                    const float hl = pure_lp_l_.process(xl);
                    const float hr = pure_lp_r_.process(xr);
                    xl += p.debug.bass_pure_harmonics * std::tanh(p.debug.bass_pure_drive * hl);
                    xr += p.debug.bass_pure_harmonics * std::tanh(p.debug.bass_pure_drive * hr);
                    xl = pure_hf_l_.process(xl);
                    xr = pure_hf_r_.process(xr);
                }
            }
            if (p.clarity_enabled) {
                xl = clarity_l_.process(xl);
                xr = clarity_r_.process(xr);
                if (clarity_bell) {
                    xl = clarity2_l_.process(xl);
                    xr = clarity2_r_.process(xr);
                }
            }
            if (p.cure_enabled) {
                cure_.process(xl, xr, p.cure_level, fs_, p.debug);
            }
            if (p.reverb_enabled) {
                reverb_.process(xl, xr, p);
            }
            float out_l = xl * post;
            float out_r = xr * post;
            if (p.swap_channels) std::swap(out_l, out_r);
            limiter_.configure(p.debug.limiter_release_ms, p.debug.limiter_margin);
            limiter_.process(out_l, out_r, p.limiter_ceiling_db, p.output_safety);
            l[i] = out_l;
            r[i] = out_r;
        }
        smooth_pre_ = pre1;
        smooth_post_ = post1;
        smooth_pan_ = pan1;
    }

    // Current safety-limiter gain (1.0 = untouched) and its dB equivalent.
    double limiter_gain() const { return limiter_.gain(); }
    double limiter_reduction_db() const { return limiter_.reduction_db(); }

private:
    // Asymmetric soft saturation with a small DC blocker and a gentle top-end
    // rolloff; the output trim keeps the loudness change under ~1 dB so the
    // switch is a tone control rather than a volume boost.
    struct TubeState {
        float hp_l = 0.0f, hp_r = 0.0f;
        double fs_ = 48000.0;
        double lp_hz_ = 9000.0, lp_q_ = 0.707;
        Biquad lp_l_, lp_r_;
        void set_sample_rate(double fs) {
            fs_ = fs;
            lp_l_.set_lowpass(fs, 9000.0, 0.707);
            lp_r_.set_lowpass(fs, 9000.0, 0.707);
            lp_hz_ = 9000.0;
            lp_q_ = 0.707;
        }
        static float shape(float x, const DebugTuning &dbg) {
            return (std::tanh(dbg.tube_drive * x + dbg.tube_bias) - std::tanh(dbg.tube_bias)) *
                   dbg.tube_trim;
        }
        void process(float &l, float &r, const DebugTuning &dbg) {
            if (dbg.tube_lp_hz != lp_hz_ || dbg.tube_lp_q != lp_q_) {
                lp_hz_ = dbg.tube_lp_hz;
                lp_q_ = dbg.tube_lp_q;
                lp_l_.set_lowpass(fs_, lp_hz_, lp_q_);
                lp_r_.set_lowpass(fs_, lp_hz_, lp_q_);
            }
            float yl = shape(l, dbg), yr = shape(r, dbg);
            const float block = 1.0f - std::exp(-2.0f * static_cast<float>(M_PI) * dbg.tube_dc_hz /
                                                static_cast<float>(fs_));
            hp_l += block * (yl - hp_l);
            hp_r += block * (yr - hp_r);
            yl -= hp_l;
            yr -= hp_r;
            l = lp_l_.process(yl);
            r = lp_r_.process(yr);
        }
    };

    struct CureState {
        float lp_l = 0.0f, lp_r = 0.0f;
        float env = 0.0f;
        bool configured = false;
        Biquad hf_l_, hf_r_;
        void configure(double fs) {
            configured = true;  // shelf coefficients are refreshed per level below
            (void)fs;
        }
        void process(float &l, float &r, int level, double fs, const DebugTuning &dbg) {
            if (!configured) configure(fs);
            // Protect the top end as well: stronger levels roll the highs off,
            // which is what makes the stage audible on bright material.
            const double hf_db = level <= 0 ? dbg.cure_hf_db_low
                                : (level == 1 ? dbg.cure_hf_db_mid : dbg.cure_hf_db_high);
            hf_l_.set_high_shelf(fs, dbg.cure_hf_hz, dbg.cure_hf_q, hf_db);
            hf_r_.set_high_shelf(fs, dbg.cure_hf_hz, dbg.cure_hf_q, hf_db);
            const float cutoff = level >= 2 ? dbg.cure_cutoff_high
                                                 : (level == 1 ? dbg.cure_cutoff_mid : dbg.cure_cutoff_low);
            const float coef = 1.0f - std::exp(-2.0f * static_cast<float>(M_PI) * cutoff /
                                               static_cast<float>(fs));
            lp_l += coef * (l - lp_l);
            lp_r += coef * (r - lp_r);
            // Protection scales with programme level, so quiet passages keep
            // their image and loud peaks get more cross-feed.
            const float peak = std::max(std::abs(l), std::abs(r));
            env += dbg.cure_env_coef * (peak - env);
            const float drive = std::clamp(env * dbg.cure_drive, 0.0f, 1.0f);
            const float base = level <= 0 ? dbg.cure_mix_low
                              : (level == 1 ? dbg.cure_mix_mid : dbg.cure_mix_high);
            const float mix = base * (0.5f + 0.5f * drive);
            const float trim = 1.0f / (1.0f + dbg.cure_trim * mix);
            const float out_l = (l + lp_r * mix) * trim;
            const float out_r = (r + lp_l * mix) * trim;
            l = hf_l_.process(out_l);
            r = hf_r_.process(out_r);
        }
    };

    struct CompState {
        float env_db = -120.0f;
        float gain_db = 0.0f;

        float process(float l, float r, const Params &p, double fs) {
            const float peak = std::max(std::abs(l), std::abs(r));
            const float level_db = 20.0f * std::log10(std::max(peak, 1e-6f));
            const float attack = 1.0f - std::exp(-1.0f / (static_cast<float>(fs) *
                                       std::max(p.comp_attack, 1.0f) / 1000.0f));
            const float release = 1.0f - std::exp(-1.0f / (static_cast<float>(fs) *
                                        std::max(p.comp_release, 10.0f) / 1000.0f));
            env_db += (level_db > env_db ? attack : release) * (level_db - env_db);
            const float over = env_db - p.comp_threshold;
            const float knee = p.debug.comp_knee_db;  // soft knee, dB
            const float slope = 1.0f - 1.0f / std::max(p.comp_ratio, 1.0f);
            float reduction = 0.0f;
            if (over >= knee * 0.5f) reduction = -over * slope;
            else if (over > -knee * 0.5f) {
                const float t = over + knee * 0.5f;
                reduction = -(t * t / (2.0f * knee)) * slope;
            }
            const float target_db = reduction + p.comp_makeup;
            // Gain follows the same attack/release ballistics as the detector.
            gain_db += (target_db < gain_db ? attack : release) * (target_db - gain_db);
            return std::pow(10.0f, gain_db / 20.0f);
        }
    };

    struct SvState {
        float env = 0.01f;
        float gain = 1.0f;

        float process(float l, float r, const Params &p, double fs) {
            const auto &dbg = p.debug;
            const float x = 0.5f * (l * l + r * r);
            const float a = dbg.sv_env_coef;
            env = (1.0f - a) * env + a * x;
            const float db = 10.0f * std::log10(env + 1e-12f);
            const float want_db = p.sv_target - db;
            float target = std::pow(10.0f, want_db / 20.0f);
            const float floor_gain = std::max(dbg.sv_min_gain, 1e-4f);
            target = std::clamp(target, floor_gain, std::max(p.sv_max_gain, floor_gain));
            const float strength = std::clamp(p.sv_strength, 0.0f, 1.0f);
            const float coef = dbg.sv_gain_smooth_base + dbg.sv_gain_smooth_scale * strength;
            gain += (target - gain) * coef;
            (void)fs;
            return gain;
        }
    };

    void rebuild_eq(const Params &p) {
        const double q = std::clamp<double>(p.debug.eq_q, 0.05, 20.0);
        const bool q_changed = q != q_;
        if (q_changed) q_ = q;
        for (std::size_t i = 0; i < eq::kBandCount; ++i) {
            // Parameters are supplied afresh each block. Only redesign changed
            // bands (or all bands after a sample-rate/Q change), preserving the
            // biquads' delay state so editing a control does not reset audio.
            if (!q_changed && !coeff_dirty_ && p.eq_gain[i] == cached_eq_gain_[i]) continue;
            const double db = eq::effective_gain_db(p.eq_gain[i]);
            eq_l_[i].set_peaking(fs_, kEqFreqs[i], q_, db);
            eq_r_[i].set_peaking(fs_, kEqFreqs[i], q_, db);
            cached_eq_gain_[i] = p.eq_gain[i];
        }
        coeff_dirty_ = false;
    }

    double fs_ = eq::kDefaultSampleRate;
    double q_ = eq::kDefaultQ;
    bool coeff_dirty_ = true;
    eq::Gains cached_eq_gain_{};
    std::array<Biquad, 18> eq_l_{};
    std::array<Biquad, 18> eq_r_{};
    CompState comp_{};
    SvState sv_{};
    Biquad bass_l_{}, bass_r_{}, clarity_l_{}, clarity_r_{}, clarity2_l_{}, clarity2_r_{};
    Biquad pure_lp_l_{}, pure_lp_r_{}, pure_hf_l_{}, pure_hf_r_{};
    CureState cure_{};
    TubeState tube_{};
    Reverb reverb_{};
    Spatial spatial_{};
    LookaheadLimiter limiter_{};
    float smooth_pre_ = 1.0f;
    float smooth_post_ = 1.0f;
    float smooth_pan_ = 0.0f;
};

}  // namespace v4w
