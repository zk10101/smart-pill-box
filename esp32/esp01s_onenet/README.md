# ESP-01S 接入 OneNET

本目录是手持 ESP-01S（ESP8266、1 MB Flash）的 Arduino 草图。它使用 UART0 和 STM32 H1 通信，MQTT 直连中国移动 OneNET **MQTTS 产品**。详见 [从零联调步骤](../../docs/ESP01S_OneNET从零联调.md)。

`configure_onenet.py` 在本机根据 OneNET 设备 key 生成有 30 天有效期的 token，并写入被 Git 忽略的 `local_config.h`。到期后重新生成并烧录；不要把真实密钥或此头文件上传 GitHub。OneNET 产品若选择了 Studio 或旧版多协议 MQTT，不能直接使用这份草图的地址与报文格式。

如果已有旧的 `esp01s-bridge.ino`，可在本机运行 `python import_bridge_config.py "旧草图路径"`，把其中有效的 Wi-Fi 与 OneNET 凭据迁到被忽略的 `local_config.h`。该工具会核对服务器、端口、产品/设备和 token 的资源及有效期；旧草图的 `$dp` 主题和 UART 调试输出不会被复制。`local_config.h` 已存在时会拒绝覆盖。

ESP 每 10 秒上报链路与 STM32 状态数据点。OneNET 设备命令支持 `GET_STATUS`、`STOP`、`SYNC_SLOT:1` 和 `MOVE_SLOT:1:2`。运动指令的成功应答仅表示 STM32 已受理；实际到位还需后续视觉确认。摄像头确认与服药计划调度尚未接入。
