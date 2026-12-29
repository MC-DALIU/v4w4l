// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 V4W4L contributors

#pragma once
// Partitioned FFT convolution for V4W4L (.irs / WAV impulse responses).

#include <algorithm>
#include <cmath>
#include <complex>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

#include <fftw3.h>
#include <sndfile.h>

namespace v4w {

class MonoConvolver {
public:
    MonoConvolver() = default;
    ~MonoConvolver() { destroy_plans(); }
    MonoConvolver(const MonoConvolver &) = delete;
    MonoConvolver &operator=(const MonoConvolver &) = delete;

    bool load(const std::vector<float> &ir, int block = 512) {
        if (block < 1 || ir.empty()) return false;
        B_ = block;
        N_ = 2 * B_;
        P_ = static_cast<int>((ir.size() + B_ - 1) / B_);
        if (P_ < 1) return false;

        destroy_plans();
        in_time_.assign(static_cast<size_t>(N_), 0.0f);
        out_time_.assign(static_cast<size_t>(N_), 0.0f);
        overlap_.assign(static_cast<size_t>(B_), 0.0f);
        const std::complex<float> zero(0.0f, 0.0f);
        X_.assign(static_cast<size_t>(N_ / 2 + 1), zero);
        acc_.assign(static_cast<size_t>(N_ / 2 + 1), zero);
        hist_.assign(static_cast<size_t>(P_),
                     std::vector<std::complex<float>>(static_cast<size_t>(N_ / 2 + 1), zero));
        H_.assign(static_cast<size_t>(P_),
                  std::vector<std::complex<float>>(static_cast<size_t>(N_ / 2 + 1), zero));
        // Fixed-size streaming state: process() never allocates or frees.
        in_block_.assign(static_cast<size_t>(B_), 0.0f);
        out_ring_.assign(static_cast<size_t>(B_) * 2, 0.0f);
        ring_read_ = ring_write_ = 0;
        ring_count_ = 0;
        in_pos_ = 0;
        head_ = 0;

        fwd_ = fftwf_plan_dft_r2c_1d(N_, in_time_.data(),
                                     reinterpret_cast<fftwf_complex *>(X_.data()), FFTW_ESTIMATE);
        inv_ = fftwf_plan_dft_c2r_1d(N_, reinterpret_cast<fftwf_complex *>(acc_.data()),
                                     out_time_.data(), FFTW_ESTIMATE);
        if (!fwd_ || !inv_) {
            destroy_plans();
            return false;
        }

        for (int p = 0; p < P_; ++p) {
            std::fill(in_time_.begin(), in_time_.end(), 0.0f);
            const size_t off = static_cast<size_t>(p) * B_;
            const size_t n = std::min<size_t>(static_cast<size_t>(B_), ir.size() - off);
            std::copy(ir.begin() + off, ir.begin() + off + n, in_time_.begin());
            fftwf_execute(fwd_);
            H_[static_cast<size_t>(p)] = X_;
        }
        std::fill(in_time_.begin(), in_time_.end(), 0.0f);
        return true;
    }

    void process(const float *in, float *out, uint32_t n) {
        for (uint32_t i = 0; i < n; ++i) {
            in_block_[static_cast<size_t>(in_pos_++)] = in[i];
            if (in_pos_ == B_) {
                process_block();
                in_pos_ = 0;
            }
            if (ring_count_ > 0) {
                out[i] = out_ring_[ring_read_];
                if (++ring_read_ == out_ring_.size()) ring_read_ = 0;
                --ring_count_;
            } else {
                out[i] = 0.0f;
            }
        }
    }

    // Delay introduced by the partitioned block, in samples.
    std::size_t latency_frames() const {
        return B_ > 1 ? static_cast<std::size_t>(B_ - 1) : 0;
    }
    int block_size() const { return B_; }

private:
    void destroy_plans() {
        if (fwd_) fftwf_destroy_plan(fwd_);
        if (inv_) fftwf_destroy_plan(inv_);
        fwd_ = inv_ = nullptr;
    }

    void push_output(float value) {
        out_ring_[ring_write_] = value;
        if (++ring_write_ == out_ring_.size()) ring_write_ = 0;
        ++ring_count_;
    }

    void process_block() {
        std::copy(in_block_.begin(), in_block_.end(), in_time_.begin());
        std::fill(in_time_.begin() + B_, in_time_.end(), 0.0f);
        fftwf_execute(fwd_);
        hist_[static_cast<size_t>(head_)] = X_;

        std::fill(acc_.begin(), acc_.end(), std::complex<float>{});
        const int bins = N_ / 2 + 1;
        for (int p = 0; p < P_; ++p) {
            const int idx = (head_ - p + P_) % P_;
            const auto *x = hist_[static_cast<size_t>(idx)].data();
            const auto *h = H_[static_cast<size_t>(p)].data();
            for (int k = 0; k < bins; ++k) acc_[static_cast<size_t>(k)] += x[k] * h[k];
        }
        fftwf_execute(inv_);
        const float norm = 1.0f / static_cast<float>(N_);
        for (int i = 0; i < B_; ++i) {
            const float v = out_time_[static_cast<size_t>(i)] * norm + overlap_[static_cast<size_t>(i)];
            push_output(v);
            overlap_[static_cast<size_t>(i)] =
                out_time_[static_cast<size_t>(B_ + i)] * norm;
        }
        head_ = (head_ + 1) % P_;
    }

    int B_ = 512, N_ = 1024, P_ = 1, head_ = 0, in_pos_ = 0;
    std::vector<float> in_time_, out_time_, overlap_;
    std::vector<std::complex<float>> X_, acc_;
    std::vector<std::vector<std::complex<float>>> hist_, H_;
    std::vector<float> in_block_, out_ring_;
    size_t ring_read_ = 0, ring_write_ = 0, ring_count_ = 0;
    fftwf_plan fwd_ = nullptr, inv_ = nullptr;
};

class StereoConvolver {
public:
    bool load_wav(const std::string &path, double target_fs, float gain, std::string *err = nullptr) {
        SF_INFO info{};
        SNDFILE *sf = sf_open(path.c_str(), SFM_READ, &info);
        if (!sf) {
            if (err) *err = sf_strerror(nullptr);
            return false;
        }
        if (info.channels != 1 && info.channels != 2 && info.channels != 4) {
            sf_close(sf);
            if (err) *err = "unsupported channel count";
            return false;
        }
        std::vector<float> inter(static_cast<size_t>(info.frames) * info.channels);
        const sf_count_t got = sf_readf_float(sf, inter.data(), info.frames);
        sf_close(sf);
        const size_t frames = static_cast<size_t>(got);

        std::vector<std::vector<float>> ch(static_cast<size_t>(info.channels),
                                           std::vector<float>(frames));
        for (size_t i = 0; i < frames; ++i)
            for (int c = 0; c < info.channels; ++c)
                ch[c][i] = inter[i * info.channels + c] * gain;

        for (auto &c : ch) c = resample_linear(c, static_cast<double>(info.samplerate), target_fs);

        // Keep the FFT block duration roughly constant (~10.7 ms) across sample
        // rates. A fixed 512-frame partition makes 384 kHz convolution do 8x
        // more work per audio second and exceed a real-time callback budget.
        const int block = choose_block(target_fs);
        if (info.channels == 1) {
            ll_ = std::make_unique<MonoConvolver>();
            rr_ = std::make_unique<MonoConvolver>();
            if (!ll_->load(ch[0], block) || !rr_->load(ch[0], block)) return false;
        } else if (info.channels == 2) {
            ll_ = std::make_unique<MonoConvolver>();
            rr_ = std::make_unique<MonoConvolver>();
            if (!ll_->load(ch[0], block) || !rr_->load(ch[1], block)) return false;
        } else {
            ll_ = std::make_unique<MonoConvolver>();
            lr_ = std::make_unique<MonoConvolver>();
            rl_ = std::make_unique<MonoConvolver>();
            rr_ = std::make_unique<MonoConvolver>();
            if (!ll_->load(ch[0], block) || !lr_->load(ch[1], block) ||
                !rl_->load(ch[2], block) || !rr_->load(ch[3], block))
                return false;
        }
        // Fixed scratch buffers used by process() for arbitrary block lengths.
        scratch_.assign(kProcessChunk, 0.0f);
        scratch2_.assign(kProcessChunk, 0.0f);
        scratch3_.assign(kProcessChunk, 0.0f);
        scratch4_.assign(kProcessChunk, 0.0f);
        return true;
    }

    void process(float *l, float *r, uint32_t n) {
        if (!ll_) return;
        const bool true_stereo = lr_ && rl_ && rr_;
        for (uint32_t off = 0; off < n; off += kProcessChunk) {
            const uint32_t m = std::min(kProcessChunk, n - off);
            if (true_stereo) {
                ll_->process(l + off, scratch_.data(), m);
                rl_->process(r + off, scratch2_.data(), m);
                lr_->process(l + off, scratch3_.data(), m);
                rr_->process(r + off, scratch4_.data(), m);
                for (uint32_t i = 0; i < m; ++i) {
                    l[off + i] = scratch_[i] + scratch2_[i];
                    r[off + i] = scratch3_[i] + scratch4_[i];
                }
            } else if (ll_ && rr_) {
                ll_->process(l + off, scratch_.data(), m);
                rr_->process(r + off, scratch2_.data(), m);
                std::copy(scratch_.begin(), scratch_.begin() + m, l + off);
                std::copy(scratch2_.begin(), scratch2_.begin() + m, r + off);
            } else {
                return;
            }
        }
    }

    std::size_t latency_frames() const { return ll_ ? ll_->latency_frames() : 0; }

private:
    static constexpr uint32_t kProcessChunk = 1024;

    static int choose_block(double target_fs) {
        if (!(target_fs > 0.0)) return 512;
        if (target_fs <= 54000.0) return 512;
        if (target_fs <= 108000.0) return 1024;
        if (target_fs <= 216000.0) return 2048;
        return 4096;
    }

    // Band-limited windowed-sinc resampling for impulse responses. A causal
    // window truncates the pre-ringing of the first tap, so the result is
    // gain-normalised (DC sum for normal IRs, energy for zero-sum IRs) to keep
    // the convolution level identical at every sample rate.
    static std::vector<float> resample_linear(const std::vector<float> &in, double src, double dst) {
        if (in.empty() || src <= 0 || dst <= 0) return in;
        if (std::abs(src - dst) < 0.5) return in;
        const double ratio = dst / src;
        const size_t n = static_cast<size_t>(std::ceil(in.size() * ratio));
        std::vector<float> out(n, 0.0f);
        const double cutoff = std::min(1.0, ratio);
        const int half = 16;
        const double radius = half / cutoff;
        constexpr double pi = 3.14159265358979323846;
        for (size_t i = 0; i < n; ++i) {
            const double t = static_cast<double>(i) / ratio;
            const long center = static_cast<long>(std::floor(t));
            const int span = static_cast<int>(std::ceil(radius));
            double sum = 0.0;
            for (long k = center - span; k <= center + span; ++k) {
                if (k < 0 || k >= static_cast<long>(in.size())) continue;
                const double x = t - static_cast<double>(k);
                if (std::abs(x) > radius) continue;
                const double arg = pi * cutoff * x;
                const double sinc = std::abs(x) < 1e-12 ? 1.0 : std::sin(arg) / arg;
                const double w = 0.42 + 0.5 * std::cos(pi * x / radius) +
                                 0.08 * std::cos(2.0 * pi * x / radius);
                sum += static_cast<double>(in[static_cast<size_t>(k)]) * cutoff * sinc * w;
            }
            out[i] = static_cast<float>(sum);
        }
        double input_sum = 0.0, output_sum = 0.0;
        for (float v : in) input_sum += v;
        for (float v : out) output_sum += v;
        double scale = 1.0;
        if (std::abs(input_sum) > 1e-6 && std::abs(output_sum) > 1e-12) {
            scale = input_sum / output_sum;
        } else {
            double input_energy = 0.0, output_energy = 0.0;
            for (float v : in) input_energy += static_cast<double>(v) * v;
            for (float v : out) output_energy += static_cast<double>(v) * v;
            if (output_energy > 1e-18) scale = std::sqrt(input_energy / output_energy);
        }
        for (float &v : out) v = static_cast<float>(v * scale);
        return out;
    }

    std::unique_ptr<MonoConvolver> ll_, lr_, rl_, rr_;
    std::vector<float> scratch_, scratch2_, scratch3_, scratch4_;
};

}  // namespace v4w
