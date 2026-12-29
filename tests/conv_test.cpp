// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 V4W4L contributors

#include "core/Convolver.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <unistd.h>
#include <sndfile.h>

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
    if (!(peak > 0.05)) return 1;

    // Resampling an IR to a higher rate must preserve convolution gain. A
    // 48 kHz IR loaded at 96/384 kHz previously gained 6/18 dB and clipped.
    const std::string wav = "/tmp/v4w-conv-rate-" + std::to_string(getpid()) + ".wav";
    {
        SF_INFO info{};
        info.samplerate = 48000; info.channels = 1; info.format = SF_FORMAT_WAV | SF_FORMAT_FLOAT;
        SNDFILE *f = sf_open(wav.c_str(), SFM_WRITE, &info);
        if (!f) return 1;
        std::vector<float> taps(200, 0.0f);
        taps[0] = 1.0f; taps[100] = 0.35f;
        sf_writef_float(f, taps.data(), static_cast<sf_count_t>(taps.size()));
        sf_close(f);
    }
    double reference = 0.0;
    bool rate_ok = true;
    for (double rate : {48000.0, 96000.0, 384000.0}) {
        v4w::StereoConvolver conv;
        if (!conv.load_wav(wav, rate, 1.0f)) { rate_ok = false; break; }
        const int frames = static_cast<int>(rate);
        std::vector<float> l(frames), r(frames);
        for (int i = 0; i < frames; ++i) {
            l[i] = r[i] = static_cast<float>(0.1 * std::sin(2.0 * M_PI * 1000.0 * i / rate));
        }
        conv.process(l.data(), r.data(), static_cast<uint32_t>(frames));
        double sum = 0.0; int count = 0;
        for (int i = frames / 2; i < frames; ++i) { sum += l[i] * l[i]; ++count; }
        const double rms = std::sqrt(sum / count);
        if (rate == 48000.0) reference = rms;
        const double ratio = reference > 0 ? rms / reference : 0.0;
        std::printf("conv rate %.0f rms=%.5f ratio=%.3f %s\n", rate, rms, ratio,
                    std::abs(ratio - 1.0) < 0.08 ? "PASS" : "FAIL");
        if (std::abs(ratio - 1.0) >= 0.08) rate_ok = false;
    }
    // Partitioned block timing and streaming must be independent of the
    // callback size and must not insert periodic zero gaps when a quantum does
    // not divide the FFT block. Also keep the convolution lookahead near a
    // constant time (~10.7 ms) instead of growing 8x at 384 kHz.
    bool streaming_ok = true;
    for (double rate : {48000.0, 192000.0, 384000.0}) {
        v4w::StereoConvolver probe;
        if (!probe.load_wav(wav, rate, 1.0f)) { streaming_ok = false; break; }
        const double latency_ms = 1000.0 * static_cast<double>(probe.latency_frames()) / rate;
        if (probe.latency_frames() == 0 || latency_ms < 9.0 || latency_ms > 12.0) {
            std::printf("conv latency %.0f Hz: %.2f ms FAIL\n", rate, latency_ms);
            streaming_ok = false;
        }
        const uint32_t frames = static_cast<uint32_t>(rate / 5.0);
        std::vector<float> ref_l(frames), ref_r(frames);
        for (uint32_t i = 0; i < frames; ++i) {
            ref_l[i] = ref_r[i] = static_cast<float>(0.1 * std::sin(2.0 * 3.141592653589793 * 1000.0 * i / rate));
        }
        v4w::StereoConvolver reference;
        if (!reference.load_wav(wav, rate, 1.0f)) { streaming_ok = false; break; }
        reference.process(ref_l.data(), ref_r.data(), frames);
        for (uint32_t chunk : {128u, 300u, 1000u}) {
            std::vector<float> l(frames), r(frames);
            for (uint32_t i = 0; i < frames; ++i)
                l[i] = r[i] = static_cast<float>(0.1 * std::sin(2.0 * 3.141592653589793 * 1000.0 * i / rate));
            v4w::StereoConvolver conv;
            if (!conv.load_wav(wav, rate, 1.0f)) { streaming_ok = false; break; }
            for (uint32_t off = 0; off < frames; off += chunk)
                conv.process(l.data() + off, r.data() + off, std::min(chunk, frames - off));
            double max_diff = 0.0;
            for (uint32_t i = 0; i < frames; ++i)
                max_diff = std::max(max_diff, static_cast<double>(std::fabs(l[i] - ref_l[i])));
            if (max_diff > 1e-6) {
                std::printf("conv %.0f Hz chunk %u differs by %.6f FAIL\n", rate, chunk, max_diff);
                streaming_ok = false;
                break;
            }
        }
    }
    std::printf("conv streaming/latency: %s\n", streaming_ok ? "PASS" : "FAIL");

    std::remove(wav.c_str());
    if (!rate_ok || !streaming_ok) return 1;
    return 0;
}
