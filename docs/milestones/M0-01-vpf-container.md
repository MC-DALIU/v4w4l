# M0-01 — `.vpf` 容器与 codec

> 状态：`done`
> 日期：2026-11-15
> 关联：[V4W 规格 §4.2](../V4W-SPEC.md) · `tools/vpf_codec.py` · `schema/vpf_schema.json`

## 目标

在不运行 V4W 的前提下，能读出 `.vpf` 预设的全部字段，并能原样写回；
这是“导入现有预设”这个硬需求的第一个门槛。

## 完成内容

- 从控制面板 IL 确认 `.vpf` 写入逻辑：
  - 14 字节 ASCII `ViPER4WindowsX`；
  - 4 字节 mode/version flags；
  - 后面是 `Marshal.StructureToPtr` 输出的原生 struct。
- 确认三种模式的 payload 大小与字段数：

| 模式 | payload | 文件总大小 | 字段 |
|---|---:|---:|---:|
| Music | 740 | 758 | 39 |
| Movie | 744 | 762 | 40 |
| Freestyle | 796 | 814 | 53 |

- 生成 `schema/vpf_schema.json`：每个字段的名称、偏移、类型、大小；
  IR 路径为 `wchar[260]`（520B），EQ 为 `float[18]`（72B）。
- 写 `tools/vpf_codec.py`：
  - `decode` / `encode` / `roundtrip`；
  - 根据 payload 大小或 header flags 识别模式；
  - Windows IR 路径转 basename 的辅助函数。
- 额外解出 `LocalPreset.bin`：
  `18B 头 + base(368) + music(740) + movie(744) + freestyle(796) = 2666B`。

## 证据 / 验收

```bash
python3 tools/vpf_codec.py roundtrip \
  "C:/Program Files/ViPER4Windows/Presets/*.vpf" \
  "C:/V4W/Presets/*.vpf"
```

结果：

```
OK ... (freestyle, 814 B)   × 9
OK ... (movie, 762 B)       × 1
10 preset(s) round-tripped
```

逐字节一致，说明容器/字段偏移/字符串/数组处理都正确。

## 产物

| 产物 | 路径 |
|---|---|
| `.vpf` codec | `tools/vpf_codec.py` |
| 字段 schema | `schema/vpf_schema.json` |
| schema 生成器 | `tools/gen_vpf_schema.py` |
| LocalPreset 解码 | `tools/vpf_codec.py decode-local` |

## 限制 / 风险

- header 4 字节的版本/模式语义只做了“按 1 的位置/按 payload 大小”兼容，
  还没有完全确认所有历史版本的写法。
- 只解出“原始值”，还没把 raw 值全部映射到 UI 物理量（dB/ms/Hz）。
- `EffectConfig.bin` 是另一种驱动侧配置块，尚未解码。

## 下一步

- M0-02：提取默认值与 schema，补齐参数表。
