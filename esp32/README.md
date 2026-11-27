# ESP32-C3 固件

当前 Arduino 草图为 [zhinengyaohe_esp/zhinengyaohe_esp.ino](zhinengyaohe_esp/zhinengyaohe_esp.ino)。选择 `ESP32C3 Dev Module`，安装 `PubSubClient`，再按 [ESP 通信联调说明](../docs/ESP通信联调.md) 配置和验证。

Wi-Fi 与 MQTT 参数参考 `zhinengyaohe_esp/local_config.example.h`，实际凭据写入同目录的 `local_config.h`；该文件被 Git 忽略。云端指令格式尚未确定，当前只实现通信诊断和只读状态查询。
