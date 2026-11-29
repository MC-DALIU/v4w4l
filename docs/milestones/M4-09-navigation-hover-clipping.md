# M4-09 — 修复导航悬浮遮挡选中高亮

> 状态：`done`
> 日期：2026-11-16
> 关联：用户截图、src/gui/NavigationDelegate.h、src/gui/MainWindow.cpp、src/gui/main.cpp

## 目标

修复原生主题中下方导航项悬浮装饰遮挡上方选中项高亮的问题。

## 完成内容

- 为导航使用专用delegate，每行绘制限定在自身矩形内，阻止原生style向相邻行越界。
- 导航行高由delegate的字体度量加20逻辑像素确定，统一行尺寸。
- 移除应用全局QListWidget::item padding，避免样式表与原生主题对行高/装饰范围的计算不一致。
- 保留原生主题选中/悬浮颜色，不改其他列表样式或音频参数。

## 证据 / 验收

- 新增navigationHoverCannotCoverAdjacentSelection：模拟故意向上下越界12像素绘制的hover主题，验证行内有hover且上下相邻像素未受影响；验证实际导航使用该delegate且相邻行不重叠。
- 完整CTest：9/9通过，0失败。
- 仅正常停止旧GUI并打开新版，daemon未重启；停止GUI前后全部音频参数差异为空。

## 产物

专用导航delegate、回归测试及本篇记录。

## 限制 / 风险

自动测试验证绘制边界，不替代用户当前原生主题下的视觉复核；用户可继续在选中项上下移动鼠标检查。

## 下一步

按用户反馈继续修正界面细节，不打包、不发布。
