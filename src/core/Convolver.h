// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 V4W4L contributors

#pragma once
// Partitioned FFT convolution for V4W4L (.irs / WAV impulse responses).

#include <algorithm>
#include <complex>
#include <cstdint>
#include <cstring>
#include <deque>
#include <memory>
#include <string>
#include <vector>

#include <fftw3.h>
#include <sndfile.h>

namespace v4w {

class MonoConvolver {
public:
    ~MonoConvolver() {
        if (fwd_) fftwf_destroy_plan(fwd_);
        if (inv_) fftwf_destroy_plan(inv_);
    }

    bool load(const std::vector<float> &ir, int block = 512) {
        B_ = block;
        N_ = 2 * B_;
        P_ = static_cast<int>((ir.size() + B_ - 1) / B_);
        if (P_ < 1) return false;

        in_time_.assign(N_, 0.0f);
        out_time_.assign(N_, 0.0f);
        overlap_.assign(B_, 0.0f);
        X_.assign(N_ / 2 + 1, {});
        acc_.assign(N_ / 2 + 1, {});
        hist_.assign(P_, std::vector<std::complex<float>>(N_ / 2 + 1, std::complex<float>(0, 0)));
        H_.assign(P_, std::vector<std::complex<float>>(N_ / 2 + 1, std::complex<float>(0, 0)));
        head_ = 0;
        in_fifo_.clear();
        out_fifo_.clear();

        fwd_ = fftwf_plan_dft_r2c_1d(N_, in_time_.data(),
                                     reinterpret_cast<fftwf_complex *>(X_.data()), FFTW_ESTIMATE);
        inv_ = fftwf_plan_dft_c2r_1d(N_, reinterpret_cast<fftwf_complex *>(acc_.data()),
                                     out_time_.data(), FFTW_ESTIMATE);
        if (!fwd_ || !inv_) return false;

        for (int p = 0; p < P_; ++p) {
            std::fill(in_time_.begin(), in_time_.end(), 0.0f);
            const size_t off = static_cast<size_t>(p) * B_;
            const size_t n = std::min<size_t>(B_, ir.size() - off);
            std::copy(ir.begin() + off, ir.begin() + off + n, in_time_.begin());
            fftwf_execute(fwd_);
            H_[p] = X_;
        }
        std::fill(in_time_.begin(), in_time_.end(), 0.0f);
        return true;
    }

    void process(const float *in, float *out, uint32_t n) {
        in_fifo_.insert(in_fifo_.end(), in, in + n);
        while (in_fifo_.size() >= static_cast<size_t>(B_)) {
            std::copy(in_fifo_.begin(), in_fifo_.begin() + B_, in_time_.begin());
            std::fill(in_time_.begin() + B_, in_time_.end(), 0.0f);
            fftwf_execute(fwd_);
            hist_[head_] = X_;

            std::fill(acc_.begin(), acc_.end(), std::complex<float>{});
            for (int p = 0; p < P_; ++p) {
                const int idx = (head_ - p + P_) % P_;
                const auto &h = H_[p];
                const auto &x = hist_[idx];
                for (size_t k = 0; k < acc_.size(); ++k) acc_[k] += x[k] * h[k];
            }
            fftwf_execute(inv_);
            const float norm = 1.0f / static_cast<float>(N_);
            for (int i = 0; i < B_; ++i) {
                const float v = out_time_[i] * norm + overlap_[i];
                out_fifo_.push_back(v);
                overlap_[i] = out_time_[B_ + i] * norm;
            }
            head_ = (head_ + 1) % P_;
            in_fifo_.erase(in_fifo_.begin(), in_fifo_.begin() + B_);
        }
        for (uint32_t i = 0; i < n; ++i) {
            if (!out_fifo_.empty()) {
                out[i] = out_fifo_.front();
                out_fifo_.pop_front();
            } else {
                out[i] = 0.0f;
            }
        }
    }

private:
    int B_ = 512, N_ = 1024, P_ = 1, head_ = 0;
    std::vector<float> in_time_, out_time_, overlap_;
    std::vector<std::complex<float>> X_, acc_;
    std::vector<std::vector<std::complex<float>>> hist_, H_;
    std::vector<float> in_fifo_;
    std::deque<float> out_fifo_;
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

        if (info.channels == 1) {
            ll_ = std::make_unique<MonoConvolver>();
            rr_ = std::make_unique<MonoConvolver>();
            if (!ll_->load(ch[0]) || !rr_->load(ch[0])) return false;
        } else if (info.channels == 2) {
            ll_ = std::make_unique<MonoConvolver>();
            rr_ = std::make_unique<MonoConvolver>();
            if (!ll_->load(ch[0]) || !rr_->load(ch[1])) return false;
        } else {
            ll_ = std::make_unique<MonoConvolver>();
            lr_ = std::make_unique<MonoConvolver>();
            rl_ = std::make_unique<MonoConvolver>();
            rr_ = std::make_unique<MonoConvolver>();
            if (!ll_->load(ch[0]) || !lr_->load(ch[1]) || !rl_->load(ch[2]) || !rr_->load(ch[3]))
                return false;
        }
        return true;
    }

    void process(float *l, float *r, uint32_t n) {
        if (n > scratch_.size()) {
            scratch_.resize(n);
            scratch2_.resize(n);
            scratch3_.resize(n);
            scratch4_.resize(n);
        }
        if (ll_ && lr_ && rl_ && rr_) {
            ll_->process(l, scratch_.data(), n);
            rl_->process(r, scratch2_.data(), n);
            lr_->process(l, scratch3_.data(), n);
            rr_->process(r, scratch4_.data(), n);
            for (uint32_t i = 0; i < n; ++i) {
                l[i] = scratch_[i] + scratch2_[i];
                r[i] = scratch3_[i] + scratch4_[i];
            }
        } else if (ll_ && rr_) {
            ll_->process(l, scratch_.data(), n);
            rr_->process(r, scratch2_.data(), n);
            std::copy(scratch_.begin(), scratch_.begin() + n, l);
            std::copy(scratch2_.begin(), scratch2_.begin() + n, r);
        }
    }

private:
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
