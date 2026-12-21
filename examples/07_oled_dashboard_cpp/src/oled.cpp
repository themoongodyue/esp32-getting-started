#include "oled.hpp"

#include <algorithm>  // std::copy、std::copy_n
#include <array>      // std::array
#include <cstring>    // std::memcpy

#include "esp_err.h"  // esp_err_t 与 ESP_ERROR_CHECK 宏

namespace dashboard {
// 匿名命名空间：其中的符号仅在当前 .cpp 编译单元内可见（等价于 C 的 static 内部链接）
namespace {

// 单个 5x7 字符点阵：占 5 列，每列 1 字节
// 位编码规则：bit0（最低位）为该页最上方像素，bit7（最高位）为最下方像素；1=亮，0=灭
using Glyph = std::array<uint8_t, 5>;

// 编译期常量字库（constexpr）：直接存入 Flash 只读段（.rodata），不占用 RAM
constexpr std::array<Glyph, 10> kDigits = {{
    {0x3E, 0x51, 0x49, 0x45, 0x3E},  // '0'
    {0x00, 0x42, 0x7F, 0x40, 0x00},  // '1'
    {0x42, 0x61, 0x51, 0x49, 0x46},  // '2'
    {0x21, 0x41, 0x45, 0x4B, 0x31},  // '3'
    {0x18, 0x14, 0x12, 0x7F, 0x10},  // '4'
    {0x27, 0x45, 0x45, 0x45, 0x39},  // '5'
    {0x3C, 0x4A, 0x49, 0x49, 0x30},  // '6'
    {0x01, 0x71, 0x09, 0x05, 0x03},  // '7'
    {0x36, 0x49, 0x49, 0x49, 0x36},  // '8'
    {0x06, 0x49, 0x49, 0x29, 0x1E},  // '9'
}};

// 5x7 大写字母点阵字库（索引 0~25 对应 'A'~'Z'）
constexpr std::array<Glyph, 26> kLetters = {{
    {0x7E, 0x11, 0x11, 0x11, 0x7E},  // 'A'
    {0x7F, 0x49, 0x49, 0x49, 0x36},  // 'B'
    {0x3E, 0x41, 0x41, 0x41, 0x22},  // 'C'
    {0x7F, 0x41, 0x41, 0x22, 0x1C},  // 'D'
    {0x7F, 0x49, 0x49, 0x49, 0x41},  // 'E'
    {0x7F, 0x09, 0x09, 0x09, 0x01},  // 'F'
    {0x3E, 0x41, 0x49, 0x49, 0x7A},  // 'G'
    {0x7F, 0x08, 0x08, 0x08, 0x7F},  // 'H'
    {0x00, 0x41, 0x7F, 0x41, 0x00},  // 'I'
    {0x20, 0x40, 0x41, 0x3F, 0x01},  // 'J'
    {0x7F, 0x08, 0x14, 0x22, 0x41},  // 'K'
    {0x7F, 0x40, 0x40, 0x40, 0x40},  // 'L'
    {0x7F, 0x02, 0x0C, 0x02, 0x7F},  // 'M'
    {0x7F, 0x04, 0x08, 0x10, 0x7F},  // 'N'
    {0x3E, 0x41, 0x41, 0x41, 0x3E},  // 'O'
    {0x7F, 0x09, 0x09, 0x09, 0x06},  // 'P'
    {0x3E, 0x41, 0x51, 0x21, 0x5E},  // 'Q'
    {0x7F, 0x09, 0x19, 0x29, 0x46},  // 'R'
    {0x46, 0x49, 0x49, 0x49, 0x31},  // 'S'
    {0x01, 0x01, 0x7F, 0x01, 0x01},  // 'T'
    {0x3F, 0x40, 0x40, 0x40, 0x3F},  // 'U'
    {0x1F, 0x20, 0x40, 0x20, 0x1F},  // 'V'
    {0x3F, 0x40, 0x38, 0x40, 0x3F},  // 'W'
    {0x63, 0x14, 0x08, 0x14, 0x63},  // 'X'
    {0x07, 0x08, 0x70, 0x08, 0x07},  // 'Y'
    {0x61, 0x51, 0x49, 0x45, 0x43},  // 'Z'
}};

// 根据 ASCII 字符查表返回对应的 5 列点阵；不支持的字符（如空格）返回全 0 空白
constexpr Glyph lookup_glyph(char c) {
    if (c >= '0' && c <= '9') {
        return kDigits[static_cast<std::size_t>(c - '0')];
    }
    if (c >= 'A' && c <= 'Z') {
        return kLetters[static_cast<std::size_t>(c - 'A')];
    }
    if (c == '.') {
        return {0x00, 0x00, 0x60, 0x00, 0x00};  // 居中列底部 2 像素小圆点
    }
    if (c == ':') {
        return {0x00, 0x00, 0x36, 0x00, 0x00};  // 居中列上下两点
    }
    if (c == '-') {
        return {0x08, 0x08, 0x08, 0x08, 0x08};  // bit3 居中水平横线
    }
    return {};
}

constexpr int kI2cTimeoutMs = 1000;  // 单次 I2C 阻塞传输超时时间（ms）

}  // namespace

OledDisplay::~OledDisplay() {
    // 严格按创建的逆序释放：先摘除从设备，再销毁总线
    if (device_ != nullptr) {
        i2c_master_bus_rm_device(device_);
        device_ = nullptr;
    }
    if (bus_ != nullptr) {
        i2c_del_master_bus(bus_);
        bus_ = nullptr;
    }
}

void OledDisplay::send_commands(const uint8_t *commands, std::size_t length) {
    // 第 0 字节放控制头，剩余 31 字节放命令载荷
    std::array<uint8_t, 32> packet{};
    ESP_ERROR_CHECK(length <= packet.size() - 1 ? ESP_OK : ESP_ERR_INVALID_SIZE);

    // SSD1306 I2C 控制字节：0x00（Co=0, D/C#=0），表示后续字节均为控制命令
    packet[0] = 0x00;
    std::memcpy(packet.data() + 1, commands, length);
    ESP_ERROR_CHECK(i2c_master_transmit(device_, packet.data(), length + 1, kI2cTimeoutMs));
}

void OledDisplay::init(const OledConfig &config) {
    // C++ 不支持 C99 嵌套指定初始化（如 .flags.enable_internal_pullup = true），
    // 先用 `{}` 将结构体零初始化，再逐字段赋值是最安全且零警告的写法
    i2c_master_bus_config_t bus_config{};
    bus_config.i2c_port = config.i2c_port;
    bus_config.sda_io_num = config.sda_pin;
    bus_config.scl_io_num = config.scl_pin;
    bus_config.clk_source = I2C_CLK_SRC_DEFAULT;
    bus_config.glitch_ignore_cnt = 7;  // 硬件毛刺滤波周期数
    bus_config.flags.enable_internal_pullup = true;  // 启用内部弱上拉
    ESP_ERROR_CHECK(i2c_new_master_bus(&bus_config, &bus_));

    // 配置并挂载 SSD1306 从设备
    i2c_device_config_t device_config{};
    device_config.dev_addr_length = I2C_ADDR_BIT_LEN_7;
    device_config.device_address = config.device_address;
    device_config.scl_speed_hz = config.scl_speed_hz;
    ESP_ERROR_CHECK(i2c_master_bus_add_device(bus_, &device_config, &device_));

    // SSD1306 128x64 标准初始化命令序列
    static constexpr std::array<uint8_t, 25> kInitCommands = {
        0xAE,        // 关闭显示（Display OFF），避免初始化过程花屏
        0xD5, 0x80,  // 设置显示时钟分频比与晶振频率（默认值）
        0xA8, 0x3F,  // 设置复用率：0x3F = 63 -> 驱动 64 行（64 MUX）
        0xD3, 0x00,  // 垂直显示偏移为 0
        0x40,        // 显示起始行为第 0 行
        0x8D, 0x14,  // 开启内部电荷泵（0x14），产生驱动 OLED 面板所需高压
        0x20, 0x00,  // 显存寻址模式：0x00 = 水平寻址（列满后自动换下一页）
        0xA1,        // 段重映射：SEG127 映射到列 0（水平正向）
        0xC8,        // COM 扫描方向：COM63 -> COM0（垂直正向）
        0xDA, 0x12,  // COM 引脚硬件配置（适配 128x64 面板）
        0x81, 0x7F,  // 对比度（亮度）设为中等值 127
        0xD9, 0xF1,  // 预充电周期
        0xDB, 0x20,  // VCOMH 取消选择电平（约 0.77 * VCC）
        0xA4,        // 恢复按 GDDRAM 内容正常输出
        0xA6,        // 正常显示模式（像素 1=点亮，0=熄灭；0xA7 为反色）
        0xAF,        // 开启显示（Display ON）
    };
    send_commands(kInitCommands.data(), kInitCommands.size());

    // 上电清屏并刷入一次，清除 GDDRAM 中的随机噪点
    clear();
    render();
}

void OledDisplay::clear() {
    frame_.fill(0);
}

void OledDisplay::draw_text(std::size_t page, std::size_t x, std::string_view text) {
    if (page >= kPages) {
        return;  // 页号越界保护
    }

    const std::size_t page_offset = page * kWidth;
    for (char c : text) {
        // 每个字符占用 5 列字形 + 1 列字间距，超出右边界则停止绘制
        if (x + 5 >= kWidth) {
            break;
        }
        const Glyph glyph = lookup_glyph(c);
        std::copy(glyph.begin(), glyph.end(), frame_.begin() + page_offset + x);
        frame_[page_offset + x + 5] = 0;  // 右侧补 1 列空白作为字符间距
        x += 6;
    }
}

void OledDisplay::render() {
    // 每次全屏刷新前重置 GDDRAM 的列地址窗口（0..127）和页地址窗口（0..7）
    static constexpr std::array<uint8_t, 6> kFullScreenRange = {
        0x21, 0, 127,  // 列范围：0 ~ 127
        0x22, 0, 7,    // 页范围：0 ~ 7
    };
    send_commands(kFullScreenRange.data(), kFullScreenRange.size());

    // 每次发送一整页（1 字节控制头 + 128 字节像素 = 129 字节）
    std::array<uint8_t, kWidth + 1> packet{};
    packet[0] = 0x40;  // SSD1306 控制字节：Co=0, D/C#=1（显存像素数据流）
    for (std::size_t page = 0; page < kPages; ++page) {
        const auto page_begin = frame_.begin() + page * kWidth;
        std::copy_n(page_begin, kWidth, packet.begin() + 1);
        ESP_ERROR_CHECK(i2c_master_transmit(device_, packet.data(), packet.size(), kI2cTimeoutMs));
    }
}

}  // namespace dashboard
