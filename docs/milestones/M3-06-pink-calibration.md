# M3-06 — Pink-noise 校准（EQ / Bass / Clarity）

> 状态：`done`
> 日期：2026-11-16
> 数据：`data/captures/2026-11-16/cal_*_pink.wav`
> 关联：`src/core/DspChain.h` · [CALIBRATION.md](../CALIBRATION.md)

## 目标

用比 sweep 更干净的 pink-noise 数据，校准 EQ Q、Bass 和 Clarity 的
中心频率/增益/Q。

## 采集

Windows 上 V4W 控制面板恢复可见后，用 loader agent 加载：

- `02_eq_flat`（EQ 全平）
- `05_bass_max`
- `06_clarity_xhifi`
- `eq_band_08`（1kHz 单段）

每个预设录 10s pink noise，48k/float。

## 拟合结果

- **EQ band08**（固定 1kHz）：`Q≈3.84, gain≈5.4dB`；
  自由中心 `≈881Hz, Q≈4.07`。→ 采用 **Q=4.0**。
- **Bass max**：`f0≈68.6Hz, Q≈1.75, gain≈11.2dB`。
- **Clarity X-HiFi**：`f0≈1623Hz, Q≈0.57, gain≈11.1dB`。

## 代码修改

- `DspChain::set_sample_rate`：EQ `q_ = 4.0`（原来 1.4）。
- Bass：
  - `f = 70 * (40/spk)^0.6`；
  - `gain_db = 20log10(1 + raw*0.6)`；
  - Natural Q=1.75，Pure Q=1.9。
- Clarity：
  - f0 = 1200/1600/2200（Natural/OZone+/X-HiFi）；
  - Q=0.6；
  - `gain_db = 20log10(1 + raw*1.3)`。

## 验证

```text
ALL PASS (0 failure(s))
100% tests passed, 0 tests failed out of 4
```

## 限制 / 风险

- 只采了一个 EQ 段（1kHz）来定 Q；其他 17 段默认同一 Q。
- Bass/Clarity 只采了 max/X-HiFi，低增益/其他模式的缩放是线性假设。
- 压缩器/SV/Reverb/3D/VHE 还没有 pink 校准。
- 频点仍有约 0.8–0.9 倍偏移的可能（band08 自由拟合 881Hz）。
