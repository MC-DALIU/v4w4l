// SPDX-License-Identifier: GPL-3.0-only
// A V4W preset may leave fields unset or store an unrelated value in a slot we
// map; loading must sanitise those instead of failing with "out of range".
// Runs entirely on generated presets, so it needs no fixtures in the tree.
#include "core/VpfPreset.h"
#include "synthetic_vpf.h"
#include <cstdio>
#include <filesystem>

namespace {
int failures = 0;
void check(bool ok, const char *name) {
    std::printf("%s: %s\n", ok ? "PASS" : "FAIL", name);
    if (!ok) ++failures;
}
}  // namespace

int main() {
    const auto dir = v4w::test::temp_dir("vpf-sanitise");
    const auto path = v4w::test::write_synthetic_vpf(dir, "clean");
    if (path.empty()) {
        std::printf("FAIL: could not create the synthetic preset\n");
        return 1;
    }

    // The generated file must load unchanged first.
    v4w::VpfPreset clean;
    check(v4w::load_vpf(path.string(), clean), "generated preset parses");
    check(clean.mode == "freestyle", "freestyle layout");
    check(clean.cure_level == 1 && clean.bass_mode == 1 && clean.vhe_room == 2,
          "generated values round-trip");

    // Now poison the fields a real V4W preset may leave unset.
    check(v4w::test::patch_vpf_i32(path, 784, 6226570), "patch cure_level");
    check(v4w::test::patch_vpf_i32(path, 536, 9), "patch bass_mode");
    check(v4w::test::patch_vpf_i32(path, 576, 77), "patch vhe_room");
    check(v4w::test::patch_vpf_f32(path, 568, 42.0f), "patch spatial_width");
    check(v4w::test::patch_vpf_f32(path, 0, 250.0f), "patch pre gain");

    v4w::VpfPreset preset;
    const bool ok = v4w::load_vpf(path.string(), preset);
    check(ok, "malformed but complete preset still parses");
    check(preset.cure_level == 0, "out-of-range Cure level falls back to the mildest setting");
    check(preset.bass_mode == 0, "invalid bass mode falls back to Natural");
    check(preset.vhe_room == 0, "invalid VHE room falls back to the smallest room");
    check(preset.spatial_width >= 1.0f && preset.spatial_width <= 3.0f, "spatial width clamped to 1..3");
    check(preset.pre <= 4.0f, "pre gain clamped to the accepted range");

    std::error_code ignored;
    std::filesystem::remove_all(dir, ignored);
    std::printf(failures ? "FAILURES: %d\n" : "ALL PASS\n", failures);
    return failures ? 1 : 0;
}
