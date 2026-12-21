#pragma once  // 头文件保护，避免同一编译单元重复包含

#include <array>        // 固定长度数组容器 std::array（零运行时开销、带长度信息）
#include <cstddef>      // std::size_t
#include <cstdint>      // 定宽整数类型（uint8_t、uint16_t、uint32_t）
#include <string_view>  // 非拥有只读字符串视图，避免传参时产生堆拷贝

#include "driver/gpio.h"        // ESP-IDF 强类型 GPIO 引脚枚举 gpio_num_t
#include "driver/i2c_master.h"  // ESP-IDF 5.x 新版 I2C 主机驱动接口

namespace dashboard {

/**
 * @brief SSD1306 OLED 的硬件与 I2C 连接配置
 *
 * 使用 C++ 默认成员初始化器提供默认接线参数，调用 init() 时可省略传参，
 * 也可只覆盖需要改动的引脚或时钟频率。
 */
struct OledConfig {
    i2c_port_num_t i2c_port = I2C_NUM_0;  // 使用 ESP32 的 I2C 控制器 0
    gpio_num_t sda_pin = GPIO_NUM_21;     // I2C 数据线 SDA（对应 diagram.json 中 esp:21）
    gpio_num_t scl_pin = GPIO_NUM_22;     // I2C 时钟线 SCL（对应 diagram.json 中 esp:22）
    uint16_t device_address = 0x3C;       // SSD1306 常见 7 位 I2C 从机地址
    uint32_t scl_speed_hz = 100000;       // I2C 通信速率：100 kHz 标准模式
};

/**
 * @brief SSD1306 128x64 单色 OLED 驱动类（基于 ESP-IDF 新版 I2C Master）
 *
 * 设计要点：
 * 1. 采用 RAII 思想管理底层 I2C 总线句柄与从设备句柄，析构时自动释放资源；
 * 2. 禁止拷贝与移动，避免多个对象同时持有同一硬件句柄导致重复释放（double-free）；
 * 3. 在内存维护 1024 字节本地显存（frame_），先离线绘制再调用 render() 一次性刷屏。
 */
class OledDisplay {
public:
    static constexpr std::size_t kWidth = 128;  // 屏幕水平分辨率：128 列像素
    static constexpr std::size_t kPages = 8;    // 屏幕垂直页数：8 页（每页高 8 像素，共 64 行）

    OledDisplay() = default;
    ~OledDisplay();  // 析构时按“先从设备、后总线”的顺序释放 I2C 硬件资源

    // 独占硬件句柄的资源类禁止拷贝与移动
    OledDisplay(const OledDisplay &) = delete;
    OledDisplay &operator=(const OledDisplay &) = delete;
    OledDisplay(OledDisplay &&) = delete;
    OledDisplay &operator=(OledDisplay &&) = delete;

    /**
     * @brief 初始化 I2C 总线、挂载 OLED 从设备并下发 SSD1306 初始化序列
     * @param config I2C 引脚、地址与速率配置，默认使用 OledConfig 中的默认值
     */
    void init(const OledConfig &config = {});

    /**
     * @brief 清空本地显存缓冲（全置 0，即黑屏；需随后调用 render() 才会生效）
     */
    void clear();

    /**
     * @brief 在本地显存指定页与列绘制单行 5x7 ASCII 文本
     * @param page 目标页号（0~7，每页高 8 像素）
     * @param x    起始水平列像素坐标（0~127）
     * @param text 待绘制的只读字符串视图（支持 0-9、A-Z、'.'、':'、'-'，其余显示为空白）
     */
    void draw_text(std::size_t page, std::size_t x, std::string_view text);

    /**
     * @brief 将本地显存（8 页共 1024 字节）一次性同步刷入 SSD1306 GDDRAM
     */
    void render();

private:
    /**
     * @brief 向 SSD1306 发送一组控制命令（自动在头部添加控制字节 0x00）
     * @param commands 命令字节数组首地址
     * @param length   命令字节数量（最大 31 字节）
     */
    void send_commands(const uint8_t *commands, std::size_t length);

    i2c_master_bus_handle_t bus_{nullptr};        // ESP-IDF I2C 主机总线句柄
    i2c_master_dev_handle_t device_{nullptr};     // 挂载在总线上的 OLED 从设备句柄
    std::array<uint8_t, kWidth * kPages> frame_{};  // 本地显存：128 * 8 = 1024 字节
};

}  // namespace dashboard
