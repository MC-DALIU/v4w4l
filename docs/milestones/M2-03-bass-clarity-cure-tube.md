# M2-03 — Bass/Clarity/Cure/Tube + comp/SV 导入

> 状态：`done`（首版近似，未与 V4W 校准）
> 日期：2026-11-16
> 关联：`src/core/DspChain.h` · `src/core/VpfPreset.h`

## 目标

把 V4W 的另外 4 个音色效果接进链，并把 `.vpf` 里的压缩器/Smart Volume/
Bass/Clarity/Cure/Tube 字段读出来。

## 完成内容

- `DspChain` 新增：
  - **ViPER Bass**：low-shelf，截止频率由 speaker size 映射（40mm≈200Hz，125mm≈60Hz），
    Natural/Pure 用不同 Q；
  - **ViPER Clarity**：high-shelf，Natural 3k / OZone+ 5k / X-HiFi 7k；
  - **Cure+**：20/30Hz 高通 + 16/18kHz 低通（level 0..2）；
  - **Tube**：`tanh(1.4x)` 软过载；
  - 链序：pre/pan → Bass → Clarity → EQ → Comp → SV → Cure → Tube → post。
- `VpfPreset` 新增字段与偏移：
  - bass（enabled/mode/spk/gain）
  - clarity（enabled/mode/gain）
  - comp（enabled + threshold/ratio/attack/release/makeup raw）
  - sv（enabled + ratio/volume/max）
  - cure/tube
- `load_preset` 映射：
  - comp raw → dB/ms（近似：threshold `-60+60r`、ratio `1+19r`、
    attack `1+199r`、release `10+990r`、makeup `24r`）；
  - sv volume → target dB、max gain、strength 由 ratio 归一化。

## 证据 / 验收

DSP 回归测试：

```text
bass 60Hz ratio: 5.747 PASS
clarity 8k ratio: 2.297 PASS
tube diff: 8172.094 PASS
ALL PASS (0 failure(s))
```

加载 `05_bass_max.vpf`：

```json
{"bass":true,"clarity":false,"comp":false,"eq":false,"mode":"freestyle","ok":true,"sv":false}
{"bass_enabled":true,"bass_gain":7.0,"bass_mode":0,"bass_spk":40,...}
```

与生成文件一致。

## 产物

| 产物 | 路径 |
|---|---|
| Bass/Clarity/Cure/Tube | `src/core/DspChain.h` |
| `.vpf` 字段 | `src/core/VpfPreset.h` |
| 测试 | `tests/dsp_test.cpp`、`tests/vpf_test.cpp` |

## 限制 / 风险

- 四个效果都是**简化近似**，没有按 V4W 的谐波/动态细节校准。
- comp/SV 的 raw 映射是启发式，不是从 V4W 测量出的曲线。
- 链序仍未确认。
- EQ 的 Q 仍是占位 1.4。
- GUI 还没有这些效果的控件。

## 下一步

- 用 Windows 录音校准 Bass/Clarity/Cure/Tube；
- GUI 加效果页与预设选择；
- 补 Convolver/Reverb/3D/VHE。
