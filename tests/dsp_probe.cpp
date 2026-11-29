// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 V4W4L contributors

// Offline probe for DspChain: impulse/sweep through EQ/comp/SV, raw output.
#include "core/DspChain.h"
#include <cmath>
#include <cstdio>
#include <fstream>
#include <vector>

int main(int argc, char **argv) {
    const int sr = 48000;
    const int n = sr * 5;
    std::vector<float> l(n), r(n);
    for (int i = 0; i < n; ++i) {
        const float t = static_cast<float>(i) / sr;
        const float x = 0.2f * std::sin(2.0f * M_PI * 1000.0f * t);
        l[i] = x;
        r[i] = x;
    }
    v4w::Params p;
    p.eq_enabled = true;
    for (int b = 0; b < 18; ++b) p.eq_gain[b] = 1.0f;
    p.eq_gain[8] = 2.0f;  // 1 kHz +6 dB
    p.comp_enabled = true;
    p.comp_threshold = -20.0f;
    p.comp_ratio = 4.0f;
    p.comp_attack = 10.0f;
    p.comp_release = 100.0f;
    p.sv_enabled = false;

    v4w::DspChain chain;
    chain.set_sample_rate(sr);
    chain.process(p, l.data(), r.data(), n);
    std::ofstream f(argv[1] ? argv[1] : "/tmp/dsp_probe.raw", std::ios::binary);
    f.write(reinterpret_cast<const char *>(l.data()), sizeof(float) * l.size());
    f.write(reinterpret_cast<const char *>(r.data()), sizeof(float) * r.size());
    float peak = 0;
    for (float x : l) peak = std::max(peak, std::abs(x));
    std::printf("peak=%.6f\n", peak);
    return 0;
}
