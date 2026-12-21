#include <stdbool.h>             // 引入布尔类型 bool 以及 true / false
#include <stdint.h>              // 引入定宽整数类型（如 uint32_t）
#include <inttypes.h>            // 引入定宽整数格式化打印宏（如 PRIu32）
#include "freertos/FreeRTOS.h"   // 引入 FreeRTOS 核心类型（TickType_t）和宏（pdMS_TO_TICKS）
#include "freertos/task.h"       // 引入 FreeRTOS 任务调度与延时函数（xTaskGetTickCount / vTaskDelay）
#include "esp_adc/adc_oneshot.h" // 引入 ESP-IDF 单次采样（Oneshot）ADC 驱动接口
#include "driver/ledc.h"         // 引入 ESP-IDF LEDC（PWM 控制器）驱动接口
#include "esp_err.h"             // 引入错误码定义及 ESP_ERROR_CHECK 宏
#include "esp_log.h"             // 引入日志打印宏（如 ESP_LOGI）

#define LED_GPIO 18                // LED 所接的 GPIO 引脚号（用于输出 PWM 信号）
#define POT_CHANNEL ADC_CHANNEL_6  // 电位器所接的 ADC1 通道号（经典 ESP32 中硬件绑定为 GPIO34）
static const char *TAG = "adc_pwm"; // 日志标签，打印日志时会作为前缀显示

void app_main(void) // ESP-IDF 用户程序入口函数（系统启动后在主任务中自动调用）
{
    /* ==================== 1. 初始化 ADC 单元 ==================== */
    adc_oneshot_unit_handle_t adc_handle; // ADC 单元句柄，后续配置通道和读取数据时都要传入
    adc_oneshot_unit_init_cfg_t adc_unit_config = { // ADC 硬件单元初始化配置结构体
        .unit_id = ADC_UNIT_1,               // 选择 ADC 硬件单元：ADC1（不与 Wi-Fi 冲突）
        .ulp_mode = ADC_ULP_MODE_DISABLE,    // 禁用 ULP 超低功耗协处理器模式（由主 CPU 正常采样）
    };
    // 创建并初始化 ADC1 单元；参数1: 配置结构体指针，参数2: 输出创建好的单元句柄
    // ESP_ERROR_CHECK: 若函数返回值不是 ESP_OK，则打印错误位置并触发重启
    ESP_ERROR_CHECK(adc_oneshot_new_unit(&adc_unit_config, &adc_handle));

    /* ==================== 2. 配置 ADC 通道 ==================== */
    adc_oneshot_chan_cfg_t adc_channel_config = { // ADC 通道采样参数配置结构体
        .atten = ADC_ATTEN_DB_12,      // 输入衰减 12dB：扩大可测电压范围至约 0~3.1V/3.3V，适配 3.3V 电位器
        .bitwidth = ADC_BITWIDTH_12,   // 采样位宽 12 位：输出原始数字值范围为 0 ~ 4095（2^12 - 1）
    };
    // 将上述参数应用到指定 ADC 通道；
    // 参数1: ADC 单元句柄，参数2: 通道号（POT_CHANNEL = ADC_CHANNEL_6），参数3: 通道配置结构体指针
    ESP_ERROR_CHECK(adc_oneshot_config_channel(
        adc_handle, POT_CHANNEL, &adc_channel_config));

    /* ==================== 3. 配置 LEDC PWM 定时器 ==================== */
    ledc_timer_config_t timer_config = { // LEDC 定时器配置结构体（决定 PWM 的频率与占空比精度）
        .speed_mode = LEDC_LOW_SPEED_MODE,     // 速度模式：低速模式（软件更新参数，所有 ESP32 系列通用）
        .duty_resolution = LEDC_TIMER_10_BIT,  // 占空比分辨率：10 位，可调范围为 0 ~ 1023（2^10 - 1）
        .timer_num = LEDC_TIMER_0,             // 使用第 0 号 LEDC 定时器（可选 0 ~ 3）
        .freq_hz = 5000,                       // PWM 信号频率：5000 Hz（5 kHz，无可见闪烁）
        .clk_cfg = LEDC_AUTO_CLK,              // 时钟源：由驱动自动选择满足频率与分辨率要求的时钟
    };
    // 应用定时器配置；参数: 定时器配置结构体指针
    ESP_ERROR_CHECK(ledc_timer_config(&timer_config));

    /* ==================== 4. 配置 LEDC PWM 输出通道 ==================== */
    ledc_channel_config_t channel_config = { // LEDC 通道配置结构体（将定时器输出映射到具体引脚）
        .gpio_num = LED_GPIO,              // PWM 输出引脚号：GPIO18
        .speed_mode = LEDC_LOW_SPEED_MODE, // 速度模式：必须与所绑定定时器的 speed_mode 保持一致
        .channel = LEDC_CHANNEL_0,         // 使用第 0 号 LEDC 输出通道（可选 0 ~ 7）
        .intr_type = LEDC_INTR_DISABLE,    // 中断类型：禁用 PWM 渐变（fade）完成中断
        .timer_sel = LEDC_TIMER_0,         // 绑定的定时器编号：关联上面配置好的 LEDC_TIMER_0
        .duty = 0,                         // 初始占空比：0（即 0/1023，初始状态 LED 熄灭）
        .hpoint = 0,                       // 高电平起始点：计数器计到 0 时拉高输出（从周期起点开始）
    };
    // 应用通道配置并启动 PWM 输出；参数: 通道配置结构体指针
    ESP_ERROR_CHECK(ledc_channel_config(&channel_config));

    /* ==================== 5. 主循环：采样 -> 调光 -> 打印 ==================== */
    TickType_t last_log = xTaskGetTickCount(); // 记录上次打印日志时的系统滴答计数（tick）
    while (true) { // 无限循环，持续读取电位器并实时调节 LED 亮度
        int raw = 0; // 用于存放本次 ADC 采样得到的原始值（0 ~ 4095）
        // 执行一次单次 ADC 采样；参数1: ADC 单元句柄，参数2: 通道号，参数3: 接收采样结果的变量指针
        ESP_ERROR_CHECK(adc_oneshot_read(adc_handle, POT_CHANNEL, &raw));

        // 线性映射：将 12 位 ADC 值（0~4095）换算成 10 位 PWM 占空比（0~1023）
        // 强转为 uint32_t 并使用无符号常量后缀 U，防止乘法溢出或有符号运算问题
        uint32_t duty = (uint32_t)raw * 1023U / 4095U;

        // 写入新的占空比到通道缓存（此时硬件输出尚未改变）；
        // 参数1: 速度模式，参数2: 通道号，参数3: 目标占空比（0~1023）
        ESP_ERROR_CHECK(ledc_set_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0, duty));

        // 触发硬件更新，使刚刚设置的占空比正式生效；
        // 参数1: 速度模式，参数2: 通道号
        ESP_ERROR_CHECK(ledc_update_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0));

        TickType_t now = xTaskGetTickCount(); // 获取当前系统滴答计数（tick）
        // 判断距离上次打印是否已超过 500ms；pdMS_TO_TICKS(500) 将毫秒转换为系统 tick 数
        // 使用无符号差值 (now - last_log) 可安全处理 tick 计数溢出回绕
        if ((TickType_t)(now - last_log) >= pdMS_TO_TICKS(500)) {
            // 打印 INFO 级别日志；参数1: 日志标签，参数2: 格式字符串（%d 对应 int，PRIu32 对应 uint32_t），
            // 参数3: ADC 原始值，参数4: 换算后的占空比
            ESP_LOGI(TAG, "ADC=%d, duty=%" PRIu32 "/1023", raw, duty);
            last_log = now; // 更新上次打印日志的时间戳
        }

        // 任务延时 20ms（采样与刷新频率约 50Hz），同时让出 CPU 避免触发任务看门狗复位
        // 参数: 延时的 tick 数（由 pdMS_TO_TICKS(20) 将 20 毫秒换算得到）
        vTaskDelay(pdMS_TO_TICKS(20));
    }
}
