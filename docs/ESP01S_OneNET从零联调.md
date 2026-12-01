# ESP-01S 到 OneNET 的从零联调

这份步骤针对手持的 ESP-01S。板上的 U2 是另一颗 ESP32-C3，本期通过 STM32 PA8 保持复位；ESP-01S 使用主板 H1 的 USART2。先不连接电机，逐段验证 ESP-01S 上电、Wi-Fi、STM32 串口和 OneNET 数据点。

## 一 在 OneNET 创建产品和设备

如果你已有使用 `mqtts.heclouds.com:1883` 的旧 `esp01s-bridge.ino`，可先在仓库根目录运行 `python esp32/esp01s_onenet/import_bridge_config.py "旧草图的完整路径"`。脚本会检查产品 ID、设备名和 token 是否对应、是否过期，再把 Wi-Fi 与登录信息写入被 Git 忽略的 `local_config.h`。这种情况下可以先跳过新建产品/设备；不要把旧草图中的 `$dp` 上报主题或 `Serial.print` 调试日志复制到新固件。若以后需要重新生成短期 token，再用设备 key 运行 `configure_onenet.py`。

1. 登录 [中国移动 OneNET 控制台](https://open.iot.10086.cn/console/summary)。进入 **MQTT 物联网套件 / MQTTS**，添加一个产品，记下产品 ID。请按此产品线创建；Studio 和“多协议 MQTT”的接口不同。
2. 在该产品下进入设备列表，添加一台设备，设一个英文设备名称（例如 `pillbox_01`），记下名称。查看设备详情中的**设备 key**。这个 key 不要发给别人或上传仓库。
3. 固件连接参数按官方 MQTTS 文档填写：服务器 `mqtts.heclouds.com`，端口 `1883`（先用非 TLS 联调）；client ID=设备名称、username=产品 ID、password=设备 key 签名得到的 token。token 不是原始 key。

平台的当前控制台若找不到“M​​QTT 物联网套件 / MQTTS”，或已创建的是其他协议产品，请先核对产品类型再烧录，不要把旧多协议 MQTT 的 `mqtt.heclouds.com:6002` 参数填入本固件。

## 二 生成本机配置并编译 ESP-01S

1. 将电脑连接到可供 ESP8266 使用的 **2.4 GHz Wi-Fi**。
2. 在 PowerShell 中运行 `python esp32/esp01s_onenet/configure_onenet.py`。先输入 Wi-Fi 名称和密码；如果还没创建 OneNET 产品，产品 ID 直接回车留空，可先编译测试 Wi-Fi。创建产品和设备后，把原 `local_config.h` 移出草图目录，重新运行脚本并输入产品 ID、设备名、设备 key。密码/key 输入时不回显；脚本只把生成的 token 写到被 Git 忽略的 `local_config.h`，不输出密钥。
3. Arduino IDE 的 Preferences → Additional Boards Manager URLs 添加 `https://arduino.esp8266.com/stable/package_esp8266com_index.json`，在 Boards Manager 安装 `esp8266`。安装 `PubSubClient` 库。
4. 打开 `esp32/esp01s_onenet/esp01s_onenet.ino`，选择 **Generic ESP8266 Module**，Flash Size 选择 **1 MB**，串口上传速度先设 **115200**。编译并烧录。此草图的 `Serial` 专供 STM32 二进制帧，不会打印调试文字。

## 三 ESP-01S 烧录接线

ESP-01S 没有板载 USB 接口，需 3.3 V 电平 USB-TTL 和稳定的 **3.3 V、至少约 500 mA** 供电；普通 USB-TTL 的 3.3 V 输出可能供电不足。烧录时先与药盒主板的 H1 断开。

| ESP-01S | 烧录时接法 |
|---|---|
| VCC | 独立稳定 3.3 V 电源 |
| GND | 3.3 V 电源 GND 与 USB-TTL GND 共地 |
| CH_PD / EN | 拉到 3.3 V |
| RST | 拉到 3.3 V，需复位时短暂拉低再放开 |
| GPIO0 | 上电/复位时接 GND 进入串口下载模式 |
| GPIO2 | 保持上拉或悬空；不得接地 |
| RXD | USB-TTL TX（3.3 V 电平） |
| TXD | USB-TTL RX |

Arduino IDE 开始上传前，先让 GPIO0 接地，然后给 ESP 上电或短暂复位。上传成功后断电，移除 GPIO0-GND，再上电进入正常运行。**GPIO0 接地不是 ESP32-C3 的 IO9 接地**，两种模块不要混淆。

## 四 接到 STM32 主板

先烧录 `stm32/main/smart-pill-box.uvprojx` 当前固件（`NET_UART_CHANNEL=1`），再断电接 ESP-01S：

| ESP-01S | 主板 |
|---|---|
| TXD | H1-3，STM32 PA3 / USART2_RX |
| RXD | H1-2，STM32 PA2 / USART2_TX |
| GND | 主板 GND / H1-4 |
| VCC、CH_PD、RST | 稳定 3.3 V；与主板共地 |
| GPIO0、GPIO2 | 正常启动所需的高电平或模块默认上拉 |

H1-1 是 `5V_SW`，**不能接 ESP-01S 的 VCC**。主板 H2-1 为 3V3 参考；只有实测其 3.3 V 轨在 Wi-Fi 发射时稳定且电源容量足够，才可从板上 3V3 给 ESP-01S 供电，否则用独立稳压 3.3 V 电源并共地。H1 在本期被 ESP-01S 占用，摄像头不能同时接 H1。

## 五 如何证明每一段接通

| 屏幕/平台表现 | 证明了什么 |
|---|---|
| STM32 屏幕 `ESP:ON` | STM32 收到 ESP-01S 的有效 PING；单向串口已通 |
| `WIFI:ON` | ESP-01S 已连上 Wi-Fi 路由器 |
| `MQTT:ON` | ESP-01S 已与 OneNET MQTT broker 建立连接 |
| `CLOUD:ON` | OneNET 对最近的数据点上报返回了 `accepted`；表明平台已接受这条上报 |
| OneNET 设备状态“在线”，且数据流 `stm32_online=1`、`stm32_uptime_ms` 增长 | ESP 收到 STM32 对 nonce 的正确 PONG，双向串口和云端上报均通 |

可在 OneNET 控制台的设备数据流中查看 `stm32_online`、`wifi_online`、`stm32_uptime_ms`、`state`、`current_slot` 等数据。ESP 会订阅 `$sys/{pid}/{device}/dp/post/json/+`，仅在收到对应消息 ID 的 `accepted` 后向 STM32 报 `CLOUD:ON`；`MQTT:ON` 单独只代表连接到 broker。

## 六 云端下行测试

在 OneNET 的设备命令页面向这台设备发送**纯文本**命令。ESP 订阅 `$sys/{pid}/{device}/cmd/request/+`，收到命令后经 H1 转发 STM32，并发布到 `$sys/{pid}/{device}/cmd/response/{cmdid}`。先发 `GET_STATUS`：若回复包含 `"ok":true` 和 STM32 状态，说明从 OneNET 下行、经过 ESP 和 STM32、再返回 OneNET 的只读闭环已通。

| 文本命令 | 行为 |
|---|---|
| `GET_STATUS` | 请求 STM32 当前状态，不驱动电机 |
| `STOP` | 立即停止电机脉冲 |
| `SYNC_SLOT:1` | 用已观察到的当前格号同步 STM32 预测位置；不是摄像头识别 |
| `MOVE_SLOT:1:2` | 声明当前为 1 格、目标为 2 格，STM32 按已标定的每格脉冲数移动 |

格号必须在 1～12。**在电机接线、使能极性、每格脉冲数和机构试转未验证前，只测试 `GET_STATUS`。**移动命令的 `"ok":true,"reason":"accepted_by_stm32"` 表示 STM32 接受了动作指令，不表示脉冲已经发完，更不表示药物已取走；后续要结合状态数据点及视觉复核。若 STM32 拒绝，回复的 `stm32_status` 为协议中的 ACK 状态码（如 `9` 表示未标定）。

OneNET 设备 key 或 token 每 30 天过期时，重新运行配置脚本生成 token 并重烧 ESP。为长期部署，后续应由设备安全存储 key 并动态生成 token，或从可信服务获取短期 token。
