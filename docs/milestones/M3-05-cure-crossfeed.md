# M3-05 — Cure+ 语义修正（crossfeed）

> 状态：`done`
> 日期：2026-11-16
> 关联：`src/core/DspChain.h` · [M3-04 链序](M3-04-chain-order.md)

## 问题

之前把 Cure+ 实现成“20Hz 高通 + 18kHz 低通”，这其实更像保护滤波器。
公开 ViPERDSP 参考实现里 Cure 是 **crossfeed**（听觉保护/串扰）：

- preset 0/1/2 分别对应不同 cutoff/feedback；
- 目标是减少极端立体声分离，而不是切频。

## 修正

- `DspChain` 的 Cure 改为简单 crossfeed：
  - 对侧信号先做一阶低通；
  - 按 level 0/1/2 混入 25%/18%/12%；
  - 仍保留 enable/level 参数。
- 删除了原来的 Cure 高通/低通 biquad 配置。
- 新增回归测试：反相立体声经过 Cure 后 side energy 应下降。

## 证据 / 验收

```text
cure side ratio: 0.841 PASS
reverb tail: 0.020623 PASS
3d width ratio: 1.250 PASS
ALL PASS (0 failure(s))
```

## 限制 / 风险

- 这是通用 crossfeed 概念，不是 ViPERDSP 的逐系数复刻（该仓库 All Rights Reserved）。
- cutoff/feedback 的 preset 细节没有完全对齐。
- 没有做耳机 AB 测试。

## 下一步

- 用真实录音验证 Cure 的 side 衰减曲线；
- 继续校准 Bass/Clarity/Reverb/VHE；
- 真实 IRS/null 测试。
