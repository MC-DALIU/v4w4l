# M4-33 — 换机安装验证（test machine）

> 状态：`done`
> 日期：2026-11-29
> 测试机：`test machine` — Arch Linux / kernel 7.3.6-arch1-1 / PipeWire 1.6.11 / Qt 6.12.1
> 验证方式：Netcatty SSH/MCP 远程操作 + 用户实机听音与界面确认

## 验证的两个安装形态

### Variant A — 源码就地构建（不安装）

- 从 `git archive` 生成的 `v4w4l-1.0.0-rc2.tar.gz` 解包构建：`cmake -G Ninja -DCMAKE_BUILD_TYPE=Release`
- CTest **15/15**，构建过程 0 警告
- 手工运行 `build/v4wd --stream-route` + `build/v4w-gui`：
  - `v4w_sink` 出现在 `pactl`，12 条 `pw-link` 连线
  - `v4w_filter:output_* → alsa_output…analog-stereo`
  - 播放流被自动搬进 `v4w_sink`
- **没有菜单项、没有开机自启**——这是预期行为（没有安装），也是当初接入「关于」页时用户找不到入口的原因

### Variant B — 系统安装（`cmake --install`）

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/usr
sudo cmake --install build
systemctl --user enable --now v4w.service
```

安装清单（11 个文件）：`/usr/bin/{v4wd,v4w-gui}`、`/usr/lib/systemd/user/v4w.service`、
desktop 文件、图标、AppStream、`/usr/share/doc/v4w4l/{README,LICENSE,schema/*}`。

验证结果：

| 项目 | 结果 |
|---|---|
| 服务自启 | `enabled`，`~/.config/systemd/user/default.target.wants/v4w.service` 链接已建 |
| 服务运行 | `active (running)`，`/usr/bin/v4wd --stream-route` |
| 音频链路 | `v4w_sink` 存在，12 条连线，输出指向物理 sink |
| 菜单项 | `desktop-file-validate` 通过，`kbuildsycoca6 --noincremental` 后可见 |
| 安装一致性 | `/usr/bin/*` 与 `build/*` 的 sha256 完全一致 |
| 关于页 | 版本、许可、发行版/内核、Qt 版本、后端与设备状态均正确；「打开文档目录」可用 |
| 状态恢复 | `preset_label` / `preset_path` 正确恢复（M4-31 生效） |

## 卸载验证

```bash
systemctl --user disable --now v4w.service
sudo sh ~/v4w-install/v4w4l-1.0.0-rc2/packaging/uninstall.sh
```

用户实测确认：

- 开始菜单条目消失；
- `/usr` 下安装的文件被移除；
- **`~/.config/v4w` 配置与状态文件仍在** —— 符合「只删程序、不动用户数据」的设计。

## 本轮实测中发现并修复的问题

| 问题 | 里程碑 |
|---|---|
| 预设库扫不到 `~/Documents/v4w`、预设名重启丢失、IR 长路径显示被裁、原版预设入口 | M4-24 |
| VPF 加载报 `cure_level out of range`、错误提示样式、EQ 预设卡片过大 | M4-25 |
| 关闭限幅仍显示介入量、当前音效名偶发丢失 | M4-26 |
| 保存不覆盖源文件、缺少另存为、默认文件名不是设备名 | M4-27 |
| 包内混入本地目录、测试依赖未入库夹具、版本号不一致 | M4-28 |
| 缺少「重置全部效果」 | M4-29 |
| Clarity 三种模式听不出差别 | M4-30 |
| 切换预设后标题不更新、缺失 IR 导致整份加载失败 | M4-31 |
| 缺少关于页；关于页排版与样式不一致 | M4-32 |

## 结论与遗留

- `test machine` 上两种形态均可用，卸载干净；可以进入发布准备。
- **仍未做**：与真实设备的 ABX / 逐样本校准、Flatpak 沙箱内实跑、AUR `makepkg` 实测（缺真实仓库地址）。
- 远端分发按计划等仓库地址确定后再做。
