# M2-01 — 第一版核心 DSP（EQ/压缩器/Smart Volume）

> 状态：`done`（首版，参数映射/Q 仍需校准）
> 日期：2026-11-15
> 关联：`src/core/DspChain.h` · [M1-04 GUI 骨架](M1-04-gui-skeleton.md)

## 目标

先让 v4wd 真正处理音频，而不是直通；优先做 V4W 里最影响听感的
18 段 EQ、压缩器、Smart Volume，并把参数接到控制 socket。

## 完成内容

- `src/core/DspChain.h`（header-only）：
  - 前置/后置音量、声道平衡、旁路；
  - 18 段 peaking biquad EQ，频点使用 M0-06 确认的
    `65..20k`，raw 线性增益 → dB；
  - 立体声联动压缩器：threshold/ratio/attack/release/makeup；
  - Smart Volume：RMS 检测 + 目标电平 + 最大增益 + 强度；
  - 参数每块平滑，避免滑块爆音。
- `v4wd` 的 process 回调改为：
  `copy input → DspChain::process → peak 统计`。
- 控制 socket 新增：
  `eq_enabled/eq_gains[18]`、`comp_*`、`sv_*` 字段。

## 证据 / 验收

1kHz、-20dBFS 正弦（0.1）经 EQ 1kHz +6dB：

```text
[v4wd] frames=96256 peak=0.200000
```

-6dBFS（0.5）经压缩器 threshold=-20/ratio=4：

```text
[v4wd] frames=385024 peak=0.165342
```

-6dBFS 经 Smart Volume target=-18/max=4：

```text
[v4wd] frames=192512 peak=0.178050
```

说明 EQ/压缩/AGC 都实际生效。离线回归测试：

```text
bypass: PASS
eq +6dB ratio: 2.000 PASS
compressor rms: 0.1191 PASS
smart volume rms: 0.1280 PASS
ALL PASS (0 failure(s))
```

## 产物

| 产物 | 路径 |
|---|---|
| DSP 核心 | `src/core/DspChain.h` |
| 离线探针 | `tests/dsp_probe.cpp` |
| daemon 集成 | `src/daemon/main.cpp` |

## 限制 / 风险

- EQ 的 Q 目前是占位 1.4；还没用 18 条单段 sweep 拟合。
- `.vpf` 的 EQ 数组索引与 UI 滑块顺序存疑（M0-06 记录），导入前要逐段验证。
- 压缩器/Smart Volume 用的是“通用参数”，还不是 V4W 的 raw 参数语义；
  需要用首批 46 条录音校准。
- 效果链顺序未最终确认；当前是 pre/pan → EQ → comp → SV → post。
- GUI 还没有 EQ/压缩器控件。

## 下一步

- 用单段 sweep 拟合 Q；
- 用 Windows 录音校准压缩器/SV；
- 把 EQ/压缩器 UI 接进 Qt6。
