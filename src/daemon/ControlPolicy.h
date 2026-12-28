// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include <nlohmann/json.hpp>
#include "core/DebugParams.h"
#include <cmath>
#include <limits>
#include <stdexcept>
#include <string>

namespace v4w::control {
using Json = nlohmann::json;
inline void require(bool condition, const std::string &message) {
    if (!condition) throw std::runtime_error(message);
}
inline void validate_patch(const Json &patch, bool strict = true, bool legacy_array = false) {
    require(patch.is_object(), "state must be a JSON object");
    for (auto it = patch.begin(); it != patch.end(); ++it) {
        const auto &k = it.key(); const auto &v = it.value();
        if (k == "cmd" || k == "request_id" || k == "format" || k == "version" || k == "scope") continue;
        if (k == "ir_path") { require(v.is_string(), "ir_path must be a string"); continue; }
        if (k == "preset_path") {
            require(v.is_string() && v.get<std::string>().size() <= 4096, "preset_path must be a path string");
            continue;
        }
        if (k == "preset_label") {
            require(v.is_string() && v.get<std::string>().size() <= 200, "preset_label must be a short string");
            continue;
        }
        if (k == "eq_gains") {
            require(v.is_array() && (legacy_array || v.size() == 18), "eq_gains must contain exactly 18 values");
            for (const auto &g : v)
                require(g.is_number() && std::isfinite(g.get<double>()) && g.get<double>() >= 0 && g.get<double>() <= std::numeric_limits<float>::max(),
                        "eq_gains must be finite nonnegative float gains");
            continue;
        }
        if (k == "sample_rate") {
            require(v.is_number_integer(), "sample_rate must be an integer");
            const int rate = v.get<int>();
            require(rate == 44100 || rate == 48000 || rate == 88200 || rate == 96000 ||
                        rate == 176400 || rate == 192000 || rate == 352800 || rate == 384000,
                    "sample_rate is not a supported rate");
            continue;
        }
        if (k == "output_format") {
            require(v.is_string(), "output_format must be a string");
            const std::string format = v.get<std::string>();
            require(format == "AUTO" || format == "S16LE" || format == "S24LE" || format == "S32LE",
                    "output_format is not supported");
            continue;
        }
        if (k == "debug") {
            require(v.is_object(), "debug must be an object");
            for (auto it2 = v.begin(); it2 != v.end(); ++it2) {
                const auto *spec = v4w::find_debug_spec(it2.key());
                require(spec != nullptr, "unknown debug parameter: " + it2.key());
                const auto &dv = it2.value();
                require(dv.is_number() && std::isfinite(dv.get<double>()),
                        "debug parameter " + it2.key() + " must be a finite number");
                const double number = dv.get<double>();
                require(number >= spec->min && number <= spec->max,
                        "debug parameter " + it2.key() + " out of range");
            }
            continue;
        }
        if (k == "output_safety_enabled") { require(v.is_boolean(), k + " must be boolean"); continue; }
        if (k == "swap_channels" || k == "bypass" || k == "anti_clip" ||
            k == "eq_enabled" || k == "comp_enabled" || k == "sv_enabled" ||
            k == "bass_enabled" || k == "clarity_enabled" || k == "cure_enabled" ||
            k == "tube_enabled" || k == "reverb_enabled" || k == "spatial_enabled" ||
            k == "vhe_enabled" || k == "conv_enabled") {
            require(v.is_boolean(), k + " must be boolean"); continue;
        }
        double lo = 0, hi = 0; bool integer = false, known = true;
        if (k == "output_ceiling_db") { lo = -12; hi = 0; }
        else if (k == "pre" || k == "post") hi = 4;
        else if (k == "pan") { lo = -1; hi = 1; }
        else if (k == "comp_threshold") { lo = -60; hi = 0; }
        else if (k == "comp_ratio") { lo = 1; hi = 20; }
        else if (k == "comp_attack") { lo = 1; hi = 200; }
        else if (k == "comp_release") { lo = 10; hi = 1000; }
        else if (k == "comp_makeup") hi = 24;
        else if (k == "sv_target") { lo = -60; hi = 0; }
        else if (k == "sv_max_gain") { lo = 1; hi = 10; }
        else if (k == "sv_strength" || k == "reverb_room" || k == "reverb_damp" ||
                 k == "reverb_wet" || k == "reverb_width") hi = 1;
        else if (k == "bass_gain") hi = 7;
        else if (k == "clarity_gain") hi = 2;
        else if (k == "conv_gain") hi = 10;
        else if (k == "spatial_width") { lo = 1; hi = 3; }
        else if (k == "bass_mode") { hi = 1; integer = true; }
        else if (k == "clarity_mode" || k == "cure_level") { hi = 2; integer = true; }
        else if (k == "vhe_room") { hi = 4; integer = true; }
        else if (k == "bass_spk") { lo = 40; hi = 125; integer = true; }
        else if (k == "quantum") { lo = 32; hi = 2048; integer = true; }
        else known = false;
        if (!known) { require(!strict, "unknown parameter: " + k); continue; }
        require(v.is_number() && (!integer || v.is_number_integer()), k + " has invalid numeric type");
        const double number = v.get<double>();
        require(std::isfinite(number) && number >= lo && number <= hi, k + " out of range");
    }
}
inline void validate_document(const Json &j) {
    require(j.is_object(), "preset must be a JSON object");
    const std::string format = j.value("format", "v4w4l-preset");
    require(format == "v4w4l-preset" || format == "v4w4l-state", "not an effects preset/state (EQ-only files are isolated)");
    const int version = j.value("version", 1);
    require(version == 1 || version == 2, "unsupported JSON version");
    if (version == 2) {
        require(format == "v4w4l-state" || j.value("scope", "") == "effects", "version 2 preset requires scope effects");
        require(format == "v4w4l-state" || !j.contains("quantum"), "effects preset must not change quantum");
        require(format == "v4w4l-state" || !j.contains("output_ceiling_db"), "effects preset must not change the output safety ceiling");
        require(format == "v4w4l-state" || !j.contains("output_safety_enabled"), "effects preset must not change the output safety switch");
        require(format == "v4w4l-state" || !j.contains("preset_label"), "effects preset must not carry a display label");
        require(format == "v4w4l-state" || !j.contains("preset_path"), "effects preset must not carry a source path");
        require(format == "v4w4l-state" || !j.contains("debug"), "effects preset must not carry debug tuning");
        require(format == "v4w4l-state" || !j.contains("sample_rate"), "effects preset must not carry a sample rate");
        require(format == "v4w4l-state" || !j.contains("output_format"), "effects preset must not carry an output format");
    }
    validate_patch(j, false, version == 1); // v1 retains prefix-array merge and unknown metadata.
}
inline Json effects_document(Json state) {
    state.erase("debug");
    state.erase("sample_rate");
    state.erase("output_format");
    state.erase("quantum");
    state.erase("output_ceiling_db");
    state.erase("output_safety_enabled");
    state.erase("preset_label");
    state.erase("preset_path");
    state["format"] = "v4w4l-preset";
    state["version"] = 2;
    state["scope"] = "effects";
    return state;
}
} // namespace v4w::control
