# V4W4L 原生 JSON 配置格式（v1）

> 状态：旧 `v1` 保持兼容；UI 重构新增音效预设 `v2` 和 EQ 局部预设 `v1`。`.vpf` 只保留导入/导出兼容。

## 重构后的格式边界（2026-11-16）

- **新全局音效预设**：`format: "v4w4l-preset"`、`version: 2`、`scope: "effects"`。保存音效参数（含卷积开关、线性增益、本机 `ir_path` 与高级页的 `debug` 调参对象），不带设备、采样率、输出格式、Quantum 或遥测。
- **旧全局 v1**：保留缺字段合并到当前运行值的兼容行为；若包含 Quantum，仍更新待启动配置。旧文件短 EQ 数组保持前缀覆盖兼容。界面明确标示此差异。
- **EQ 局部预设**：`format: "v4w4l-eq-preset"`、`version: 1`、`eq_gains: [18个非负有限线性增益]`。不包含开关，不改变任何其他效果或应用设置。全局 `load_json` 拒绝此格式，避免作用域混用。
- EQ 页也能从全局 JSON / VPF 中仅提取18段；即使 VPF 内 EQ 关闭，也读取其保存的原始曲线，不自动开启。
- **自动状态**：`format: "v4w4l-state"`、`version: 2`，包含 Quantum。仅 daemon 启动恢复，不作为 GUI 全局预设导入格式。
- 原版 11 项 EQ 表已从程序中移除（M4-24）：EQ 页面只处理用户自己的 18 段增益文件，不再有 `v4w4l-local-eq-presets` 读取路径。

EQ 原始线性值1表示0dB，0会在界面按极低原始值显示；当前引擎每段有效增益仍夹限 −60…+13dB。较低/较高原始值保留，曲线按实际夹限计算，不能把 −120dB 原始值标成引擎实现了同等衰减。
- `output_ceiling_db`（M4-22，−12…0 dBFS，默认 −1）是**应用级设置**：只存在自动状态，effects 预设不得携带；`set` 可实时修改，立即影响安全限幅上限。
- `output_safety_enabled`（M4-22，布尔，默认 true）同属应用级设置：关闭后安全限幅不再压低过载采样，但 4 ms 延迟仍保留；不写入 effects 预设。
- `preset_label`（≤200 字符）与 `preset_path`（≤4096 字符）是**应用级显示字段**（M4-26/M4-27）：记录当前音效的显示名与来源文件，供界面显示与“保存覆盖源文件”使用；effects 预设若携带会被拒绝。
- `meters` 返回的 `limiter_reduction_db` 是**实际施加**的衰减（开关关闭时为 0）。
- `anti_clip` 自 M4-22 起 deprecated：仍可读写以兼容旧文件，但**不再开关**输出保护。输出安全限幅常开（4 ms 前瞻、估计 true-peak 上限 −1 dBFS），全局旁路也保留该级。

- `reset`（M4-29）：把全部效果参数恢复默认（EQ、音色、动态、空间、卷积、`preset_label`/`preset_path`），**保留** Quantum、`output_safety_enabled`、`output_ceiling_db` 与设备路由；等价于一次事务写，成功后才持久化。

新命令示例：

```json
{"cmd":"save_json","scope":"effects","path":"/path/effects.json","request_id":"save-1"}
{"cmd":"set","eq_gains":[1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1],"request_id":"eq-1"}
```

所有命令可以附带 `request_id`，响应原样回显。成功写入的 `accepted` / `control_revision` 只表示控制状态接受；`applied_revision` 表示音频处理块已采用该快照，不证明设备发声，也不代表 Quantum 已重新启动生效。新 `get` 返回完整参数、启动/待用/当前块 Quantum 和固定引擎采样率。峰值是最近处理块的采样峰，暂停处理后可能保留，不是 true-peak 或持续响度测量。

以下保留旧 v1 示例用于兼容说明。

## 文件

- 扩展名：`.json`
- 顶层字段：

```json
{
  "format": "v4w4l-preset",
  "version": 1,
  "pre": 0.9,
  "post": 1.0,
  "pan": 0.0,
  "swap_channels": false,
  "bypass": false,
  "eq_enabled": true,
  "eq_gains": [1.5, 1.5, 1.4, 1.25, 1.1, 1.0, 1.0, 1.0,
               1.0, 1.0, 1.0, 1.0, 1.05, 1.15, 1.25, 1.3, 1.3, 1.2],
  "comp_enabled": false,
  "comp_threshold": -20.0,
  "comp_ratio": 4.0,
  "comp_attack": 10.0,
  "comp_release": 100.0,
  "comp_makeup": 0.0,
  "sv_enabled": false,
  "sv_target": -18.0,
  "sv_max_gain": 4.0,
  "sv_strength": 0.5,
  "bass_enabled": true,
  "bass_mode": 0,
  "bass_spk": 50,
  "bass_gain": 3.0,
  "clarity_enabled": true,
  "clarity_mode": 1,
  "clarity_gain": 0.8,
  "cure_enabled": false,
  "cure_level": 0,
  "tube_enabled": false,
  "reverb_enabled": false,
  "reverb_room": 0.5,
  "reverb_damp": 0.5,
  "reverb_wet": 0.3,
  "reverb_width": 0.7,
  "spatial_enabled": false,
  "spatial_width": 1.0,
  "vhe_enabled": false,
  "vhe_room": 0
}
```

## 单位

- pre/post/pan：线性增益 / -1..1 pan；
- eq_gains：18 段线性增益，1.0 = 0dB；
- comp_*：dB / 比率 / ms；
- sv_*：dB / 线性最大增益 / 0..1 强度；
- bass_gain / clarity_gain：V4W raw 参数；
- reverb_* / spatial_*：0..1 或 raw；
- `swap_channels`：左右声道交换。

## 命令

```json
{"cmd":"save_json","path":"/path/preset.json"}
{"cmd":"load_json","path":"/path/preset.json"}
```

GUI：

- “保存配置 (.json)…”；
- “打开预设…”支持 `.json`；
- “导出 .vpf（兼容）…”单独保留。

`.vpf` 仍可导入/导出，但不再是主配置格式。
