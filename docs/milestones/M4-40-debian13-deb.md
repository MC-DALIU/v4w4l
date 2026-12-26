# M4-40 — Debian 13 独立 deb 包

> 状态：`done`；日期：2026-12-26
> 关联：`.github/workflows/packages.yml`、`README*.md`、`docs/RELEASE.md`

## 问题

用户在 Debian 13 (trixie, Xfce) 上安装 `v4w4l_1.0.0.rc9_amd64.deb` 失败：

```
v4w4l : 依赖: libqt6gui6t64 (>= 6.4.0) 但无法安装它
        依赖: libqt6network6t64 (>= 6.1.2) 但无法安装它
        依赖: libqt6widgets6t64 (>= 6.3.0) 但无法安装它
```

## 根因

之前只有一个从 Ubuntu 24.04 构建的 deb。CPack 的 `SHLIBDEPS` 调用 Ubuntu 的
`dpkg-shlibdeps` 生成依赖，Ubuntu 24.04 在做 64 位 time_t 转换时把 Qt6 / PipeWire
的运行时库改名为 `libqt6*6t64`、`libpipewire-0.3-0t64`；Debian 13 仍然使用不带
`t64` 的库包名（`libqt6gui6` 等）。因此包内容本身能运行，但 APT 解析依赖时直接拒绝。

## 实现

- CI 新增 `debian13` job：`container: debian:trixie`，安装 Debian 自己的 Qt6 / PipeWire /
  FFTW / libsndfile / nlohmann-json 构建依赖（加 fontconfig + fonts-dejavu-core，避免
  offscreen GUI 测试在无字体环境失败），构建、15 项 CTest、`cpack -G DEB`、`apt-get install`
  烟测、文件/desktop/ldd 检查、卸载。
- 两个 deb 任务生成的文件名带上目标发行版：
  `v4w4l_<version>_ubuntu24.04_amd64.deb` 与 `v4w4l_<version>_debian13_amd64.deb`。
  包内部的 `Package: v4w4l` 不变，升级/卸载行为一致。
- release job 的 `needs` 加入 `debian13`，四类包一起附到 Release。
- 版本升到 `1.0.0-rc10`；README 中英表格与安装命令分开列出两个 deb。

## 验证

- GitHub Actions 中 `debian13` job 在 Debian 13 容器里构建+安装+卸载通过。
- Git tag `v1.0.0-rc10` 的 Release 包含 Arch / Ubuntu 24.04 / Debian 13 / Fedora 四种原生包。

## 现场临时办法（仅 rc9 Ubuntu deb，在 Debian 13 上）

本次真正的修复是 rc10 的 Debian 13 deb。若想在 rc10 出来前验证 rc9 包，可先装运行时库再
`sudo dpkg -i --force-depends`；这会留下未满足依赖的 dpkg 状态，测试后 `sudo dpkg -r v4w4l`
并 `sudo apt --fix-broken install` 清理。正式安装请用 rc10 的 `_debian13_amd64.deb`。
