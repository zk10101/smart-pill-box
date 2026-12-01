# 智能药盒固件

STM32F103RCT6 负责转盘执行与本地状态，ESP32-C3 负责联网。代码工程、说明文稿分别放在以下目录。

| 类别 | 目录 | 内容 |
|---|---|---|
| STM32 主程序 | [stm32/main](stm32/main/README.md) | Keil 工程、主控源码、启动文件与标准外设库 |
| STM32 电机测试 | [stm32/motor-test](stm32/motor-test/README.md) | 独立 Keil 工程，串口手动测试 STEP/DIR/EN |
| STM32 烧录桥 | [stm32/tools/esp_flash_bridge](stm32/tools/esp_flash_bridge/README.md) | 独立 Keil 工程，H1 与 ESP UART0 透传 |
| ESP-01S 与 ESP32-C3 | [esp32](esp32/README.md) | Arduino 草图及配置示例；当前联调用 ESP-01S |
| 说明文稿 | [docs](docs/README.md) | 协议、状态机、硬件评审与联调说明 |

从各工程自己的目录打开 `.uvprojx`，其相对源码路径才能正常解析。`stm32/main` 是药盒固件；电机测试和烧录桥是独立的临时固件，烧入 STM32 会替换主程序。仓库外的旧 ESP 草稿和云端同伴资料没有合并进本仓库。
