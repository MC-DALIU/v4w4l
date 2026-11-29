// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 V4W4L contributors

// Parse .vpf presets without a Windows machine. Uses generated presets so a
// clean clone has real coverage; an optional directory may add extra fixtures.
#include "core/VpfPreset.h"
#include "synthetic_vpf.h"
#include <cstdio>
#include <filesystem>
#include <string>
#include <utility>
#include <vector>

namespace {
struct Totals {
    int ok = 0;
    int bad = 0;
};

Totals parse_directory(const std::filesystem::path &dir) {
    Totals totals;
    for (const auto &entry : std::filesystem::directory_iterator(dir)) {
        if (!entry.is_regular_file() || entry.path().extension() != ".vpf") continue;
        v4w::VpfPreset preset;
        if (v4w::load_vpf(entry.path().string(), preset)) {
            ++totals.ok;
            std::printf("OK   %-30s mode=%-9s eq=%d bass=%d conv=%d\n",
                        entry.path().filename().string().c_str(), preset.mode.c_str(),
                        preset.eq_enabled, preset.bass_enabled, preset.conv_enabled);
        } else {
            ++totals.bad;
            std::printf("FAIL %s\n", entry.path().filename().string().c_str());
        }
    }
    return totals;
}
}  // namespace

int main(int argc, char **argv) {
    // Always sweep generated presets: the test must not pass silently just
    // because the machine has no local fixtures.
    const auto generated = v4w::test::temp_dir("vpf-sweep");
    for (const auto &[name, eq] : std::vector<std::pair<std::string, bool>>{
             {"synth-eq-bass", true}, {"synth-flat", false}}) {
        v4w::test::write_synthetic_vpf(generated, name, eq, true);
        v4w::test::write_synthetic_vpf(generated, name + "-nobass", eq, false);
    }
    Totals totals = parse_directory(generated);

    if (argc > 1) {
        const std::filesystem::path extra_dir = argv[1];
        if (std::filesystem::exists(extra_dir)) {
            const Totals extra = parse_directory(extra_dir);
            totals.ok += extra.ok;
            totals.bad += extra.bad;
        } else {
            std::printf("note: %s not present; generated presets only\n", argv[1]);
        }
    }

    std::error_code ignored;
    std::filesystem::remove_all(generated, ignored);
    std::printf("%d ok, %d failed\n", totals.ok, totals.bad);
    return totals.bad == 0 && totals.ok > 0 ? 0 : 1;
}
