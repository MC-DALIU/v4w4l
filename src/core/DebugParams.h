// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 V4W4L contributors
#pragma once
// Internal DSP tuning constants exposed only through the debug console
// (GUI: --debug or seven clicks on the version label). Defaults MUST match the
// behavioural values the effects were tuned with; changing one is an
// experiment, not a preset. These values are app-level state: they live in
// state.json, are excluded from effects presets/VPF, and reset() keeps them.
#include <array>
#include <cstddef>

namespace v4w {

struct DebugTuning;

// group, key, label, min, max, step, default, tooltip
#define V4W_DEBUG_PARAM_LIST(X) \
    X("均衡器", eq_q, "峰值 Q 值", 0.3f, 12.0f, 0.05f, 4.0f, "18 段 EQ 共用的 biquad Q 值（默认 4.0）") \
    X("低音", bass_f0_base, "基准频率 (Hz)", 20.0f, 300.0f, 0.1f, 72.4f, "40 mm 口径下的低架起始频率") \
    X("低音", bass_f0_exp, "口径指数", 0.0f, 2.0f, 0.01f, 0.6f, "f = base × (40/spk)^exp") \
    X("低音", bass_shelf_gain_db, "低架最大增益 (dB)", 0.0f, 24.0f, 0.1f, 9.7f, "raw=7 时的 low-shelf 增益") \
    X("低音", bass_pure_gain_mul, "Pure Bass 增益倍率", 1.0f, 3.0f, 0.01f, 1.3f, "Pure 模式对低架增益的倍率") \
    X("低音", bass_q_natural, "Natural Q", 0.3f, 6.0f, 0.01f, 1.75f, "Natural 模式 low-shelf Q") \
    X("低音", bass_q_pure, "Pure Q", 0.3f, 6.0f, 0.01f, 2.2f, "Pure 模式 low-shelf Q") \
    X("低音", bass_pure_freq_mul, "Pure 频率倍率", 0.3f, 2.0f, 0.01f, 0.85f, "Pure 模式 low-shelf 频率倍率") \
    X("低音", bass_pure_lp_hz, "Pure 谐波低通 (Hz)", 30.0f, 1000.0f, 1.0f, 120.0f, "取低频做谐波的低通截止") \
    X("低音", bass_pure_hf_hz, "Pure 高频搁架 (Hz)", 500.0f, 16000.0f, 10.0f, 3500.0f, "Pure 模式压高频的搁架频率") \
    X("低音", bass_pure_hf_gain_db, "Pure 高频增益 (dB)", -18.0f, 0.0f, 0.1f, -4.0f, "Pure 模式压高频的搁架增益") \
    X("低音", bass_pure_harmonics, "Pure 谐波量", 0.0f, 1.0f, 0.01f, 0.18f, "tanh 谐波叠加量") \
    X("低音", bass_pure_drive, "Pure 谐波驱动", 0.1f, 6.0f, 0.01f, 2.0f, "tanh 谐波驱动倍率") \
    X("清晰度", clarity_gain_scale, "增益曲线系数", 0.1f, 3.0f, 0.01f, 1.3f, "dB = 20 log10(1 + raw × 系数)") \
    X("清晰度", clarity_nat_hz, "Natural 频率 (Hz)", 1000.0f, 16000.0f, 10.0f, 6000.0f, "Natural 高频搁架频率") \
    X("清晰度", clarity_nat_q, "Natural Q", 0.3f, 4.0f, 0.01f, 0.7f, "Natural 高频搁架 Q") \
    X("清晰度", clarity_nat_gain_mul, "Natural 增益倍率", 0.0f, 2.0f, 0.01f, 0.75f, "Natural 增益倍率") \
    X("清晰度", clarity_oz_hz, "OZone+ 临场频率 (Hz)", 500.0f, 12000.0f, 10.0f, 3200.0f, "OZone+ 中频 bell 频率") \
    X("清晰度", clarity_oz_q, "OZone+ Q", 0.3f, 4.0f, 0.01f, 1.1f, "OZone+ 中频 bell Q") \
    X("清晰度", clarity_oz_gain_mul, "OZone+ 增益倍率", 0.0f, 2.0f, 0.01f, 0.9f, "OZone+ 中频增益倍率") \
    X("清晰度", clarity_oz_air_hz, "OZone+ 空气频率 (Hz)", 2000.0f, 20000.0f, 10.0f, 10000.0f, "OZone+ 空气搁架频率") \
    X("清晰度", clarity_oz_air_q, "OZone+ 空气 Q", 0.3f, 4.0f, 0.01f, 0.7f, "OZone+ 空气搁架 Q") \
    X("清晰度", clarity_oz_air_gain_mul, "OZone+ 空气倍率", 0.0f, 2.0f, 0.01f, 0.45f, "OZone+ 空气增益倍率") \
    X("清晰度", clarity_xh_hz, "X-HiFi 频率 (Hz)", 1000.0f, 16000.0f, 10.0f, 8000.0f, "X-HiFi 高频搁架频率") \
    X("清晰度", clarity_xh_q, "X-HiFi Q", 0.3f, 4.0f, 0.01f, 0.55f, "X-HiFi 高频搁架 Q") \
    X("清晰度", clarity_xh_gain_mul, "X-HiFi 增益倍率", 0.0f, 2.0f, 0.01f, 1.0f, "X-HiFi 增益倍率") \
    X("清晰度", clarity_xh_bell_hz, "X-HiFi 空气 bell (Hz)", 2000.0f, 20000.0f, 10.0f, 12000.0f, "X-HiFi 空气 bell 频率") \
    X("清晰度", clarity_xh_bell_q, "X-HiFi 空气 bell Q", 0.3f, 4.0f, 0.01f, 0.9f, "X-HiFi 空气 bell Q") \
    X("清晰度", clarity_xh_bell_gain_mul, "X-HiFi 空气倍率", 0.0f, 2.0f, 0.01f, 0.35f, "X-HiFi 空气 bell 增益倍率") \
    X("压缩器", comp_knee_db, "软拐点宽度 (dB)", 0.0f, 24.0f, 0.5f, 6.0f, "压缩器软拐点总宽度") \
    X("SmartVolume", sv_env_coef, "包络平滑系数", 0.00005f, 0.05f, 0.0001f, 0.001f, "RMS 包络平滑") \
    X("SmartVolume", sv_gain_smooth_base, "增益平滑基值", 0.00001f, 0.01f, 0.0001f, 0.0005f, "增益追赶的固定系数") \
    X("SmartVolume", sv_gain_smooth_scale, "增益平滑强度系数", 0.0f, 0.1f, 0.001f, 0.01f, "乘以作用于强度后加到增益追赶") \
    X("SmartVolume", sv_min_gain, "最小增益", 0.001f, 1.0f, 0.01f, 0.05f, "目标增益下限") \
    X("混响", reverb_input_gain, "输入增益", 0.001f, 0.2f, 0.001f, 0.015f, "comb 前的 (L+R) 增益") \
    X("混响", reverb_feedback_base, "反馈基值", 0.0f, 0.95f, 0.01f, 0.70f, "feedback = base + span × room") \
    X("混响", reverb_feedback_span, "反馈随机系数", 0.0f, 0.3f, 0.01f, 0.28f, "feedback 随 room 增加的跨度") \
    X("混响", reverb_ap_feedback, "全通反馈", 0.0f, 0.95f, 0.01f, 0.5f, "4 个全通级的反馈系数") \
    X("空间/VHE", spatial_width_gain, "宽度增益系数", 0.0f, 2.0f, 0.01f, 0.6f, "gain = 1 + 系数 × (width−1)") \
    X("空间/VHE", spatial_trim, "宽度补偿", 0.0f, 1.0f, 0.01f, 0.2f, "trim = 1 / (1 + 系数 × (gain−1))") \
    X("空间/VHE", vhe_wet_base, "VHE 湿声基值", 0.0f, 1.0f, 0.01f, 0.22f, "wet = base + step × room") \
    X("空间/VHE", vhe_wet_step, "VHE 湿声步进", 0.0f, 0.5f, 0.01f, 0.10f, "每档房间增加的湿声") \
    X("空间/VHE", vhe_feedback_base, "VHE 反馈基值", 0.0f, 0.95f, 0.01f, 0.55f, "feedback = base + step × room") \
    X("空间/VHE", vhe_feedback_step, "VHE 反馈步进", 0.0f, 0.2f, 0.01f, 0.075f, "每档房间增加的反馈") \
    X("空间/VHE", vhe_damping, "VHE 阻尼", 0.0f, 0.95f, 0.01f, 0.30f, "comb 低通阻尼") \
    X("空间/VHE", vhe_crossfeed, "VHE 交叉馈送", 0.0f, 1.0f, 0.01f, 0.30f, "入耳的 L/R 交叉量") \
    X("空间/VHE", vhe_tail_gain, "VHE 尾巴增益", 0.0f, 1.0f, 0.01f, 0.25f, "comb 求和后的缩放") \
    X("空间/VHE", vhe_wet_mix, "VHE 湿声混合", 0.0f, 1.0f, 0.01f, 0.35f, "干声衰减 1 − 系数×wet") \
    X("Cure+", cure_hf_hz, "高频搁架频率 (Hz)", 2000.0f, 16000.0f, 10.0f, 7000.0f, "Cure+ 高频搁架频率") \
    X("Cure+", cure_hf_q, "高频搁架 Q", 0.3f, 4.0f, 0.01f, 0.7f, "Cure+ 高频搁架 Q") \
    X("Cure+", cure_hf_db_low, "轻微档高频 (dB)", -12.0f, 0.0f, 0.1f, -1.5f, "level 0 高频搁架增益") \
    X("Cure+", cure_hf_db_mid, "适中档高频 (dB)", -12.0f, 0.0f, 0.1f, -3.0f, "level 1 高频搁架增益") \
    X("Cure+", cure_hf_db_high, "极端档高频 (dB)", -12.0f, 0.0f, 0.1f, -4.5f, "level 2 高频搁架增益") \
    X("Cure+", cure_cutoff_low, "轻微档低通 (Hz)", 100.0f, 4000.0f, 10.0f, 1000.0f, "level 0 低通截止") \
    X("Cure+", cure_cutoff_mid, "适中档低通 (Hz)", 100.0f, 4000.0f, 10.0f, 900.0f, "level 1 低通截止") \
    X("Cure+", cure_cutoff_high, "极端档低通 (Hz)", 100.0f, 4000.0f, 10.0f, 800.0f, "level 2 低通截止") \
    X("Cure+", cure_env_coef, "包络平滑系数", 0.00001f, 0.05f, 0.0001f, 0.0005f, "节目电平包络平滑") \
    X("Cure+", cure_drive, "电平驱动倍率", 0.0f, 10.0f, 0.1f, 2.0f, "drive = clamp(env × 倍率, 0..1)") \
    X("Cure+", cure_mix_low, "轻微档交叉量", 0.0f, 1.0f, 0.01f, 0.12f, "level 0 基础交叉量") \
    X("Cure+", cure_mix_mid, "适中档交叉量", 0.0f, 1.0f, 0.01f, 0.22f, "level 1 基础交叉量") \
    X("Cure+", cure_mix_high, "极端档交叉量", 0.0f, 1.0f, 0.01f, 0.34f, "level 2 基础交叉量") \
    X("Cure+", cure_trim, "交叉补偿", 0.0f, 2.0f, 0.01f, 0.7f, "trim = 1 / (1 + 系数 × mix)") \
    X("Tube", tube_bias, "偏置", 0.0f, 1.0f, 0.01f, 0.15f, "tanh 偏置，造成不对称") \
    X("Tube", tube_drive, "驱动", 0.1f, 10.0f, 0.05f, 1.6f, "tanh 输入驱动") \
    X("Tube", tube_trim, "输出修整", 0.0f, 2.0f, 0.01f, 0.62f, "tanh 输出缩放") \
    X("Tube", tube_dc_hz, "DC 阻断 (Hz)", 1.0f, 100.0f, 0.5f, 15.0f, "DC 阻断一阶高通") \
    X("Tube", tube_lp_hz, "低通 (Hz)", 1000.0f, 20000.0f, 10.0f, 9000.0f, "Tube 后低通截止") \
    X("Tube", tube_lp_q, "低通 Q", 0.3f, 4.0f, 0.01f, 0.707f, "Tube 后低通 Q") \
    X("安全限幅", limiter_release_ms, "释放时间 (ms)", 1.0f, 1000.0f, 0.5f, 100.0f, "增益释放时间常数") \
    X("安全限幅", limiter_margin, "插值余量", 1.0f, 1.5f, 0.001f, 1.015f, "4 相位插值峰值估计后的安全系数")

struct DebugTuning {
#define V4W_DEBUG_FIELD(group, key, label, lo, hi, step, def, tip) float key = def;
    V4W_DEBUG_PARAM_LIST(V4W_DEBUG_FIELD)
#undef V4W_DEBUG_FIELD
};

struct DebugSpec {
    const char *group;
    const char *key;
    const char *label;
    float min;
    float max;
    float step;
    float def;
    const char *tip;
    float DebugTuning::*member;
};

#define V4W_DEBUG_SPEC(group, key, label, lo, hi, step, def, tip) \
    {group, #key, label, lo, hi, step, def, tip, &DebugTuning::key},
inline constexpr DebugSpec kDebugSpecs[] = {
    V4W_DEBUG_PARAM_LIST(V4W_DEBUG_SPEC)
};
#undef V4W_DEBUG_SPEC
inline constexpr std::size_t kDebugParamCount = sizeof(kDebugSpecs) / sizeof(kDebugSpecs[0]);

inline const DebugSpec *find_debug_spec(const std::string &key) {
    for (const auto &spec : kDebugSpecs)
        if (key == spec.key) return &spec;
    return nullptr;
}
inline const DebugSpec *find_debug_spec(const char *key) {
    for (const auto &spec : kDebugSpecs)
        if (std::strcmp(key, spec.key) == 0) return &spec;
    return nullptr;
}

}  // namespace v4w
