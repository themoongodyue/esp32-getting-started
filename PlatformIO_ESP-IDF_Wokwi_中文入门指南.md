# PlatformIO + ESP-IDF + Wokwi 中文入门指南

从 VS Code 插件安装，到七个可复现的 ESP32 仿真实验（含手写 GPIO 外部中断）。

编写日期：2026-10-02。适用系统：Windows 10/11；其他系统可沿用代码与配置，终端和路径操作略有不同。

## 阅读前先明确目标

完成本文后，你应该能够自己创建一个纯 ESP-IDF 工程，理解每个主要文件的作用，编译出 ESP32 固件，在 Wokwi 中连接外设并观察程序运行；最后得到一个显示 Wi-Fi 状态、IP 地址、按钮计数和 LED 状态的 OLED 小仪表盘。

本文以普通 ESP32 为目标，固定使用以下版本组合。它是一组教程基线，不会随着“最新版本”自动改变。

| 项目 | 本文选择 |
|---|---|
| 编辑器 | VS Code |
| 构建工具 | PlatformIO IDE，包含 PlatformIO Core |
| PlatformIO 平台 | `platformio/espressif32@6.13.0` |
| 开发框架 | ESP-IDF 5.5.3，`framework = espidf` |
| PlatformIO 板型 | `esp32dev`，即 ESP32 Dev Module |
| Wokwi 板型 | `board-esp32-devkit-c-v4` |
| 程序语言 | C，入口为 `app_main()` |
| 模拟 Flash | 4 MB |
| 串口日志波特率 | 115200 |

平台版本与 ESP-IDF 版本是两个不同的编号。`espressif32 6.13.0` 对应 ESP-IDF 5.5.3，依据 [PlatformIO 6.13.0 发布说明](https://github.com/platformio/platform-espressif32/releases/tag/v6.13.0)。本文链接到 ESP-IDF 5.5 系列 API 文档；查其他教程时也应选择同一系列。

需要的 C 基础包括变量、条件、循环、函数、结构体和指针。不熟悉时可以边做边查；本文会解释代码里的关键写法。无需购买开发板即可完成仿真。

在 VS Code 中打开本 Markdown 文档，按 `Ctrl+Shift+V` 可查看预览；目录链接可以跳到各节。若打算手动重建工程，按公共配置、当前实验代码和当前电路的顺序复制。

## 目录

- [1. 三个工具如何配合](#toolchain)
- [2. 安装 VS Code 和插件](#install)
- [3. 建立第一个工程](#create)
- [4. 理解完整的项目结构](#structure)
- [5. 写好公共配置和电路](#configuration)
- [6. 实验一：Hello World 与 LED 闪烁](#blink)
- [7. 编译并完成第一次仿真](#first-simulation)
- [8. 实验二：按钮、消抖和 LED](#button)
- [9. 实验三：ADC 与 PWM 调光](#adc-pwm)
- [10. 实验四：FreeRTOS 任务与队列](#tasks)
- [11. 实验五：Wi-Fi 与 HTTP 请求](#network)
- [12. 实验六：OLED 综合仪表盘](#oled)
- [13. 实验七：GPIO 外部中断（手写 ISR）](#interrupt)
- [14. 日常开发、配置和组件管理](#workflow)
- [15. 常见问题排查](#troubleshooting)
- [16. 学习安排与下一步](#learning)
- [17. 验证记录与官方资料](#references)

<a id="toolchain"></a>

## 1. 三个工具如何配合

VS Code 是写代码和查看日志的编辑器。PlatformIO 为工程准备编译器、ESP-IDF、CMake 等依赖，并组织构建。ESP-IDF 是运行在 ESP32 上的软件框架，提供 GPIO、FreeRTOS、Wi-Fi 等接口。Wokwi 模拟芯片和电路，加载已经编译好的固件。

```text
main.c + CMakeLists.txt + platformio.ini + sdkconfig
                       │
                       │ PlatformIO / pio run
                       ▼
         bootloader.bin + partitions.bin + firmware.bin
                       │
                       │ wokwi.toml + 电路 diagram.json
                       ▼
              Wokwi 模拟 ESP32 与外设
                       │
                       ▼
                LED、电位器、OLED、日志
```

因此，每次改动 C 代码之后，都需要先编译，再运行或重启仿真。Wokwi for VS Code 不负责把 C 源码编译成固件。[Wokwi 的 PlatformIO 构建流程](https://docs.wokwi.com/vscode/platformio)

本文程序没有 Arduino 的 `setup()`、`loop()`、`digitalWrite()`，也不包含 `Arduino.h`。ESP-IDF 在系统初始化和调度器启动后调用 `app_main()`；后面会在这个入口里创建任务。

<a id="install"></a>

## 2. 安装 VS Code 和插件

### 2.1 安装编辑器

从 [VS Code 官方下载页](https://code.visualstudio.com/download)下载安装包，完成安装后启动。安装器如果提供“添加到 PATH”“通过 Code 打开”等选项，可以勾选，方便从终端和资源管理器打开项目。

建议准备稳定的网络连接，首次构建会下载编译器和框架，耗时显著长于后续构建。

**Windows 下请将用于构建的工程放到纯英文短路径，例如 `C:\esp32-learning\01_blink`。完整路径中的用户名、父目录和构建输出目录也应满足这一条件。** 本指南在当前中文路径里实际遇到了 `objdump: ... No such file or directory`：源码能够编译，但链接工具读取库文件失败。移动源码到纯英文路径并重新构建是这个问题的解决方式。

### 2.2 安装 PlatformIO IDE

1. 在 VS Code 左侧点击“扩展”，或按 `Ctrl+Shift+X`。
2. 搜索 `PlatformIO IDE`。
3. 确认发布者为 **PlatformIO**，扩展标识为 `platformio.platformio-ide`。
4. 点击安装，等待扩展完成 PlatformIO Core 的初始化。
5. 按提示重新加载 VS Code。
6. 左侧出现 PlatformIO 图标后，打开它，确认能够进入 PIO Home。

PlatformIO IDE 已包含 Core 的安装与管理。通常不需要再手动安装第二份 PlatformIO；如果初始化失败，查看 VS Code 的“输出”面板并选择 PlatformIO 相关输出。按照错误信息处理下载或 Python 环境问题。[PlatformIO IDE 官方安装说明](https://docs.platformio.org/en/latest/integration/ide/vscode.html#installation)

### 2.3 安装 Wokwi 并激活许可证

1. 在扩展面板搜索 `Wokwi`。
2. 确认扩展标识为 `wokwi.wokwi-vscode`，安装。
3. 按 `F1`，输入并选择 `Wokwi: Request a new License`。
4. 允许打开 Wokwi 网站，登录或注册账户。
5. 按网页提示获取许可证，并允许浏览器把它返回给 VS Code。
6. 确认 VS Code 出现许可证激活成功的提示。

网页仿真与 VS Code 扩展的许可流程不同。扩展可用期限、免费试用和套餐以申请页面当时显示的内容为准；本文不假定所有本地功能长期免费。官方激活步骤见 [Wokwi for VS Code 入门](https://docs.wokwi.com/vscode/getting-started)。

### 2.4 本文需要的插件就这两个

PlatformIO 会提供本教程使用的 ESP-IDF 构建环境，所以这条路线无需另行配置乐鑫的 ESP-IDF VS Code 扩展。以后如果学习官方 `idf.py` 工作流，可以另建工程使用那套工具。

中文语言包属于可选项。本文给出了命令面板中的英文命令名，界面语言不会影响工程代码。

### 2.5 检查终端

按 `F1`，运行 `PlatformIO: New Terminal`。在该终端输入：

```powershell
pio --version
```

出现 `PlatformIO Core, version ...` 即可。如果普通 PowerShell 提示找不到 `pio`，优先使用上述 PlatformIO 终端，不必先修改系统 PATH。

Windows 默认安装位置还可以这样调用：

```powershell
$pioExe = Join-Path $env:USERPROFILE '.platformio\penv\Scripts\platformio.exe'
& $pioExe --version
```

路径可能因自定义安装而不同；以本机实际安装目录为准。

<a id="create"></a>

## 3. 建立第一个工程

### 3.1 从零创建

1. 打开 PIO Home，点击 **New Project**。
2. Name 填写 `01_blink`。
3. Board 搜索并选择 **Espressif ESP32 Dev Module**，板型 ID 为 `esp32dev`。
4. Framework 选择 **Espressif IoT Development Framework**，也就是 ESP-IDF。
5. 设置项目位置，点击 Finish，等待创建完成。
6. 用“文件 → 打开文件夹”打开这个项目目录。

向导生成的文件可能因插件版本略有差异。下面将给出最终使用的内容，按照它补齐或替换相关文件即可。如果生成了其他入口文件，例如 `src/main.cpp`，先将其移出 `src` 或删除这个空模板，确保只保留本文的 `src/main.c`，避免重复定义 `app_main()`。

### 3.2 使用本指南配套工程

本指南同目录的 `examples` 中提供了完整的配套工程（其中 `01`～`06` 和 `08` 为本文七个 C 语言实验，`07_oled_dashboard_cpp` 为实验六的 C++ 重构参考版）：

| 路径 | 内容 |
|---|---|
| [examples/01_blink](examples/01_blink/) | LED 闪烁与日志 |
| [examples/02_button](examples/02_button/) | 按钮消抖并切换 LED（轮询） |
| [examples/03_adc_pwm](examples/03_adc_pwm/) | 电位器调光 |
| [examples/04_tasks_queue](examples/04_tasks_queue/) | 两个任务通过队列通信 |
| [examples/05_wifi_http](examples/05_wifi_http/) | Wi-Fi 联网和 HTTP 请求 |
| [examples/06_oled_dashboard](examples/06_oled_dashboard/) | 按钮、LED、Wi-Fi、OLED 仪表盘 |
| [examples/07_oled_dashboard_cpp](examples/07_oled_dashboard_cpp/) | OLED 综合仪表盘（C++ 面向对象参考版） |
| [examples/08_gpio_interrupt](examples/08_gpio_interrupt/) | GPIO 外部中断（手写 ISR）与下半部消抖 |

想理解工程，按顺序阅读和手动输入代码。想先看结果，本机已经准备好一份与上述源码一致的纯英文路径副本：

```text
C:\Users\yueca\esp32-learning-guide\
├── 01_blink
├── 02_button
├── 03_adc_pwm
├── 04_tasks_queue
├── 05_wifi_http
└── 06_oled_dashboard
```

直接用 VS Code 打开 `C:\Users\yueca\esp32-learning-guide\01_blink`，再跳到第 7 节。目录位于本机用户目录中，没有覆盖原有工程；六个副本的手写文件均与文档配套源码一致。

如果在另一台 Windows 电脑使用本文，请先把需要的工程复制到自己的纯英文目录。复制 `src`、`wokwi` 和根目录的五个手写配置文件；构建缓存和自动生成的配置在新目录重新生成即可。整个 `examples` 目录含有中文父路径时，直接在其中构建仍可能遇到上述链接问题。

**每次打开一个具体实验目录作为 VS Code 根目录。** 打开整个 `examples` 或指南所在目录，可能使 Wokwi 无法确定要使用哪份 `wokwi.toml`。PlatformIO 和 Wokwi 都应面对同一个项目根目录。

后续实验以实验一的公共配置为底座。每章说明哪些文件要替换或新增；未提及的文件保持上一份公共配置。配套工程之间相互独立，不需要把两个实验的源码放进同一个 `src` 目录。

<a id="structure"></a>

## 4. 理解完整的项目结构

实验一的手写文件如下：

```text
01_blink/
├── platformio.ini
├── CMakeLists.txt
├── sdkconfig.defaults
├── wokwi.toml
├── diagram.json
├── wokwi/
│   └── flasher_args.json
└── src/
    ├── CMakeLists.txt
    └── main.c
```

构建后还会出现：

```text
01_blink/
├── .pio/
│   └── build/
│       └── esp32dev/
│           ├── bootloader.bin
│           ├── partitions.bin
│           ├── firmware.bin
│           ├── firmware.elf
│           └── ...其他构建文件
├── sdkconfig.esp32dev
└── .vscode/                 # VS Code / PlatformIO 自动生成的编辑器配置
```

| 文件或目录 | 作用 | 何时修改 |
|---|---|---|
| `platformio.ini` | 选择平台、板型、框架和构建环境 | 换开发板、固定版本、增加构建选项时 |
| 根目录 `CMakeLists.txt` | 启用 ESP-IDF 构建系统并定义项目 | 设置项目名称或引入额外组件目录时 |
| `src/CMakeLists.txt` | 注册当前应用组件的源码和依赖 | 新增 `.c` 文件或使用新的驱动组件时 |
| `src/main.c` | 应用入口与业务逻辑 | 开发功能时 |
| `sdkconfig.defaults` | 一组可共享的默认配置 | 希望新工程使用确定的配置时 |
| `sdkconfig.esp32dev` | 此构建环境实际生效的配置，通常自动生成 | 通常通过 `menuconfig` 修改 |
| `diagram.json` | 虚拟器件、位置和接线 | 加外设或换引脚时 |
| `wokwi.toml` | 指定 Wokwi 加载哪个固件和 ELF 文件 | 换环境名或镜像加载方式时 |
| 手写 `wokwi/flasher_args.json` | 给 Wokwi 列出启动器、分区表和应用的加载位置 | 本文基线下固定使用；更改布局时重新核对 |
| `.pio` | 中间文件、固件和构建缓存 | 通常让工具管理 |
| `include`、`lib`、`test` | 向导可能创建的目录，本实验不使用 | 后续组织代码时按需要使用 |

PlatformIO 默认把源文件放在 `src`；原生 ESP-IDF 常用 `main` 目录。本文统一使用 `src`，并显式声明组件依赖。[PlatformIO ESP-IDF 项目结构说明](https://docs.platformio.org/en/latest/frameworks/espidf.html#project-structure)

`firmware.bin` 是应用的机器码；`firmware.elf` 还带有符号等信息，便于调试。`bootloader.bin` 负责启动，`partitions.bin` 说明 Flash 中各区域的布局。初学阶段先把它们理解为“启动程序、存储地图、应用程序”即可。

<a id="configuration"></a>

## 5. 写好公共配置和电路

以下文件是各实验共用的配置。把代码块放进相应文件，文件名和目录层级必须一致。

### 5.1 `platformio.ini`

<!-- CODE: examples/01_blink/platformio.ini -->

```ini
[env:esp32dev]
platform = platformio/espressif32@6.13.0
board = esp32dev
framework = espidf
monitor_speed = 115200
```

| 配置行 | 含义 |
|---|---|
| `[env:esp32dev]` | 声明名为 `esp32dev` 的构建环境；这个名字决定产物目录 |
| `platform = ...@6.13.0` | 选择 Espressif32 平台并固定版本 |
| `board = esp32dev` | 告诉构建工具目标板型，进而确定芯片与默认参数 |
| `framework = espidf` | 使用纯 ESP-IDF 框架 |
| `monitor_speed = 115200` | 配置 PlatformIO 实物串口监视器的波特率；Wokwi 日志不需要真实 COM 口 |

这里环境名和板型刚好同名，但它们并非同一概念。例如环境改叫 `demo` 后，板型仍可为 `esp32dev`，产物目录则变为 `.pio/build/demo`，Wokwi 的所有相关路径也要同步修改。

### 5.2 根目录 `CMakeLists.txt`

<!-- CODE: examples/01_blink/CMakeLists.txt -->

```cmake
cmake_minimum_required(VERSION 3.16)
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(esp32_learning)
```

三行分别表示最低 CMake 版本、加载 ESP-IDF 的构建规则、声明项目名称。`$ENV{IDF_PATH}` 从环境变量读取框架位置；用 PlatformIO 构建时由工具准备，不需要把本机框架路径硬写进文件。

文件名必须是 `CMakeLists.txt`，注意大小写和末尾扩展名。

### 5.3 `src/CMakeLists.txt`

<!-- CODE: examples/01_blink/src/CMakeLists.txt -->

```cmake
idf_component_register(
    SRCS "main.c"
    INCLUDE_DIRS "."
    REQUIRES esp_driver_gpio freertos log
)
```

`idf_component_register()` 把 `src` 注册为组件：`SRCS` 列出需要编译的源文件；`INCLUDE_DIRS "."` 表示这个目录也是头文件搜索路径；`REQUIRES` 声明组件依赖。实验一使用 GPIO、FreeRTOS 和日志，所以列出对应组件。

根目录文件负责整个工程，`src` 中的文件负责当前组件。它们的名字相同、职责不同，两个都要存在。

### 5.4 `sdkconfig.defaults`

<!-- CODE: examples/01_blink/sdkconfig.defaults -->

```text
CONFIG_FREERTOS_HZ=1000
CONFIG_LOG_DEFAULT_LEVEL_INFO=y
CONFIG_ESPTOOLPY_FLASHSIZE_4MB=y
```

这里设置 1000 Hz 的 FreeRTOS tick、默认 INFO 日志和 4 MB Flash。1000 Hz 表示一个 tick 约为 1 ms，便于理解本教程的 10 ms 采样和 30 ms 消抖。

`sdkconfig.defaults` 用于初始化默认值。已有 `sdkconfig.esp32dev` 后，修改 defaults 不一定覆盖已保存的值。遇到这种情况，用 `pio run -t menuconfig` 修改实际配置；对于可丢弃的练习工程，也可以先备份生成的配置，再移走它并重新构建。

### 5.5 `wokwi.toml`

<!-- CODE: examples/01_blink/wokwi.toml -->

```toml
[wokwi]
version = 1
firmware = "wokwi/flasher_args.json"
elf = ".pio/build/esp32dev/firmware.elf"
```

`version` 是 Wokwi 配置格式版本，不是 ESP-IDF 版本。`firmware` 指向下面手写的 Flash 描述文件；`elf` 指向编译生成的 ELF。所有路径均相对于项目根目录，统一使用 `/`，不要写成 Windows 的 `\`。

### 5.6 手写 `wokwi/flasher_args.json`

<!-- CODE: examples/01_blink/wokwi/flasher_args.json -->

```json
{
  "flash_settings": { "flash_size": "4MB" },
  "flash_files": {
    "0x1000": "../.pio/build/esp32dev/bootloader.bin",
    "0x8000": "../.pio/build/esp32dev/partitions.bin",
    "0x10000": "../.pio/build/esp32dev/firmware.bin"
  }
}
```

本文固定为普通 ESP32、默认分区、4 MB Flash：启动器放在 `0x1000`，分区表在 `0x8000`，应用在 `0x10000`。JSON 中的路径相对于 **这个 JSON 自身所在目录**，所以要用 `../` 返回项目根目录。

这里使用的文件是我们手写的描述文件。不要把 `firmware` 改成 PlatformIO 在 `.pio/build/esp32dev/` 中生成的同名 `flasher_args.json`：其默认文件名布局和 PlatformIO 实际产物可能不一致。官方支持用这种手写描述文件加载完整应用，也支持合并镜像方式。[Wokwi 对 PlatformIO + ESP-IDF 的说明](https://docs.wokwi.com/vscode/platformio#esp-idf-framework-under-platformio)

上一条路线里用单独的 `firmware.bin` 可以跑基础实验；本文采用完整 Flash 描述，便于同时加载自己的启动器和分区表。更换为 ESP32-C3/S3 或修改分区、启动器偏移后，不能照搬上面的地址，应根据新的构建配置核对。

### 5.7 `diagram.json`：LED 电路

<!-- CODE: examples/01_blink/diagram.json -->

```json
{
  "version": 1,
  "author": "ESP32 learning guide",
  "editor": "wokwi",
  "parts": [
    { "type": "board-esp32-devkit-c-v4", "id": "esp", "top": 0, "left": 0, "attrs": {} },
    { "type": "wokwi-led", "id": "led", "top": -30, "left": 230, "attrs": { "color": "red" } },
    { "type": "wokwi-resistor", "id": "r1", "top": 70, "left": 220, "attrs": { "value": "220" } }
  ],
  "connections": [
    [ "esp:18", "r1:1", "green", [] ],
    [ "r1:2", "led:A", "green", [] ],
    [ "led:C", "esp:GND.1", "black", [] ],
    [ "esp:TX", "$serialMonitor:RX", "", [] ],
    [ "esp:RX", "$serialMonitor:TX", "", [] ]
  ]
}
```

此电路包含 ESP32、红色 LED 和 220 Ω 电阻。接线对应：

```text
GPIO18 ── 220 Ω ── LED 的 A（正极）
GND    ────────── LED 的 C（负极）
```

输出高电平时 LED 亮，低电平时灭。使用外接 LED 可以让引脚和接线清晰可见，不依赖不同开发板的板载 LED 差异。

`parts` 定义器件，`type` 是 Wokwi 的器件类型，`id` 是此电路中的唯一名称。`top/left` 只决定图上位置，`attrs` 设置颜色或电阻值。

`connections` 的一行连接两个端点，例如 `esp:18` 是 ESP32 的 GPIO18，`led:A` 是 LED 正极。第三项是线的显示颜色；第四项是走线信息，空数组让编辑器处理。`GND.1` 指板上一个 GND 接点。

最后两行将 ESP32 的 TX 接到虚拟串口的 RX，将 RX 接到虚拟串口的 TX。发送端连接接收端，所以是交叉对应。这里的“串口”由模拟器提供，无需连接真实板子。

安装 Wokwi 后，点击 `diagram.json` 可能默认打开电路编辑器。如果要粘贴本文的 JSON 文本，右键文件标签页，选择 **Reopen Editor With... → Text Editor**（重新打开编辑器 → 文本编辑器）。保存后再切回电路视图。可视化编辑权限取决于账户套餐，直接编辑 JSON 的方式仍可使用。[Wokwi 电路编辑器说明](https://docs.wokwi.com/vscode/diagram-editor)

<a id="blink"></a>

## 6. 实验一：Hello World 与 LED 闪烁

### 6.1 完整 `src/main.c`

<!-- CODE: examples/01_blink/src/main.c -->

```c
#include <stdbool.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/gpio.h"
#include "esp_err.h"
#include "esp_log.h"

#define LED_GPIO GPIO_NUM_18
static const char *TAG = "blink";

void app_main(void)
{
    gpio_config_t led_config = {
        .pin_bit_mask = 1ULL << LED_GPIO,
        .mode = GPIO_MODE_OUTPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    ESP_ERROR_CHECK(gpio_config(&led_config));

    bool led_on = false;
    ESP_LOGI(TAG, "Hello, ESP-IDF! LED is on GPIO %d", LED_GPIO);
    while (true) {
        led_on = !led_on;
        ESP_ERROR_CHECK(gpio_set_level(LED_GPIO, led_on));
        ESP_LOGI(TAG, "LED %s", led_on ? "ON" : "OFF");
        vTaskDelay(pdMS_TO_TICKS(500));
    }
}
```

### 6.2 从上到下理解

头文件让编译器知道相关类型、宏和函数声明。`stdbool.h` 提供 `bool`、`true` 和 `false`；`FreeRTOS.h` 和 `task.h` 提供任务与延时 API；`gpio.h` 提供 GPIO 驱动；`esp_err.h` 和 `esp_log.h` 提供错误处理与日志。

`#define LED_GPIO GPIO_NUM_18` 给引脚取一个有意义的名字。以后换引脚，修改这处以及电路接线即可。

`static const char *TAG = "blink"` 定义日志标签。`static` 把这个变量的可见范围限制在当前源文件；`const char *` 指向一段不应通过该指针修改的字符串。

`void app_main(void)` 是应用入口。`void` 返回类型表示不向调用方返回结果，参数中的 `void` 表示不接收参数。

结构体初始化中的 `.mode = GPIO_MODE_OUTPUT` 是 C 的指定字段初始化，表示把 GPIO 配成输出。`1ULL << LED_GPIO` 是位掩码：把 64 位无符号数 1 左移 18 位，选中 GPIO18。没有显式填写的结构体字段会初始化为零。

`ESP_ERROR_CHECK(gpio_config(...))` 调用函数并检查返回值。若返回 `ESP_OK`，继续运行；如果出现错误，输出信息并触发终止处理。它适合本教程中“初始化或配置失败就不能继续”的位置。网络请求失败则会作为可恢复错误处理。

`led_on = !led_on` 每次取反；`gpio_set_level()` 把布尔值转换为高或低电平。`ESP_LOGI()` 输出 INFO 级日志，三元表达式 `led_on ? "ON" : "OFF"` 按状态选择文字。

`while (true)` 保持循环。`pdMS_TO_TICKS(500)` 将 500 ms 转换为 FreeRTOS tick；`vTaskDelay()` 让当前任务暂停这段时间，调度器可以运行其他任务。这比空转循环“等时间”更合适。程序每 500 ms 切换一次 LED，一个完整亮灭周期为 1 秒。

GPIO 接口、错误码等可查 [ESP-IDF 5.5 GPIO 文档](https://docs.espressif.com/projects/esp-idf/en/v5.5/esp32/api-reference/peripherals/gpio.html)。

<a id="first-simulation"></a>

## 7. 编译并完成第一次仿真

### 7.1 构建

保存所有文件，确认 VS Code 当前打开的是 `01_blink` 项目根目录。在 PlatformIO 终端输入：

```powershell
pio run -e esp32dev
```

也可以在 PlatformIO 的 Project Tasks 中选择 `esp32dev → General → Build`。按钮位置可能随插件版本变化，终端命令更容易核对。

首次构建会下载固定版本的平台、框架和工具链，然后进行 CMake 配置、源码编译和链接。下载期间等待；如果明确报下载失败，先处理网络并重试同一命令。

成功时日志末尾出现 `SUCCESS`。同时检查以下文件确实存在：

```text
.pio/build/esp32dev/bootloader.bin
.pio/build/esp32dev/partitions.bin
.pio/build/esp32dev/firmware.bin
.pio/build/esp32dev/firmware.elf
```

编译器把源码编成目标文件，链接器将应用与所需框架组件组合成 ELF，然后生成可加载的固件镜像。编辑器里“没有红线”不等于构建成功，以上实际构建结果才是依据。

### 7.2 启动 Wokwi

1. 按 `F1`，选择 `Wokwi: Start Simulator`。
2. Wokwi 应显示 ESP32、电阻和 LED，仿真开始运行。
3. 查看 Wokwi 的串口终端，找到 `Hello, ESP-IDF!` 以及交替的 `LED ON`、`LED OFF`。
4. 观察 LED 每半秒切换一次。

模拟 ESP32 在启动时会打印较多框架日志。找带有 `blink` 标签的应用日志即可。

```text
I (...) blink: Hello, ESP-IDF! LED is on GPIO 18
I (...) blink: LED ON
I (...) blink: LED OFF
```

括号里的数字是日志时间，不需要与示例一致。不要点击 PlatformIO Upload 或 Monitor 来启动 Wokwi：这两个动作主要面向真实串口设备，本实验通过 Wokwi 命令启动。

### 7.3 修改并观察

把 `500` 改成 `1000`，保存，重新 `pio run -e esp32dev`。Wokwi 通常会自动重新加载新固件；如果显示状态未变化，停止并重新启动仿真。此时 LED 每 1 秒切换一次，一个周期为 2 秒。

### 7.4 验收

- [ ] 能说明 PlatformIO、ESP-IDF、Wokwi 各做什么。
- [ ] 能构建出四个主要产物。
- [ ] 日志正常，LED 亮灭与日志一致。
- [ ] 修改延时并重新构建后，现象随之变化。

<a id="button"></a>

## 8. 实验二：按钮、消抖和 LED

目标：每完成一次有效按下，LED 状态切换一次，日志计数加一；长按不会一直切换。

保留公共配置。替换 `src/main.c` 和 `diagram.json`，`src/CMakeLists.txt` 与实验一的依赖一致。配套工程是 `examples/02_button`。

### 8.1 电路与输入电平

| 端点 | 连接 |
|---|---|
| 按钮 `1.l` | GPIO19 |
| 按钮 `2.l` | GND |
| LED 与电阻 | 保持实验一接线 |

代码开启 GPIO19 的内部上拉。没按时，上拉使输入为 1；按下时，按钮把 GPIO19 接到 GND，输入变成 0。这种连接方式称为低电平有效。

Wokwi 按钮的 `1.l` 与 `1.r` 属于同一个接点，始终互通；`2.l` 与 `2.r` 同理。必须分别连接接点 1 和接点 2，而不是把同一组的两脚当成开关两端。Wokwi 默认模拟按钮抖动，本文保留它。[按钮器件说明](https://docs.wokwi.com/parts/wokwi-pushbutton)

### 8.2 完整 `diagram.json`

<!-- CODE: examples/02_button/diagram.json -->

```json
{
  "version": 1,
  "author": "ESP32 learning guide",
  "editor": "wokwi",
  "parts": [
    {
      "type": "board-esp32-devkit-c-v4",
      "id": "esp",
      "top": 0,
      "left": 0,
      "attrs": {}
    },
    {
      "type": "wokwi-led",
      "id": "led",
      "top": -30,
      "left": 230,
      "attrs": {
        "color": "red"
      }
    },
    {
      "type": "wokwi-resistor",
      "id": "r1",
      "top": 70,
      "left": 220,
      "attrs": {
        "value": "220"
      }
    },
    {
      "type": "wokwi-pushbutton",
      "id": "btn",
      "top": 170,
      "left": 230,
      "attrs": {
        "color": "blue",
        "label": "TOGGLE",
        "key": "q"
      }
    }
  ],
  "connections": [
    [
      "esp:18",
      "r1:1",
      "green",
      []
    ],
    [
      "r1:2",
      "led:A",
      "green",
      []
    ],
    [
      "led:C",
      "esp:GND.1",
      "black",
      []
    ],
    [
      "esp:TX",
      "$serialMonitor:RX",
      "",
      []
    ],
    [
      "esp:RX",
      "$serialMonitor:TX",
      "",
      []
    ],
    [
      "esp:19",
      "btn:1.l",
      "blue",
      []
    ],
    [
      "btn:2.l",
      "esp:GND.1",
      "black",
      []
    ]
  ]
}
```

`key = "q"` 允许在仿真电路获得焦点后按 Q 控制按钮。也可以直接用鼠标按住并释放。

### 8.3 完整 `src/main.c`

<!-- CODE: examples/02_button/src/main.c -->

```c
#include <stdbool.h>
#include <stdint.h>
#include <inttypes.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/gpio.h"
#include "esp_err.h"
#include "esp_log.h"

#define LED_GPIO GPIO_NUM_18
#define BUTTON_GPIO GPIO_NUM_19
#define DEBOUNCE_MS 30
static const char *TAG = "button";

void app_main(void)
{
    gpio_config_t led_config = {
        .pin_bit_mask = 1ULL << LED_GPIO,
        .mode = GPIO_MODE_OUTPUT,
        .intr_type = GPIO_INTR_DISABLE,
    };
    gpio_config_t button_config = {
        .pin_bit_mask = 1ULL << BUTTON_GPIO,
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    ESP_ERROR_CHECK(gpio_config(&led_config));
    ESP_ERROR_CHECK(gpio_config(&button_config));
    ESP_ERROR_CHECK(gpio_set_level(LED_GPIO, 0));

    bool led_on = false;
    uint32_t press_count = 0;
    int last_read = gpio_get_level(BUTTON_GPIO);
    int stable_level = last_read;
    TickType_t last_change = xTaskGetTickCount();

    ESP_LOGI(TAG, "Press the button to toggle the LED");
    while (true) {
        int current = gpio_get_level(BUTTON_GPIO);
        TickType_t now = xTaskGetTickCount();
        if (current != last_read) {
            last_read = current;
            last_change = now;
        }
        if (current != stable_level &&
            (TickType_t)(now - last_change) >= pdMS_TO_TICKS(DEBOUNCE_MS)) {
            stable_level = current;
            if (stable_level == 0) {
                led_on = !led_on;
                press_count++;
                ESP_ERROR_CHECK(gpio_set_level(LED_GPIO, led_on));
                ESP_LOGI(TAG, "press=%" PRIu32 ", LED=%s",
                         press_count, led_on ? "ON" : "OFF");
            }
        }
        vTaskDelay(pdMS_TO_TICKS(10));
    }
}
```

### 8.4 消抖为何这样写

机械按钮在刚按下或松开时会快速重复通断。若见到一个 0 就计数，很容易一次按下算成多次。

这里维护三个信息：`last_read` 是最近一次原始读数，`stable_level` 是已确认的稳定电平，`last_change` 是原始读数最后变化的时间。

```text
原始值变化 → 重置计时
原始值保持至少 30 ms → 接受为新的稳定状态
稳定状态从 1 变 0 → 计数并切换 LED
稳定状态从 0 变 1 → 记录释放，等待下一次按下
```

任务每 10 ms 检查一次，但不会每 10 ms 触发动作。只有稳定电平发生变化，并且新状态为 0，才认定为一次按下。

`xTaskGetTickCount()` 读取 tick 计数；`now - last_change` 得到经过的 tick。使用无符号 `TickType_t` 的差值也能处理正常计数回绕。`PRIu32` 是 `inttypes.h` 提供的 32 位无符号数打印格式，避免不同平台上整数类型对应的格式差异。

`"press=%" PRIu32` 利用 C 的相邻字符串常量拼接规则，在编译时形成完整格式字符串。`&led_config` 中的 `&` 表示取地址，让函数读取结构体；数组或缓冲区传给函数时也需要理解其地址与长度。

启动时用当前电平初始化稳定状态。因此，如果在启动瞬间就一直按着按钮，它不会凭空记录一次按下；释放后再按即可。

### 8.5 构建、仿真与验收

打开 `02_button`，执行 `pio run -e esp32dev`，再启动 Wokwi。按下按钮至少约 50 ms，再释放。

- [ ] 每次正常点击只增加一个计数。
- [ ] 连续长按一秒，只切换一次。
- [ ] 释放后再按，才产生下一次切换。
- [ ] 仿真日志中的 ON/OFF 与 LED 一致。

进阶练习：删除消抖判断观察差别，然后恢复；或者将按下与释放分别记录为两个事件。

<a id="adc-pwm"></a>

## 9. 实验三：ADC 与 PWM 调光

目标：转动电位器，LED 亮度连续变化，日志显示 ADC 原始读数和 PWM 占空比。

使用 `examples/03_adc_pwm`，或从实验一复制公共配置并替换以下三个文件。此实验不需要按钮。

### 9.1 接线

| 电位器端点 | ESP32 接点 |
|---|---|
| VCC | 3V3 |
| GND | GND |
| SIG | GPIO34 |

GPIO34 在普通 ESP32 上是 ADC1 的通道 6，代码中写 `ADC_CHANNEL_6`。它只支持输入，适合采样，不适合驱动 LED。使用 ADC1 也便于以后加入 Wi-Fi，避开普通 ESP32 的 ADC2 使用限制。[ESP32 引脚与 ADC 限制](https://docs.espressif.com/projects/esp-idf/en/v5.5/esp32/api-reference/peripherals/gpio.html#gpio-summary)

### 9.2 `src/CMakeLists.txt`

<!-- CODE: examples/03_adc_pwm/src/CMakeLists.txt -->

```cmake
idf_component_register(SRCS "main.c" INCLUDE_DIRS "."
    REQUIRES esp_adc esp_driver_ledc freertos log)
```

ADC 单次采样驱动属于 `esp_adc`；PWM 驱动属于 `esp_driver_ledc`。

### 9.3 完整 `diagram.json`

<!-- CODE: examples/03_adc_pwm/diagram.json -->

```json
{
  "version": 1,
  "author": "ESP32 learning guide",
  "editor": "wokwi",
  "parts": [
    {
      "type": "board-esp32-devkit-c-v4",
      "id": "esp",
      "top": 0,
      "left": 0,
      "attrs": {}
    },
    {
      "type": "wokwi-led",
      "id": "led",
      "top": -30,
      "left": 230,
      "attrs": {
        "color": "red"
      }
    },
    {
      "type": "wokwi-resistor",
      "id": "r1",
      "top": 70,
      "left": 220,
      "attrs": {
        "value": "220"
      }
    },
    {
      "type": "wokwi-potentiometer",
      "id": "pot",
      "top": 170,
      "left": 220,
      "attrs": {
        "value": "0"
      }
    }
  ],
  "connections": [
    [
      "esp:18",
      "r1:1",
      "green",
      []
    ],
    [
      "r1:2",
      "led:A",
      "green",
      []
    ],
    [
      "led:C",
      "esp:GND.1",
      "black",
      []
    ],
    [
      "esp:TX",
      "$serialMonitor:RX",
      "",
      []
    ],
    [
      "esp:RX",
      "$serialMonitor:TX",
      "",
      []
    ],
    [
      "pot:SIG",
      "esp:34",
      "blue",
      []
    ],
    [
      "pot:VCC",
      "esp:3V3",
      "red",
      []
    ],
    [
      "pot:GND",
      "esp:GND.1",
      "black",
      []
    ]
  ]
}
```

### 9.4 完整 `src/main.c`

<!-- CODE: examples/03_adc_pwm/src/main.c -->

```c
#include <stdbool.h>
#include <stdint.h>
#include <inttypes.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_adc/adc_oneshot.h"
#include "driver/ledc.h"
#include "esp_err.h"
#include "esp_log.h"

#define LED_GPIO 18
#define POT_CHANNEL ADC_CHANNEL_6  // ESP32 ADC1 channel 6 = GPIO34
static const char *TAG = "adc_pwm";

void app_main(void)
{
    adc_oneshot_unit_handle_t adc_handle;
    adc_oneshot_unit_init_cfg_t adc_unit_config = {
        .unit_id = ADC_UNIT_1,
        .ulp_mode = ADC_ULP_MODE_DISABLE,
    };
    ESP_ERROR_CHECK(adc_oneshot_new_unit(&adc_unit_config, &adc_handle));
    adc_oneshot_chan_cfg_t adc_channel_config = {
        .atten = ADC_ATTEN_DB_12,
        .bitwidth = ADC_BITWIDTH_12,
    };
    ESP_ERROR_CHECK(adc_oneshot_config_channel(
        adc_handle, POT_CHANNEL, &adc_channel_config));

    ledc_timer_config_t timer_config = {
        .speed_mode = LEDC_LOW_SPEED_MODE,
        .duty_resolution = LEDC_TIMER_10_BIT,
        .timer_num = LEDC_TIMER_0,
        .freq_hz = 5000,
        .clk_cfg = LEDC_AUTO_CLK,
    };
    ESP_ERROR_CHECK(ledc_timer_config(&timer_config));
    ledc_channel_config_t channel_config = {
        .gpio_num = LED_GPIO,
        .speed_mode = LEDC_LOW_SPEED_MODE,
        .channel = LEDC_CHANNEL_0,
        .intr_type = LEDC_INTR_DISABLE,
        .timer_sel = LEDC_TIMER_0,
        .duty = 0,
        .hpoint = 0,
    };
    ESP_ERROR_CHECK(ledc_channel_config(&channel_config));

    TickType_t last_log = xTaskGetTickCount();
    while (true) {
        int raw = 0;
        ESP_ERROR_CHECK(adc_oneshot_read(adc_handle, POT_CHANNEL, &raw));
        uint32_t duty = (uint32_t)raw * 1023U / 4095U;
        ESP_ERROR_CHECK(ledc_set_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0, duty));
        ESP_ERROR_CHECK(ledc_update_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0));

        TickType_t now = xTaskGetTickCount();
        if ((TickType_t)(now - last_log) >= pdMS_TO_TICKS(500)) {
            ESP_LOGI(TAG, "ADC=%d, duty=%" PRIu32 "/1023", raw, duty);
            last_log = now;
        }
        vTaskDelay(pdMS_TO_TICKS(20));
    }
}
```

### 9.5 理解 ADC 与 PWM

ADC 把模拟输入转换成数字。这里选择单次采样模式，每次调用 `adc_oneshot_read()` 获取一个值。12 位结果的数字范围为 0～4095；衰减设置用于选择输入测量范围。

ADC 的原始值不是精确电压。此项目只用于调光，不实现校准，也不把原始值直接换算成可靠的毫伏数。实物上测量范围、非线性和校准会影响结果；Wokwi 的电位器也不属于完整模拟电路仿真。[ADC 单次采样说明](https://docs.espressif.com/projects/esp-idf/en/v5.5/esp32/api-reference/peripherals/adc_oneshot.html)、[Wokwi 电位器说明](https://docs.wokwi.com/parts/wokwi-potentiometer)

PWM 通过快速重复输出高低电平调节 LED 的平均亮度。`freq_hz = 5000` 表示每秒约 5000 个周期。10 位 PWM 使用 0～1023 的占空比数值。

```text
ADC 原始值：0 ........... 2048 ........... 4095
PWM duty： 0 ............ 511 ............ 1023
LED：      灭 ........... 中等亮度 ........ 较亮
```

转换公式为 `duty = raw × 1023 / 4095`。先乘再除可减少整数除法的精度损失。`ledc_timer_config()` 配置计时基础，`ledc_channel_config()` 将一个通道连接到 GPIO18；先 `ledc_set_duty()` 再 `ledc_update_duty()`，让新数值实际生效。

循环每 20 ms 采样和更新亮度，但每 500 ms 才打印一次日志，避免刷屏。PWM 的 5 kHz 波形由硬件驱动产生，不是靠这个 20 ms 循环逐个切换电平。[LEDC 文档](https://docs.espressif.com/projects/esp-idf/en/v5.5/esp32/api-reference/peripherals/ledc.html)

### 9.6 构建、仿真与验收

构建并启动仿真，点击电位器，用鼠标旋转，或按方向键微调、Home/End 切换到两端。

- [ ] 电位器转动时 ADC 和 duty 读数变化。
- [ ] 最小端 LED 熄灭，增大数值后逐渐变亮。
- [ ] 能解释 PWM 频率与占空比是两个不同参数。

进阶练习：对连续五次 ADC 读数求平均，让亮度变化更平滑。

<a id="tasks"></a>

## 10. 实验四：FreeRTOS 任务与队列

目标：将“读取按钮”和“控制 LED”拆成两个独立任务，通过队列传递按钮事件。

使用 `examples/04_tasks_queue`。电路直接采用实验二的 `diagram.json`；公共配置不变，替换 `src/main.c`。组件依赖与实验一相同。

### 10.1 完整 `src/main.c`

<!-- CODE: examples/04_tasks_queue/src/main.c -->

```c
#include <stdbool.h>
#include <stdint.h>
#include <inttypes.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "driver/gpio.h"
#include "esp_err.h"
#include "esp_log.h"

#define LED_GPIO GPIO_NUM_18
#define BUTTON_GPIO GPIO_NUM_19
static const char *TAG = "tasks_queue";
static QueueHandle_t button_queue;

typedef enum {
    BUTTON_PRESSED = 1,
} button_event_t;

static void button_task(void *arg)
{
    (void)arg;
    int last_read = gpio_get_level(BUTTON_GPIO);
    int stable_level = last_read;
    TickType_t last_change = xTaskGetTickCount();

    while (true) {
        int current = gpio_get_level(BUTTON_GPIO);
        TickType_t now = xTaskGetTickCount();
        if (current != last_read) {
            last_read = current;
            last_change = now;
        }
        if (current != stable_level &&
            (TickType_t)(now - last_change) >= pdMS_TO_TICKS(30)) {
            stable_level = current;
            if (stable_level == 0) {
                button_event_t event = BUTTON_PRESSED;
                if (xQueueSend(button_queue, &event, 0) != pdTRUE) {
                    ESP_LOGW(TAG, "Queue full: button event dropped");
                }
            }
        }
        vTaskDelay(pdMS_TO_TICKS(10));
    }
}

static void led_task(void *arg)
{
    (void)arg;
    bool led_on = false;
    uint32_t press_count = 0;
    button_event_t event;
    while (true) {
        if (xQueueReceive(button_queue, &event, portMAX_DELAY) == pdTRUE &&
            event == BUTTON_PRESSED) {
            led_on = !led_on;
            press_count++;
            ESP_ERROR_CHECK(gpio_set_level(LED_GPIO, led_on));
            ESP_LOGI(TAG, "press=%" PRIu32 ", LED=%s",
                     press_count, led_on ? "ON" : "OFF");
        }
    }
}

void app_main(void)
{
    gpio_config_t led_config = {
        .pin_bit_mask = 1ULL << LED_GPIO,
        .mode = GPIO_MODE_OUTPUT,
        .intr_type = GPIO_INTR_DISABLE,
    };
    gpio_config_t button_config = {
        .pin_bit_mask = 1ULL << BUTTON_GPIO,
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    ESP_ERROR_CHECK(gpio_config(&led_config));
    ESP_ERROR_CHECK(gpio_config(&button_config));
    ESP_ERROR_CHECK(gpio_set_level(LED_GPIO, 0));

    button_queue = xQueueCreate(8, sizeof(button_event_t));
    ESP_ERROR_CHECK(button_queue != NULL ? ESP_OK : ESP_ERR_NO_MEM);
    BaseType_t ret = xTaskCreate(button_task, "button", 3072, NULL, 5, NULL);
    ESP_ERROR_CHECK(ret == pdPASS ? ESP_OK : ESP_ERR_NO_MEM);
    ret = xTaskCreate(led_task, "led", 3072, NULL, 5, NULL);
    ESP_ERROR_CHECK(ret == pdPASS ? ESP_OK : ESP_ERR_NO_MEM);
    ESP_LOGI(TAG, "Button and LED tasks started");
}
```

### 10.2 数据怎样流动

```text
button_task：采样、消抖
        │
        │ xQueueSend，放入 BUTTON_PRESSED
        ▼
button_queue：最多保存 8 个事件
        │
        │ xQueueReceive
        ▼
led_task：切换 LED、计数、打印日志
```

`xQueueCreate(8, sizeof(button_event_t))` 创建容量为 8 的队列，每个元素占一个事件类型的大小。队列会复制事件的值，不会保存局部变量 `event` 的地址。因此，把局部变量地址传入 `xQueueSend()` 在这里是正确的。

`xQueueSend(..., 0)` 表示如果队列满，就立即返回；代码记录丢弃事件的日志。`xQueueReceive(..., portMAX_DELAY)` 表示当前任务等待事件到来。在本文配置下，它会一直阻塞等待，不会靠忙循环耗 CPU。

`xTaskCreate()` 创建任务，其参数依次是任务函数、名称、栈大小、参数、优先级、任务句柄输出位置。**ESP-IDF 的任务栈大小参数以字节计**，这里的 `3072` 是 3072 字节；不要直接照搬某些通用 FreeRTOS 教程的“字数”说明。优先级 5 只是本文的选择，数值更大代表更高优先级。[ESP-IDF FreeRTOS 差异和任务 API](https://docs.espressif.com/projects/esp-idf/en/v5.5/esp32/api-reference/system/freertos_idf.html)

两个任务没有指定固定核心，让调度器安排。拆成两个任务不代表一定运行在两个核心上，也不需要初学时就进行核心绑定。

LED 的状态和计数只由 `led_task` 修改。这能避免多个任务同时写同一个状态。队列负责传事件，变量不必简单地加一个 `volatile` 来代替同步。

任务函数必须保持运行，或用 `vTaskDelete(NULL)` 结束自己；不应随意返回。`app_main()` 创建完任务后可以返回，已经创建的两个任务仍会运行。

### 10.3 验收

构建后启动 Wokwi，现象应与实验二相同，但日志标签为 `tasks_queue`。

- [ ] 按钮任务不直接调用 `gpio_set_level()` 控制 LED。
- [ ] LED 任务等待队列，有事件才工作。
- [ ] 每次点击计数一次，长按不反复计数。
- [ ] 能说明队列元素大小和容量各是什么意思。

进阶练习：增加 `BUTTON_RELEASED`，或让长按事件切换到自动闪烁模式。如果不想让任务每 10 ms 定时轮询按键引脚，而是希望由硬件电平跳变直接触发中断，可继续阅读 [实验七：GPIO 外部中断（手写 ISR）](#interrupt)。

<a id="network"></a>

## 11. 实验五：Wi-Fi 与 HTTP 请求

目标：连接虚拟 Wi-Fi，获取 IP，再每隔约 15 秒发起一次 HTTP GET，日志显示结果；断线后尝试重连。

使用 `examples/05_wifi_http`。公共配置不变，电路可以沿用实验一。此阶段 LED 不参与业务，保持熄灭也属正常。新增 `src/wifi.h`、`src/wifi.c`，替换 `src/main.c` 和 `src/CMakeLists.txt`。

Wokwi 默认提供名为 `Wokwi-GUEST` 的开放网络，密码为空。它是虚拟网络，不会直接连接你家中的同名或其他路由器。HTTP/MQTT 向外发起连接适合入门；访问本机服务或从浏览器连入模拟 ESP32，要额外了解网关和端口转发。[Wokwi 网络说明](https://docs.wokwi.com/guides/esp32-wifi)

### 11.1 项目结构

```text
05_wifi_http/
├── ...公共配置与电路
└── src/
    ├── CMakeLists.txt
    ├── main.c        # 业务：等联网、发 HTTP 请求
    ├── wifi.h        # 网络模块对外声明
    └── wifi.c        # 网络初始化、事件和 IP 状态
```

把 Wi-Fi 逻辑分成模块，后续 OLED 工程即可复用。`.h` 文件告诉其他源码可以调用哪些函数，`.c` 文件实现这些函数。

### 11.2 `src/CMakeLists.txt`

<!-- CODE: examples/05_wifi_http/src/CMakeLists.txt -->

```cmake
idf_component_register(SRCS "main.c" "wifi.c" INCLUDE_DIRS "."
    REQUIRES freertos log nvs_flash esp_netif esp_event esp_wifi esp_http_client)
```

新增的依赖分别负责持久存储、网络接口、事件系统、Wi-Fi 驱动和 HTTP 客户端。现在 `SRCS` 要包含 `main.c` 和 `wifi.c`。

### 11.3 `src/wifi.h`

<!-- CODE: examples/05_wifi_http/src/wifi.h -->

```c
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

void wifi_start(void);
bool wifi_wait_connected(uint32_t timeout_ms);
bool wifi_is_connected(void);
void wifi_get_ip(char *output, size_t output_size);
```

`#pragma once` 避免一个头文件被重复包含。对外提供四个函数：初始化网络、等待连通、查询连通状态、把 IP 写进调用方提供的字符缓冲区。

### 11.4 `src/wifi.c`

<!-- CODE: examples/05_wifi_http/src/wifi.c -->

```c
#include <stdio.h>
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include "esp_err.h"
#include "esp_log.h"
#include "esp_event.h"
#include "esp_netif.h"
#include "esp_wifi.h"
#include "nvs_flash.h"
#include "wifi.h"

#define WIFI_CONNECTED_BIT BIT0
static const char *TAG = "wifi";
static EventGroupHandle_t wifi_events;
static esp_ip4_addr_t current_ip;
static portMUX_TYPE ip_lock = portMUX_INITIALIZER_UNLOCKED;

static void on_wifi_event(void *arg, esp_event_base_t base,
                          int32_t event_id, void *event_data)
{
    (void)arg;
    if (base == WIFI_EVENT && event_id == WIFI_EVENT_STA_START) {
        ESP_ERROR_CHECK(esp_wifi_connect());
    } else if (base == WIFI_EVENT && event_id == WIFI_EVENT_STA_DISCONNECTED) {
        xEventGroupClearBits(wifi_events, WIFI_CONNECTED_BIT);
        portENTER_CRITICAL(&ip_lock);
        current_ip.addr = 0;
        portEXIT_CRITICAL(&ip_lock);
        ESP_LOGW(TAG, "Disconnected; reconnecting...");
        ESP_ERROR_CHECK(esp_wifi_connect());
    } else if (base == IP_EVENT && event_id == IP_EVENT_STA_GOT_IP) {
        ip_event_got_ip_t *event = (ip_event_got_ip_t *)event_data;
        portENTER_CRITICAL(&ip_lock);
        current_ip = event->ip_info.ip;
        portEXIT_CRITICAL(&ip_lock);
        xEventGroupSetBits(wifi_events, WIFI_CONNECTED_BIT);
        ESP_LOGI(TAG, "Got IP: " IPSTR, IP2STR(&event->ip_info.ip));
    }
}

void wifi_start(void)
{
    // Call once. The event group is created before registering callbacks.
    wifi_events = xEventGroupCreate();
    ESP_ERROR_CHECK(wifi_events != NULL ? ESP_OK : ESP_ERR_NO_MEM);

    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        err = nvs_flash_init();
    }
    ESP_ERROR_CHECK(err);
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    esp_netif_t *netif = esp_netif_create_default_wifi_sta();
    ESP_ERROR_CHECK(netif != NULL ? ESP_OK : ESP_ERR_NO_MEM);

    wifi_init_config_t init_config = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&init_config));
    ESP_ERROR_CHECK(esp_event_handler_register(
        WIFI_EVENT, ESP_EVENT_ANY_ID, on_wifi_event, NULL));
    ESP_ERROR_CHECK(esp_event_handler_register(
        IP_EVENT, IP_EVENT_STA_GOT_IP, on_wifi_event, NULL));

    wifi_config_t config = {
        .sta = {
            .ssid = "Wokwi-GUEST",
            .password = "",
            .threshold.authmode = WIFI_AUTH_OPEN,
        },
    };
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &config));
    ESP_ERROR_CHECK(esp_wifi_start());
}

bool wifi_wait_connected(uint32_t timeout_ms)
{
    EventBits_t bits = xEventGroupWaitBits(wifi_events, WIFI_CONNECTED_BIT,
        pdFALSE, pdTRUE, pdMS_TO_TICKS(timeout_ms));
    return (bits & WIFI_CONNECTED_BIT) != 0;
}

bool wifi_is_connected(void)
{
    return (xEventGroupGetBits(wifi_events) & WIFI_CONNECTED_BIT) != 0;
}

void wifi_get_ip(char *output, size_t output_size)
{
    esp_ip4_addr_t snapshot;
    portENTER_CRITICAL(&ip_lock);
    snapshot = current_ip;
    portEXIT_CRITICAL(&ip_lock);
    if (snapshot.addr == 0) {
        snprintf(output, output_size, "OFFLINE");
    } else {
        snprintf(output, output_size, IPSTR, IP2STR(&snapshot));
    }
}
```

### 11.5 理解 Wi-Fi 初始化顺序

先创建事件组，再初始化 NVS、网络接口层和默认事件循环；创建默认 STA 接口，初始化 Wi-Fi 驱动，注册回调，设置 STA 模式与网络参数，最后启动驱动。

STA 是“作为客户端连接接入点”的模式；AP 则是自己作为接入点。这里使用 STA。

NVS 是 Flash 中的键值存储，Wi-Fi 相关功能会使用它。代码在空间不足或存储格式版本不兼容时擦除默认 NVS 再初始化，这适用于本文新建的练习固件；如果以后在设备中保存了用户数据，就应设计自己的迁移和恢复策略。

`WIFI_INIT_CONFIG_DEFAULT()` 提供框架要求的默认初始化参数。代码中的空密码和 `WIFI_AUTH_OPEN` 与 Wokwi 默认开放网络相匹配。

### 11.6 事件、连通状态和 IP

Wi-Fi 启动不等于马上能够发送网络请求。整个过程是异步的：

```text
esp_wifi_start()
    → WIFI_EVENT_STA_START
    → esp_wifi_connect()
    → 连上接入点并通过 DHCP 获取地址
    → IP_EVENT_STA_GOT_IP
    → 设置 WIFI_CONNECTED_BIT
    → 业务代码开始 HTTP 请求
```

`on_wifi_event()` 在事件任务上下文中执行，不是中断处理函数。收到断线事件时清除连接位、清除 IP，并调用连接函数重试；收到 IP 事件时记录地址并置位。不要在这个回调中执行长时间 HTTP 请求或大段延时，以免阻塞事件处理。Wi-Fi 事件流程可查 [乐鑫 Wi-Fi 驱动指南](https://docs.espressif.com/projects/esp-idf/en/v5.5/esp32/api-guides/wifi.html)。

事件组相当于一组状态位。`xEventGroupWaitBits()` 让业务任务等待“已经获取 IP”这个条件；这里的 `pdFALSE` 表示等待成功后不自动清除状态位，`pdTRUE` 表示要求所选位都满足。

IP 地址可能由事件任务写入、显示任务读取，所以代码使用很短的临界区复制地址，复制完成后再格式化字符串。临界区里不做网络请求、显示传输或日志输出。

这里连通位表示已获取 IP，不保证外部服务器一定可达。即使 Wi-Fi 正常，DNS、网关或远端服务仍可能失败，下一段会分别处理。

### 11.7 `src/main.c`

<!-- CODE: examples/05_wifi_http/src/main.c -->

```c
#include <stdbool.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_http_client.h"
#include "esp_err.h"
#include "esp_log.h"
#include "wifi.h"

static const char *TAG = "http_demo";

void app_main(void)
{
    wifi_start();
    while (true) {
        if (!wifi_wait_connected(10000)) {
            ESP_LOGW(TAG, "Still waiting for Wi-Fi...");
            continue;
        }

        esp_http_client_config_t config = {
            .url = "http://example.com/",
            .method = HTTP_METHOD_GET,
            .timeout_ms = 5000,
        };
        esp_http_client_handle_t client = esp_http_client_init(&config);
        if (client == NULL) {
            ESP_LOGE(TAG, "Cannot create HTTP client");
            vTaskDelay(pdMS_TO_TICKS(5000));
            continue;
        }

        esp_err_t err = esp_http_client_perform(client);
        if (err == ESP_OK) {
            ESP_LOGI(TAG, "HTTP status=%d, content_length=%lld",
                     esp_http_client_get_status_code(client),
                     (long long)esp_http_client_get_content_length(client));
        } else {
            ESP_LOGW(TAG, "HTTP failed: %s", esp_err_to_name(err));
        }
        ESP_ERROR_CHECK(esp_http_client_cleanup(client));
        vTaskDelay(pdMS_TO_TICKS(15000));
    }
}
```

`esp_http_client_init()` 根据配置创建客户端，`esp_http_client_perform()` 执行请求，`get_status_code()` 读取服务器返回的 HTTP 状态。每轮结束都调用 `cleanup()` 释放资源。

这段 HTTP 请求是同步操作：调用期间当前任务等待网络结果；其他可运行的任务仍由调度器管理。超时设置为 5000 ms。

`ESP_OK` 表示请求流程在传输层面成功，不代表 HTTP 状态一定是 200；例如服务器返回 404 仍可能是一次成功完成的 HTTP 传输。`content_length` 可能为 `-1`，表示服务端未给出确定长度，不必将其直接判为失败。[HTTP 客户端说明](https://docs.espressif.com/projects/esp-idf/en/v5.5/esp32/api-reference/protocols/esp_http_client.html)

此示例用 HTTP 练习请求流程，不涉及 TLS 证书和系统时间。后续改成 HTTPS 时，应学习证书验证，不能只改 URL 后忽略校验失败。

### 11.8 构建、仿真与验收

构建后启动仿真，保持网络可用，观察：

```text
I (...) wifi: Got IP: ...
I (...) http_demo: HTTP status=200, content_length=...
```

IP 地址和响应长度随运行环境变化。`example.com` 的响应也受外部网络影响；如果已拿到 IP 但请求失败，先根据日志区分 DNS、超时或服务器状态，不能把它全部归为 Wi-Fi 接线错误。

- [ ] 可以获得 IP。
- [ ] 应用在联网之后才请求 HTTP。
- [ ] 有 HTTP 状态日志；外部失败时有错误日志，程序继续运行。
- [ ] 能解释 Wi-Fi 连通与 HTTP 成功之间的区别。

验证重连逻辑可以在一份练习副本里暂时改错 SSID，观察断线/等待日志，再恢复；或者后续添加主动断开、重新连接的控制按钮。不要把“改源码重新启动后恢复”当成运行中重连已经通过的证据。

<a id="oled"></a>

## 12. 实验六：OLED 综合仪表盘

目标：显示标题、Wi-Fi 状态、IP 地址、按钮计数和 LED 状态。按钮仍通过队列传递事件，Wi-Fi 异步联网；网络未连通时屏幕和按钮仍能工作。

使用 `examples/06_oled_dashboard`。公共配置不变，复用实验五的完整 `wifi.c`、`wifi.h`；新增 `oled.c`、`oled.h`，替换 `main.c`、组件 CMake 和电路。

本文实现一个只显示大写英文字母、数字和少量符号的小型 SSD1306 驱动，便于看清 I²C 传输和显示缓冲区。中文指南不意味着屏幕内置中文字库。更丰富的界面可以在完成这个实验后学习 `esp_lcd` 与 LVGL。

### 12.1 接线与 I²C

| OLED 端点 | ESP32 接点 |
|---|---|
| VCC | 3V3 |
| GND | GND |
| SDA | GPIO21 |
| SCL | GPIO22 |

SDA 传数据，SCL 提供时钟。同一总线上可以连接多个地址不同的设备。本文 OLED 使用 7 位地址 `0x3C`，不是移位后的 `0x78`。[Wokwi SSD1306 器件说明](https://docs.wokwi.com/parts/board-ssd1306)

电路中为 SDA、SCL 各加一个 4.7 kΩ 电阻拉到 3V3。I²C 的总线信号需要上拉；驱动中也启用了内部上拉，但它们较弱，实物上通常仍需合适的外部上拉。迁移到实物时，还要核对 OLED 模块的供电与上拉电压。[ESP-IDF I²C 主机驱动说明](https://docs.espressif.com/projects/esp-idf/en/v5.5/esp32/api-reference/peripherals/i2c.html)

### 12.2 最终结构

```text
06_oled_dashboard/
├── ...公共配置
├── diagram.json
└── src/
    ├── CMakeLists.txt
    ├── main.c
    ├── wifi.h
    ├── wifi.c
    ├── oled.h
    └── oled.c
```

### 12.3 `src/CMakeLists.txt`

<!-- CODE: examples/06_oled_dashboard/src/CMakeLists.txt -->

```cmake
idf_component_register(SRCS "main.c" "wifi.c" "oled.c" INCLUDE_DIRS "."
    REQUIRES esp_driver_gpio esp_driver_i2c freertos log
             nvs_flash esp_netif esp_event esp_wifi)
```

此项目不发 HTTP 请求，所以没有 `esp_http_client` 依赖；新增 `esp_driver_i2c`。

### 12.4 完整 `diagram.json`

<!-- CODE: examples/06_oled_dashboard/diagram.json -->

```json
{
  "version": 1,
  "author": "ESP32 learning guide",
  "editor": "wokwi",
  "parts": [
    {
      "type": "board-esp32-devkit-c-v4",
      "id": "esp",
      "top": 0,
      "left": 0,
      "attrs": {}
    },
    {
      "type": "wokwi-led",
      "id": "led",
      "top": -30,
      "left": 230,
      "attrs": {
        "color": "red"
      }
    },
    {
      "type": "wokwi-resistor",
      "id": "r1",
      "top": 70,
      "left": 220,
      "attrs": {
        "value": "220"
      }
    },
    {
      "type": "wokwi-pushbutton",
      "id": "btn",
      "top": 170,
      "left": 230,
      "attrs": {
        "color": "blue",
        "label": "TOGGLE",
        "key": "q"
      }
    },
    {
      "type": "board-ssd1306",
      "id": "oled",
      "top": -20,
      "left": 350,
      "attrs": {
        "i2cAddress": "0x3c"
      }
    },
    {
      "type": "wokwi-resistor",
      "id": "rsda",
      "top": 80,
      "left": 350,
      "attrs": {
        "value": "4700"
      }
    },
    {
      "type": "wokwi-resistor",
      "id": "rscl",
      "top": 110,
      "left": 350,
      "attrs": {
        "value": "4700"
      }
    }
  ],
  "connections": [
    [
      "esp:18",
      "r1:1",
      "green",
      []
    ],
    [
      "r1:2",
      "led:A",
      "green",
      []
    ],
    [
      "led:C",
      "esp:GND.1",
      "black",
      []
    ],
    [
      "esp:TX",
      "$serialMonitor:RX",
      "",
      []
    ],
    [
      "esp:RX",
      "$serialMonitor:TX",
      "",
      []
    ],
    [
      "esp:19",
      "btn:1.l",
      "blue",
      []
    ],
    [
      "btn:2.l",
      "esp:GND.1",
      "black",
      []
    ],
    [
      "oled:SDA",
      "esp:21",
      "green",
      []
    ],
    [
      "oled:SCL",
      "esp:22",
      "blue",
      []
    ],
    [
      "oled:VCC",
      "esp:3V3",
      "red",
      []
    ],
    [
      "oled:GND",
      "esp:GND.1",
      "black",
      []
    ],
    [
      "rsda:1",
      "esp:3V3",
      "red",
      []
    ],
    [
      "rsda:2",
      "esp:21",
      "green",
      []
    ],
    [
      "rscl:1",
      "esp:3V3",
      "red",
      []
    ],
    [
      "rscl:2",
      "esp:22",
      "blue",
      []
    ]
  ]
}
```

按钮和 LED 的引脚沿用前面实验。OLED 使用 GPIO21/22，不与按钮 GPIO19 或 LED GPIO18 冲突。

### 12.5 `src/oled.h`

<!-- CODE: examples/06_oled_dashboard/src/oled.h -->

```c
#pragma once

void oled_init(void);
void oled_clear(void);
void oled_text(unsigned page, unsigned x, const char *text);
void oled_render(void);
```

四个函数分别完成显示初始化、清空内存中的画面、写文字到内存、把画面真正发送到屏幕。

### 12.6 `src/oled.c`

<!-- CODE: examples/06_oled_dashboard/src/oled.c -->

```c
#include <stdint.h>
#include <string.h>
#include "driver/i2c_master.h"
#include "esp_err.h"
#include "oled.h"

#define OLED_WIDTH 128
#define OLED_PAGES 8
static i2c_master_dev_handle_t oled_device;
static uint8_t frame[OLED_WIDTH * OLED_PAGES];

// Each column is one byte; bit 0 is the uppermost pixel of a page.
static const uint8_t digits[10][5] = {
    {0x3E,0x51,0x49,0x45,0x3E}, {0x00,0x42,0x7F,0x40,0x00},
    {0x42,0x61,0x51,0x49,0x46}, {0x21,0x41,0x45,0x4B,0x31},
    {0x18,0x14,0x12,0x7F,0x10}, {0x27,0x45,0x45,0x45,0x39},
    {0x3C,0x4A,0x49,0x49,0x30}, {0x01,0x71,0x09,0x05,0x03},
    {0x36,0x49,0x49,0x49,0x36}, {0x06,0x49,0x49,0x29,0x1E},
};
static const uint8_t letters[26][5] = {
    {0x7E,0x11,0x11,0x11,0x7E}, {0x7F,0x49,0x49,0x49,0x36},
    {0x3E,0x41,0x41,0x41,0x22}, {0x7F,0x41,0x41,0x22,0x1C},
    {0x7F,0x49,0x49,0x49,0x41}, {0x7F,0x09,0x09,0x09,0x01},
    {0x3E,0x41,0x49,0x49,0x7A}, {0x7F,0x08,0x08,0x08,0x7F},
    {0x00,0x41,0x7F,0x41,0x00}, {0x20,0x40,0x41,0x3F,0x01},
    {0x7F,0x08,0x14,0x22,0x41}, {0x7F,0x40,0x40,0x40,0x40},
    {0x7F,0x02,0x0C,0x02,0x7F}, {0x7F,0x04,0x08,0x10,0x7F},
    {0x3E,0x41,0x41,0x41,0x3E}, {0x7F,0x09,0x09,0x09,0x06},
    {0x3E,0x41,0x51,0x21,0x5E}, {0x7F,0x09,0x19,0x29,0x46},
    {0x46,0x49,0x49,0x49,0x31}, {0x01,0x01,0x7F,0x01,0x01},
    {0x3F,0x40,0x40,0x40,0x3F}, {0x1F,0x20,0x40,0x20,0x1F},
    {0x3F,0x40,0x38,0x40,0x3F}, {0x63,0x14,0x08,0x14,0x63},
    {0x07,0x08,0x70,0x08,0x07}, {0x61,0x51,0x49,0x45,0x43},
};

static void oled_commands(const uint8_t *commands, size_t length)
{
    uint8_t packet[32];
    ESP_ERROR_CHECK(length <= sizeof(packet) - 1 ? ESP_OK : ESP_ERR_INVALID_SIZE);
    packet[0] = 0x00;
    memcpy(packet + 1, commands, length);
    ESP_ERROR_CHECK(i2c_master_transmit(oled_device, packet, length + 1, 1000));
}

void oled_init(void)
{
    i2c_master_bus_handle_t bus;
    i2c_master_bus_config_t bus_config = {
        .i2c_port = I2C_NUM_0,
        .sda_io_num = 21,
        .scl_io_num = 22,
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .glitch_ignore_cnt = 7,
        .flags.enable_internal_pullup = true,
    };
    ESP_ERROR_CHECK(i2c_new_master_bus(&bus_config, &bus));
    i2c_device_config_t device_config = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = 0x3C,
        .scl_speed_hz = 100000,
    };
    ESP_ERROR_CHECK(i2c_master_bus_add_device(bus, &device_config, &oled_device));
    const uint8_t init_commands[] = {
        0xAE, 0xD5,0x80, 0xA8,0x3F, 0xD3,0x00, 0x40,
        0x8D,0x14, 0x20,0x00, 0xA1, 0xC8, 0xDA,0x12,
        0x81,0x7F, 0xD9,0xF1, 0xDB,0x20, 0xA4, 0xA6, 0xAF,
    };
    oled_commands(init_commands, sizeof(init_commands));
    oled_clear();
    oled_render();
}

void oled_clear(void)
{
    memset(frame, 0, sizeof(frame));
}

void oled_text(unsigned page, unsigned x, const char *text)
{
    if (page >= OLED_PAGES) {
        return;
    }
    while (*text != '\0' && x + 5 < OLED_WIDTH) {
        char c = *text++;
        uint8_t glyph[5] = {0};
        if (c >= '0' && c <= '9') {
            memcpy(glyph, digits[c - '0'], 5);
        } else if (c >= 'A' && c <= 'Z') {
            memcpy(glyph, letters[c - 'A'], 5);
        } else if (c == '.') {
            glyph[2] = 0x60;
        } else if (c == ':') {
            glyph[2] = 0x36;
        } else if (c == '-') {
            memset(glyph, 0x08, 5);
        }
        memcpy(frame + page * OLED_WIDTH + x, glyph, 5);
        frame[page * OLED_WIDTH + x + 5] = 0;
        x += 6;
    }
}

void oled_render(void)
{
    const uint8_t range[] = {0x21,0,127, 0x22,0,7};
    oled_commands(range, sizeof(range));
    uint8_t packet[OLED_WIDTH + 1];
    packet[0] = 0x40;
    for (unsigned page = 0; page < OLED_PAGES; page++) {
        memcpy(packet + 1, frame + page * OLED_WIDTH, OLED_WIDTH);
        ESP_ERROR_CHECK(i2c_master_transmit(oled_device, packet, sizeof(packet), 1000));
    }
}
```

### 12.7 把显示过程分成四步理解

**第一步，建立总线和设备。** `i2c_new_master_bus()` 配置 GPIO21/22 和总线；`i2c_master_bus_add_device()` 把地址 `0x3C` 的 OLED 注册进来，通信频率设为 100 kHz。本文使用 ESP-IDF 5.5 的新 I²C 主机 API；不要在同一个工程中混用旧 `driver/i2c.h` 的总线安装方式。

**第二步，初始化 SSD1306。** `init_commands` 配置屏幕高度、地址模式、扫描方向、供电相关设置，并打开显示。初学时可先视为该显示控制器的初始化序列；它不是普通文本。`0xAE/0xAF` 分别关闭/开启显示，`0x20,0x00` 选择水平寻址。具体命令依据 [SSD1306 控制器数据手册](https://cdn-shop.adafruit.com/datasheets/SSD1306.pdf)。

初始化序列各组的职责如下，第一字节通常是命令，后续字节是参数：

| 字节组 | 本文用途 |
|---|---|
| `AE` | 初始化期间关闭显示 |
| `D5 80` | 设置显示时钟与分频 |
| `A8 3F` | 配置 64 行的复用扫描 |
| `D3 00`、`40` | 设置显示偏移和起始行 |
| `8D 14` | 启用控制器的电荷泵 |
| `20 00` | 选择水平寻址 |
| `A1`、`C8` | 设置列映射和行扫描方向 |
| `DA 12` | 配置适用于此 128×64 面板的 COM 引脚布局 |
| `81 7F` | 设置对比度参数 |
| `D9 F1` | 设置预充电周期 |
| `DB 20` | 设置 VCOMH 参数 |
| `A4`、`A6` | 使用显存内容，正常显示而非反色 |
| `AF` | 打开显示 |

这些十六进制数由控制器协议定义，不是任意的“魔法数”。更换其他控制器或屏幕高度时，初始化参数也要跟着改变。

**第三步，在 RAM 中组织画面。** 128×64 单色屏一共 8192 个像素，每个像素一位，因此一帧为 1024 字节。这里按页布局，一页高 8 像素、宽 128 像素，一共有 8 页。

```text
page 0：y =  0～ 7，128 字节
page 1：y =  8～15，128 字节
...
page 7：y = 56～63，128 字节
```

`frame[page * 128 + x]` 是这一页第 x 列的 8 个像素。一个 5×7 字符占五列，再加一列间隔，每个字符总共占六列。字模数组里的一字节是一列像素，最低位在上方。

`oled_clear()` 只清空这个 RAM 缓冲区，`oled_text()` 只改缓冲区，还没有与屏幕通信。未知字符会显示为空白，超出行宽的文字会被截断。

**第四步，刷新。** `oled_render()` 设置列和页范围，将每页 128 字节发到屏幕。I²C 载荷第一个字节为 `0x00` 时发送控制器命令，为 `0x40` 时发送图像数据。字体和标题是经这些数据画出来的，而不是直接把字符串当成 I²C 命令。

本项目只有仪表盘任务操作 OLED，避免不同任务同时修改同一帧缓冲区。实际刷新周期还包括 I²C 传输和调度时间，所以“延时 100 ms”不等于严格每秒十帧。

### 12.8 完整 `src/main.c`

<!-- CODE: examples/06_oled_dashboard/src/main.c -->

```c
#include <stdio.h>
#include <stdbool.h>
#include <stdint.h>
#include <inttypes.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "driver/gpio.h"
#include "esp_err.h"
#include "esp_log.h"
#include "wifi.h"
#include "oled.h"

#define LED_GPIO GPIO_NUM_18
#define BUTTON_GPIO GPIO_NUM_19
static const char *TAG = "dashboard";
static QueueHandle_t button_queue;

static void button_task(void *arg)
{
    (void)arg;
    int last_read = gpio_get_level(BUTTON_GPIO);
    int stable_level = last_read;
    TickType_t last_change = xTaskGetTickCount();
    while (true) {
        int current = gpio_get_level(BUTTON_GPIO);
        TickType_t now = xTaskGetTickCount();
        if (current != last_read) {
            last_read = current;
            last_change = now;
        }
        if (current != stable_level &&
            (TickType_t)(now - last_change) >= pdMS_TO_TICKS(30)) {
            stable_level = current;
            if (stable_level == 0) {
                uint8_t event = 1;
                if (xQueueSend(button_queue, &event, 0) != pdTRUE) {
                    ESP_LOGW(TAG, "Queue full: button event dropped");
                }
            }
        }
        vTaskDelay(pdMS_TO_TICKS(10));
    }
}

static void dashboard_task(void *arg)
{
    (void)arg;
    bool led_on = false;
    uint32_t press_count = 0;
    while (true) {
        uint8_t event;
        while (xQueueReceive(button_queue, &event, 0) == pdTRUE) {
            if (event == 1) {
                led_on = !led_on;
                press_count++;
                ESP_ERROR_CHECK(gpio_set_level(LED_GPIO, led_on));
                ESP_LOGI(TAG, "press=%" PRIu32 ", LED=%s",
                         press_count, led_on ? "ON" : "OFF");
            }
        }
        char count_text[24];
        char ip_text[16];
        snprintf(count_text, sizeof(count_text), "COUNT %" PRIu32, press_count);
        wifi_get_ip(ip_text, sizeof(ip_text));
        oled_clear();
        oled_text(0, 0, "ESP-IDF DASHBOARD");
        oled_text(2, 0, wifi_is_connected() ? "WIFI UP" : "WIFI DOWN");
        oled_text(3, 0, ip_text);
        oled_text(5, 0, count_text);
        oled_text(6, 0, led_on ? "LED ON" : "LED OFF");
        oled_render();
        vTaskDelay(pdMS_TO_TICKS(100));
    }
}

void app_main(void)
{
    gpio_config_t led_config = {
        .pin_bit_mask = 1ULL << LED_GPIO,
        .mode = GPIO_MODE_OUTPUT,
        .intr_type = GPIO_INTR_DISABLE,
    };
    gpio_config_t button_config = {
        .pin_bit_mask = 1ULL << BUTTON_GPIO,
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    ESP_ERROR_CHECK(gpio_config(&led_config));
    ESP_ERROR_CHECK(gpio_config(&button_config));
    ESP_ERROR_CHECK(gpio_set_level(LED_GPIO, 0));
    oled_init();
    wifi_start();

    button_queue = xQueueCreate(8, sizeof(uint8_t));
    ESP_ERROR_CHECK(button_queue != NULL ? ESP_OK : ESP_ERR_NO_MEM);
    BaseType_t ret = xTaskCreate(button_task, "button", 3072, NULL, 5, NULL);
    ESP_ERROR_CHECK(ret == pdPASS ? ESP_OK : ESP_ERR_NO_MEM);
    ret = xTaskCreate(dashboard_task, "dashboard", 4096, NULL, 5, NULL);
    ESP_ERROR_CHECK(ret == pdPASS ? ESP_OK : ESP_ERR_NO_MEM);
}
```

### 12.9 理解综合程序

`app_main()` 先配置 GPIO 和 OLED，启动异步 Wi-Fi，再创建按钮队列与两个任务。它不等待 Wi-Fi 成功才创建显示任务，因此网络暂时失败时仍能显示 `WIFI DOWN` 并响应按钮。

按钮任务仍然每 10 ms 采样并进行 30 ms 消抖；确认按下后，向队列发送一个值为 1 的事件。

仪表盘任务先取出队列中已到达的事件并切换 LED、计数，再获取 IP 快照，清空缓冲区并绘制当前状态，最后刷新屏幕并延时。此阶段将实验四的 LED 消费者任务扩展为仪表盘任务：LED、计数和显示状态都由同一个任务维护。

`snprintf()` 按缓冲区大小写入格式化文字，比没有长度参数的写法更容易控制边界。IPv4 最长文本是 15 个字符，加末尾零字符需要 16 字节，所以 `ip_text[16]` 足够。

画面位置中的 `page = 2` 表示 y 坐标从 16 开始，不是第二个像素；`x = 0` 表示从最左列开始。

### 12.10 完成最终仿真

1. VS Code 打开 `06_oled_dashboard`。
2. 保存文件，运行 `pio run -e esp32dev`。
3. 确认 `SUCCESS`，按 F1 运行 `Wokwi: Start Simulator`。
4. 屏幕应出现标题和 `WIFI DOWN` 或很快变成 `WIFI UP`。
5. 联网后出现 IP 文本。
6. 点击按钮：`COUNT` 增加，`LED ON/OFF` 切换，红色 LED 同步变化。
7. 长按按钮：计数不会不断增加；松开后再次按下，才加一。

预期画面示意如下，IP 仅为格式示例：

```text
ESP-IDF DASHBOARD

WIFI UP
10.10.0.2

COUNT 3
LED ON
```

停止并重启仿真后，计数从 0 开始。计数保存在 RAM 中，没有存入 NVS；这与本实验的设计一致。

### 12.11 验收清单

- [ ] OLED 有清晰可读的标题与状态文字。
- [ ] 按钮计数、LED 实物效果和屏幕状态一致。
- [ ] 联网成功时显示 UP 和 IP，未联网时仍能使用按钮。
- [ ] 能指出 Wi-Fi 模块、显示模块和业务模块分别在哪里。
- [ ] 能解释队列解决的通信问题、临界区保护的数据以及屏幕刷新过程。

<a id="interrupt"></a>

## 13. 实验七：GPIO 外部中断（手写 ISR）

目标：不再使用每 10 ms 定时轮询读取按钮，而是启用 GPIO19 的硬件下降沿中断，手写中断服务程序（ISR）把中断事件投递到队列，由下半部任务完成消抖、LED 切换与日志输出。

配套工程为 [examples/08_gpio_interrupt](examples/08_gpio_interrupt/)（注：`examples/07_oled_dashboard_cpp` 为实验六的 C++ 重构参考工程）。公共配置和 `src/CMakeLists.txt` 与实验一相同，电路接线与实验二、实验四完全一致（LED 接 GPIO18，按钮接 GPIO19 和 GND），便于直接对比**轮询**与**硬件中断**两种驱动方式的差异。

### 13.1 轮询 vs 中断：上下半部架构

在实验二和实验四中，按钮检测代码每 10 ms 醒来一次调用 `gpio_get_level()`，即使没人按键也会持续唤醒 CPU。改用硬件外部中断后，平时处理任务完全阻塞休眠；只有按键真正产生电平下降沿时，硬件才打断当前执行流进入我们手写的 ISR。

为了保证中断响应迅速且不触发系统崩溃，嵌入式系统普遍把中断拆成**上半部（ISR）**和**下半部（任务）**：

```text
按下按钮（GPIO19 下降沿：1 → 0）
        │ 硬件立即触发中断
        ▼
button_isr_handler（上半部 ISR，位于 IRAM）
  • 递增原始中断序号、记录当前 tick
  • xQueueSendFromISR() 投递事件到队列
  • 若唤醒更高优先级任务，调用 portYIELD_FROM_ISR()
        │
        ▼
irq_queue（容量 16，解耦中断上下文与任务上下文）
        │ xQueueReceive(..., portMAX_DELAY)
        ▼
button_irq_task（下半部普通 FreeRTOS 任务）
  • 延时 30 ms 等待机械抖动结束
  • 排空抖动期间进入队列的多余边沿事件
  • 再读 gpio_get_level() 核对引脚是否仍为低电平 0
  • 确认有效按下 → 切换 LED、计数、输出日志
```

### 13.2 完整 `diagram.json`

电路与实验二相同，仅将按钮文字标为 `IRQ`，依然支持鼠标点击或按键盘 `Q` 键触发：

<!-- CODE: examples/08_gpio_interrupt/diagram.json -->

```json
{
  "version": 1,
  "author": "ESP32 learning guide",
  "editor": "wokwi",
  "parts": [
    {
      "type": "board-esp32-devkit-c-v4",
      "id": "esp",
      "top": 0,
      "left": 0,
      "attrs": {}
    },
    {
      "type": "wokwi-led",
      "id": "led",
      "top": -30,
      "left": 230,
      "attrs": {
        "color": "red"
      }
    },
    {
      "type": "wokwi-resistor",
      "id": "r1",
      "top": 70,
      "left": 220,
      "attrs": {
        "value": "220"
      }
    },
    {
      "type": "wokwi-pushbutton",
      "id": "btn",
      "top": 170,
      "left": 230,
      "attrs": {
        "color": "blue",
        "label": "IRQ",
        "key": "q"
      }
    }
  ],
  "connections": [
    [
      "esp:18",
      "r1:1",
      "green",
      []
    ],
    [
      "r1:2",
      "led:A",
      "green",
      []
    ],
    [
      "led:C",
      "esp:GND.1",
      "black",
      []
    ],
    [
      "esp:TX",
      "$serialMonitor:RX",
      "",
      []
    ],
    [
      "esp:RX",
      "$serialMonitor:TX",
      "",
      []
    ],
    [
      "esp:19",
      "btn:1.l",
      "blue",
      []
    ],
    [
      "btn:2.l",
      "esp:GND.1",
      "black",
      []
    ]
  ]
}
```

### 13.3 完整 `src/main.c`

<!-- CODE: examples/08_gpio_interrupt/src/main.c -->

```c
#include <stdbool.h>
#include <stdint.h>
#include <inttypes.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "driver/gpio.h"
#include "esp_attr.h"
#include "esp_err.h"
#include "esp_log.h"

#define LED_GPIO GPIO_NUM_18
#define BUTTON_GPIO GPIO_NUM_19
#define DEBOUNCE_MS 30
#define ESP_INTR_FLAG_DEFAULT 0

static const char *TAG = "gpio_irq";
static QueueHandle_t irq_queue;

typedef struct {
    gpio_num_t gpio_num;
    uint32_t raw_irq_seq;
    TickType_t irq_tick;
} button_irq_event_t;

/*
 * GPIO 下降沿中断服务程序（ISR，中断上半部）
 * 注意：ISR 必须尽量短小，绝不能调用 ESP_LOGI、vTaskDelay 或普通 xQueueSend。
 */
static void IRAM_ATTR button_isr_handler(void *arg)
{
    static uint32_t raw_irq_seq = 0;
    raw_irq_seq++;

    button_irq_event_t event = {
        .gpio_num = (gpio_num_t)(uintptr_t)arg,
        .raw_irq_seq = raw_irq_seq,
        .irq_tick = xTaskGetTickCountFromISR(),
    };

    BaseType_t high_task_wakeup = pdFALSE;
    (void)xQueueSendFromISR(irq_queue, &event, &high_task_wakeup);
    if (high_task_wakeup == pdTRUE) {
        portYIELD_FROM_ISR();
    }
}

/*
 * 中断下半部处理任务：平时阻塞等待队列，不占用 CPU 轮询。
 * 收到边沿中断后等待抖动结束、排空抖动期间的额外边沿，再核对引脚电平。
 */
static void button_irq_task(void *arg)
{
    (void)arg;
    bool led_on = false;
    uint32_t press_count = 0;
    button_irq_event_t event;

    while (true) {
        if (xQueueReceive(irq_queue, &event, portMAX_DELAY) != pdTRUE) {
            continue;
        }

        vTaskDelay(pdMS_TO_TICKS(DEBOUNCE_MS));

        uint32_t latest_seq = event.raw_irq_seq;
        uint32_t extra_edges = 0;
        button_irq_event_t dropped;
        while (xQueueReceive(irq_queue, &dropped, 0) == pdTRUE) {
            latest_seq = dropped.raw_irq_seq;
            extra_edges++;
        }

        if (gpio_get_level(event.gpio_num) == 0) {
            led_on = !led_on;
            press_count++;
            ESP_ERROR_CHECK(gpio_set_level(LED_GPIO, led_on));
            ESP_LOGI(TAG,
                     "press=%" PRIu32 ", LED=%s (gpio=%d, tick=%" PRIu32
                     ", raw_irq=%" PRIu32 ", bounce_filtered=%" PRIu32 ")",
                     press_count, led_on ? "ON" : "OFF",
                     (int)event.gpio_num, (uint32_t)event.irq_tick,
                     latest_seq, extra_edges);
        } else {
            ESP_LOGI(TAG,
                     "Ignored glitch/release bounce (gpio=%d, raw_irq=%" PRIu32
                     ", extra_edges=%" PRIu32 ")",
                     (int)event.gpio_num, latest_seq, extra_edges);
        }
    }
}

void app_main(void)
{
    gpio_config_t led_config = {
        .pin_bit_mask = 1ULL << LED_GPIO,
        .mode = GPIO_MODE_OUTPUT,
        .intr_type = GPIO_INTR_DISABLE,
    };
    gpio_config_t button_config = {
        .pin_bit_mask = 1ULL << BUTTON_GPIO,
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
        .intr_type = GPIO_INTR_NEGEDGE,
    };
    ESP_ERROR_CHECK(gpio_config(&led_config));
    ESP_ERROR_CHECK(gpio_config(&button_config));
    ESP_ERROR_CHECK(gpio_set_level(LED_GPIO, 0));

    /* 先创建队列与处理任务，再安装中断服务，防止首个中断到达时队列尚未就绪 */
    irq_queue = xQueueCreate(16, sizeof(button_irq_event_t));
    ESP_ERROR_CHECK(irq_queue != NULL ? ESP_OK : ESP_ERR_NO_MEM);

    BaseType_t ret = xTaskCreate(button_irq_task, "button_irq", 3072, NULL, 5, NULL);
    ESP_ERROR_CHECK(ret == pdPASS ? ESP_OK : ESP_ERR_NO_MEM);

    ESP_ERROR_CHECK(gpio_install_isr_service(ESP_INTR_FLAG_DEFAULT));
    ESP_ERROR_CHECK(gpio_isr_handler_add(
        BUTTON_GPIO, button_isr_handler, (void *)(uintptr_t)BUTTON_GPIO));

    ESP_LOGI(TAG, "GPIO interrupt ready on GPIO %d (falling edge)", BUTTON_GPIO);
}
```

### 13.4 理解手写中断的四个核心要点

**1. 配置边沿触发并绑定 ISR**

此前实验的按钮配置都是 `.intr_type = GPIO_INTR_DISABLE`。这里改成 `GPIO_INTR_NEGEDGE`（下降沿触发），因为按钮启用内部上拉、按下接 GND，按下瞬间正好产生高电平到低电平的跳变。常见触发类型如下：

| 触发枚举 | 含义 | 常见用途 |
|---|---|---|
| `GPIO_INTR_NEGEDGE` | 下降沿（1 → 0） | 低电平有效按键按下 |
| `GPIO_INTR_POSEDGE` | 上升沿（0 → 1） | 高电平有效信号、按键松开 |
| `GPIO_INTR_ANYEDGE` | 双边沿（任意跳变） | 同时捕获按下和释放、编码器脉冲 |
| `GPIO_INTR_LOW_LEVEL` / `HIGH_LEVEL` | 电平触发 | 持续低/高电平期间反复触发（需及时屏蔽或清除外部信号源） |

`gpio_install_isr_service(ESP_INTR_FLAG_DEFAULT)` 安装 ESP-IDF 的按引脚分发服务（整个程序只需安装一次）；随后 `gpio_isr_handler_add()` 把我们手写的 `button_isr_handler` 绑定到 `GPIO_NUM_19`，并通过 `(void *)(uintptr_t)BUTTON_GPIO` 把引脚号作为回调参数传入，以后新增第二个按键时可以复用同一个 ISR 函数。[ESP-IDF 5.5 GPIO 中断说明](https://docs.espressif.com/projects/esp-idf/en/v5.5/esp32/api-reference/peripherals/gpio.html)

**2. 初始化顺序不能颠倒**

`app_main()` 中必须**先创建 `irq_queue` 和 `button_irq_task`，再安装中断服务并注册回调**。如果先开中断再建队列，只要在建队列前引脚上出现抖动或噪声，ISR 里调用 `xQueueSendFromISR(irq_queue, ...)` 就会访问空句柄，直接触发 `Guru Meditation Error` 崩溃。

**3. `IRAM_ATTR` 与 ISR 禁区**

中断上下文不是普通任务，编写手写 ISR 必须遵守严格限制：

- **`IRAM_ATTR`**：来自 `esp_attr.h`，告诉链接器把函数放进内部 RAM（IRAM），而不是外部 Flash。写 NVS/Flash 时 Flash Cache 会短暂关闭，位于 IRAM 的中断函数可避免取指崩溃；即使这里使用默认中断标志 `0`，为 ISR 标注 `IRAM_ATTR` 也是 ESP-IDF 官方示例的通用规范。
- **绝不能阻塞或打印日志**：不要在 ISR 中调用 `ESP_LOGI()`、`printf()`、`vTaskDelay()`、`malloc()` 或普通 `xQueueSend()`。串口输出耗时且内部加锁，极易触发中断看门狗（Interrupt WDT）或断言崩溃。
- **只能调用 `FromISR` 族 API**：本例使用 `xTaskGetTickCountFromISR()` 和 `xQueueSendFromISR()`。当 `xQueueSendFromISR()` 把 `high_task_wakeup` 设为 `pdTRUE` 时，说明刚唤醒的 `button_irq_task` 优先级高于被打断的代码，此时调用 `portYIELD_FROM_ISR()` 即可在退出中断瞬间立刻切换任务，获得最低延迟。[ESP-IDF FreeRTOS 中断安全 API](https://docs.espressif.com/projects/esp-idf/en/v5.5/esp32/api-reference/system/freertos_idf.html)

**4. 下半部消抖为何既能防按下抖动，又能防释放抖动**

机械按键不仅在**按下**时会抖动，在**长按后松开**的瞬间也会弹跳出 `1 → 0` 的虚假下降沿。如果只靠“判断两次中断时间差是否超过 30 ms”来消抖，长按 1 秒后松手就会误触发第二次计数。

本实验的下半部做法可以同时避免这两类误触发：

1. 收到首个下降沿事件后，任务延时 `30 ms` 等待触点稳定；
2. 用非阻塞 `xQueueReceive(..., 0)` 排空这 30 ms 内积压的额外抖动边沿，并统计 `bounce_filtered`；
3. 最后调用 `gpio_get_level()` 复核引脚当前电平：若仍为 `0`，说明确实处于按下状态，切换 LED 并计数；若已回到 `1`，则说明刚才只是短毛刺或松手时的释放弹跳，直接忽略并打印提示。

因此日志里的 `raw_irq`（累计硬件触发次数）通常会大于 `press`（有效按下次数），能直观看到机械抖动确实触发了多次硬件中断。

### 13.5 构建、仿真与验收

1. 用 VS Code 打开 `examples/08_gpio_interrupt`（或纯英文路径副本）。
2. 在 PlatformIO 终端运行 `pio run -e esp32dev`，确认出现 `SUCCESS`。
3. 按 `F1` 运行 `Wokwi: Start Simulator`，查看串口终端启动日志：

```text
I (...) gpio_irq: GPIO interrupt ready on GPIO 19 (falling edge)
I (...) gpio_irq: press=1, LED=ON (gpio=19, tick=..., raw_irq=..., bounce_filtered=...)
I (...) gpio_irq: Ignored glitch/release bounce (gpio=19, raw_irq=..., extra_edges=...)
```

4. 多次短按（按住至少 50 ms 后松开）与长按（按住 1 秒以上再松开），对照 LED 状态与日志中的 `press`、`raw_irq`、`bounce_filtered`。

验收清单：

- [ ] 不按按钮时无持续轮询代码，任务阻塞等待队列事件。
- [ ] 每次正常点击只增加一次 `press`，LED 同步翻转。
- [ ] 长按 1 秒后松开，不会在松手瞬间多算一次按下。
- [ ] 日志中能观察到 `raw_irq` 与 `press` 的差异，理解硬件抖动与下半部消抖的作用。
- [ ] 能说出至少三条 ISR 中不能调用的 API，以及为什么必须先建队列再注册中断。

进阶练习：
1. 在 `diagram.json` 中再接一个按钮到其他空闲 GPIO，复用同一个 `button_isr_handler`（靠 `arg` 区分是哪个引脚触发）。
2. 如果只需要“唤醒任务”而不传递结构体数据，尝试把队列替换为更轻量的 `vTaskNotifyGiveFromISR()` / `ulTaskNotifyTake()`。

<a id="workflow"></a>

## 14. 日常开发、配置和组件管理

### 14.1 固定的一轮开发

```text
修改 C 源码或配置 → 保存 → PlatformIO Build → 查看 SUCCESS
                 → Wokwi 启动/重启 → 操作器件 → 对照日志
```

修改电路后也应重启一次仿真，确认代码中的引脚和电路匹配。改引脚只改 JSON 或只改 C 代码都不够。

### 14.2 常用命令

以下命令在具体实验根目录中执行：

| 命令 | 用途 |
|---|---|
| `pio --version` | 查看 Core 版本 |
| `pio run -e esp32dev` | 构建指定环境 |
| `pio run -e esp32dev -t clean` | 清理该环境的构建产物 |
| `pio run -e esp32dev -t menuconfig` | 打开 ESP-IDF 配置菜单 |
| `pio run -e esp32dev -v` | 构建并输出更多细节，用于排错 |

清理会移除固件；清理后要重新构建才能启动仿真。更换框架版本、出现明显过期缓存时可以 clean；普通源码修改不必每次清理。

如果终端当前位于指南所在目录，也可明确指定本机的纯英文工程路径：

```powershell
pio run -d C:/Users/yueca/esp32-learning-guide/01_blink -e esp32dev
```

其他电脑将路径替换为自己的目录。这适用于命令行构建；Wokwi 的 UI 仿真仍建议单独打开具体项目。

### 14.3 `menuconfig`、defaults 与实际配置

`platformio.ini` 管构建工具和平台选择；`sdkconfig` 管 ESP-IDF 内部功能。它们职责不同。例如换目标板看前者，改 FreeRTOS tick 或日志级别看后者。

运行 menuconfig 后，可以检查 `Component config` 下的相关项目。保存退出后重新构建，设置才会进入新固件。改 defaults 时还要考虑已有环境配置的优先级，不能只看 defaults 文件就断言当前值已生效。

### 14.4 新增自己的组件

前面实验中把模块放在 `src`，适合小工程。规模变大后，可以建立：

```text
components/
└── my_sensor/
    ├── CMakeLists.txt
    ├── my_sensor.c
    └── include/
        └── my_sensor.h
```

组件里的 CMake 可以写：

```cmake
idf_component_register(
    SRCS "my_sensor.c"
    INCLUDE_DIRS "include"
    REQUIRES esp_driver_i2c
)
```

使用它的应用组件再声明 `REQUIRES my_sensor`。对于仅在 `.c` 实现中使用的依赖，也可以学习 `PRIV_REQUIRES`，进一步限制依赖传播。[ESP-IDF 构建系统](https://docs.espressif.com/projects/esp-idf/en/v5.5/esp32/api-guides/build-system.html)

Arduino Library Manager 里的库与 ESP-IDF 组件不能默认互换。看见教程使用 `Adafruit_...` 或 `Arduino.h` 时，先确认它的框架；不要把依赖名称直接塞进纯 ESP-IDF 工程并期望自动兼容。

### 14.5 从仿真迁移到实物

基本流程是在核对真实板型、供电、外设引脚与配置后，连接 USB，再使用 PlatformIO Upload 和 Monitor。代码中的 `Wokwi-GUEST` 需要换成实际 Wi-Fi 信息；不要把个人密码提交到公开仓库。

仿真适合学习业务逻辑和常见驱动接口，但不能证明实物电气特性、ADC 校准、无线性能和精确执行耗时。Wokwi 的支持范围也按芯片和外设不同而变化；蓝牙当前不在该 ESP32 仿真支持范围内。[Wokwi ESP32 功能表](https://docs.wokwi.com/guides/esp32#simulation-features)

<a id="troubleshooting"></a>

## 15. 常见问题排查

先区分失败发生在哪一层：插件安装、依赖下载、编译、固件加载，还是程序运行。不同层的问题不能通过反复修改 C 代码解决。

| 现象 | 优先检查与处理 |
|---|---|
| `pio` 找不到 | 使用 `PlatformIO: New Terminal`；检查 Core 初始化是否结束 |
| 依赖下载超时或镜像失败 | 查看具体失败 URL，确认网络；重试同一构建，不必改源码 |
| 选了 Arduino 框架 | 检查 `framework = espidf`；移除模板里的 Arduino 入口 |
| `multiple definition of app_main` | `src` 中是否留下多个入口文件；每个实验单独一个工程 |
| 找不到 `driver/...h` | 固定平台版本是否正确；组件 CMake 是否声明所用驱动依赖 |
| 编辑器红线但构建成功 | 等索引结束，运行命令面板里的 `PlatformIO: Rebuild C/C++ Project Index`；以实际编译为依据 |
| Wokwi 找不到固件 | 先构建；核对环境名、目录、`firmware` 与 `elf` 路径 |
| 找不到 `bootloader/bootloader.bin` | 是否误用构建生成的 Flash JSON；使用本文手写文件 |
| Wokwi 提示没有配置 | VS Code 是否打开了具体实验根目录；`wokwi.toml` 是否位于根目录 |
| JSON 解析失败 | 是否有尾随逗号、中文引号或注释；JSON 不允许这些写法 |
| LED 不亮但日志切换 | GPIO18、LED A/C、电阻和 GND 是否匹配 |
| 按钮一直触发或没有变化 | 是否接在接点 1 与 2；是否启用上拉；按下要持续超过消抖时间 |
| 开启 GPIO 中断后按键直接崩溃或看门狗重启 | 检查 ISR 是否标注 `IRAM_ATTR`；禁止在 ISR 内调用 `ESP_LOGI`、`vTaskDelay` 或非 `FromISR` API；确认已先创建队列再注册中断 |
| 按 Q 不工作 | 先让仿真电路获得焦点，或用鼠标测试 |
| ADC 数值不变 | 是否操作了电位器；SIG 是否接 GPIO34；ADC1 通道是否为 6 |
| PWM 数值变化但 LED 不变 | 是否调用 `ledc_update_duty()`，通道与 GPIO 是否对应 |
| Wi-Fi 一直等待 | SSID、空密码、开放认证是否与默认网络一致；查看 Wi-Fi 事件日志 |
| 已获取 IP，但 HTTP 失败 | 检查 DNS、网络网关、URL 和超时；分别记录传输错误和 HTTP 状态 |
| OLED 黑屏 | 供电、GND、SDA/SCL、`0x3C` 地址；初始化或 I²C 调用是否报错 |
| OLED 字符为空白 | 本文字库只支持大写、数字、点、冒号、横线和空格 |
| 改代码后现象没变 | 保存所有文件，重新构建，停止并重启仿真 |
| 改 defaults 后设置没变 | 实际生成配置可能覆盖默认值；用 menuconfig 核对 |
| Windows 路径相关构建错误，特别是 objdump 找不到已存在的库 | 把手写工程文件复制到短的纯英文路径，在新目录重新构建；本机已提供 `C:\Users\yueca\esp32-learning-guide` 副本 |

### 怎样阅读一条日志

```text
I (1234) button: press=1, LED=ON
```

`I` 是 INFO，`1234` 是日志时间，`button` 是 TAG，冒号后是业务内容。常见级别还有 E（错误）、W（警告）和 D（调试）。先从第一条实质错误向上找原因，后面一串失败可能只是连锁反应。

如果出现 `ESP_ERROR_CHECK failed`，定位它指出的文件和函数；如果出现 `Guru Meditation Error` 或看门狗重启，则进一步看任务阻塞、栈大小、非法指针和循环是否让出 CPU。不要遇到异常就只增加延时，先定位具体原因。

<a id="learning"></a>

## 16. 学习安排与下一步

一个可参考的节奏：

| 次数 | 内容 | 完成标准 |
|---|---|---|
| 第 1 次 | 插件、结构、公共配置、实验一 | 可解释文件用途，并成功运行 LED |
| 第 2 次 | 实验二 | 可解释低电平有效和消抖 |
| 第 3 次 | 实验三 | 可解释 ADC 与 PWM，能调光 |
| 第 4 次 | 实验四 | 可画出任务间的数据流 |
| 第 5 次 | 实验五 | 可解释事件、IP、HTTP 状态 |
| 第 6～7 次 | 实验六 | 可独立运行并修改综合仪表盘 |
| 第 8 次 | 实验七 | 可解释轮询与中断的差异、ISR 限制及上下半部消抖 |

每次在跑通原版后只改一个参数或一项行为，例如引脚、延时、队列事件或显示内容，预测现象再运行验证。把“能运行”逐步变成“能解释为什么运行”。

接下来可以做三种扩展：

1. **持久化按钮计数**：学习 NVS，重启后恢复计数；避免每次高速刷新都写 Flash。
2. **联网环境监测**：加入 Wokwi 支持的传感器，将采样、显示和 MQTT 上报分成任务。
3. **更丰富的屏幕界面**：学习 `esp_lcd` 和 LVGL，参考 [Wokwi 官方 OLED 示例](https://github.com/wokwi/esp-idf-oled-ssd1306)。该示例原本使用 `idf.py`，迁到 PlatformIO 时还要处理结构、依赖和路径。

<a id="references"></a>

## 17. 验证记录与官方资料

### 17.1 本文验证范围

<!-- VALIDATION -->

- 验证日期：2026-10-02（实验一～六）与 2026-12-25（新增实验七 `08_gpio_interrupt`）；系统为 Windows，PlatformIO Core 6.2.0，`espressif32 6.13.0`，ESP-IDF 5.5.3。
- 已通过：七个 C 实验工程的配置、源码引用、JSON 接线、文档代码块与手写源码一致性检查。
- 已通过：七个工程全部实际编译、链接和生成固件（零警告零错误）。
- 已核对：生成配置中的 1000 Hz tick、4 MB Flash，以及启动器、分区表、应用加载偏移与手写 Wokwi 描述一致。

| 工程 | 构建结果 | 应用镜像字节数 |
|---|---|---:|
| `01_blink` | SUCCESS | 168592 |
| `02_button` | SUCCESS | 168864 |
| `03_adc_pwm` | SUCCESS | 178576 |
| `04_tasks_queue` | SUCCESS | 169504 |
| `05_wifi_http` | SUCCESS | 873216 |
| `06_oled_dashboard` | SUCCESS | 772448 |
| `08_gpio_interrupt` | SUCCESS | 172064 |

构建副本位于 `C:\Users\yueca\esp32-learning-guide`，详细结果保存在 [构建记录](.guide-verification/build-results.json)。本会话未操作 Wokwi 的可视化仿真；编译通过不等于完成运行验收。激活 Wokwi 后，按各章步骤启动并完成验收清单，以确认本机的 LED、按钮、网络和显示现象。

<!-- END VALIDATION -->

文中的日志和 OLED 画面是预期结果示意，时间、地址和外部 HTTP 响应不要求逐字符一致。完成各章的验收操作，才算在你本机完成运行验证。

### 17.2 推荐查阅顺序

- [PlatformIO IDE for VS Code](https://docs.platformio.org/en/latest/integration/ide/vscode.html)：编辑器、安装和工具使用。
- [PlatformIO ESP-IDF 框架](https://docs.platformio.org/en/latest/frameworks/espidf.html)：项目结构与配置。
- [Wokwi for VS Code 入门](https://docs.wokwi.com/vscode/getting-started)：激活与启动。
- [Wokwi PlatformIO 接入](https://docs.wokwi.com/vscode/platformio)：固件和 Flash 描述配置。
- [ESP-IDF 5.5 中文编程指南](https://docs.espressif.com/projects/esp-idf/zh_CN/v5.5/esp32/index.html)：中文主参考。
- [乐鑫基础 Workshop](https://developer.espressif.com/workshops/esp-idf-basic/)：进一步学习网络、外设和组件。
- [PlatformIO 官方 Hello World](https://github.com/platformio/platform-espressif32/tree/develop/examples/espidf-hello-world)：参考官方工程；使用时注意分支版本。
- [Wokwi 官方 Hello WiFi](https://github.com/wokwi/esp32-idf-hello-wifi)：参考网络仿真；原生 `idf.py` 工程。

本文示例代码独立编写，资料链接用于核对工具流程和 API。以后升级平台版本时，应同时复查依赖组件、配置项、驱动 API 和 Wokwi 的支持情况。
