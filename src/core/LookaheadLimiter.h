// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace v4w {
// Always-on output safety limiter.
//
// Stated behaviour: stereo-linked, 4 ms lookahead, 100 ms release, ceiling
// -1.0 dBFS. The detector estimates inter-sample peaks with a 4-phase
// windowed-sinc FIR on the recent input history and keeps a small margin on
// top of the estimate. It is an estimate, not a certified ITU-R BS.1770
// true-peak meter, and it cannot undo distortion produced earlier in the
// chain; it only stops this stage from emitting samples at or above FS.
//
// Fixed storage, no allocation, no locks, no I/O inside process().
class LookaheadLimiter {
public:
    static constexpr double kLookaheadMs = 4.0;
    static constexpr double kReleaseMs = 100.0;
    static constexpr double kCeilingDb = -1.0;      // default ceiling
    static constexpr float kCeiling = 0.8912509381f;  // 10^(-1/20)
    static constexpr float kMinCeilingDb = -12.0f;    // user-selectable range
    static constexpr float kMaxCeilingDb = 0.0f;
    static constexpr int kPhases = 4;
    // Symmetric detection window: interpolate `kDetectDelay` samples in the
    // past so each estimate is centred in the tap window (one-sided kernels
    // droop badly near Nyquist). The lookahead absorbs the extra delay.
    static constexpr int kDetectDelay = 16;
    static constexpr int kTaps = 2 * kDetectDelay + 1;
    // Residual headroom for peaks that fall between the 4 detection phases.
    static constexpr double kInterpolationMargin = 1.015;  // ~+0.13 dB
    static constexpr std::size_t kCapacity = 4096;

    LookaheadLimiter() { set_sample_rate(48000.0); }

    void set_sample_rate(double rate) {
        const double finite = std::isfinite(rate) && rate >= 8000 && rate <= 384000 ? rate : 48000.0;
        finite_rate_ = finite;
        delay_ = std::clamp<std::size_t>(
            static_cast<std::size_t>(std::lround(finite * kLookaheadMs / 1000.0)), 1, kCapacity - 1);
        ramp_ = delay_ > kDetectDelay ? delay_ - kDetectDelay : delay_;
        if (ramp_ < 1) ramp_ = 1;
        release_ = 1.0 - std::exp(-1.0 / (finite * release_ms_ / 1000.0));
        reset();
    }

    // Debug tuning: release time and interpolation safety margin. Cheap to
    // call every block; it only recomputes the coefficient when values change.
    void configure(double release_ms, double margin) {
        release_ms = std::clamp(release_ms, 1.0, 1000.0);
        margin = std::clamp(margin, 1.0, 1.5);
        if (release_ms != release_ms_) {
            release_ms_ = release_ms;
            release_ = 1.0 - std::exp(-1.0 / (finite_rate_ * release_ms_ / 1000.0));
        }
        margin_ = margin;
    }

    void reset() {
        left_.fill(0.0f);
        right_.fill(0.0f);
        history_l_.fill(0.0f);
        history_r_.fill(0.0f);
        dq_count_ = 0;
        dq_head_ = 0;
        avg_ring_.fill(1.0);
        avg_sum_ = static_cast<double>(ramp_);
        avg_pos_ = 0;
        position_ = 0;
        time_ = 0;
        gain_ = 1.0;
        mix_ = 0.0;
        initialized_ = false;
        enable_step_ = 1.0 / static_cast<double>(delay_);
        disable_step_ = 1.0 / (finite_rate_ * 0.010);
    }

    std::size_t latency_frames() const { return delay_; }
    double gain() const { return gain_; }
    float ceiling_db() const { return ceiling_db_; }
    double reduction_db() const {
        return 20.0 * std::log10(std::max(gain_, 1e-6));
    }

    // Safety stage. The ceiling is a user setting (dBFS, clamped to the
    // supported range) and the user may switch protection off; switching is
    // ramped so it never clicks. The delay line always runs, so toggling does
    // not shift the timeline.
    void process(float &left, float &right) { process(left, right, kCeilingDb, true); }

    void process(float &left, float &right, float ceiling_db, bool enabled = true) {
        if (ceiling_db != ceiling_db_) {
            ceiling_db_ = std::clamp(ceiling_db, kMinCeilingDb, kMaxCeilingDb);
            ceiling_ = static_cast<float>(std::pow(10.0, static_cast<double>(ceiling_db_) / 20.0));
        }
        const std::size_t length = delay_ + 1;
        const std::size_t write = (position_ + delay_) % length;
        const float lin = std::isfinite(left) ? left : 0.0f;
        const float rin = std::isfinite(right) ? right : 0.0f;
        left_[write] = lin;
        right_[write] = rin;

        push_history(history_l_, lin);
        push_history(history_r_, rin);

        double peak = std::max(std::abs(static_cast<double>(lin)), std::abs(static_cast<double>(rin)));
        for (int phase = 1; phase < kPhases; ++phase) {
            peak = std::max(peak, std::abs(interpolate(history_l_, phase)));
            peak = std::max(peak, std::abs(interpolate(history_r_, phase)));
        }
        peak *= margin_;
        const double required = peak > ceiling_ ? static_cast<double>(ceiling_) / peak : 1.0;

        // The current sample will be emitted `delay_` ticks from now. Keep a
        // sliding minimum of the gains required by all pending samples in the
        // lookahead window, then average that target over the attack ramp so a
        // sudden peak produces a smooth linear reduction that still completes
        // `kDetectDelay` samples before the peak reaches the output. Both the
        // monotonic deque and the moving average are O(1) per sample; the old
        // per-peak schedule loop was O(delay) (1536 iterations per boosted
        // sample at 384 kHz) and could not keep up in real time.
        const double target = push_requirement(required);
        const double old_average = avg_ring_[avg_pos_];
        avg_ring_[avg_pos_] = target;
        avg_sum_ += target - old_average;
        if (++avg_pos_ >= ramp_) avg_pos_ = 0;
        const double averaged =
            std::clamp(avg_sum_ / static_cast<double>(ramp_), 0.0, 1.0);
        if (averaged < gain_) {
            gain_ = averaged;
        } else {
            const double released = gain_ + (1.0 - gain_) * release_;
            gain_ = std::min(averaged, released);
        }

        // Arm over one lookahead when switching on, fade out over 10 ms when
        // switching off, so the toggle cannot produce a discontinuity.
        if (!initialized_) { mix_ = enabled ? 1.0 : 0.0; initialized_ = true; }
        else if (enabled) mix_ = std::min(1.0, mix_ + enable_step_);
        else mix_ = std::max(0.0, mix_ - disable_step_);
        const double applied = 1.0 - mix_ * (1.0 - gain_);

        left = static_cast<float>(left_[position_] * applied);
        right = static_cast<float>(right_[position_] * applied);
        position_ = (position_ + 1) % length;
        ++time_;
    }

private:
    using History = std::array<float, kTaps>;

    static void push_history(History &history, float value) {
        for (std::size_t i = 0; i + 1 < history.size(); ++i) history[i] = history[i + 1];
        history.back() = value;
    }

    // Reconstruct the signal at (newest sample - kDetectDelay + phase/4) from
    // the last kTaps input samples: y = sum_j c_j * x[n - kTaps + 1 + j].
    static double interpolate(const History &history, int phase) {
        const auto &taps = kernel(phase);
        double sum = 0.0;
        for (int j = 0; j < kTaps; ++j) sum += taps[j] * static_cast<double>(history[j]);
        return sum;
    }

    // 4-phase, DC-normalised Blackman-windowed sinc. Computed once.
    static const std::array<double, kTaps> &kernel(int phase) {
        static const std::array<std::array<double, kTaps>, kPhases> table = [] {
            std::array<std::array<double, kTaps>, kPhases> result{};
            constexpr double pi = 3.14159265358979323846;
            for (int ph = 1; ph < kPhases; ++ph) {
                // Distance in samples between the interpolation point and each tap.
                const double fraction = static_cast<double>(ph) / kPhases - 1.0;  // (-1, 0)
                double sum = 0.0;
                for (int j = 0; j < kTaps; ++j) {
                    const double distance = static_cast<double>(kDetectDelay - j) + fraction;
                    const double sinc = std::abs(distance) < 1e-12 ? 1.0 : std::sin(pi * distance) / (pi * distance);
                    const double radius = static_cast<double>(kDetectDelay);
                    const double w = 0.42 + 0.5 * std::cos(pi * distance / radius) +
                                     0.08 * std::cos(2.0 * pi * distance / radius);
                    const double value = sinc * (std::abs(distance) < radius ? w : 0.0);
                    result[static_cast<std::size_t>(ph)][static_cast<std::size_t>(j)] = value;
                    sum += value;
                }
                // Force unity DC gain so a constant signal is preserved exactly.
                for (int j = 0; j < kTaps; ++j) result[static_cast<std::size_t>(ph)][static_cast<std::size_t>(j)] /= sum;
            }
            return result;
        }();
        return table[static_cast<std::size_t>(phase)];
    }

    // Monotonic deque over the last (delay_ + 1) required-gain values. Returns
    // their minimum, which is the gain target for the current output sample.
    double push_requirement(double value) {
        while (dq_count_ > 0) {
            const std::size_t back = (dq_head_ + dq_count_ - 1) % kCapacity;
            if (dq_val_[back] < value) break;
            --dq_count_;
        }
        const std::size_t slot = (dq_head_ + dq_count_) % kCapacity;
        dq_time_[slot] = time_;
        dq_val_[slot] = value;
        ++dq_count_;
        const uint64_t window = static_cast<uint64_t>(delay_ + 1);
        const uint64_t keep_from = time_ + 1 >= window ? time_ + 1 - window : 0;
        while (dq_count_ > 0 && dq_time_[dq_head_] < keep_from) {
            dq_head_ = (dq_head_ + 1) % kCapacity;
            --dq_count_;
        }
        return dq_val_[dq_head_];
    }

    std::array<float, kCapacity> left_{};
    std::array<float, kCapacity> right_{};
    std::array<uint64_t, kCapacity> dq_time_{};
    std::array<double, kCapacity> dq_val_{};
    std::array<double, kCapacity> avg_ring_{};
    History history_l_{};
    History history_r_{};
    std::size_t delay_ = 192;
    std::size_t ramp_ = 176;
    std::size_t position_ = 0;
    std::size_t dq_head_ = 0, dq_count_ = 0;
    std::size_t avg_pos_ = 0;
    double avg_sum_ = 176.0;
    uint64_t time_ = 0;
    double gain_ = 1.0;
    double mix_ = 0.0, enable_step_ = 1.0 / 192.0, disable_step_ = 1.0 / 480.0;
    bool initialized_ = false;
    double release_ = 0.0;
    double release_ms_ = kReleaseMs;
    double margin_ = kInterpolationMargin;
    double finite_rate_ = 48000.0;
    float ceiling_db_ = static_cast<float>(kCeilingDb);
    float ceiling_ = kCeiling;
};
}  // namespace v4w
