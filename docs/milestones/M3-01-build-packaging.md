# M3-01 — CMake 构建、systemd 与 AUR 模板

> 状态：`done`（AUR 仓库地址/Flatpak 待补）
> 日期：2026-11-16
> 关联：`CMakeLists.txt` · `packaging/`

## 目标

把之前散落的 `g++` 命令收成正式构建系统，并提供 systemd 与 AUR 的交付骨架。

## 完成内容

- `CMakeLists.txt`：
  - `v4w_core` interface library（`src/` + nlohmann-json）；
  - `v4wd` 链接 PipeWire/FFTW3f/libsndfile；
  - `v4w-gui` 链接 Qt6 Widgets/Network；
  - `dsp_test`、`conv_test` 注册到 CTest；
  - install 规则：二进制、systemd user unit、desktop、schema、README/LICENSE。
- `packaging/v4w.service.in` 用 `@CMAKE_INSTALL_FULL_BINDIR@` 生成正确路径。
- `packaging/v4w-gui.desktop`、`packaging/PKGBUILD`（AUR 模板，`_repo` 待替换）。
- 添加 GPLv3 `LICENSE`。

## 证据 / 验收

```text
cmake -S . -B build-cmake -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build-cmake
ctest --test-dir build-cmake --output-on-failure

100% tests passed, 0 tests failed out of 2
```

本地用临时 `_repo=file://...` 跑过 `makepkg -f --nodeps --nocheck`，
成功生成 `v4w4l-git-r28...pkg.tar.zst`（176 KiB），
包内文件与 install 规则一致；AUR 只差真实仓库 URL。

`DESTDIR=/tmp/v4w-install cmake --install build-cmake` 产物：

```text
usr/local/bin/v4wd
usr/local/bin/v4w-gui
usr/local/lib/systemd/user/v4w.service
usr/local/share/applications/v4w-gui.desktop
usr/local/share/v4w4l/schema/*.json
usr/local/share/doc/v4w4l/{README.md,LICENSE}
```

## 产物

| 产物 | 路径 |
|---|---|
| 构建 | `CMakeLists.txt` |
| systemd | `packaging/v4w.service.in` |
| AUR | `packaging/PKGBUILD` |
| desktop | `packaging/v4w-gui.desktop` |

## 限制 / 风险

- PKGBUILD 的 `_repo` 还是占位 URL，不能直接上传 AUR。
- 还没有 Flatpak manifest、图标、AppStream metainfo。
- `systemd-analyze verify` 在未安装到 `/usr` 时会报 `ExecStart` 不存在，属预期。
- 没有 CI。

## 下一步

- 换成真实仓库地址、补 Flatpak/图标；
- 处理 JDSP 冲突与默认 sink 的用户级配置。
