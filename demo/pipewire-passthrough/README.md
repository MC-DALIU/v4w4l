# 最小 PipeWire filter 直通 demo（M0）

验证 `pw_filter` + RT process 回调在本机可用。

## 构建

```bash
g++ -std=c++20 -O2 -Wall -Wextra \
  $(pkg-config --cflags libpipewire-0.3) main.cpp \
  $(pkg-config --libs libpipewire-0.3) -o v4w-pw-demo
```

## 运行

```bash
./v4w-pw-demo
```

另开终端：

```bash
pw-cli ls Node | grep -A6 v4w-demo
pw-link -l | grep v4w-demo
```

## 快速直通测试（M0 实测步骤）

```bash
# 1. 让 pw-play 不要自动 link
pw-play --target 0 your_48k_stereo.wav &

# 2. 把播放流直接接到 filter 输入
pw-link pw-play:output_FL v4w-demo:input_FL
pw-link pw-play:output_FR v4w-demo:input_FR

# 3. 把 filter 输出接到一个真实 sink（示例）
SINK=alsa_output.your_device
pw-link v4w-demo:output_FL "$SINK:playback_FL"
pw-link v4w-demo:output_FR "$SINK:playback_FR"
```

demo 的 stderr 每 2 秒打印一次 `frames/peak`。输入 1kHz、幅度 0.2 时，
实测 `peak=0.199982`，说明回调/缓冲/直通正确；`pw-top` 无 xrun。

> 这是“直接 link”验证，不是最终路由。M1 会做 null sink → filter → 默认设备，
> 并处理默认设备接管/恢复/热插拔。
