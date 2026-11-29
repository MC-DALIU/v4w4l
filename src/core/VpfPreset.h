// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 V4W4L contributors

#pragma once
// Minimal .vpf reader for V4W 1.0.5.4 presets (2ch).
// Only the fields used by the M2 chain are exposed: pre/post gain, EQ enable
// and the 18 linear EQ gains. Unknown fields are left at defaults.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <string>
#include <vector>

namespace v4w {

struct VpfPreset {
    std::string mode;
    float pre = 1.0f;
    float post = 1.0f;
    bool eq_enabled = false;
    std::array<float, 18> eq_gain = [] {
        std::array<float, 18> a{};
        a.fill(1.0f);
        return a;
    }();
    bool comp_enabled = false;
    float comp_threshold_raw = 0.5f;
    float comp_ratio_raw = 0.5f;
    float comp_attack_raw = 0.1f;
    float comp_release_raw = 0.5f;
    float comp_gain_raw = 0.0f;

    bool bass_enabled = false;
    int bass_mode = 0;
    int bass_spk = 60;
    float bass_gain = 0.0f;

    bool clarity_enabled = false;
    int clarity_mode = 0;
    float clarity_gain = 0.0f;

    bool sv_enabled = false;
    float sv_ratio = 0.5f;
    float sv_volume = 0.5f;
    float sv_max_gain = 1.0f;

    bool cure_enabled = false;
    int cure_level = 0;
    bool tube_enabled = false;

    bool reverb_enabled = false;
    float reverb_room = 0.5f;
    float reverb_damp = 0.5f;
    float reverb_wet = 0.3f;
    float reverb_width = 0.7f;

    bool spatial_enabled = false;
    float spatial_width = 1.0f;
    bool vhe_enabled = false;
    int vhe_room = 0;

    bool conv_enabled = false;
    float conv_gain = 1.0f;
    std::string ir_path;
};

inline float read_f32(const std::vector<uint8_t> &b, size_t off) {
    float v = 0;
    std::memcpy(&v, b.data() + off, sizeof(v));
    return v;
}
inline int32_t read_i32(const std::vector<uint8_t> &b, size_t off) {
    int32_t v = 0;
    std::memcpy(&v, b.data() + off, sizeof(v));
    return v;
}

inline bool load_vpf(const std::string &path, VpfPreset &out) {
    std::ifstream f(path, std::ios::binary);
    if (!f) return false;
    std::vector<uint8_t> data((std::istreambuf_iterator<char>(f)), {});
    if (data.size() < 18) return false;
    if (std::memcmp(data.data(), "ViPER4WindowsX", 14) != 0) return false;

    constexpr size_t N = static_cast<size_t>(-1);
    struct Off {
        size_t bass_en = N, bass_mode = N, bass_spk = N, bass_gain = N;
        size_t clar_en = N, clar_mode = N, clar_gain = N;
        size_t comp_en = N, comp_thr = N, comp_ratio = N, comp_attack = N,
               comp_release = N, comp_gain = N;
        size_t sv_en = N, sv_ratio = N, sv_volume = N, sv_max = N;
        size_t cure_en = N, cure_level = N, tube_en = N;
        size_t rev_en = N, rev_size = N, rev_damp = N, rev_mix = N;
        size_t sp_en = N, sp_width = N, vhe_en = N, vhe_room = N;
        size_t eq_en = 0, eq_band = 0, post = 0;
    } o;

    const size_t payload = data.size() - 18;
    if (payload == 740) {  // music
        out.mode = "music";
        o.eq_en = 604; o.eq_band = 608; o.post = 736;
        o.bass_en = 532; o.bass_spk = 536; o.bass_gain = 540;
        o.clar_en = 544; o.clar_mode = 548; o.clar_gain = 552;
        o.comp_en = 680; o.comp_thr = 700; o.comp_ratio = 704;
        o.comp_attack = 716; o.comp_release = 720; o.comp_gain = 712;
        o.cure_en = 724; o.cure_level = 728; o.tube_en = 732;
        o.rev_en = 564; o.rev_size = 568; o.rev_damp = 576; o.rev_mix = 596;
        o.vhe_en = 556; o.vhe_room = 560;
    } else if (payload == 744) {  // movie
        out.mode = "movie";
        o.eq_en = 604; o.eq_band = 608; o.post = 740;
        o.bass_en = 532; o.bass_spk = 536; o.bass_gain = 540;
        o.clar_en = 544; o.clar_gain = 548;
        o.comp_en = 680; o.comp_thr = 700; o.comp_ratio = 704;
        o.comp_attack = 716; o.comp_release = 720; o.comp_gain = 712;
        o.sv_en = 724; o.sv_ratio = 728; o.sv_volume = 732; o.sv_max = 736;
        o.rev_en = 564; o.rev_size = 568; o.rev_damp = 576; o.rev_mix = 596;
    } else if (payload == 796) {  // freestyle
        out.mode = "freestyle";
        o.eq_en = 620; o.eq_band = 624; o.post = 792;
        o.bass_en = 532; o.bass_mode = 536; o.bass_spk = 540; o.bass_gain = 544;
        o.clar_en = 548; o.clar_mode = 552; o.clar_gain = 556;
        o.comp_en = 696; o.comp_thr = 720; o.comp_ratio = 724;
        o.comp_attack = 736; o.comp_release = 740; o.comp_gain = 732;
        o.sv_en = 764; o.sv_ratio = 768; o.sv_volume = 772; o.sv_max = 776;
        o.cure_en = 780; o.cure_level = 784; o.tube_en = 788;
        o.rev_en = 580; o.rev_size = 584; o.rev_damp = 592; o.rev_mix = 612;
        o.sp_en = 560; o.sp_width = 568; o.vhe_en = 564; o.vhe_room = 576;
    } else {
        return false;
    }

    const std::vector<uint8_t> p(data.begin() + 18, data.end());
    auto f32 = [&](size_t off, float def) { return off == N ? def : read_f32(p, off); };
    auto i32 = [&](size_t off, int def) { return off == N ? def : read_i32(p, off); };

    out.conv_enabled = read_i32(p, 4) != 0;
    out.conv_gain = read_f32(p, 8);
    {
        std::string ir;
        for (int i = 0; i < 260; ++i) {
            const uint16_t w = static_cast<uint16_t>(p[12 + 2 * i] | (p[13 + 2 * i] << 8));
            if (w == 0) break;
            ir.push_back(w < 128 ? static_cast<char>(w) : '?');
        }
        out.ir_path = ir;
    }

    out.pre = std::clamp(read_f32(p, 0), 0.0f, 4.0f);
    out.post = std::clamp(read_f32(p, o.post), 0.0f, 4.0f);
    out.eq_enabled = read_i32(p, o.eq_en) != 0;
    if (out.eq_enabled) {
        for (int i = 0; i < 18; ++i) {
            const float gain = read_f32(p, o.eq_band + 4 * i);
            out.eq_gain[i] = std::isfinite(gain) && gain >= 0.0f ? gain : 1.0f;
        }
    }
    out.comp_enabled = i32(o.comp_en, 0) != 0;
    out.comp_threshold_raw = f32(o.comp_thr, 0.5f);
    out.comp_ratio_raw = f32(o.comp_ratio, 0.5f);
    out.comp_attack_raw = f32(o.comp_attack, 0.1f);
    out.comp_release_raw = f32(o.comp_release, 0.5f);
    out.comp_gain_raw = f32(o.comp_gain, 0.0f);

    // Fields a V4W preset may leave unset (or store as an unrelated enum) are
    // clamped into the ranges this engine accepts, so a weird file cannot
    // abort the whole load with "out of range".
    const auto sanitise = [](float v, float lo, float hi, float def) {
        return std::isfinite(v) ? std::clamp(v, lo, hi) : def;
    };
    // Enum-like fields fall back to their default when the stored value does
    // not name a valid setting (a V4W preset may leave them unset or reuse the
    // slot for something else).
    const auto valid_enum = [](int v, int lo, int hi, int def) {
        return v >= lo && v <= hi ? v : def;
    };
    out.bass_enabled = i32(o.bass_en, 0) != 0;
    out.bass_mode = valid_enum(i32(o.bass_mode, 0), 0, 1, 0);
    out.bass_spk = valid_enum(i32(o.bass_spk, 60), 40, 125, 60);
    out.bass_gain = sanitise(f32(o.bass_gain, 0.0f), 0.0f, 7.0f, 0.0f);

    out.clarity_enabled = i32(o.clar_en, 0) != 0;
    out.clarity_mode = valid_enum(i32(o.clar_mode, 0), 0, 2, 0);
    out.clarity_gain = sanitise(f32(o.clar_gain, 0.0f), 0.0f, 2.0f, 0.0f);

    out.sv_enabled = i32(o.sv_en, 0) != 0;
    out.sv_ratio = f32(o.sv_ratio, 0.5f);
    out.sv_volume = f32(o.sv_volume, 0.5f);
    out.sv_max_gain = f32(o.sv_max, 1.0f);

    out.cure_enabled = i32(o.cure_en, 0) != 0;
    out.cure_level = valid_enum(i32(o.cure_level, 0), 0, 2, 0);
    out.tube_enabled = i32(o.tube_en, 0) != 0;

    out.reverb_enabled = i32(o.rev_en, 0) != 0;
    out.reverb_room = sanitise(f32(o.rev_size, 0.5f), 0.0f, 1.0f, 0.5f);
    out.reverb_damp = sanitise(f32(o.rev_damp, 0.5f), 0.0f, 1.0f, 0.5f);
    out.reverb_wet = sanitise(f32(o.rev_mix, 0.3f), 0.0f, 1.0f, 0.3f);

    out.spatial_enabled = i32(o.sp_en, 0) != 0;
    out.spatial_width = sanitise(f32(o.sp_width, 1.0f), 1.0f, 3.0f, 1.0f);
    out.vhe_enabled = i32(o.vhe_en, 0) != 0;
    out.vhe_room = valid_enum(i32(o.vhe_room, 0), 0, 4, 0);
    return true;
}

}  // namespace v4w

namespace v4w {

inline void put_f32(std::vector<uint8_t> &b, size_t off, float v) {
    std::memcpy(b.data() + off, &v, sizeof(v));
}
inline void put_i32(std::vector<uint8_t> &b, size_t off, int32_t v) {
    std::memcpy(b.data() + off, &v, sizeof(v));
}

// Export the currently supported fields as a Freestyle 796-byte payload.
// Unknown/unsupported fields stay zero; users can still load the file in V4W
// and in v4wd (fields we understand are preserved).
inline bool save_vpf_freestyle(const std::string &path, const VpfPreset &p) {
    std::vector<uint8_t> data(18 + 796, 0);
    std::memcpy(data.data(), "ViPER4WindowsX", 14);
    std::vector<uint8_t> body(796, 0);

    put_f32(body, 0, p.pre);
    put_i32(body, 4, p.conv_enabled ? 1 : 0);
    put_f32(body, 8, p.conv_gain);
    // IR path (UTF-16) at 12 is intentionally left empty.
    put_i32(body, 532, p.bass_enabled ? 1 : 0);
    put_i32(body, 536, p.bass_mode);
    put_i32(body, 540, p.bass_spk);
    put_f32(body, 544, p.bass_gain);
    put_i32(body, 548, p.clarity_enabled ? 1 : 0);
    put_i32(body, 552, p.clarity_mode);
    put_f32(body, 556, p.clarity_gain);
    put_i32(body, 560, p.spatial_enabled ? 1 : 0);
    put_i32(body, 564, p.vhe_enabled ? 1 : 0);
    put_f32(body, 568, p.spatial_width);
    put_i32(body, 576, p.vhe_room);
    put_i32(body, 580, p.reverb_enabled ? 1 : 0);
    put_f32(body, 584, p.reverb_room);
    put_f32(body, 592, p.reverb_damp);
    put_f32(body, 612, p.reverb_wet);
    put_i32(body, 620, p.eq_enabled ? 1 : 0);
    for (int i = 0; i < 18; ++i) put_f32(body, 624 + 4 * i, p.eq_gain[i]);
    put_i32(body, 696, p.comp_enabled ? 1 : 0);
    put_f32(body, 720, p.comp_threshold_raw);
    put_f32(body, 724, p.comp_ratio_raw);
    put_f32(body, 728, 0.0f);  // knee
    put_f32(body, 732, p.comp_gain_raw);
    put_f32(body, 736, p.comp_attack_raw);
    put_f32(body, 740, p.comp_release_raw);
    put_i32(body, 764, p.sv_enabled ? 1 : 0);
    put_f32(body, 768, p.sv_ratio);
    put_f32(body, 772, p.sv_volume);
    put_f32(body, 776, p.sv_max_gain);
    put_i32(body, 780, p.cure_enabled ? 1 : 0);
    put_i32(body, 784, p.cure_level);
    put_i32(body, 788, p.tube_enabled ? 1 : 0);
    put_f32(body, 792, p.post);

    std::copy(body.begin(), body.end(), data.begin() + 18);
    std::ofstream f(path, std::ios::binary);
    if (!f) return false;
    f.write(reinterpret_cast<const char *>(data.data()), data.size());
    return f.good();
}

}  // namespace v4w
