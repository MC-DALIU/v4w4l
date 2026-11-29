// SPDX-License-Identifier: GPL-3.0-only
// Builds small, valid .vpf files at test time so the test-suite never depends
// on untracked fixtures (which would also drag original preset data into the
// repository). Only the public layout writer from VpfPreset.h is used.
#pragma once
#include "core/VpfPreset.h"
#include <cstdio>
#include <cstring>
#include <unistd.h>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace v4w::test {
inline std::filesystem::path temp_dir(const char *tag) {
    const auto base = std::filesystem::temp_directory_path() /
                      (std::string("v4w-") + tag + "-" + std::to_string(::getpid()));
    std::error_code ignored;
    std::filesystem::remove_all(base, ignored);
    std::filesystem::create_directories(base, ignored);
    return base;
}

// Creates a freestyle preset (796-byte payload) with recognisable settings.
inline std::filesystem::path write_synthetic_vpf(const std::filesystem::path &dir,
                                                 const std::string &name,
                                                 bool eq_enabled = true,
                                                 bool bass_enabled = true) {
    v4w::VpfPreset preset;
    preset.pre = 1.0f;
    preset.post = 0.96f;
    preset.eq_enabled = eq_enabled;
    if (eq_enabled)
        for (int i = 0; i < 18; ++i) preset.eq_gain[i] = 1.0f + 0.05f * static_cast<float>(i % 4);
    preset.bass_enabled = bass_enabled;
    preset.bass_mode = 1;
    preset.bass_spk = 40;
    preset.bass_gain = 5.0f;
    preset.clarity_enabled = true;
    preset.clarity_mode = 2;
    preset.clarity_gain = 0.3f;
    preset.comp_enabled = true;
    preset.comp_threshold_raw = 0.5f;
    preset.comp_ratio_raw = 0.4f;
    preset.comp_attack_raw = 0.2f;
    preset.comp_release_raw = 0.3f;
    preset.sv_enabled = false;
    preset.cure_enabled = true;
    preset.cure_level = 1;
    preset.tube_enabled = true;
    preset.reverb_enabled = true;
    preset.reverb_room = 0.4f;
    preset.reverb_damp = 0.5f;
    preset.reverb_wet = 0.3f;
    preset.spatial_enabled = true;
    preset.spatial_width = 1.5f;
    preset.vhe_enabled = true;
    preset.vhe_room = 2;
    preset.conv_enabled = false;
    const auto path = dir / (name + ".vpf");
    if (!v4w::save_vpf_freestyle(path.string(), preset)) return {};
    return path;
}

// Overwrites a 32-bit field inside the freestyle payload.
inline bool patch_vpf_i32(const std::filesystem::path &path, std::size_t payload_offset, int32_t value) {
    std::ifstream in(path, std::ios::binary);
    std::vector<char> data{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    if (data.size() < 18 + payload_offset + 4) return false;
    std::memcpy(data.data() + 18 + payload_offset, &value, sizeof(value));
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    out.write(data.data(), static_cast<std::streamsize>(data.size()));
    return static_cast<bool>(out);
}

inline bool patch_vpf_f32(const std::filesystem::path &path, std::size_t payload_offset, float value) {
    std::ifstream in(path, std::ios::binary);
    std::vector<char> data{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
    if (data.size() < 18 + payload_offset + 4) return false;
    std::memcpy(data.data() + 18 + payload_offset, &value, sizeof(value));
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    out.write(data.data(), static_cast<std::streamsize>(data.size()));
    return static_cast<bool>(out);
}
}  // namespace v4w::test
