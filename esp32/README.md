# ESP32-C3 固件

当前 Arduino 草图为 [zhinengyaohe_esp/zhinengyaohe_esp.ino](zhinengyaohe_esp/zhinengyaohe_esp.ino)。选择 `ESP32C3 Dev Module`，安装 `PubSubClient`，再按 [ESP 通信联调说明](../docs/ESP通信联调.md) 配置和验证。

板载 ESP32-C3 的 Wi-Fi 与 MQTT 参数参考 `zhinengyaohe_esp/local_config.example.h`，实际凭据写入同目录的 `local_config.h`；该文件被 Git 忽略。

手持的 **ESP-01S / ESP8266** 使用独立的 [esp01s_onenet](esp01s_onenet/README.md) 草图，通过主板 H1 的 USART2 连接 STM32，并按 OneNET MQTTS 的 token 与数据点协议接入。板载 ESP32-C3 的草图仍在 `zhinengyaohe_esp/`，两者不可混烧。
