# M3-04 — 效果链顺序（参考 ViPERDSP 重排）

> 状态：`done`（行为参考，不等于 1.0.5.4 的逐指令复刻）
> 日期：2026-11-16
> 关联：`src/core/DspChain.h` · [likelikeslike/ViPER4Windows](https://github.com/likelikeslike/ViPER4Windows)

## 目标

之前的效果链顺序是猜的；用公开的 ViPER4Windows 重制版 / ViPERDSP
源码确认一个可参考的顺序，并重排 `DspChain`。

## 依据

公开仓库 `likelikeslike/ViPER4Windows` 的 `ViPERDSP/ViPER/ViPER.cpp`
里 `ViPER::Process()` 的顺序（节选，仅作行为参考）：

```text
Convolver/VHE
  -> DDC -> SpectrumExtend -> IIRFilter(EQ) -> DynamicEQ
  -> ColorfulMusic -> StereoImager -> DiffSurround
  -> PlaybackGain -> MultibandCompressor -> FETCompressor
  -> DynamicSystem -> Tube -> PsychoacousticBass
  -> ViPERBass -> BassMono -> ViPERClarity -> Cure
  -> AnalogX -> Reverberation -> SpeakerCorrection -> LUFS
  -> limiter -> frame scale/pan
```

**法律说明**：ViPERDSP 的 README 明确写的是 “personal use only /
All Rights Reserved”，不是 GPL。我们**没有复制它的代码**，只使用了
可观察的处理顺序这一事实；本项目仍为 GPLv3。

## 重排后的 v4w 链

```text
Convolver
  -> pre gain/pan
  -> 18-band EQ
  -> 3D/VHE
  -> Smart Volume
  -> Compressor
  -> Tube
  -> Bass
  -> Clarity
  -> Cure
  -> Reverb
  -> post gain
```

与原来的 `Bass → Clarity → EQ → Comp → SV → Reverb → Spatial → Tube`
相比，EQ/空间/电平/压缩的位置更接近参考实现。

## 证据 / 验收

- CMake 重新构建通过；
- `ctest`：

```text
100% tests passed, 0 tests failed out of 2
```

- 各个效果的回归测试仍全部 PASS。

## 产物

| 产物 | 路径 |
|---|---|
| 重排后的链 | `src/core/DspChain.h` |

## 限制 / 风险

- 参考的是**重制版**，不是 1.0.5.4 原版；顺序可能仍有差异。
- 没有做 ABX/null 测试证明听感一致。
- 各效果内部算法仍是自写近似，不是 ViPERDSP 的逐样本复刻。
- 由于许可原因，后续也不能直接搬 ViPERDSP 代码。

## 下一步

- 用 V4W 原版录音做双效果组合测试，验证顺序；
- 继续校准参数；
- 真实 IRS/null 测试。
