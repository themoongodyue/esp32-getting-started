#include <stdint.h>            // 引入标准定宽整数类型（如 uint8_t）
#include <string.h>            // 引入内存操作函数（memcpy、memset）
#include "driver/i2c_master.h" // 引入 ESP-IDF 新版 I2C 主机驱动接口
#include "esp_err.h"           // 引入 ESP-IDF 错误码类型与 ESP_ERROR_CHECK 断言宏
#include "oled.h"              // 引入本 OLED 驱动模块对外声明的头文件

#define OLED_WIDTH 128 // OLED 屏幕水平分辨率：128 列像素
#define OLED_PAGES 8   // OLED 屏幕垂直页数：8 页（每页高 8 像素，共 8 × 8 = 64 行像素）

static i2c_master_dev_handle_t oled_device;    // 模块内静态保存的 OLED I2C 从设备句柄
static uint8_t frame[OLED_WIDTH * OLED_PAGES]; // 本地显存帧缓冲：128 × 8 = 1024 字节，每字节控制 1 列 × 8 行像素

// 5×7 数字点阵字库（索引 0~9 对应字符 '0'~'9'，每字符宽 5 列）
// 编码规则：每列占 1 个字节；bit0（最低位）为该页最上方像素，bit7（最高位）为最下方像素；1 表示点亮，0 表示熄灭
static const uint8_t digits[10][5] = {
    {0x3E, 0x51, 0x49, 0x45, 0x3E}, // '0'：第 0~4 列像素位图（带斜杠的 0）
    {0x00, 0x42, 0x7F, 0x40, 0x00}, // '1'：第 0~4 列像素位图
    {0x42, 0x61, 0x51, 0x49, 0x46}, // '2'：第 0~4 列像素位图
    {0x21, 0x41, 0x45, 0x4B, 0x31}, // '3'：第 0~4 列像素位图
    {0x18, 0x14, 0x12, 0x7F, 0x10}, // '4'：第 0~4 列像素位图
    {0x27, 0x45, 0x45, 0x45, 0x39}, // '5'：第 0~4 列像素位图
    {0x3C, 0x4A, 0x49, 0x49, 0x30}, // '6'：第 0~4 列像素位图
    {0x01, 0x71, 0x09, 0x05, 0x03}, // '7'：第 0~4 列像素位图
    {0x36, 0x49, 0x49, 0x49, 0x36}, // '8'：第 0~4 列像素位图
    {0x06, 0x49, 0x49, 0x29, 0x1E}, // '9'：第 0~4 列像素位图
};

// 5×7 大写字母点阵字库（索引 0~25 对应字符 'A'~'Z'，每字符宽 5 列，位编码规则同上）
static const uint8_t letters[26][5] = {
    {0x7E, 0x11, 0x11, 0x11, 0x7E}, // 'A'：第 0~4 列像素位图
    {0x7F, 0x49, 0x49, 0x49, 0x36}, // 'B'：第 0~4 列像素位图
    {0x3E, 0x41, 0x41, 0x41, 0x22}, // 'C'：第 0~4 列像素位图
    {0x7F, 0x41, 0x41, 0x22, 0x1C}, // 'D'：第 0~4 列像素位图
    {0x7F, 0x49, 0x49, 0x49, 0x41}, // 'E'：第 0~4 列像素位图
    {0x7F, 0x09, 0x09, 0x09, 0x01}, // 'F'：第 0~4 列像素位图
    {0x3E, 0x41, 0x49, 0x49, 0x7A}, // 'G'：第 0~4 列像素位图
    {0x7F, 0x08, 0x08, 0x08, 0x7F}, // 'H'：第 0~4 列像素位图
    {0x00, 0x41, 0x7F, 0x41, 0x00}, // 'I'：第 0~4 列像素位图
    {0x20, 0x40, 0x41, 0x3F, 0x01}, // 'J'：第 0~4 列像素位图
    {0x7F, 0x08, 0x14, 0x22, 0x41}, // 'K'：第 0~4 列像素位图
    {0x7F, 0x40, 0x40, 0x40, 0x40}, // 'L'：第 0~4 列像素位图
    {0x7F, 0x02, 0x0C, 0x02, 0x7F}, // 'M'：第 0~4 列像素位图
    {0x7F, 0x04, 0x08, 0x10, 0x7F}, // 'N'：第 0~4 列像素位图
    {0x3E, 0x41, 0x41, 0x41, 0x3E}, // 'O'：第 0~4 列像素位图
    {0x7F, 0x09, 0x09, 0x09, 0x06}, // 'P'：第 0~4 列像素位图
    {0x3E, 0x41, 0x51, 0x21, 0x5E}, // 'Q'：第 0~4 列像素位图
    {0x7F, 0x09, 0x19, 0x29, 0x46}, // 'R'：第 0~4 列像素位图
    {0x46, 0x49, 0x49, 0x49, 0x31}, // 'S'：第 0~4 列像素位图
    {0x01, 0x01, 0x7F, 0x01, 0x01}, // 'T'：第 0~4 列像素位图
    {0x3F, 0x40, 0x40, 0x40, 0x3F}, // 'U'：第 0~4 列像素位图
    {0x1F, 0x20, 0x40, 0x20, 0x1F}, // 'V'：第 0~4 列像素位图
    {0x3F, 0x40, 0x38, 0x40, 0x3F}, // 'W'：第 0~4 列像素位图
    {0x63, 0x14, 0x08, 0x14, 0x63}, // 'X'：第 0~4 列像素位图
    {0x07, 0x08, 0x70, 0x08, 0x07}, // 'Y'：第 0~4 列像素位图
    {0x61, 0x51, 0x49, 0x45, 0x43}, // 'Z'：第 0~4 列像素位图
};

/**
 * 向 SSD1306 OLED 发送一组控制命令（内部辅助函数）
 * @param commands 指向待发送命令字节数组的只读指针
 * @param length   待发送命令的字节长度（最大 31 字节，因需预留 1 字节控制头）
 */
static void oled_commands(
    const uint8_t *commands, // 参数1：命令字节数组首地址
    size_t length            // 参数2：命令字节数量
)
{
    uint8_t packet[32]; // I2C 发送数据包缓冲区：第 0 字节放控制字节，后 31 字节放命令
    ESP_ERROR_CHECK(    // 校验命令长度是否合法，若失败则中止并打印错误
        length <= sizeof(packet) - 1 ? ESP_OK : ESP_ERR_INVALID_SIZE // 条件：命令长度不能超过 31 字节；合法返回 ESP_OK，否则返回 ESP_ERR_INVALID_SIZE
    );
    packet[0] = 0x00; // 设置 SSD1306 I2C 控制字节：0x00（Co=0, D/C#=0），表示后续所有字节均为控制命令
    memcpy(           // 将待发送的命令序列复制到数据包的有效载荷区域
        packet + 1,   // 参数1：目标地址（跳过第 0 字节控制头，从 packet[1] 开始）
        commands,     // 参数2：源地址（调用方传入的命令数组）
        length        // 参数3：复制的字节数
    );
    ESP_ERROR_CHECK(        // 执行 I2C 主机阻塞发送，并检查返回错误码
        i2c_master_transmit(
            oled_device,    // 参数1：目标 I2C 从设备句柄（OLED）
            packet,         // 参数2：待发送的数据包首地址
            length + 1,     // 参数3：发送总字节数（1 字节控制头 + length 字节命令）
            1000            // 参数4：I2C 传输超时时间（单位：ms，此处为 1000 ms）
        )
    );
}

/**
 * 初始化 I2C 总线、挂载 OLED 从设备，并下发 SSD1306 初始化序列后清屏刷新
 * @param void 无输入参数
 */
void oled_init(void)
{
    i2c_master_bus_handle_t bus; // 临时保存新建的 I2C 主机总线句柄
    i2c_master_bus_config_t bus_config = {       // I2C 主机总线配置结构体
        .i2c_port = I2C_NUM_0,                   // 使用 ESP32 的 I2C 控制器 0
        .sda_io_num = 21,                        // I2C 数据线 SDA 对应 GPIO21
        .scl_io_num = 22,                        // I2C 时钟线 SCL 对应 GPIO22
        .clk_source = I2C_CLK_SRC_DEFAULT,       // 使用 ESP-IDF 默认 I2C 时钟源
        .glitch_ignore_cnt = 7,                  // 硬件滤波周期数：滤除宽度小于 7 个时钟周期的毛刺干扰
        .flags.enable_internal_pullup = true,    // 开启 SDA/SCL 内部弱上拉电阻
    };
    ESP_ERROR_CHECK(               // 创建并初始化 I2C 主机总线，检查是否成功
        i2c_new_master_bus(
            &bus_config,           // 参数1：指向总线配置结构体的指针
            &bus                   // 参数2：输出参数，返回新建的总线句柄
        )
    );

    i2c_device_config_t device_config = {        // OLED 从设备配置结构体
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,   // 使用标准 7 位 I2C 从机地址模式
        .device_address = 0x3C,                  // OLED 的 7 位 I2C 设备地址（SSD1306 常见为 0x3C）
        .scl_speed_hz = 100000,                  // I2C 通信时钟频率：100000 Hz（100 kHz 标准模式）
    };
    ESP_ERROR_CHECK(               // 将 OLED 从设备挂载到上述 I2C 总线上，检查是否成功
        i2c_master_bus_add_device(
            bus,                   // 参数1：已创建的 I2C 主机总线句柄
            &device_config,        // 参数2：指向从设备配置结构体的指针
            &oled_device           // 参数3：输出参数，返回 OLED 从设备句柄并保存到静态全局变量
        )
    );

    // SSD1306 128×64 OLED 初始化命令序列
    const uint8_t init_commands[] = {
        0xAE,       // 关闭显示（Display OFF，进入休眠以便安全配置寄存器）
        0xD5, 0x80, // 设置显示时钟分频比与振荡器频率：0xD5 命令；参数 0x80（低4位分频比=1，高4位默认晶振频率）
        0xA8, 0x3F, // 设置多路复用率（驱动行数）：0xA8 命令；参数 0x3F=63，表示 64 MUX（64 行像素）
        0xD3, 0x00, // 设置垂直显示偏移量：0xD3 命令；参数 0x00（无垂直偏移）
        0x40,       // 设置显示起始行为第 0 行（命令格式 0x40 | 起始行号 0~63）
        0x8D, 0x14, // 电荷泵控制：0x8D 命令；参数 0x14（开启内部电荷泵升压，驱动 OLED 面板）
        0x20, 0x00, // 设置显存寻址模式：0x20 命令；参数 0x00（水平寻址模式，列地址满后自动换下一页）
        0xA1,       // 设置段重映射（Segment Remap）：列地址 127 映射到 SEG0（水平方向正向显示）
        0xC8,       // 设置 COM 扫描方向：反向扫描 COM63→COM0（垂直方向正向显示）
        0xDA, 0x12, // 设置 COM 引脚硬件配置：0xDA 命令；参数 0x12（交替式 COM 引脚，禁用左右重映射，适配 128×64）
        0x81, 0x7F, // 设置对比度（亮度）：0x81 命令；参数 0x7F=127（中等亮度，范围 0x00~0xFF）
        0xD9, 0xF1, // 设置预充电周期：0xD9 命令；参数 0xF1（Phase 1 = 1 时钟，Phase 2 = 15 时钟）
        0xDB, 0x20, // 设置 VCOMH 取消选择电平：0xDB 命令；参数 0x20（约 0.77 × VCC）
        0xA4,       // 恢复按 GDDRAM 内容显示（非强制全屏点亮模式）
        0xA6,       // 设置正常显示模式（像素位 1=点亮，0=熄灭；0xA7 为反色）
        0xAF,       // 开启显示（Display ON，点亮屏幕）
    };
    oled_commands(          // 发送整组初始化命令到 SSD1306
        init_commands,      // 参数1：初始化命令数组首地址
        sizeof(init_commands) // 参数2：初始化命令数组总字节数（25 字节）
    );
    oled_clear();           // 清空本地显存缓冲（全置 0，黑屏）
    oled_render();          // 将清空后的显存刷入 OLED，消除上电随机花屏
}

/**
 * 清空本地显存缓冲区（全部像素熄灭，需调用 oled_render() 才会刷新到屏幕）
 * @param void 无输入参数
 */
void oled_clear(void)
{
    memset(          // 使用字节 0x00 填充整个本地显存数组
        frame,       // 参数1：目标内存首地址（本地显存 frame）
        0,           // 参数2：填充值（0 表示所有 8 个像素均熄灭）
        sizeof(frame) // 参数3：填充总字节数（1024 字节）
    );
}

/**
 * 在本地显存的指定页和列位置绘制单行 ASCII 文本（支持 0-9、A-Z、'.'、':'、'-' 及空白）
 * @param page 目标页号（垂直行号，有效范围 0~7，每页高 8 像素）
 * @param x    起始水平列坐标（像素 X 坐标，有效范围 0~127）
 * @param text 指向以 '\0' 结尾的待绘制字符串的只读指针
 */
void oled_text(
    unsigned page,   // 参数1：绘制所在的页号（0~7）
    unsigned x,      // 参数2：当前字符绘制的起始 X 像素列坐标
    const char *text // 参数3：待绘制的字符串指针
)
{
    if (page >= OLED_PAGES) { // 边界检查：若页号大于等于总页数（8），说明越界
        return;               // 直接返回，防止访问 frame 数组越界
    }
    while (*text != '\0' && x + 5 < OLED_WIDTH) { // 循环条件：未到字符串结尾，且剩余宽度够放下 6 列（5 列字形 + 1 列间距）
        char c = *text++;       // 读取当前字符到 c，并将字符串指针推进至下一字符
        uint8_t glyph[5] = {0}; // 当前字符的 5 列临时字形缓冲，默认全 0（空格等未支持字符显示为空白）
        if (c >= '0' && c <= '9') { // 若字符是数字 '0'~'9'
            memcpy(                 // 从数字字库拷贝对应字形
                glyph,              // 参数1：目标字形缓冲
                digits[c - '0'],    // 参数2：源字形数据（利用 ASCII 差值索引 0~9）
                5                   // 参数3：拷贝字节数（每字符 5 列）
            );
        } else if (c >= 'A' && c <= 'Z') { // 若字符是大写字母 'A'~'Z'
            memcpy(                        // 从大写字母字库拷贝对应字形
                glyph,                     // 参数1：目标字形缓冲
                letters[c - 'A'],          // 参数2：源字形数据（利用 ASCII 差值索引 0~25）
                5                          // 参数3：拷贝字节数（每字符 5 列）
            );
        } else if (c == '.') { // 若字符是小数点 '.'
            glyph[2] = 0x60;   // 在第 2 列（居中列）点亮 bit5、bit6（0b0110_0000），形成底部小圆点
        } else if (c == ':') { // 若字符是冒号 ':'
            glyph[2] = 0x36;   // 在第 2 列（居中列）点亮 bit1、2 和 bit4、5（0b0011_0110），形成上下两点
        } else if (c == '-') { // 若字符是连字符/负号 '-'
            memset(            // 将全部 5 列填充为同一水平中线
                glyph,         // 参数1：目标字形缓冲
                0x08,          // 参数2：填充字节（0b0000_1000，仅点亮 bit3 居中一行）
                5              // 参数3：填充字节数（5 列）
            );
        }
        memcpy(                              // 将当前字符的 5 列字形写入本地显存对应位置
            frame + page * OLED_WIDTH + x,   // 参数1：显存目标地址（第 page 页偏移 + 当前 x 列）
            glyph,                           // 参数2：源字形数据（5 字节）
            5                                // 参数3：写入字节数（5 列像素）
        );
        frame[page * OLED_WIDTH + x + 5] = 0; // 在字符右侧补 1 列空白（0x00）作为字间距，并覆盖旧残留像素
        x += 6;                               // 水平光标向右推进 6 列（5 列字符宽 + 1 列间距）
    }
}

/**
 * 将本地显存 frame 的全部 8 页（1024 字节）一次性同步刷新到 OLED 屏幕
 * @param void 无输入参数
 */
void oled_render(void)
{
    // 设置 SSD1306 GDDRAM 写入窗口覆盖整块屏幕
    const uint8_t range[] = {
        0x21, 0, 127, // 设置列地址范围：0x21 命令；参数1 起始列=0，参数2 结束列=127
        0x22, 0, 7,   // 设置页地址范围：0x22 命令；参数1 起始页=0，参数2 结束页=7
    };
    oled_commands(       // 下发显存地址窗口设置命令
        range,           // 参数1：窗口范围命令数组首地址
        sizeof(range)    // 参数2：命令数组总字节数（6 字节）
    );

    uint8_t packet[OLED_WIDTH + 1]; // 单页 I2C 数据发送缓冲：1 字节控制头 + 128 字节像素数据 = 129 字节
    packet[0] = 0x40;               // 设置 SSD1306 I2C 控制字节：0x40（Co=0, D/C#=1），表示后续字节均为显存像素数据
    for (unsigned page = 0; page < OLED_PAGES; page++) { // 按页循环（page 从 0 到 7）逐页发送显存数据
        memcpy(                         // 将本地显存中当前页的 128 字节复制到发送数据包
            packet + 1,                 // 参数1：目标地址（跳过控制字节，从 packet[1] 开始）
            frame + page * OLED_WIDTH,  // 参数2：源地址（显存中第 page 页的起始位置）
            OLED_WIDTH                  // 参数3：复制字节数（128 字节，即整页宽度）
        );
        ESP_ERROR_CHECK(        // 通过 I2C 将当前页数据包发送给 OLED，并校验返回状态
            i2c_master_transmit(
                oled_device,    // 参数1：目标 I2C 从设备句柄（OLED）
                packet,         // 参数2：待发送数据包首地址（控制字节 + 128 字节像素）
                sizeof(packet), // 参数3：发送总字节数（129 字节）
                1000            // 参数4：I2C 传输超时时间（1000 ms）
            )
        );
    }
}
