# FS4412 机械臂 Logo 识别与分类 · 通信模块（服务端 TCP + Qt 客户端）

校外实训（7 天 · 团队项目）· 本人负责 **服务器与客户端通信** · 2026.06

团队项目整体为 C/S 架构：FS4412（Cortex-A9）开发板作为服务端，用 V4L2 采集摄像头图像，经 TCP 推送给 Qt 上位机；上位机调用百度 AI 图像分类（Logo）识别品牌，按结果生成多自由度机械臂的舵机动作序列，再经 TCP 下发回开发板，由开发板通过串口转发给机械臂控制器。

**本仓库只包含本人负责的通信部分**，并把两端通信层抽取为可独立运行的模块 + PC 端演示程序；摄像头采集、百度 AI 识别、Qt 界面、机械臂动作序列等队友模块未包含。

## 通信协议

| 方向 | 数据 | 格式 |
| --- | --- | --- |
| 服务端 → 客户端 | 连续 JPEG 图像流 | `[4 字节小端长度 len][len 字节 JPEG]`，约 10 帧/秒循环 |
| 客户端 → 服务端 | 机械臂舵机指令（ASCII） | `[4 字节小端长度 len][len 字节指令字符串]` |
| 服务端 → 机械臂 | 串口 `/dev/ttyUSB0`，115200 bps | 收到多少字节就原样写多少字节 |

指令格式为舵机控制器的 `{#舵机号P脉宽T时间!}`，例如 `{#005P1800T3000!}` 共 **17 字节**：

```
11 00 00 00  7B 23 30 30 35 50 31 38 30 30 54 33 30 30 30 21 7D
|-- 17 --|   {  #  0  0  5  P  1  8  0  0  T  3  0  0  0  !  }
```

## 我做了什么

1. **服务端 TCP 搭建**：`socket → setsockopt(SO_REUSEADDR) → bind(INADDR_ANY, 7777) → listen → accept`，并开启图像发送、指令接收两个工作线程（`pthread`）。
2. **解决 TCP 粘包 / 半包**
   - 服务端：`myread` / `mywrite` 循环读写直到凑满指定字节数，处理一次 `read/write` 不完整的情况；
   - 客户端：`readyRead` 中用状态机按“4 字节长度头 → 帧体”消费字节流，一次信号里可能是半个头、半个帧或多帧，都能正确重组。
3. **定位并修复“机械臂不动”的问题**：原代码服务端固定 `read(connfd, order, 4)` 后每 4 字节发一次串口，一条 92 字节的抓取序列被切成 23 段碎片，舵机控制器解析失败；改为两端统一“**4 字节长度 + 指令体**”分帧，服务端读满整条指令后调用 `serial_send_exact_nbytes(fd, buf, len)` 一次性写串口，机械臂按预期动作。
4. **修复串口描述符为 0 的问题**：`serial_init()` 可能返回 `fd = 0`（stdin），导致指令写不到串口；初始化时若 `fd < 3` 用 `dup()` 复制到新的描述符再使用。
5. 对长度字段做范围检查（`0 < len <= 1000`），异常长度直接丢弃，避免缓冲区越界或死等。

## 目录结构

```
server/
  net_link.h / net_link.c   服务端通信模块（可直接交叉编译进开发板程序）
  demo/main.c               PC 端联调程序：模拟发送图像帧 + 打印收到的指令（替代摄像头/串口）
client/
  armtcpclient.h / .cpp     Qt 通信类（QTcpSocket 封装：连接、收帧、发指令）
  demo/main.cpp, demo.pro   控制台演示：连服务端、保存第一帧 frame.jpg、发一条演示指令
```

## 编译与运行

**PC 端联调（Linux，不需要开发板）**

```bash
cd server/demo
gcc -Wall -O2 -o arm_server_demo main.c ../net_link.c -lpthread
./arm_server_demo 7777                 # 另开一个终端运行客户端

cd client/demo
qmake && make                          # Qt 5/6，需要 Qt Network 模块
./arm_client_demo 127.0.0.1 7777       # 收到帧后保存 frame.jpg，并发送 {#005P1800T3000!}
```

服务端终端会打印 `recv cmd (17 bytes)` 和 `[mock serial] send 17 bytes`。

**交叉编译到 FS4412 开发板**

```bash
arm-none-linux-gnueabi-gcc net_link.c main.c -lpthread -L. -lserial -o arm_server
```

开发板上的 `main.c` 只需：调用 `net_accept_client(7777)` 得到 `connfd`；摄像头线程每采集一帧就调用 `net_send_frame(connfd, jpg, len)`；启动 `pthread_create(..., net_cmd_forward_loop, &ctx)`，其中 `ctx.arm_fd` 为 `serial_init("/dev/ttyUSB0", 115200)` 的返回值（`< 3` 时 `dup()`）。`libserial.a` 与 V4L2 采集代码为实训提供 / 队友实现，未随仓库分发。

## 说明

- 百度 AI 的 API Key / Secret Key 属于敏感信息，本仓库不包含，也不要提交到公开仓库；
- 该仓库是团队实训中个人负责模块的整理版，`demo` 下的模拟程序是整理时新增的 PC 联调入口，不改变开发板上实际使用的协议与逻辑。