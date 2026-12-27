// SPDX-License-Identifier: GPL-3.0-only
// Behavioural regression for the tone/dynamics/spatial stages: each effect
// must actually change the signal, and toggling it must not work as a hidden
// volume control.
#include "core/DspChain.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <stdexcept>
#include <vector>

namespace {
constexpr int kRate = 48000;
constexpr size_t kFrames = kRate * 2;
constexpr double kPi = 3.141592653589793;
using Buffer = std::vector<float>;

void require(bool value, const char *message) {
    if (!value) throw std::runtime_error(message);
}

void stereo_tone(Buffer &l, Buffer &r, double amplitude, double left_hz, double right_hz, double phase = 0.0) {
    l.assign(kFrames, 0.0f);
    r.assign(kFrames, 0.0f);
    for (size_t i = 0; i < kFrames; ++i) {
        const double t = static_cast<double>(i) / kRate;
        l[i] = static_cast<float>(amplitude * std::sin(2 * kPi * left_hz * t));
        r[i] = static_cast<float>(amplitude * std::sin(2 * kPi * right_hz * t + phase));
    }
}

void render(const v4w::Params &params, Buffer &l, Buffer &r) {
    v4w::DspChain chain;
    chain.set_sample_rate(kRate);
    for (size_t offset = 0; offset < l.size(); offset += 256)
        chain.process(params, l.data() + offset, r.data() + offset,
                      static_cast<uint32_t>(std::min<size_t>(256, l.size() - offset)));
}

double rms(const Buffer &x) {
    double sum = 0;
    for (size_t i = kFrames / 2; i < x.size(); ++i) sum += static_cast<double>(x[i]) * x[i];
    return std::sqrt(sum / static_cast<double>(x.size() - kFrames / 2));
}

double difference_db(const Buffer &a, const Buffer &b) {
    double sum = 0;
    for (size_t i = kFrames / 2; i < a.size(); ++i) sum += std::pow(static_cast<double>(a[i] - b[i]), 2);
    return 10 * std::log10(std::max(sum / static_cast<double>(a.size() - kFrames / 2), 1e-20));
}

double thd(const Buffer &x, double hz) {
    const size_t from = kFrames / 2, count = x.size() - from;
    double fundamental = 0, harmonics = 0;
    for (int h = 1; h <= 8; ++h) {
        double re = 0, im = 0;
        for (size_t i = 0; i < count; ++i) {
            const double phase = 2 * kPi * h * hz * static_cast<double>(from + i) / kRate;
            re += x[from + i] * std::cos(phase);
            im += x[from + i] * std::sin(phase);
        }
        const double power = re * re + im * im;
        if (h == 1) fundamental = power; else harmonics += power;
    }
    return std::sqrt(harmonics / std::max(fundamental, 1e-30));
}

double tone_amplitude(const Buffer &x, double hz) {
    const size_t from = kFrames / 2, count = x.size() - from;
    double re = 0, im = 0;
    for (size_t i = 0; i < count; ++i) {
        const double phase = 2 * kPi * hz * static_cast<double>(from + i) / kRate;
        re += x[from + i] * std::cos(phase);
        im += x[from + i] * std::sin(phase);
    }
    return 2 * std::sqrt(re * re + im * im) / static_cast<double>(count);
}

// Side/mid energy ratio, a simple stereo-width indicator.
double side_mid(const Buffer &l, const Buffer &r) {
    double side = 0, mid = 0;
    for (size_t i = kFrames / 2; i < kFrames; ++i) {
        side += std::pow((static_cast<double>(l[i]) - r[i]) / 2, 2);
        mid += std::pow((static_cast<double>(l[i]) + r[i]) / 2, 2);
    }
    return std::sqrt(side / std::max(mid, 1e-30)); 
}

v4w::Params base_params() {
    v4w::Params p;
    p.output_safety = false;   // measure the effect, not the safety stage
    p.limiter_ceiling_db = 0;
    return p;
}
}  // namespace

int main() {
    int failures = 0;
    auto check = [&](bool ok, const char *name) {
        std::printf("%s: %s\n", ok ? "PASS" : "FAIL", name);
        if (!ok) ++failures;
    };
    try {
        // Tube: asymmetric saturation, but not a volume knob.
        {
            Buffer ref_l, ref_r; stereo_tone(ref_l, ref_r, .30, 220, 220);
            const Buffer dry_l = ref_l;
            render(base_params(), ref_l, ref_r);
            Buffer wet_l, wet_r; stereo_tone(wet_l, wet_r, .30, 220, 220);
            // Level-neutrality is a property of the Tube stage shape; pin the
            // reference bias/trim so the test does not depend on the baked
            // default tone colour (which intentionally lowers output).
            auto p = base_params(); p.tube_enabled = true;
            p.debug.tube_bias = 0.15f; p.debug.tube_trim = 0.62f;
            render(p, wet_l, wet_r);
            const double delta = 20 * std::log10(rms(wet_l) / rms(ref_l));
            const double distortion = thd(wet_l, 220);
            std::printf("tube: level %+.2f dB, THD %.2f%%\n", delta, 100 * distortion);
            check(std::abs(delta) < 1.0, "tube is roughly level-neutral");
            check(distortion > 0.02, "tube adds audible harmonic content");
            Buffer quiet_l, quiet_r; stereo_tone(quiet_l, quiet_r, .05, 220, 220);
            Buffer quiet_ref_l = quiet_l, quiet_ref_r = quiet_r;
            render(base_params(), quiet_ref_l, quiet_ref_r);
            auto qp = base_params(); qp.tube_enabled = true;
            qp.debug.tube_bias = 0.15f; qp.debug.tube_trim = 0.62f;
            render(qp, quiet_l, quiet_r);
            check(std::abs(20 * std::log10(rms(quiet_l) / rms(quiet_ref_l))) < .6,
                  "tube does not just raise the level at low input");
        }

        // Compressor: ratio has to change gain reduction, ratio 1 is a no-op.
        {
            Buffer l, r; stereo_tone(l, r, .5, 220, 1100);
            Buffer ref_l = l, ref_r = r; render(base_params(), ref_l, ref_r);
            const double dry = rms(ref_l);
            double previous = 0;
            for (double ratio : {1.0, 2.0, 4.0, 8.0}) {
                Buffer a, b; stereo_tone(a, b, .5, 220, 1100);
                auto p = base_params(); p.comp_enabled = true; p.comp_threshold = -20;
                p.comp_ratio = ratio; p.comp_attack = 10; p.comp_release = 100;
                render(p, a, b);
                const double attenuation = -20 * std::log10(rms(a) / dry);
                std::printf("compressor ratio %.0f: %.2f dB reduction\n", ratio, attenuation);
                if (ratio == 1.0) check(attenuation < .05, "ratio 1 does not compress");
                else check(attenuation > previous, "more ratio means more gain reduction");
                previous = attenuation;
            }
        }

        // 3D surround: width 1 is neutral, higher settings widen the image.
        {
            Buffer dry_l, dry_r; stereo_tone(dry_l, dry_r, .3, 700, 700, .9);
            render(base_params(), dry_l, dry_r);
            const Buffer ref_l = dry_l;
            const double neutral = side_mid(dry_l, dry_r);
            double previous = neutral;
            for (double width : {1.5, 2.0, 3.0}) {
                Buffer l, r; stereo_tone(l, r, .3, 700, 700, .9);
                auto p = base_params(); p.spatial_enabled = true; p.spatial_width = width;
                render(p, l, r);
                const double width_ratio = side_mid(l, r);
                std::printf("3D width %.1f: side/mid %.3f\n", width, width_ratio);
                check(width_ratio > previous, "wider setting widens the stereo image");
                previous = width_ratio;
            }
            Buffer exact_l, exact_r; stereo_tone(exact_l, exact_r, .3, 700, 700, .9);
            auto p = base_params(); p.spatial_enabled = true; p.spatial_width = 1.0;
            render(p, exact_l, exact_r);
            check(difference_db(exact_l, ref_l) < -120.0, "width 1 leaves the image untouched");
        }

        // VHE: the room setting must change how much reflection is added.
        {
            Buffer dry_l, dry_r; stereo_tone(dry_l, dry_r, .3, 700, 1100);
            render(base_params(), dry_l, dry_r);
            const Buffer ref_l = dry_l;
            double previous = -200.0;
            for (int room : {0, 1, 2, 3, 4}) {
                Buffer l, r; stereo_tone(l, r, .3, 700, 1100);
                auto p = base_params(); p.vhe_enabled = true; p.vhe_room = room;
                render(p, l, r);
                const double wet = difference_db(l, ref_l);
                std::printf("VHE room %d: wet/dry %.1f dB\n", room, wet);
                check(wet > previous, "larger room adds more reflection energy");
                previous = wet;
            }
        }

        // Cure+: level 0..2 must both cross-feed and tame the top end, and the
        // muting must grow with the level.
        {
            Buffer dry_l, dry_r; stereo_tone(dry_l, dry_r, .3, 700, 1100);
            render(base_params(), dry_l, dry_r);
            const double dry_width = side_mid(dry_l, dry_r);
            Buffer hf_ref_l, hf_ref_r; stereo_tone(hf_ref_l, hf_ref_r, .3, 8000, 8000);
            const double hf_dry = tone_amplitude(hf_ref_l, 8000);
            double previous_width = dry_width, previous_hf = 0;
            for (int level : {0, 1, 2}) {
                Buffer l, r; stereo_tone(l, r, .3, 700, 1100);
                auto p = base_params(); p.cure_enabled = true; p.cure_level = level;
                render(p, l, r);
                const double width = side_mid(l, r);
                Buffer hl, hr; stereo_tone(hl, hr, .3, 8000, 8000);
                auto hp = base_params(); hp.cure_enabled = true; hp.cure_level = level;
                render(hp, hl, hr);
                const double hf = 20 * std::log10(tone_amplitude(hl, 8000) / hf_dry);
                std::printf("Cure level %d: side/mid %.3f, 8 kHz %+.2f dB\n", level, width, hf);
                check(width < previous_width, "stronger Cure narrows the image further");
                check(hf < previous_hf - .5, "stronger Cure rolls off the top end further");
                previous_width = width;
                previous_hf = hf;
            }
        }
        // Clarity: the three modes must have distinguishable responses, not
        // just a shifted shelf corner.
        {
            auto response = [&](int mode, double hz) {
                Buffer dry_l, dry_r; stereo_tone(dry_l, dry_r, .25, hz, hz);
                render(base_params(), dry_l, dry_r);
                Buffer wet_l, wet_r; stereo_tone(wet_l, wet_r, .25, hz, hz);
                auto p = base_params(); p.clarity_enabled = true; p.clarity_mode = mode; p.clarity_gain = 1.0f;
                render(p, wet_l, wet_r);
                return 20 * std::log10(tone_amplitude(wet_l, hz) / tone_amplitude(dry_l, hz));
            };
            const double natural_3k = response(0, 3200), ozone_3k = response(1, 3200), xhifi_3k = response(2, 3200);
            const double natural_12k = response(0, 12000), ozone_12k = response(1, 12000), xhifi_12k = response(2, 12000);
            std::printf("clarity 3.2k: natural %+.2f ozone %+.2f xhifi %+.2f dB\n", natural_3k, ozone_3k, xhifi_3k);
            std::printf("clarity 12k : natural %+.2f ozone %+.2f xhifi %+.2f dB\n", natural_12k, ozone_12k, xhifi_12k);
            check(natural_3k < 1.5, "Natural keeps the presence band untouched");
            check(ozone_3k > natural_3k + 3.0, "OZone+ lifts presence well above Natural");
            check(xhifi_12k > natural_12k + 2.0, "X-HiFi is clearly airier than Natural");
            check(xhifi_12k > ozone_12k + 3.0, "X-HiFi has more top end than OZone+");
            check(ozone_3k > xhifi_3k + 3.0, "OZone+ has more presence than X-HiFi");
            check(natural_12k > 3.0 && natural_12k < 7.0, "Natural is a gentle air shelf");
        }
    } catch (const std::exception &error) {
        std::printf("FAIL: %s\n", error.what());
        return 1;
    }
    std::printf(failures ? "FAILURES: %d\n" : "ALL PASS\n", failures);
    return failures ? 1 : 0;
}
