# M4-03 — Flatpak 实物构建

> 状态：`done`（本地 user 安装；未上传 Flathub）
> 日期：2026-11-16
> 关联：`packaging/flatpak/` · [M3-02](M3-02-flatpak-metadata.md)

## 环境

- 系统 `flatpak-builder` 1.4.12；
- `org.kde.Platform` / `org.kde.Sdk` 6.8（通过 127.0.0.1:7897 代理下载）；
- SDK 自带 pipewire 1.2.4、libsndfile 1.2.2；
- SDK 缺 fftw3f、nlohmann-json → manifest 新增两个模块。

## 构建

```bash
flatpak-builder --user --force-clean \
  --repo=/tmp/v4w-flatpak-repo \
  build-flatpak packaging/flatpak/io.github.v4w4l.V4W4L.yml
```

产物：

```text
io.github.v4w4l.V4W4L 0.1.0  master
```

安装后：

```bash
$ flatpak run --command=sh io.github.v4w4l.V4W4L -c 'test -S /run/user/1000/v4w.sock'
socket_ok
$ QT_QPA_PLATFORM=offscreen flatpak run --command=v4w-gui io.github.v4w4l.V4W4L
exit=124（正常运行）
```

## 关键修正

- desktop 文件名必须是 app-id：`io.github.v4w4l.V4W4L.desktop`，
  否则 Flatpak 不会导出；
- finish-args 增加 `--filesystem=xdg-run/v4w.sock`，让沙箱 GUI 能连宿主 daemon；
- manifest 增加 fftw（float）和 nlohmann-json 模块。

## 限制

- 当前是 **user 本地安装**，不是 Flathub 发布；
- Flatpak 里默认只跑 GUI；`v4wd` 仍在宿主运行；
- manifest 下载依赖网络/代理；
- 版本仍是 0.1.0，尚未打正式 release tag。

## 下一步

- 宿主/沙箱启动模型（GUI 拉起 v4wd）；
- Flathub 提交流程；
- 更新版本号和 AUR 包。
