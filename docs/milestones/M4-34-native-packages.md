# M4-34 — 原生安装包与 Release 自动化

> 状态：`done`（pacman / deb / rpm 三包随 v1.0.0-rc4 发布）
> 日期：2026-11-29
> 关联：`.github/workflows/packages.yml` · `CMakeLists.txt`（CPack）· `packaging/aur/`

## 背景

Flathub 因生成式 AI 政策与本地化要求暂不适合提交（评估见 `docs/FLATHUB.md` 的结论，
未入库），改为直接提供系统级安装包：先 pacman，再 deb / rpm。

本机只有 Arch，没有 Ubuntu/CentOS；Docker Hub 在开发机网络不可达。因此 deb/rpm
改为**由 GitHub Actions 在 Ubuntu 24.04 与 Fedora 容器中构建并做安装烟测**，
pacman 包在 Arch 容器中构建 + 本机真机验证。

## 实现

- `CMakeLists.txt` 增加 CPack 段落：DEB / RPM / TGZ 生成器、维护者、section、
  `SHLIBDEPS`、RPM license/group/依赖。
- **版本号按生态规范化**：`1.0.0-rc4` → pacman/rpm `1.0.0rc4`、deb `1.0.0~rc4`
  （`~` 让预发布排在正式版之前）。
- **systemd 用户单元固定装到 `lib/systemd/user`**：不能用 `CMAKE_INSTALL_LIBDIR`，
  否则 Fedora 会装到 `lib64/systemd/user`，systemd 永远找不到。
- `packaging/aur/v4w4l`（release）与 `v4w4l-git`（VCS）两个 AUR 模板，`options=('!debug')`
  避免产生无用调试包；`.SRCINFO` 已生成。
- CI `packages.yml`：标签触发，三个容器任务并行构建；每个包安装后验证二进制、
  desktop 文件、`/usr/lib/systemd/user/v4w.service`、`ldd` 无缺失，再卸载；全部通过后
  `softprops/action-gh-release` 创建预发布并附上三个包。

## 验证（v1.0.0-rc4 Release）

| 包 | 版本 | 大小 | 验证 |
|---|---|---|---|
| `v4w4l-1.0.0rc4-1-x86_64.pkg.tar.zst` | 1.0.0rc4-1 | 350 KB | 本机 `pacman -U` 真机安装通过；CI 容器安装/卸载通过 |
| `v4w4l-1.0.0rc4-1.x86_64.rpm` | 1.0.0rc4-1 | 318 KB | Fedora 容器 `dnf install` → 校验 → 卸载通过 |
| `v4w4l_1.0.0.rc4_amd64.deb` | 1.0.0~rc4 | 363 KB | Ubuntu 24.04 容器 `apt install` → 校验 → 卸载通过 |

三种包的 payload 均包含：`/usr/bin/{v4wd,v4w-gui}`、`/usr/lib/systemd/user/v4w.service`、
desktop 文件、图标、AppStream、`/usr/share/doc/v4w4l`。

## 本轮修掉的打包问题

1. `uninstall.sh` 用 `while read` 会跳过无换行结尾的最后一行 → 残留 `LICENSE` 挡住 pacman 安装。
2. AUR release PKGBUILD 假设标签归档目录不带 dash（`v4w4l-1.0.0-rc4` vs `$pkgver`）。
3. `check()` / `package()` 未进入 `$srcdir/<pkg>-<tag>`。
4. Arch 容器无字体 → GUI 布局测试失败（装 `fontconfig ttf-dejavu`）。
5. 容器缺 `desktop-file-validate`、缺 `bsdtar` → 步骤换成已装工具。
6. deb/rpm 包版本丢掉 rc 后缀（显示成 1.0.0）。
7. rpm 的 systemd 单元落到 `lib64/systemd/user`。

## 限制

- deb 的库依赖由 Ubuntu 24.04 的 `dpkg-shlibdeps` 生成（含 `t64` 包名），适合
  Ubuntu 24.04 及相近版本；更老的 Debian/Ubuntu 需要另行构建。
- rpm 依赖按当前 Fedora 命名；CentOS Stream 未实测。
- AUR 新账号注册暂停，两个 PKGBUILD 尚未上传。
