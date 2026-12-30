// SPDX-License-Identifier: GPL-3.0-only
#include "daemon/ControlPolicy.h"
#include <cstdio>
#include <limits>
using v4w::control::Json;
int main() {
    int failures = 0;
    auto check = [&](bool ok, const char *name) {
        std::printf("%s: %s\n", name, ok ? "PASS" : "FAIL");
        if (!ok) ++failures;
    };
    auto accepts = [](const Json &j, bool document = false) {
        try {
            if (document) v4w::control::validate_document(j);
            else v4w::control::validate_patch(j);
            return true;
        } catch (...) { return false; }
    };
    check(accepts({{"pre", 0.5}, {"comp_makeup", 12.0}, {"conv_gain", 0.25}, {"request_id", "abc"}}), "valid incremental patch");
    check(!accepts({{"pre", 0.5}, {"pan", "bad"}}), "mixed valid and invalid patch rejected before apply");
    check(!accepts({{"pan", 2}}), "pan bounded");
    check(!accepts({{"bass_mode", 0.5}}), "enum must be integer");
    check(!accepts({{"anti_clip", 1}}), "boolean must be boolean");
    check(!accepts({{"pre", std::numeric_limits<double>::infinity()}}), "nonfinite rejected");
    check(!accepts({{"unknown", 5}}), "unknown set rejected");
    check(!accepts({{"eq_gains", Json::array({1.0})}}), "partial set EQ rejected");
    Json large_gains = Json::array();
    for (int i = 0; i < 18; ++i) large_gains.push_back(i == 8 ? 100.0 : 1.0);
    check(accepts({{"eq_gains", large_gains}}), "finite raw EQ above effective clamp retained");
    large_gains[8] = -1.0;
    check(!accepts({{"eq_gains", large_gains}}), "negative raw EQ rejected");
    large_gains[8] = std::numeric_limits<double>::max();
    check(!accepts({{"eq_gains", large_gains}}), "raw EQ float overflow rejected");
    check(accepts({{"version", 1}, {"eq_gains", Json::array({1.0})}, {"quantum", 128}}, true), "v1 prefix array and quantum preserved");
    Json old = {{"quantum", 128}, {"pre", 0.5}, {"conv_gain", 0.25}, {"ir_path", "/tmp/local.wav"}};
    const Json out = v4w::control::effects_document(old);
    check(out.at("version") == 2 && out.at("scope") == "effects" && !out.contains("quantum") && out.at("conv_gain") == 0.25, "effects document excludes global quantum");
    check(accepts(out, true), "effects document accepted");
    auto invalid = out; invalid["quantum"] = 256;
    check(!accepts(invalid, true), "v2 effects quantum rejected");
    check(accepts({{"output_safety_enabled", false}}, false), "safety switch accepted");
    check(accepts({{"preset_label", "example preset"}}, false), "display label accepted");
    check(!accepts({{"preset_label", 5}}, false), "display label must be a string");
    check(!accepts({{"preset_label", std::string(300, 'x')}}, false), "display label bounded");
    { Json withLabel = out; withLabel["preset_label"] = "x"; check(!accepts(withLabel, true), "effects preset may not carry a display label"); }
    check(!accepts({{"output_safety_enabled", 0}}, false), "safety switch must be boolean");
    check(accepts({{"output_ceiling_db", -3.0}}, false), "safety ceiling set accepted in range");
    check(!accepts({{"output_ceiling_db", 1.0}}, false), "safety ceiling above 0 rejected");
    check(!accepts({{"output_ceiling_db", -20.0}}, false), "safety ceiling below -12 rejected");
    {
        Json withCeiling = out; withCeiling["output_ceiling_db"] = -2.0;
        check(!accepts(withCeiling, true), "effects preset may not change the safety ceiling");
    }
    check(!accepts({{"format", "v4w4l-eq-preset"}, {"version", 1}}, true), "EQ-only file rejected by global loader");
    check(!accepts({{"format", "v4w4l-preset"}, {"version", 99}}, true), "future version rejected");
    check(!accepts({{"format", "v4w4l-preset"}, {"version", 2}}, true), "v2 requires effects scope");
    check(accepts({{"sample_rate", 96000}}, false), "supported sample rate accepted");
    check(accepts({{"sample_rate", 44100}}, false) && accepts({{"sample_rate", 384000}}, false), "full rate list accepted");
    check(!accepts({{"sample_rate", 12345}}, false), "unsupported sample rate rejected");
    check(!accepts({{"sample_rate", 96000.5}}, false), "fractional sample rate rejected");
    check(accepts({{"output_format", "AUTO"}}, false) && accepts({{"output_format", "S24LE"}}, false), "output formats accepted");
    check(!accepts({{"output_format", "S48LE"}}, false), "unknown output format rejected");
    check(!accepts({{"output_format", 24}}, false), "output format must be a string");
    // Debug tuning: a nested object of known, finite, bounded internal values.
    check(accepts({{"debug", {{"eq_q", 2.5}, {"limiter_release_ms", 50.0}}}}, false), "valid debug patch accepted");
    check(!accepts({{"debug", {{"nope", 1.0}}}}, false), "unknown debug parameter rejected");
    check(!accepts({{"debug", {{"eq_q", 99.0}}}}, false), "debug parameter range enforced");
    check(!accepts({{"debug", {{"eq_q", "x"}}}}, false), "debug parameter must be numeric");
    check(!accepts({{"debug", 5}}, false), "debug must be an object");
    {
        Json effectsWithDebug = out; effectsWithDebug["debug"] = {{"eq_q", 2.0}};
        check(accepts(effectsWithDebug, true), "effects preset may carry debug tuning");
        Json stateWithDebug = out; stateWithDebug["format"] = "v4w4l-state"; stateWithDebug.erase("scope");
        stateWithDebug["debug"] = {{"eq_q", 2.0}};
        check(accepts(stateWithDebug, true), "saved state may carry debug tuning");
    }
    {
        Json old = {{"pre", 0.5}, {"debug", {{"eq_q", 3.0}}}};
        const Json cleaned = v4w::control::effects_document(old);
        check(cleaned.contains("debug") && cleaned["debug"]["eq_q"] == 3.0,
              "effects document keeps debug tuning");
    }
    {
        Json stateWithOutput = out; stateWithOutput["format"] = "v4w4l-state"; stateWithOutput.erase("scope");
        stateWithOutput["sample_rate"] = 96000; stateWithOutput["output_format"] = "S24LE";
        check(accepts(stateWithOutput, true), "saved state may carry sample rate and output format");
        Json presetWithOutput = out; presetWithOutput["sample_rate"] = 96000;
        check(!accepts(presetWithOutput, true), "effects preset may not carry a sample rate");
        Json presetWithFormat = out; presetWithFormat["output_format"] = "S24LE";
        check(!accepts(presetWithFormat, true), "effects preset may not carry an output format");
        Json old = {{"pre", 0.5}, {"sample_rate", 96000}, {"output_format", "S24LE"}};
        const Json cleaned = v4w::control::effects_document(old);
        check(!cleaned.contains("sample_rate") && !cleaned.contains("output_format"), "effects document strips output settings");
    }
    {
        // The baked tuning defaults (2026-12-27 user set). Keep this in sync
        // with DebugParams.h so an accidental edit cannot silently drift.
        const v4w::DebugTuning d;
        auto near=[](float a,float b){return std::abs(a-b)<1e-5f;};
        check(near(d.eq_q,6.0f) && near(d.bass_f0_base,170.0f) &&
              near(d.bass_f0_exp,1.3f) && near(d.bass_shelf_gain_db,0.2f) &&
              near(d.bass_pure_gain_mul,2.7f) && near(d.bass_q_natural,1.45f) &&
              near(d.bass_pure_freq_mul,0.4f) && near(d.bass_pure_lp_hz,170.0f) &&
              near(d.bass_pure_hf_hz,750.0f) && near(d.bass_pure_hf_gain_db,-12.0f) &&
              near(d.bass_pure_harmonics,0.34f) && near(d.bass_pure_drive,0.5f) &&
              near(d.clarity_gain_scale,1.95f) && near(d.clarity_xh_q,1.8f) &&
              near(d.clarity_xh_gain_mul,1.4f) && near(d.tube_bias,0.25f) &&
              near(d.tube_trim,0.53f),
              "baked debug tuning defaults match the 2026-12-27 set");
    }
    return failures ? 1 : 0;
}
