# M2-04 — Reverb / 3D Surround / VHE

> 状态：`done`（首版近似）
> 日期：2026-11-16
> 关联：`src/core/DspChain.h` · `src/core/VpfPreset.h`

## 目标

补上混响和空间类效果，让 11 个 V4W 效果只剩 Convolver 未实现。

## 完成内容

- **Reverb**：Freeverb 风格（8 comb + 4 allpass，左右微延迟），
  参数 room/damp/wet/width；预延迟、密度等高级参数暂未实现。
- **3D Surround**：mid/side 宽度控制（raw 1..3）。
- **VHE**：根据 room 0..4 取 6–14ms 延迟，交叉反馈 + 20% 混合。
- 链序：`... → SV → Reverb → 3D/VHE → Tube → post`（仍待最终确认）。
- `.vpf` 导入：
  - Freestyle 的 reverb 580/584/592/612、3D 560/568、VHE 564/576；
  - Music 的 VHE 556/560、reverb 564..；
  - Movie 的 3D 552/556、reverb 564..。

## 证据 / 验收

DSP 回归：

```text
reverb tail: 0.020623 PASS
3d width ratio: 1.250 PASS
ALL PASS (0 failure(s))
```

加载 `10_vhe_large.vpf`：

```json
{"ok":true,"vhe_enabled":true,"vhe_room":4,...}
```

加载 `09_3d_max.vpf` 解析为 `spatial=1 width=3.00`。

## 产物

| 产物 | 路径 |
|---|---|
| Reverb/3D/VHE | `src/core/DspChain.h` |
| `.vpf` 字段 | `src/core/VpfPreset.h` |
| 测试 | `tests/dsp_test.cpp`、`tests/vpf_test.cpp` |

## 限制 / 风险

- Reverb 是 Freeverb 近似，不是 V4W 的 CRevModel 参数映射；
- 3D/VHE 是简化空间处理，未按 V4W 的 HRTF/早期反射校准；
- **Convolver 还没实现**，`.irs` 兼容仍缺；
- GUI 还没有这些效果的控件。

## 下一步

- Convolver（WAV/IRS + 分区 FFT + true stereo）；
- GUI 效果页/预设选择；
- 用 Windows 录音校准 Reverb/3D/VHE。
