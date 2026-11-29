// SPDX-License-Identifier: GPL-3.0-only
#include "core/MeterHistory.h"
#include <atomic>
#include <cstdio>
#include <thread>

// Optional socketpair integration mode, without a daemon/PipeWire connection.
// Build with -DV4W_METER_DAEMON_TEST and daemon's usual link dependencies.
#ifdef V4W_METER_DAEMON_TEST
#define main v4wd_application_main
#include "../src/daemon/main.cpp"
#undef main
#include <stdexcept>

bool daemon_meter_test() {
    char config[] = "/tmp/v4w-meter-protocol-XXXXXX";
    if (!mkdtemp(config)) return false;
    setenv("XDG_CONFIG_HOME", config, 1);
    Demo demo;
    int first[2], second[2];
    if (socketpair(AF_UNIX, SOCK_STREAM, 0, first) ||
        socketpair(AF_UNIX, SOCK_STREAM, 0, second)) return false;
    for (int fd : {first[0], second[0]}) {
        timeval timeout{1, 0};
        setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout));
    }
    std::thread a([&] { handle_client(&demo, first[1]); });
    std::thread b([&] { handle_client(&demo, second[1]); });
    bool passed = true;
    auto receive = [](int fd) {
        std::string line;
        char ch;
        while (recv(fd, &ch, 1, 0) == 1 && ch != '\n') line += ch;
        if (line.empty()) throw std::runtime_error("meter reply timed out");
        return nlohmann::json::parse(line);
    };
    try {
        // Holding the control lock must not block meters on either connection.
        std::lock_guard lock(demo.control_mutex);
        send_all(first[0], "{\"cmd\":\"met");
        send_all(first[0], "ers\",\"request_id\":{\"nested\":7}}\n{\"cmd\":\"meters\",\"request_id\":null}\n");
        auto initial = receive(first[0]);
        auto idle = receive(first[0]);
        passed &= initial.at("request_id") == nlohmann::json{{"nested", 7}};
        passed &= !initial.at("has_processed").get<bool>() && initial.at("meter_sequence") == 0;
        passed &= initial.size() == 12 && idle.at("request_id").is_null();
        demo.meter_history.publish(0.9f, 0.0f, 0.0f, 0.4f);
        for (int i = 0; i < 5; ++i) demo.meter_history.publish(0.1f, 0.6f, 0.3f, 0.2f);
        send_all(first[0], "{\"cmd\":\"meters\",\"request_id\":\"a\"}\n");
        const auto spike_a = receive(first[0]);
        send_all(second[0], "{\"cmd\":\"meters\",\"request_id\":\"b\"}\n");
        const auto spike_b = receive(second[0]);
        passed &= spike_a.at("request_id") == "a" && spike_b.at("request_id") == "b";
        passed &= spike_a.at("input_peak") == spike_b.at("input_peak");
        passed &= std::abs(spike_a.at("input_peak").get<float>() - 0.9f) < 1e-6f;
        passed &= spike_a.at("meter_sequence") == 6 && spike_a.at("has_processed").get<bool>();
        for (const char *key : {"input_peak_l", "input_peak_r", "output_peak_l", "output_peak_r"})
            passed &= spike_a.at(key) == spike_b.at(key);
        passed &= spike_a.at("input_peak_l").get<float>() == 0.9f;
        passed &= spike_a.at("input_peak_r").get<float>() == 0.6f;
        passed &= spike_a.at("output_peak_l").get<float>() == 0.3f;
        passed &= spike_a.at("output_peak_r").get<float>() == 0.4f;
        send_all(first[0], "{\"cmd\":\"meters\"}\n");
        idle = receive(first[0]);
        passed &= idle.at("input_peak") == 0 && idle.at("output_peak") == 0;
        for (const char *key : {"input_peak_l", "input_peak_r", "output_peak_l", "output_peak_r"})
            passed &= idle.at(key) == 0;
        for (int i = 0; i < 300; ++i) demo.meter_history.publish(0.2f, 0.3f);
        send_all(first[0], "{\"cmd\":\"meters\"}\n");
        passed &= receive(first[0]).value("meter_overrun", false);
        passed &= demo.control_revision.load() == 0 && demo.parameter_epoch.load() == 0;
    } catch (...) { passed = false; }
    for (int fd : {first[0], second[0]}) { shutdown(fd, SHUT_RDWR); close(fd); }
    a.join();
    b.join();
    passed &= !std::filesystem::exists(std::string(config) + "/v4w");
    return passed;
}
#endif

int main() {
    int failures = 0;
    auto check = [&](bool ok, const char *name) {
        std::printf("%s: %s\n", name, ok ? "PASS" : "FAIL");
        if (!ok) ++failures;
    };
    v4w::MeterHistory history;
    v4w::MeterHistory::Cursor a, b;
    const auto empty = history.read(a);
    check(!empty.has_processed && empty.meter_sequence == 0 && empty.input_peak == 0,
          "empty history");
    history.publish(0.9f, 0.3f);
    for (int i = 0; i < 5; ++i) history.publish(0.1f, 0.2f);
    auto window = history.read(a);
    check(window.input_peak == 0.9f && window.output_peak == 0.3f && window.meter_sequence == 6,
          "short spike survives six-block polling window");
    check(history.read(b).input_peak == 0.9f, "independent reader does not consume peaks");
    window = history.read(a);
    check(window.input_peak == 0 && window.output_peak == 0 && window.has_processed &&
          window.meter_sequence == 6 && !window.meter_overrun, "idle returns zero without resetting sequence");
    history.publish(0.4f, 0.8f);
    window = history.read(a);
    check(window.input_peak == 0.4f && window.output_peak == 0.8f && window.meter_sequence == 7,
          "next window excludes consumed spike");
    check(history.read(b).output_peak == 0.8f, "second reader advances independently");
    for (std::size_t i = 0; i < v4w::MeterHistory::kCapacity + 20; ++i)
        history.publish(0.05f, 0.15f);
    window = history.read(a);
    check(window.meter_overrun && window.input_peak == 0.05f && window.output_peak == 0.15f,
          "overrun discards missing history and returns bounded recent window");
    check(!history.read(a).meter_overrun, "overrun catches cursor up without sticking");

    check(window.input_peak_l == 0 && window.input_peak_r == 0 &&
          window.output_peak_l == 0 && window.output_peak_r == 0,
          "legacy aggregate-only publish does not invent stereo peaks");

    v4w::MeterHistory stereo;
    v4w::MeterHistory::Cursor stereo_a, stereo_b;
    stereo.publish(0.9f, 0.0f, 0.0f, 0.7f);
    window = stereo.read(stereo_a);
    check(window.input_peak_l == 0.9f && window.input_peak_r == 0 &&
          window.output_peak_l == 0 && window.output_peak_r == 0.7f &&
          window.input_peak == 0.9f && window.output_peak == 0.7f,
          "left input and right output remain isolated");
    stereo.publish(0.1f, 0.8f, 0.6f, 0.2f);
    window = stereo.read(stereo_b);
    check(window.input_peak_l == 0.9f && window.input_peak_r == 0.8f &&
          window.output_peak_l == 0.6f && window.output_peak_r == 0.7f &&
          window.input_peak == 0.9f && window.output_peak == 0.7f,
          "window retains independent per-channel maxima across blocks");
    window = stereo.read(stereo_a);
    check(window.input_peak_l == 0.1f && window.input_peak_r == 0.8f &&
          window.output_peak_l == 0.6f && window.output_peak_r == 0.2f &&
          window.input_peak == 0.8f && window.output_peak == 0.6f,
          "stereo readers advance independently and aggregates use channel max");
    window = stereo.read(stereo_a);
    check(window.input_peak_l == 0 && window.input_peak_r == 0 &&
          window.output_peak_l == 0 && window.output_peak_r == 0,
          "idle returns zero for all four channels");

    v4w::MeterHistory fresh_history;
    fresh_history.publish(1.0f, 1.0f);
    for (std::size_t i = 0; i < v4w::MeterHistory::kInitialWindow; ++i)
        fresh_history.publish(0.1f, 0.2f);
    v4w::MeterHistory::Cursor fresh;
    window = fresh_history.read(fresh);
    check(window.input_peak == 0.1f && window.output_peak == 0.2f && !window.meter_overrun,
          "first read limits history to latest 64 blocks");

    v4w::MeterHistory concurrent;
    std::atomic<bool> finished{false};
    std::thread producer([&] {
        for (int i = 1; i <= 100000; ++i) {
            const float peak = static_cast<float>(i);
            concurrent.publish(peak, peak * 2, peak * 3, peak * 4);
        }
        finished.store(true);
    });
    v4w::MeterHistory::Cursor concurrent_cursor;
    bool consistent = true;
    uint64_t previous = 0;
    do {
        const auto observed = concurrent.read(concurrent_cursor);
        consistent &= observed.input_peak_r == observed.input_peak_l * 2;
        consistent &= observed.output_peak_l == observed.input_peak_l * 3;
        consistent &= observed.output_peak_r == observed.input_peak_l * 4;
        consistent &= observed.input_peak == observed.input_peak_r;
        consistent &= observed.output_peak == observed.output_peak_r;
        consistent &= observed.meter_sequence >= previous;
        previous = observed.meter_sequence;
    } while (!finished.load());
    producer.join();
    const auto last = concurrent.read(concurrent_cursor);
    check(consistent && last.meter_sequence == 100000,
          "concurrent overwrite never mixes four channels or decreases sequence");
#ifdef V4W_METER_DAEMON_TEST
    check(daemon_meter_test(), "daemon meters lock bypass, framing, ids, independent cursors, idle, overrun and no persistence");
#endif
    return failures ? 1 : 0;
}
