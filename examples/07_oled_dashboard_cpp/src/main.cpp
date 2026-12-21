#include <array>      // 栈上定长字符串缓冲区 std::array，避免动态堆分配
#include <cinttypes>  // PRIu32 跨平台 32 位无符号整数格式化宏
#include <cstdint>    // uint8_t、uint32_t
#include <cstdio>     // std::snprintf

#include "driver/gpio.h"       // ESP-IDF GPIO 驱动与强类型引脚枚举 gpio_num_t
#include "esp_err.h"           // ESP_ERROR_CHECK
#include "esp_log.h"           // ESP_LOGI / ESP_LOGW
#include "freertos/FreeRTOS.h" // FreeRTOS 核心类型与 pdMS_TO_TICKS 宏
#include "freertos/queue.h"    // FreeRTOS 消息队列（用于任务间解耦传递按键事件）
#include "freertos/task.h"     // FreeRTOS 任务创建与延时
#include "oled.hpp"            // 本地 SSD1306 OLED 驱动类
#include "wifi.hpp"            // 本地 Wi-Fi STA 管理类

namespace dashboard {
namespace {

constexpr const char *kTag = "dashboard";  // 主应用日志标签
constexpr gpio_num_t kLedPin = GPIO_NUM_18;     // 红色 LED 引脚（对应 diagram.json 中 esp:18）
constexpr gpio_num_t kButtonPin = GPIO_NUM_19;  // 蓝色按键引脚（对应 diagram.json 中 esp:19，接地触发）

/**
 * @brief 按键事件强类型枚举（底层占 1 字节，方便直接放入 FreeRTOS Queue）
 *
 * 使用 enum class 替代裸 uint8_t 魔数，防止与其他整数混淆，同时便于后续扩展
 * （例如 DoubleClick、LongPress 等事件）。
 */
enum class ButtonEvent : uint8_t {
    Pressed = 1,  // 按键完成消抖并确认按下（下降沿：高电平 -> 低电平）
};

/**
 * @brief LED 输出引脚封装类
 *
 * 将“硬件引脚配置 + 电平输出 + 当前亮灭状态”内聚在对象中，
 * 避免在业务代码里维护散落的布尔变量和重复调用 gpio_set_level()。
 */
class Led {
public:
    explicit Led(gpio_num_t pin) : pin_(pin) {}

    // 配置为推挽输出模式，并确保上电初始状态为熄灭
    void init() {
        gpio_config_t cfg{};
        cfg.pin_bit_mask = 1ULL << pin_;
        cfg.mode = GPIO_MODE_OUTPUT;
        cfg.intr_type = GPIO_INTR_DISABLE;
        ESP_ERROR_CHECK(gpio_config(&cfg));
        set(false);
    }

    // 同步更新软件状态与硬件电平
    void set(bool on) {
        on_ = on;
        ESP_ERROR_CHECK(gpio_set_level(pin_, on_ ? 1 : 0));
    }

    // 翻转 LED 状态
    void toggle() {
        set(!on_);
    }

    bool is_on() const {
        return on_;
    }

private:
    gpio_num_t pin_;
    bool on_{false};
};

/**
 * @brief 机械按键输入引脚封装类（低电平有效）
 *
 * 电路中按键另一端接 GND，因此开启芯片内部上拉电阻：
 * 未按下时读到高电平（1），按下时被拉低为低电平（0）。
 */
class Button {
public:
    explicit Button(gpio_num_t pin) : pin_(pin) {}

    void init() {
        gpio_config_t cfg{};
        cfg.pin_bit_mask = 1ULL << pin_;
        cfg.mode = GPIO_MODE_INPUT;
        cfg.pull_up_en = GPIO_PULLUP_ENABLE;  // 开启内部上拉，悬空时保持高电平
        cfg.intr_type = GPIO_INTR_DISABLE;
        ESP_ERROR_CHECK(gpio_config(&cfg));
    }

    // 读取当前瞬时电平（0=按下，1=松开）
    int read_level() const {
        return gpio_get_level(pin_);
    }

private:
    gpio_num_t pin_;
};

/**
 * @brief 仪表盘总控应用类：负责装配所有硬件模块并编排 FreeRTOS 多任务
 *
 * 并发架构（生产者-消费者模型）：
 *   [button 任务] --(软件消抖 30ms)--> [button_queue_] --> [dashboard 任务]
 *                                                             |-- 翻转 LED + 计数 + 日志
 *                                                             |-- 查询 WifiManager 联网/IP
 *                                                             `-- 每 100ms 刷新 OLED 画面
 */
class DashboardApp {
public:
    DashboardApp() : led_(kLedPin), button_(kButtonPin) {}

    ~DashboardApp() {
        if (button_queue_ != nullptr) {
            vQueueDelete(button_queue_);
            button_queue_ = nullptr;
        }
    }

    // 持有 FreeRTOS 队列句柄并将 this 传给后台任务，禁止拷贝与移动
    DashboardApp(const DashboardApp &) = delete;
    DashboardApp &operator=(const DashboardApp &) = delete;
    DashboardApp(DashboardApp &&) = delete;
    DashboardApp &operator=(DashboardApp &&) = delete;

    // 初始化所有外设与网络，创建事件队列，并拉起两个常驻 FreeRTOS 任务
    void start() {
        led_.init();
        button_.init();
        oled_.init();
        wifi_.start();

        // 创建深度为 8 的按键事件队列（缓冲短时间内的连续按键，防止丢事件）
        button_queue_ = xQueueCreate(8, sizeof(ButtonEvent));
        ESP_ERROR_CHECK(button_queue_ != nullptr ? ESP_OK : ESP_ERR_NO_MEM);

        // 创建按键扫描任务（栈 3072 字节，优先级 5），通过 pvParameters 传入 this
        BaseType_t ret = xTaskCreate(&DashboardApp::button_task_entry, "button",
                                     3072, this, 5, nullptr);
        ESP_ERROR_CHECK(ret == pdPASS ? ESP_OK : ESP_ERR_NO_MEM);

        // 创建仪表盘渲染任务（栈 4096 字节，优先级 5；因含 snprintf 与 I2C 发送，栈略大）
        ret = xTaskCreate(&DashboardApp::dashboard_task_entry, "dashboard",
                          4096, this, 5, nullptr);
        ESP_ERROR_CHECK(ret == pdPASS ? ESP_OK : ESP_ERR_NO_MEM);
    }

private:
    // FreeRTOS xTaskCreate 需要 C 风格函数指针 `void (*)(void*)`，
    // 使用 static 跳板函数将 void* 还原为 DashboardApp* 后再进入成员函数循环
    static void button_task_entry(void *arg) {
        static_cast<DashboardApp *>(arg)->run_button_loop();
    }

    static void dashboard_task_entry(void *arg) {
        static_cast<DashboardApp *>(arg)->run_dashboard_loop();
    }

    /**
     * @brief 按键轮询与 30ms 软件消抖任务循环（生产者）
     *
     * 每 10ms 采样一次 GPIO19：当电平变化且连续稳定 >= 30ms 后，
     * 才认定为有效状态翻转；若翻转为低电平（按下），向队列发送 Pressed 事件。
     */
    [[noreturn]] void run_button_loop() {
        int last_read = button_.read_level();       // 上一次采样值（用于检测电平跳变）
        int stable_level = last_read;               // 已确认的稳定电平
        TickType_t last_change = xTaskGetTickCount();  // 最近一次电平跳变的系统滴答时刻

        while (true) {
            const int current = button_.read_level();
            const TickType_t now = xTaskGetTickCount();

            if (current != last_read) {
                // 电平发生抖动或变化，重置稳定计时起点
                last_read = current;
                last_change = now;
            }

            // 无符号 TickType_t 减法天然安全处理节拍计数器回绕
            if (current != stable_level &&
                static_cast<TickType_t>(now - last_change) >= pdMS_TO_TICKS(30)) {
                stable_level = current;
                if (stable_level == 0) {
                    // 检测到有效下降沿（按键按下），非阻塞投递到队列
                    const ButtonEvent event = ButtonEvent::Pressed;
                    if (xQueueSend(button_queue_, &event, 0) != pdTRUE) {
                        ESP_LOGW(kTag, "Queue full: button event dropped");
                    }
                }
            }

            // 主动让出 CPU 10ms（依赖 sdkconfig.defaults 中 CONFIG_FREERTOS_HZ=1000）
            vTaskDelay(pdMS_TO_TICKS(10));
        }
    }

    /**
     * @brief 仪表盘主业务与 OLED 刷新任务循环（消费者）
     *
     * 每 100ms（10 FPS）执行一轮：
     * 1. 非阻塞排空按键事件队列，更新 LED 状态、累计次数并打印串口日志；
     * 2. 读取 Wi-Fi 联网状态与 IPv4 字符串；
     * 3. 清空本地显存、重绘 5 行状态信息，最后一次性通过 I2C 刷新到 OLED。
     */
    [[noreturn]] void run_dashboard_loop() {
        uint32_t press_count = 0;

        while (true) {
            // 一次性消费队列中所有待处理的按键事件（超时设为 0，不阻塞屏幕刷新）
            ButtonEvent event{};
            while (xQueueReceive(button_queue_, &event, 0) == pdTRUE) {
                if (event == ButtonEvent::Pressed) {
                    led_.toggle();
                    ++press_count;
                    ESP_LOGI(kTag, "press=%" PRIu32 ", LED=%s",
                             press_count, led_.is_on() ? "ON" : "OFF");
                }
            }

            // 全部使用栈上定长缓冲区格式化文本，运行期零堆内存分配（无碎片风险）
            std::array<char, 24> count_text{};
            std::array<char, 16> ip_text{};
            std::snprintf(count_text.data(), count_text.size(), "COUNT %" PRIu32, press_count);
            wifi_.format_ip(ip_text);

            // 离线绘制到 frame_ 显存缓冲，最后 render() 一次性刷屏避免闪烁
            oled_.clear();
            oled_.draw_text(0, 0, "ESP-IDF DASHBOARD");
            oled_.draw_text(2, 0, wifi_.is_connected() ? "WIFI UP" : "WIFI DOWN");
            oled_.draw_text(3, 0, ip_text.data());
            oled_.draw_text(5, 0, count_text.data());
            oled_.draw_text(6, 0, led_.is_on() ? "LED ON" : "LED OFF");
            oled_.render();

            vTaskDelay(pdMS_TO_TICKS(100));
        }
    }

    Led led_;
    Button button_;
    OledDisplay oled_;
    WifiManager wifi_;
    QueueHandle_t button_queue_{nullptr};
};

}  // namespace
}  // namespace dashboard

/**
 * @brief ESP-IDF 应用程序入口点
 *
 * 关键注意事项（C++ 写 ESP-IDF 必知的两条规则）：
 * 1. 必须加 `extern "C"`：ESP-IDF 启动代码按 C 链接规则查找符号 `app_main`，
 *    不加的话会被 C++ 名称修饰（name mangling）导致链接报 undefined reference；
 * 2. 必须使用函数内 `static` 对象（而不能是普通局部变量）：
 *    ESP-IDF 在 `app_main()` 返回后会销毁主任务栈，普通局部变量会被立即析构，
 *    导致仍在后台运行的 FreeRTOS 任务访问悬垂 `this` 指针；
 *    同时，函数内 `static` 延迟到进入 `app_main()` 后才构造，也避免了全局构造时
 *    ESP-IDF / FreeRTOS 尚未初始化完成的问题。
 */
extern "C" void app_main(void) {
    static dashboard::DashboardApp app;
    app.start();
}
