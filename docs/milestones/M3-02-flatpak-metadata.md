# M3-02 — Flatpak 模板、图标与 AppStream

> 状态：`done`（模板；未在本机 `flatpak-builder` 实构建）
> 日期：2026-11-16
> 关联：`packaging/flatpak/` · [M3-01 CMake/systemd/AUR](M3-01-build-packaging.md)

## 目标

补齐发布所需的最小元数据：图标、AppStream、Flatpak manifest。

## 完成内容

- `packaging/v4w4l.svg`：简单 V4W 图标；
- `packaging/io.github.v4w4l.V4W4L.metainfo.xml`：AppStream 描述；
- `packaging/flatpak/io.github.v4w4l.V4W4L.yml`：
  - `org.kde.Platform` 6.8 / `org.kde.Sdk`；
  - `cmake-ninja` 构建；
  - `--filesystem=xdg-run/pipewire-0` 访问宿主 PipeWire；
- CMake install 增加图标、metainfo；
- desktop 的 `Icon=` 改为 `io.github.v4w4l.V4W4L`。

## 证据 / 验收

YAML 解析通过；`cmake --install` 产物包含：

```text
share/applications/v4w-gui.desktop
share/icons/hicolor/scalable/apps/io.github.v4w4l.V4W4L.svg
share/metainfo/io.github.v4w4l.V4W4L.metainfo.xml
share/v4w4l/schema/*.json
```

## 限制 / 风险

- 本机没有 `flatpak-builder`，未做实际 Flatpak 构建。
- Flatpak 内只启动了 GUI；`v4wd` 仍需宿主运行（或后续让 GUI 拉起沙箱内 daemon）。
- `_repo`/homepage 仍是占位 URL。
- 沙箱内系统级默认 sink 接管可能需要额外 portal/权限。

## 下一步

- 在装有 flatpak-builder 的机器上实构建；
- 让 GUI 自动拉起/停止 `v4wd`；
- 补真实仓库 URL 与签名。
