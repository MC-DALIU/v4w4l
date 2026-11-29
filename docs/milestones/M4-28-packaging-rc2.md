# M4-28 — 打包清理与 1.0.0-rc2 准备

> 状态：`done`（本地验证完成；远端分发未做）
> 日期：2026-11-21
> 关联：`CMakeLists.txt` · `packaging/` · `tests/synthetic_vpf.h` · `README.md` · `docs/RELEASE.md`

## 结论

版本定为 **1.0.0-rc2**：软件仍处于换机验证前的测试期，用 rc 后缀比 1.0.0 诚实，也不妨碍后续升为正式版。

## 清理项

### 测试不再依赖未入库文件

`tests/data/presets/*.vpf` 从未入库（`.gitignore` 全局忽略 `*.vpf`），导致干净克隆里
`vpf_sanitise` 直接失败、`preset_sweep` 因目录为空**静默通过**。
现在 `tests/synthetic_vpf.h` 在测试时用 `save_vpf_freestyle` 生成预设并按需改字节，
两个测试都自带夹具；命令行仍可追加本地目录做额外覆盖。

### Flatpak 不再打包工作目录

原来的 `type: dir, path: ../..` 会把 `_vendor/`、`research/`、`data/`、`.venv` 和构建目录
一起塞进包里。改为 `type: archive`，指向 `packaging/make-source-archive.sh` 用
`git archive` 生成的、**只含 git 跟踪文件**的源码包，并固定了 sha256。

### 版本与元数据

- CMake `project(VERSION 1.0.0)` + `V4W_RELEASE_TAG=1.0.0-rc2`；
- metainfo 版本/日期更新，删除不可达的占位主页（AppStream 因此仍有 `url-homepage-missing` 警告，等真实仓库地址）；
- PKGBUILD 的 `_repo`/`url` 标注 TODO，暂用 `example.invalid`，避免出现“看起来能装”的假地址；
- systemd unit 删除占位 `Documentation=`。

### 安装清单

`schema/` 36 KB 无人读取，从 `/usr/share/v4w4l/schema` 移到 `share/doc/v4w4l/schema`。
最终安装内容：`v4wd`、`v4w-gui`、user unit、desktop、AppStream、图标、README/LICENSE、schema（文档）。

### 文档

README、STATUS、RELEASE 重写为 rc2 实况（去掉“原版 11 项 EQ 预设可读取”“9 项 CTest”等已失效表述）；
JSON-FORMAT 补 `preset_label`/`preset_path` 与 `limiter_reduction_db` 语义；UI-REBUILD 修正原版预设相关约束。

## 验证

| 项目 | 结果 |
|---|---|
| 发布归档构建（`git archive` 解包） | 成功，**0 编译警告** |
| 发布归档 CTest | **15/15 通过** |
| `cmake --install` 清单 | 与上面一致，无多余文件 |
| `desktop-file-validate` | 通过 |
| `appstreamcli validate` | 仅 `url-homepage-missing` 警告（等真实 URL） |
| `flatpak-builder` 本地构建 | 成功（org.kde.Platform/SDK 6.8） |
| 沙箱内路径 | `$XDG_RUNTIME_DIR` 下能看到 `pipewire-0` 与 `v4w.sock` |
| 沙箱内二进制 | `/app/bin/v4w-gui` 依赖全部解析 |

## 仍未完成

- **换机安装测试**（下一步，用户侧）。
- 真实仓库地址：决定后要更新 metainfo `<url>`、PKGBUILD `url`/`_repo`，并重新生成归档 sha。
- Flatpak 里 GUI/daemon 的实跑（沙箱权限可见性已验证，交互未测）。
- AUR `makepkg` 实跑（依赖真实 `_repo`）。
- 打 tag 与发布说明只在仓库地址确定后进行。
