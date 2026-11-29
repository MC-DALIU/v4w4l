# M2-06 — Qt6 效果面板 / 预设 / IR

> 状态：`done`（功能面板首版，不是 V4W 像素级复刻）
> 日期：2026-11-16
> 关联：`src/gui/main.cpp` · `src/daemon/main.cpp`

## 目标

把已经实现的 11 个效果和 `.vpf`/`.irs` 接进 GUI，让不用命令行也能调音。

## 完成内容

Qt6 控制面板新增 5 个页：

- **基础**：前置/后置音量、声道平衡、旁路、连接状态；
- **均衡器**：18 段垂直滑块（65..20k）+ 启用 + 全部 0dB；
- **压缩器**：threshold/ratio/attack/release/makeup + 启用；
- **效果**：Bass（模式/口径/增益）、Clarity（模式/增益）、Cure、
  Tube、Reverb（room/damp/wet）、3D Width、VHE Room、Convolver（IR 选择/增益）；
- **预设**：打开 `.vpf`、刷新 daemon 状态。

daemon 控制 socket 补齐：

- `set` 支持 bass/clarity/cure/tube/reverb/spatial/vhe/conv 字段；
- 新增 `{"cmd":"load_ir","path":"...","gain":1.0}`；
- `get` 返回全部效果状态。

GUI 用 `QSignalBlocker` 的思路（`updating_` 标志）避免回填时回环发送。

## 证据 / 验收

- GUI 构建通过：

```bash
g++ -std=c++20 -O2 -fPIC -no-pie \
  $(pkg-config --cflags Qt6Widgets Qt6Network) src/gui/main.cpp \
  $(pkg-config --libs Qt6Widgets Qt6Network) -o build/v4w-gui
```

- `QT_QPA_PLATFORM=offscreen timeout 3 ./build/v4w-gui` 返回 124（持续运行、无崩溃）；
- daemon `get` 返回完整状态（bass/clarity/comp/sv/reverb/spatial/vhe/conv）。

## 产物

| 产物 | 路径 |
|---|---|
| GUI | `src/gui/main.cpp` |
| daemon `set/load_ir` | `src/daemon/main.cpp` |

## 限制 / 风险

- 布局不是 V4W 原版复刻；Reverb 的 density/bandwidth/predelay/early 等参数还没控件。
- 压缩器/SV 的 raw 映射仍是近似。
- 没有托盘、systemd、自动启动、预设导出。
- IR 选择只支持本地路径，`.vpf` 里的 Windows 路径仍按 basename 找。

## 下一步

- 补 Reverb 高级参数、模式切换（Music/Movie/Freestyle）；
- systemd/托盘/AUR/Flatpak；
- 用真实 V4W 录音校准。
