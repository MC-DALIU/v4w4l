# M2-05 — Convolver（.irs / WAV）

> 状态：`done`（首版；重采样/true-stereo 仍需校准）
> 日期：2026-11-16
> 关联：`src/core/Convolver.h` · [M2-02 `.vpf` 导入](M2-02-vpf-import.md)

## 目标

实现 V4W 的 Convolver（脉冲反馈），支持 `.irs`（实际是 WAV）与
单声道/立体声/4 声道 IR，让 11 个 V4W 效果全部有对应实现。

## 完成内容

- `src/core/Convolver.h`：
  - 均匀分区 FFT 卷积（B=512，N=1024，FFTW3f）；
  - 支持 mono / stereo / 4ch true-stereo（LL/LR/RL/RR，通道顺序假设）；
  - 用 libsndfile 读取 WAV；
  - 线性插值重采样到 48k（首版）；
  - `StereoConvolver` 管理 2 或 4 个 `MonoConvolver`。
- `DspChain` 增加 `conv_enabled` / `convolver` 指针，链首执行卷积。
- `VpfPreset` 读取 `m_bConvolverEnabled`、`m_rConvolverIRGain`、260 字符 IR 路径。
- `v4wd` 的 `load_preset`：
  - 按 basename 在 `~/.local/share/v4w/irs/`、`~/.config/v4w/irs/`、
    原路径、`/tmp/` 查找 IR；
  - 加载成功后 atomic 发布给 RT 回调；旧实例保留到退出，避免 RT 释放。

## 证据 / 验收

离线卷积测试（delta + echo IR）：

```text
conv peak=0.1315 PASS
```

4ch true-stereo 测试（LL=1, LR=0.25, RL=0.25, RR=0.5）：

```text
true-stereo peaks: L=1.000 R=0.250
PASS
```

加载 `07_conv_aspr.vpf`：

```json
{"conv":true,"ir":"C:\\Program Files\\...\\ASPR Optimization.irs",...}
{"conv_enabled":true,"conv_gain":1.0,...}
```

daemon 日志：

```text
[v4wd] convolver loaded: ~/.local/share/v4w/irs/example.irs
```

## 产物

| 产物 | 路径 |
|---|---|
| 分区 FFT 卷积 | `src/core/Convolver.h` |
| 测试 | `tests/conv_test.cpp` |
| 预设字段 | `src/core/VpfPreset.h` |
| daemon 加载 | `src/daemon/main.cpp` |

## 限制 / 风险

- IR 重采样是线性插值，音质/精度不如 soxr/libsamplerate；
- 4ch true-stereo 的通道顺序（LL/LR/RL/RR）是假设，未用真实 4ch IRS 验证；
- Windows `.vpf` 里的绝对路径只按 basename 找本地 IR；
- 分区卷积有约 512 samples（10.6ms @48k）的块延迟；
- 没有 GUI IR 选择器，也没有导出 `.vpf`。

## 下一步

- 用真实 `.irs` 做 null/AB 测试，确认 4ch 顺序；
- 接 GUI IR/预设选择；
- 校准 IR gain 与 V4W 的“样本能量”。
