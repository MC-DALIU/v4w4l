// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <algorithm>
#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>

namespace v4w {

// One RT producer, any number of readers with their own Cursor. All storage is
// fixed and lock-free. Sequentially consistent atomic slot fields make the
// stamp/peak/stamp validation portable even while a slot is overwritten.
class MeterHistory {
public:
    static constexpr std::size_t kCapacity = 256;
    static constexpr std::size_t kInitialWindow = 64;
    struct Cursor {
        uint64_t sequence = 0;
        bool initialized = false;
    };
    struct Window {
        float input_peak = 0;
        float output_peak = 0;
        float input_peak_l = 0, input_peak_r = 0;
        float output_peak_l = 0, output_peak_r = 0;
        uint64_t meter_sequence = 0;
        bool has_processed = false;
        bool meter_overrun = false;
    };

    // Legacy aggregate-only producer: preserve its peaks without inventing L/R.
    void publish(float input_peak, float output_peak) noexcept {
        publish_slot(input_peak, output_peak, 0, 0, 0, 0);
    }

    void publish(float input_l, float input_r, float output_l, float output_r) noexcept {
        publish_slot(std::max(input_l, input_r), std::max(output_l, output_r),
                     input_l, input_r, output_l, output_r);
    }

    Window read(Cursor &cursor) const noexcept {
        Window result;
        const uint64_t latest = published_.load();
        result.meter_sequence = latest;
        result.has_processed = latest != 0;
        uint64_t first;
        if (!cursor.initialized) {
            first = latest > kInitialWindow ? latest - kInitialWindow + 1 : 1;
        } else {
            first = cursor.sequence + 1;
            if (latest - cursor.sequence > kCapacity) {
                first = latest - kCapacity + 1;
                result.meter_overrun = true;
            }
        }
        // Bounded: never wait for RT or retry an overwritten/in-flight slot.
        for (uint64_t sequence = first; sequence <= latest; ++sequence) {
            const auto &slot = slots_[sequence % kCapacity];
            const uint64_t expected = sequence * 2;
            if (slot.stamp.load() != expected) {
                result.meter_overrun = true;
                continue;
            }
            const float input = slot.input.load();
            const float output = slot.output.load();
            const float input_l = slot.input_l.load();
            const float input_r = slot.input_r.load();
            const float output_l = slot.output_l.load();
            const float output_r = slot.output_r.load();
            if (slot.stamp.load() != expected) {
                result.meter_overrun = true;
                continue;
            }
            result.input_peak = std::max(result.input_peak, input);
            result.output_peak = std::max(result.output_peak, output);
            result.input_peak_l = std::max(result.input_peak_l, input_l);
            result.input_peak_r = std::max(result.input_peak_r, input_r);
            result.output_peak_l = std::max(result.output_peak_l, output_l);
            result.output_peak_r = std::max(result.output_peak_r, output_r);
        }
        cursor.sequence = latest;
        cursor.initialized = true;
        return result;
    }

private:
    static_assert(std::atomic<uint64_t>::is_always_lock_free);
    static_assert(std::atomic<float>::is_always_lock_free);
    struct Slot {
        std::atomic<uint64_t> stamp{0};
        std::atomic<float> input{0};
        std::atomic<float> output{0};
        std::atomic<float> input_l{0}, input_r{0};
        std::atomic<float> output_l{0}, output_r{0};
    };
    void publish_slot(float input, float output, float input_l, float input_r,
                      float output_l, float output_r) noexcept {
        const uint64_t sequence = ++producer_sequence_;
        auto &slot = slots_[sequence % kCapacity];
        slot.stamp.store(sequence * 2 + 1);
        slot.input.store(input);
        slot.output.store(output);
        slot.input_l.store(input_l);
        slot.input_r.store(input_r);
        slot.output_l.store(output_l);
        slot.output_r.store(output_r);
        slot.stamp.store(sequence * 2);
        published_.store(sequence);
    }
    std::array<Slot, kCapacity> slots_{};
    std::atomic<uint64_t> published_{0};
    uint64_t producer_sequence_ = 0; // accessed only by the RT producer
};

} // namespace v4w
