# M0-00 — 计划、范围与决策确认

> 状态：`done`
> 日期：2026-11-15
> 关联：[项目计划](../PLAN.md) · [V4W 逆向规格](../V4W-SPEC.md)

## 目标

在写实现之前，确认 V4W 到底有哪些效果、Linux 上用什么架构、哪些需求必须先定，
避免“照着 V4A 的功能表做了一个 V4W 并不存在的东西”。

## 完成内容

- 找到本机 Windows 分区上已安装的 **ViPER4Windows 1.0.5.4**
  （`C:/Program Files/ViPER4Windows/`），直接读取控制面板与参数结构。
- 确认该版本真实功能集：**11 个 DSP 效果 + 虚拟化 + 基础音量/声道控制**；
  DDC、频谱扩展、动态系统、Analog-X、差分环绕、独立限幅器等是 V4A 的功能，不在其中。
- 确认控制面板是 .NET 程序集：61 个 TypeDef、952 个 Field、654 个 Method；
  参数结构体、默认值、`.vpf` 序列化都在里面，可离线逆向。
- 比较 Viper4Linux（GStreamer + 私有 `libviperfx`，已死）与 JDSP4Linux
  （PipeWire `pw_filter` + null sink，架构可参考，DSP 不同），确定自研路线。
- 与用户确认范围：
  - 严格 V4W 1.0.5.4，v1.0 只做 11 个效果、2ch；
  - 虚拟化/多声道 post-1.0；
  - PipeWire 优先，PA 走 `pipewire-pulse`；
  - 必须兼容 `.vpf` + `.irs`；
  - Qt6 + AUR/Flatpak + GPLv3；
  - 用户可配合 Windows 参考录音；
  - 主场景可选，默认音乐优先。

## 证据 / 验收

- `docs/V4W-SPEC.md` 记录了安装路径、二进制、效果矩阵、参数结构体与文件格式证据。
- 计划文档包含 M0–M5 路线图、验收标准、风险与法律边界。
- 范围决策已写进 `docs/PLAN.md` 第 12 节。

## 产物

| 产物 | 路径 | 说明 |
|---|---|---|
| 项目计划 | `docs/PLAN.md` | 范围、架构、路线图、决策 |
| V4W 规格 | `docs/V4W-SPEC.md` | 效果/参数/格式证据 |
| README | `README.md` | 项目入口 |

## 限制 / 风险

- 虚拟化/多声道不在 v1.0；后续要做时需要额外逆向与参考录音。
- 专有算法/许可问题仍存在；当前策略是 clean-room + 不打包 V4W 素材。

## 下一步

- M0-01：把 `.vpf` 容器和参数结构真正解出来，验证 round-trip。
