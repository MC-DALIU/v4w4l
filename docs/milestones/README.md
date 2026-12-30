# 里程碑文档索引

> 约定：**每完成一个可验收的进度，就新增一篇独立文档，不覆盖旧文档。**
> 阶段汇总（如 `docs/M0-REPORT.md`）只做索引和概述，细节以本目录的单篇里程碑为准。

## 命名

```
M<阶段>-<两位序号>-<英文短名>.md
例如：M0-01-vpf-container.md
      M1-03-pipewire-routing.md
```

- `阶段`：M0/M1/.../M5
- `序号`：该阶段内递增，从 00 开始；00 可用于阶段启动/范围确认
- `英文短名`：小写、短横线分隔，便于排序

## 状态

| 状态 | 含义 |
|---|---|
| `planned` | 已计划，尚未开始 |
| `in-progress` | 进行中 |
| `done` | 已达成该文档定义的验收标准 |
| `blocked` | 被外部条件阻塞，文档里写明原因 |
| `superseded` | 被后续里程碑取代（保留原文，链接新文档） |

## 写作纪律

1. 一个里程碑一个文件；不要把多个不相关进度塞进同一篇。
2. 完成后不要重写历史；需要修正时在文末追加 `## 补记（YYYY-MM-DD）`。
3. 每篇必须包含：目标、完成内容、证据/验收、产物、限制/风险、下一步。
4. 新增文档后，更新本索引的表格。
5. 证据尽量是可复现的命令/输出/文件路径，而不是“我觉得可以”。

## 索引

| ID | 标题 | 状态 | 日期 | 文档 |
|---|---|---|---|---|
| M0-00 | 计划、范围与决策确认 | done | 2026-11-15 | [M0-00-plan-and-scope.md](M0-00-plan-and-scope.md) |
| M0-01 | `.vpf` 容器与 codec | done | 2026-11-15 | [M0-01-vpf-container.md](M0-01-vpf-container.md) |
| M0-02 | 参数 schema、默认值与 IL 工具 | done | 2026-11-15 | [M0-02-params-and-tooling.md](M0-02-params-and-tooling.md) |
| M0-03 | 最小 PipeWire filter 直通 | done | 2026-11-15 | [M0-03-pipewire-passthrough.md](M0-03-pipewire-passthrough.md) |
| M0-05 | 效果链顺序确认 | planned | — | — |
| M0-06 | EQ 18 段频点确认 | done（Q 待测） | 2026-11-15 | [M0-06-eq-bands.md](M0-06-eq-bands.md) |
| M1-01 | `v4wd` 虚拟 sink 与路由 | done | 2026-11-15 | [M1-01-v4wd-routing.md](M1-01-v4wd-routing.md) |
| M4-06 | 动态 EQ 与共享理论频响 | done（核心） | 2026-11-16 | [M4-06-shared-eq-response.md](M4-06-shared-eq-response.md) |
| M4-07 | 完整状态、请求确认与预设作用域 | done（协议） | 2026-11-16 | [M4-07-control-state-integrity.md](M4-07-control-state-integrity.md) |
| M4-08 | 原生控制面板重构与整体验收 | done（本轮） | 2026-11-16 | [M4-08-ui-rebuild-validation.md](M4-08-ui-rebuild-validation.md) |
| M4-09 | 导航悬浮绘制边界修复 | done | 2026-11-16 | [M4-09-navigation-hover-clipping.md](M4-09-navigation-hover-clipping.md) |
| M4-10 | 本机新版 daemon 登录自启动 | done（启动已测） | 2026-11-17 | [M4-10-local-user-service.md](M4-10-local-user-service.md) |
| M4-11 | 4ms前瞻输出保护替换硬截幅 | superseded（由 M4-22 取代） | 2026-11-17 | [M4-11-output-lookahead-limiter.md](M4-11-output-lookahead-limiter.md) |
| M4-12 | 轻量电平查询与流畅显示 | done | 2026-11-17 | [M4-12-smooth-meter-telemetry.md](M4-12-smooth-meter-telemetry.md) |
| M4-13 | 输入/输出 L/R 双声道电平表 | done（GUI视觉待复核） | 2026-11-17 | [M4-13-stereo-input-output-meters.md](M4-13-stereo-input-output-meters.md) |
| M4-14 | 登录退出原因与临时JamesDSP切换 | done（临时） | 2026-11-18 | [M4-14-temporary-jdsp-switch.md](M4-14-temporary-jdsp-switch.md) |
| M4-15 | 唤醒无声：硬件PCM音量恢复 | done（根因确认并已持久化0 dB） | 2026-11-18 | [M4-15-wake-hardware-pcm-volume.md](M4-15-wake-hardware-pcm-volume.md) |
| M4-16 | 服务重启后路由状态恢复 | done | 2026-11-18 | [M4-16-route-state-recovery.md](M4-16-route-state-recovery.md) |
| M4-17 | Stream-route 保留物理默认 sink | done | 2026-11-18 | [M4-17-stream-route-volume.md](M4-17-stream-route-volume.md) |
| M4-18 | 系统明暗主题动态切换兼容 | done（KDE切换待复核） | 2026-11-18 | [M4-18-live-system-theme-switch.md](M4-18-live-system-theme-switch.md) |
| M4-19 | 开机输出连线与增量设备信息恢复 | done（真机开机已验证） | 2026-11-19 | [M4-19-cold-boot-output-recovery.md](M4-19-cold-boot-output-recovery.md) |
| M4-20 | 控制面板手动重启后端 | done（隔离测试通过） | 2026-11-19 | [M4-20-backend-restart-control.md](M4-20-backend-restart-control.md) |
| M4-21 | 目标设备消失时回退与待接入 | done（现场确认有声） | 2026-11-20 | [M4-21-stale-output-fallback.md](M4-21-stale-output-fallback.md) |
| M4-22 | 常开 true-peak 安全限幅与 Bass 校准 | done（实现+离线回归） | 2026-11-21 | [M4-22-always-on-true-peak-limiter.md](M4-22-always-on-true-peak-limiter.md) |
| M4-23 | Tube / 压缩器 / 3D / VHE / Cure+ 行为修正 | done（算法+离线回归） | 2026-11-21 | [M4-23-effect-behaviour-fixes.md](M4-23-effect-behaviour-fixes.md) |
| M4-24 | 预设列表、当前音效名、IR 路径与原版预设移除 | done | 2026-11-21 | [M4-24-preset-list-and-ir-path.md](M4-24-preset-list-and-ir-path.md) |
| M4-25 | VPF 字段清理、错误提示样式、EQ 预设卡片 | done | 2026-11-21 | [M4-25-vpf-sanitise-and-ui-alerts.md](M4-25-vpf-sanitise-and-ui-alerts.md) |
| M4-26 | 限幅介入量如实显示、当前音效名持久化 | done | 2026-11-21 | [M4-26-limiter-readout-and-preset-label.md](M4-26-limiter-readout-and-preset-label.md) |
| M4-27 | 保存直接覆盖源文件、另存为、设备名默认文件名 | done | 2026-11-21 | [M4-27-save-overwrites-source.md](M4-27-save-overwrites-source.md) |
| M4-28 | 打包清理与 1.0.0-rc2 准备 | done（本地） | 2026-11-21 | [M4-28-packaging-rc2.md](M4-28-packaging-rc2.md) |
| M4-29 | 重置全部效果 | done | 2026-11-22 | [M4-29-reset-all-effects.md](M4-29-reset-all-effects.md) |
| M4-30 | Clarity 三种模式真正区分 | done | 2026-11-22 | [M4-30-clarity-modes.md](M4-30-clarity-modes.md) |
| M4-31 | 切换预设名称不更新、缺失 IR 不再整份失败 | done | 2026-11-22 | [M4-31-preset-identity-and-missing-ir.md](M4-31-preset-identity-and-missing-ir.md) |
| M4-32 | 关于页（版本/许可/运行环境/诊断） | done | 2026-11-29 | [M4-32-about-page.md](M4-32-about-page.md) |
| M4-33 | 换机安装验证（test machine，两种形态 + 卸载） | done | 2026-11-29 | [M4-33-hardware-install-validation.md](M4-33-hardware-install-validation.md) |
| M4-34 | 原生安装包（pacman/deb/rpm）与 Release 自动化 | done | 2026-11-29 | [M4-34-native-packages.md](M4-34-native-packages.md) |
| M4-35 | 系统托盘图标与登录自启动 | done | 2026-12-03 | [M4-35-tray-icon.md](M4-35-tray-icon.md) |
| M4-36 | VPF 保存清除「已修改」与警告本地化 | done | 2026-12-03 | [M4-36-vpf-save-and-warning-l10n.md](M4-36-vpf-save-and-warning-l10n.md) |
| M4-37 | 单实例托盘、设置开关可用性与并发 DSP 防护 | done | 2026-12-06 | [M4-37-single-instance-tray-and-dsp-conflict.md](M4-37-single-instance-tray-and-dsp-conflict.md) |
| M4-38 | 调试控制台（内部 DSP 参数、7 连击与 --debug） | done | 2026-12-25 | [M4-38-debug-console.md](M4-38-debug-console.md) |
| M4-39 | 调试控制台滑块与键盘输入修复（热加载说明） | done | 2026-12-26 | [M4-39-debug-controls-usability.md](M4-39-debug-controls-usability.md) |
| M4-40 | Debian 13 独立 deb 包（修复 t64 依赖名） | done | 2026-12-26 | [M4-40-debian13-deb.md](M4-40-debian13-deb.md) |
| M4-41 | 固化 2026-12-27 内部调音默认值 | done | 2026-12-27 | [M4-41-baked-tuning-defaults.md](M4-41-baked-tuning-defaults.md) |
| M4-42 | 高音质输出设置（采样率/位深） | done | 2026-12-28 | [M4-42-high-quality-output.md](M4-42-high-quality-output.md) |
| M4-43 | 高音质输出：自动位深恢复修复 | done | 2026-12-28 | [M4-43-output-format-auto.md](M4-43-output-format-auto.md) |
| M4-44 | 自动输出格式：UNKNOWN 重置 ALSA 约束 | done | 2026-12-28 | [M4-44-output-format-auto-reset.md](M4-44-output-format-auto-reset.md) |
| M4-45 | 高采样率卷积 IR 重采样增益修复 | done | 2026-12-28 | [M4-45-convolver-rate-gain.md](M4-45-convolver-rate-gain.md) |
| M4-46 | 高采样率（192/384 kHz）毛刺与失真修复 | done（离线回归） | 2026-12-29 | [M4-46-high-rate-glitches.md](M4-46-high-rate-glitches.md) |
| M4-47 | 输出设置自动检测、自动重启与快捷采样率 | done | 2026-12-29 | [M4-47-output-settings-ux.md](M4-47-output-settings-ux.md) |
| M4-48 | 输出设备支持采样率过滤（按 stream0/EnumFormat） | done | 2026-12-30 | [M4-48-output-rate-support.md](M4-48-output-rate-support.md) |
| M4-49 | 高级页调试参数、随预设保存与顶栏确认重置 | done | 2026-12-30 | [M4-49-advanced-page-and-reset.md](M4-49-advanced-page-and-reset.md) |

> 新增里程碑时，复制 [`TEMPLATE.md`](TEMPLATE.md) 并更新上表。

## 模板

见 [`TEMPLATE.md`](TEMPLATE.md)。
