// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 V4W4L contributors

#include "core/Convolver.h"
#include <cmath>
#include <cstdio>

int main() {
    const int sr = 48000;
    // Short IR: delta at 0 + a small echo at 100 samples.
    std::vector<float> ir(200, 0.0f);
    ir[0] = 1.0f;
    ir[100] = 0.35f;
    v4w::MonoConvolver c;
    if (!c.load(ir, 512)) return 1;
    const int n = 48000;
    std::vector<float> in(n, 0.0f), out(n, 0.0f);
    for (int i = 0; i < n; ++i) in[i] = 0.1f * std::sin(2.0 * M_PI * 1000.0 * i / sr);
    c.process(in.data(), out.data(), n);
    // The first block is buffered; after that the delta should pass through.
    double peak = 0;
    for (int i = 1000; i < n; ++i) peak = std::max(peak, std::fabs(static_cast<double>(out[i])));
    std::printf("conv peak=%.4f %s\n", peak, peak > 0.05 ? "PASS" : "FAIL");
    return peak > 0.05 ? 0 : 1;
}
