// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 V4W4L contributors

#include "core/Convolver.h"
#include <cmath>
#include <cstdio>
#include <vector>
#include <sndfile.h>

int main() {
    const int sr = 48000;
    const int frames = 512;
    std::vector<float> ir(frames * 4, 0.0f);
    // 4ch order assumed: LL, LR, RL, RR.
    ir[0 * 4 + 0] = 1.0f;   // LL
    ir[0 * 4 + 1] = 0.25f;  // LR
    ir[0 * 4 + 2] = 0.25f;  // RL
    ir[0 * 4 + 3] = 0.5f;   // RR
    const char *path = "/tmp/v4w_stereo_ir.wav";
    SF_INFO info{};
    info.samplerate = sr;
    info.channels = 4;
    info.format = SF_FORMAT_WAV | SF_FORMAT_FLOAT;
    SNDFILE *sf = sf_open(path, SFM_WRITE, &info);
    if (!sf) { std::printf("cannot write IR\n"); return 1; }
    sf_writef_float(sf, ir.data(), frames);
    sf_close(sf);

    v4w::StereoConvolver c;
    std::string err;
    if (!c.load_wav(path, sr, 1.0f, &err)) {
        std::printf("load failed: %s\n", err.c_str());
        return 1;
    }
    const int n = 4096;
    std::vector<float> l(n, 0.0f), r(n, 0.0f);
    l[0] = 1.0f;
    c.process(l.data(), r.data(), n);
    float peak_l = 0, peak_r = 0;
    for (int i = 0; i < n; ++i) {
        peak_l = std::max(peak_l, std::fabs(l[i]));
        peak_r = std::max(peak_r, std::fabs(r[i]));
    }
    std::printf("true-stereo peaks: L=%.3f R=%.3f\n", peak_l, peak_r);
    const bool ok = peak_l > 0.9f && peak_l < 1.1f && peak_r > 0.2f && peak_r < 0.3f;
    std::printf("%s\n", ok ? "PASS" : "FAIL");
    return ok ? 0 : 1;
}
