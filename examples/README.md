# 配套 ESP32 仿真实验

完整讲解见上级目录的 [中文入门指南](../PlatformIO_ESP-IDF_Wokwi_中文入门指南.md)。

Windows 构建工具在中文路径下可能发生链接错误。本机已经准备了纯英文路径副本 `C:\Users\yueca\esp32-learning-guide`，其中的手写文件与本目录一致。

请用 VS Code 单独打开一个具体实验目录，例如 `C:\Users\yueca\esp32-learning-guide\01_blink`。在 PlatformIO 终端执行：

```powershell
pio run -e esp32dev
```

看到 `SUCCESS` 后，按 F1 运行 `Wokwi: Start Simulator`。首次运行需先激活 Wokwi for VS Code 许可证。

| 工程 | 内容 |
|---|---|
| `01_blink` | Hello World 和 LED 闪烁 |
| `02_button` | 按钮消抖与 LED 状态切换 |
| `03_adc_pwm` | 电位器 ADC 采样与 PWM 调光 |
| `04_tasks_queue` | FreeRTOS 任务与队列 |
| `05_wifi_http` | Wi-Fi、事件组和 HTTP GET |
| `06_oled_dashboard` | OLED 综合仪表盘 |
| `07_oled_dashboard_cpp` | OLED 综合仪表盘（C++ 面向对象参考版） |
| `08_gpio_interrupt` | GPIO 外部中断（手写 ISR）与下半部消抖 |

所有工程固定为 `platformio/espressif32@6.13.0`（ESP-IDF 5.5.3）和普通 ESP32。公共配置相同，工程之间独立。
