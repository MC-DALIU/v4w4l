# M4-10 — 本机新版 daemon 登录自启动

> 状态：`done`（配置及立即启动验证；尚未实际重启电脑验收）
> 日期：2026-11-17

## 目标

修复关机后再次登录，GUI显示“未连接控制端”：之前仅手动启动daemon，未注册用户服务。

## 完成内容

- 检查确认仅新版GUI运行、socket不存在、v4w.service not-found。
- 在用户目录 ~/.config/systemd/user/v4w.service 注册本机开发构建，ExecStart指向项目build-ui-rebuild/v4wd --takeover。
- 依赖pipewire/wireplumber，Restart=on-failure；enable --now成功。
- 不打包、不发布，不改GUI菜单入口或音效参数。

## 证据 / 验收

- systemctl --user status v4w.service：active (running)。
- systemctl --user is-enabled v4w.service：enabled。
- socket get响应ok并回显request_id。
- 原有state字段逐项与get比较差异为空。
- 当前目标Example headset 数字立体声 (IEC958)，输入/输出link报告true，默认sink=v4w_sink，quantum256。

## 产物

本机用户服务单元；此文记录开发路径启动依赖。

## 限制 / 风险

- 未实际重启电脑测试；已验证服务启动和enable链接。
- 用户服务依赖项目路径及build-ui-rebuild可执行文件，移动/删除目录后须更新服务；正式安装时改用安装路径。
- 开始菜单仍可能打开旧GUI，启动新版仍用build-ui-rebuild/v4w-gui；本轮未改菜单入口。
- socket/links不等于扬声器听测通过。

## 下一步

用户检查已打开GUI自动重连，后续登录验证服务自动启动。
