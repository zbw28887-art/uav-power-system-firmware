# 无人机动力系统下位机开发（ESP32-S3）

本仓库包含下位机固件源码和项目说明文档。上位机代码仓库：

https://frp-oil.com:54935/dtsMaster/wind_tunnel

目标：ESP32-S3 连接 2.4 GHz WiFi，作为 TCP 客户端连接上位机的 `9000` 端口，保持 TCP 长连接，每 5 秒交替发送 `hello` 和 `world`。

当前阶段的约定：

- 服务器 IP 手动填写；
- 不实现 Magic / Version / Type / Length 协议头；
- 不实现 UDP 37020 自动发现；
- 连接成功后立即发送 `hello`，之后每 5 秒在 `hello` / `world` 之间切换；
- 发送过程中连接保持打开，不主动关闭；
- 连接或发送失败后自动重连；
- 串口只用于开发日志，不参与客户使用流程。

后续需要换成正式数据包格式、接上位机 Web 前端，再把“手填 IP”替换成 UDP 自动发现。

> **文档维护约定**：每次修改固件功能、配置项、日志、协议、依赖、编译烧录方式或上位机接口后，必须同步更新本文件的“当前如何使用”章节。只改代码、不改使用方法，视为该次更新未完成。

## 当前如何使用

1. **准备**
   - ESP32-S3 开发板通过 USB 连接电脑，确认串口号（Windows 设备管理器中为 COMx）。
   - 电脑安装 ESP-IDF 5.4.x，当前验证环境为 5.4.5。
   - 电脑和 ESP32-S3 连接同一个局域网，ESP32-S3 只支持 2.4 GHz WiFi。
   - 启动上位机服务端（代码见上方上位机仓库链接），确认显示“运行中”，并记下上位机的 IPv4 地址。

2. **配置 WiFi 和上位机地址**

   在工程目录打开 ESP-IDF PowerShell 或 VS Code 的 ESP-IDF Terminal：

   > ESP-IDF PowerShell 启动后可能默认停在 `D:\Espressif\frameworks\esp-idf-v5.4.5` 之类的安装目录。该目录不是工程目录，直接运行 `idf.py` 会报 `Current directory ... is not buildable`。必须先 `cd` 到本仓库根目录。也不要使用普通 `cmd.exe`，那里没有加载 ESP-IDF 环境，会报 `idf.py` 不是可运行命令。

   ```powershell
   # 先进入本仓库根目录；不要在 ESP-IDF 安装目录执行 idf.py
   cd <本仓库根目录>

   # 全新拉取工程、还没有 sdkconfig 时先执行一次
   idf.py set-target esp32s3

   # 已有 sdkconfig 时只执行 menuconfig；不要重复执行 set-target，否则会重置 WiFi/IP 配置
   idf.py menuconfig
   ```

   在 `Wind Tunnel hello demo` 菜单中填写：

   ```text
   WiFi SSID (2.4 GHz)          填 WiFi 名称
   WiFi password                填 WiFi 密码
   Upper computer IPv4 address  填上位机当前 IPv4
   Upper computer TCP port      默认 9000
   ```

   保存并退出。`sdkconfig` 包含 WiFi 密码，已被 `.gitignore` 忽略，不要提交。

3. **编译、烧录并看日志**

   ```powershell
   idf.py build
   idf.py -p COMx flash monitor
   ```

   把 `COMx` 换成实际串口，例如 `COM5`。

4. **确认运行**

   固件连接 WiFi 和上位机的 9000 端口后，会先发送 `hello`，之后每 5 秒在 `world`、`hello` 之间切换，TCP 连接保持不断开。

   - ESP32 串口应出现 `TCP connected. Keeping the connection open.`、`Sent: hello`、`Sent: world`。
   - 上位机日志应出现 `收到 ... 数据: hello` / `world`，同一连接不应出现“连接已断开”。
   - 如果连接或发送失败，固件会关闭旧连接，2 秒后自动重连；重连后从 `hello` 重新开始。

5. **停止和重新运行**

   按开发板 RESET 可以重新启动；断开网络或上位机后，固件会自动重试连接。串口只用于开发、烧录和查看日志，不是客户操作入口。

## 项目文档

- [上下位机通信协议及数据格式说明（草案）](docs/communication-protocol.md)
- [传感器数据采集初步方案（草案）](docs/sensor-acquisition-plan.md)
- [联调演示视频录制步骤](docs/demo-video-guide.md)

## 交付物对照

| 交付物 | 位置/状态 |
|---|---|
| 硬件采购清单及原型搭建照片 | 由硬件负责人提供，不在本仓库范围内 |
| 上下位机通信协议及数据格式说明 | [docs/communication-protocol.md](docs/communication-protocol.md)（草案） |
| 通信程序源码 | 本仓库 `main/`，已实现 WiFi/TCP 长连接和 hello/world 周期发送 |
| 联调演示视频 | 按 [docs/demo-video-guide.md](docs/demo-video-guide.md) 录制，视频文件单独提交 |
| 传感器数据采集初步方案 | [docs/sensor-acquisition-plan.md](docs/sensor-acquisition-plan.md)（草案） |

协议文档和传感器方案目前是初步设计，具体实现时会按实际情况更新。

## 目录结构

```text
esp32s3_wt_hello/
├── CMakeLists.txt
├── sdkconfig.defaults
├── main/
│   ├── CMakeLists.txt
│   ├── Kconfig.projbuild
│   └── main.c
└── README.md
```

## 准备工作

1. 启动上位机服务端（代码见上方上位机仓库链接），确认状态为“运行中”。
2. 看服务端窗口里显示的“本机地址”。如果有多个地址，选和 ESP32 处在同一局域网的那个 IPv4。
3. ESP32-S3 和 Windows 电脑连接同一个局域网。
   - ESP32-S3 **只支持 2.4 GHz WiFi**，不能连 5 GHz。
   - 如果电脑用网线、ESP32 用 WiFi，只要在同一个路由器局域网内也可以。
   - 如果 Windows 上开的是手机热点：电脑和 ESP32 都连同一个手机热点。
4. ESP32-S3 用 USB 线连接电脑，并确认串口端口号（Windows 设备管理器中的 COMx）。
5. 本机已安装 ESP-IDF 5.4.5。

## 配置 WiFi 和服务器 IP

在工程目录打开 ESP-IDF PowerShell（或 VS Code 的 ESP-IDF Terminal）。注意先确认当前目录是本仓库根目录；**不要停在 ESP-IDF 安装目录执行 `idf.py`**（否则会报 `Current directory ... is not buildable`）。普通 `cmd.exe` 中也没有 `idf.py` 命令。

```powershell
cd <本仓库根目录>
```

```powershell
# 如果 sdkconfig 已经存在（当前工作区已生成），不要重复执行 set-target，直接 menuconfig
idf.py menuconfig
```

如果是全新拉取工程、还没有 `sdkconfig`，先执行一次：

```powershell
idf.py set-target esp32s3
idf.py menuconfig
```

进入：

```text
Wind Tunnel hello demo
    WiFi SSID (2.4 GHz)            -> 填 WiFi 名称
    WiFi password                  -> 填 WiFi 密码
    Upper computer IPv4 address    -> 填上位机的 IPv4，例如 192.168.1.100
    Upper computer TCP port        -> 默认 9000
```

保存并退出。注意：

- `sdkconfig` 含 WiFi 密码，已被 `.gitignore` 忽略，不要提交到仓库。
- 密码为空表示开放网络，一般不要留空。

## 编译、烧录、看日志

```powershell
idf.py build
idf.py -p COMx flash monitor
```

把 `COMx` 换成实际端口，例如 `COM5`。如果板子没有自动复位，可以按一下 BOOT/RESET 键。

## 成功标志

ESP32-S3 串口日志中应出现类似：

```text
I (...) wt_link: Boot: alternating hello/world every 5000 ms over TCP
I (...) wt_link: Connecting to 192.168.1.100:9000 ...
I (...) wt_link: Got IP: 192.168.1.20
I (...) wt_link: TCP connected. Keeping the connection open.
I (...) wt_link: Sent: hello
I (...) wt_link: Sent: world
I (...) wt_link: Sent: hello
I (...) wt_link: Sent: world
```

上位机日志中应出现一条连接记录和多条数据记录，**没有“连接已断开”**（只要 ESP32 没复位、网络没断）：

```text
收到下位机连接: 192.168.1.20:xxxxx
收到 [192.168.1.20:xxxxx] 数据: hello
收到 [192.168.1.20:xxxxx] 数据: world
收到 [192.168.1.20:xxxxx] 数据: hello
收到 [192.168.1.20:xxxxx] 数据: world
```

服务端当前仍会在收到第一条数据时回 `HELLO_ACK`；本固件不依赖它，保持长连接即可。

## 连不上时按顺序排查

### 1. WiFi 连不上

串口里会打印：

```text
W (...):wifi: ... reason=...
```

常见原因：

- SSID 或密码填错；
- 选了 5 GHz WiFi（ESP32-S3 不支持）；
- 路由器开了 AP 隔离 / 访客网络隔离；
- 手机热点端有客户端隔离，或者热点频段不对。

### 2. WiFi 连上了，但 TCP connect 超时

先确认：

- 上位机正在运行；
- 填的 IP 是上位机在**同一局域网**中的 IPv4；
- ESP32 和上位机确实在同一个子网，例如都是 `192.168.1.x`；
- Windows 防火墙允许 TCP `9000` 入站。

如果 Windows 网络被识别为“公用网络”，可以改用专用网络配置，或者在管理员 PowerShell 中加一条只对专用网络生效的规则：

```powershell
New-NetFirewallRule -DisplayName "WindTunnelServer TCP 9000" `
  -Direction Inbound -Protocol TCP -LocalPort 9000 -Action Allow -Profile Private
```

也可以临时把电脑的 WiFi 网络配置文件改成“专用网络”。不要把 9000 直接暴露给不可信的公网。

### 3. 上位机收不到，但连接显示成功

- 检查服务端窗口日志是否滚动；
- 检查是否启动了多个服务端实例，导致看错窗口；
- 检查 IP 是否填成了另一个网卡的地址（尤其电脑有 VPN、虚拟机网卡时）。

### 4. 烧录失败

- 确认 COM 口号；
- 若 ESP32-S3 板子有两个 USB 口，换另一个口试试（USB Serial/JTAG 与 UART 的区别）；
- 安装正确的 USB 转串口驱动（CP210x / CH340 / 原生 USB）；
- 按住 BOOT 再点按 RESET 进入下载模式。

## 当前实现说明

`main.c` 做的流程：

1. 初始化 NVS 和 WiFi STA 模式，连接 2.4 GHz WiFi；
2. 等待 DHCP 分配 IP；
3. 用 TCP 连接配置的上位机 IP 和 9000 端口；
4. 立即发送 `hello`，之后每 5 秒交替发送 `world`、`hello`；
5. 连接不主动关闭；
6. 如果连接或发送失败，关闭旧 socket，2 秒后自动重连，重连后从 `hello` 重新开始。

发送间隔由 `SEND_INTERVAL_MS` 控制，默认 `5000` 毫秒。

本阶段只实现 ESP32 侧的数据上行和长连接。上位机 Web 页面、客户输入指令下发、UDP 自动发现、正式协议头仍未实现。

## 文档维护约定

每次更新或优化本项目后，提交前按下面顺序检查，并同步更新 README：

- [ ] “当前如何使用”是否仍能照着跑通？
- [ ] WiFi / 服务器 IP / 端口等配置项是否变化？
- [ ] 数据内容、发送周期、协议或消息格式是否变化？
- [ ] 串口日志和上位机日志示例是否需要更新？
- [ ] 编译、烧录、复位、重连步骤是否需要更新？
- [ ] 新增或修改的功能是否已在“当前实现说明”中说明？

任何功能变更都必须和“使用方法”一起更新，不能只提交代码。

## 许可协议

本项目采用 **专有许可（Proprietary License / All Rights Reserved）**，**不是开源许可**。

未经版权所有者事先书面许可，禁止他人使用、复制、修改、合并、发布、分发、再许可或销售本项目代码的全部或部分内容。公开本仓库仅供查看；本许可不授予任何开源使用权。

详见 [LICENSE](LICENSE)。公开仓库仍受 GitHub 服务条款约束：其他人可以在 GitHub 平台上查看仓库，并按平台功能进行有限操作；如需使用代码，必须另行取得版权所有者许可。
