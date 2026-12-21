#include <stdbool.h>            // 标准布尔类型头文件，提供 bool、true、false
#include <stdint.h>             // 标准定宽整数头文件，提供 uint32_t 等类型
#include <inttypes.h>           // 定宽整数格式化宏头文件，提供 PRIu32 等 printf 占位符宏
#include "freertos/FreeRTOS.h"  // FreeRTOS 核心头文件（需先于其他 FreeRTOS 头文件包含），提供基础类型与宏
#include "freertos/task.h"      // FreeRTOS 任务管理头文件，提供 xTaskCreate、vTaskDelay、xTaskGetTickCount 等
#include "freertos/queue.h"     // FreeRTOS 队列头文件，提供 QueueHandle_t、xQueueCreate、xQueueSend、xQueueReceive 等
#include "driver/gpio.h"        // ESP-IDF GPIO 驱动头文件，提供引脚编号、配置结构体及读写接口
#include "esp_err.h"            // ESP-IDF 错误码与检查宏头文件，提供 ESP_OK、ESP_ERR_NO_MEM、ESP_ERROR_CHECK
#include "esp_log.h"            // ESP-IDF 日志头文件，提供 ESP_LOGI、ESP_LOGW 等日志输出宏

#define LED_GPIO GPIO_NUM_18    // 定义 LED 连接的 GPIO 引脚号为 GPIO18
#define BUTTON_GPIO GPIO_NUM_19 // 定义按键连接的 GPIO 引脚号为 GPIO19
static const char *TAG = "tasks_queue"; // 本文件静态日志标签，用于 ESP_LOGx 输出时标识模块名
static QueueHandle_t button_queue;      // 静态全局队列句柄，用于在按键任务与 LED 任务间传递按键事件

typedef enum {                  // 定义按键事件枚举类型
    BUTTON_PRESSED = 1,         // 按键按下事件枚举值（赋值为 1，区别于默认 0 值）
} button_event_t;               // 枚举类型别名 button_event_t

/*
 * 按键检测与软件消抖任务（生产者）
 * 参数 arg: FreeRTOS 任务入口固定参数指针，由 xTaskCreate 第 4 个参数传入（本任务未使用）
 */
static void button_task(void *arg)
{                               // 按键任务函数体开始
    (void)arg;                  // 显式忽略未使用的参数 arg，防止编译器发出未使用参数警告
    int last_read = gpio_get_level(BUTTON_GPIO);   // 读取按键引脚初始电平；参数 gpio_num=BUTTON_GPIO(GPIO19)，返回 0(低) 或 1(高)
    int stable_level = last_read;                  // 记录消抖后已确认的稳定电平，初始值与当前读取电平一致
    TickType_t last_change = xTaskGetTickCount();  // 获取当前 FreeRTOS 系统节拍(Tick)数（无参数），作为最近一次电平变化时刻

    while (true) {                                 // 任务主循环（FreeRTOS 任务不能直接返回，需保持常驻循环）
        int current = gpio_get_level(BUTTON_GPIO); // 轮询读取按键引脚当前电平；参数 gpio_num=BUTTON_GPIO(GPIO19)
        TickType_t now = xTaskGetTickCount();      // 获取当前系统 Tick 计数（无参数），用于计算电平稳定持续时间
        if (current != last_read) {                // 若本次采样电平与上次不同，说明发生了电平跳变（可能是抖动或真实操作）
            last_read = current;                   // 更新最近一次采样的原始电平
            last_change = now;                     // 重置电平变化的起始时间，重新开始消抖计时
        }                                          // 电平跳变判断结束
        if (current != stable_level &&             // 条件1：当前电平与已确认的稳定电平不同，且
            (TickType_t)(now - last_change) >= pdMS_TO_TICKS(30)) { // 条件2：持续稳定时长 >= 30ms（强转 TickType_t 处理溢出；pdMS_TO_TICKS 参数 30 表示 30 毫秒转 Tick 数）
            stable_level = current;                // 消抖通过，更新已确认的稳定电平
            if (stable_level == 0) {               // 判断是否为低电平 0（按键启用内部上拉，按下接地时为低电平）
                button_event_t event = BUTTON_PRESSED; // 构造“按键按下”事件变量
                /*
                 * 向队列尾部发送事件数据（值拷贝）
                 * 参数 1 (xQueue):        button_queue —— 目标队列句柄
                 * 参数 2 (pvItemToQueue): &event       —— 指向待发送数据的指针
                 * 参数 3 (xTicksToWait):  0            —— 队列满时的阻塞等待 Tick 数，0 表示不阻塞立即返回
                 * 返回值: pdTRUE 表示入队成功；否则（errQUEUE_FULL）表示队列已满
                 */
                if (xQueueSend(button_queue, &event, 0) != pdTRUE) {
                    ESP_LOGW(TAG, "Queue full: button event dropped"); // 输出警告日志；参数 1: 日志标签 TAG，参数 2: 格式字符串
                }                                  // 发送失败处理结束
            }                                      // 低电平按下判断结束
        }                                          // 消抖确认判断结束
        vTaskDelay(pdMS_TO_TICKS(10));             // 阻塞延时 10ms 让出 CPU 并形成 10ms 轮询周期；参数 xTicksToDelay=pdMS_TO_TICKS(10)（10ms 对应的 Tick 数）
    }                                              // 任务主循环结束
}                                                  // button_task 函数体结束

/*
 * LED 控制任务（消费者）
 * 参数 arg: FreeRTOS 任务入口固定参数指针，由 xTaskCreate 第 4 个参数传入（本任务未使用）
 */
static void led_task(void *arg)
{                                                  // LED 任务函数体开始
    (void)arg;                                     // 显式忽略未使用的参数 arg，避免编译警告
    bool led_on = false;                           // 保存 LED 当前开关状态，初始为 false（熄灭）
    uint32_t press_count = 0;                      // 累计有效按键按下次数，初始为 0
    button_event_t event;                          // 接收缓冲区，用于存放从队列中取出的按键事件
    while (true) {                                 // 任务主循环，持续阻塞等待按键事件
        /*
         * 从队列头部读取并移除一条事件
         * 参数 1 (xQueue):       button_queue  —— 源队列句柄
         * 参数 2 (pvBuffer):     &event        —— 接收数据的缓冲区指针
         * 参数 3 (xTicksToWait): portMAX_DELAY —— 队列为空时的最大等待时间，portMAX_DELAY 表示永久阻塞直到有数据
         * 返回值: pdTRUE 表示成功收到数据
         */
        if (xQueueReceive(button_queue, &event, portMAX_DELAY) == pdTRUE &&
            event == BUTTON_PRESSED) {             // 同时确认收到的事件类型为 BUTTON_PRESSED
            led_on = !led_on;                      // 翻转 LED 状态（开变关，关变开）
            press_count++;                         // 按键次数计数加 1
            // 设置 LED 引脚电平并校验返回错误码（非 ESP_OK 会打印错误并中止）
            // gpio_set_level 参数 1: LED_GPIO(引脚号 GPIO18)；参数 2: led_on(输出电平，0 为低电平，非 0 为高电平)
            ESP_ERROR_CHECK(gpio_set_level(LED_GPIO, led_on));
            // 输出信息级日志；参数 1: 标签 TAG；参数 2: 格式串（PRIu32 适配 uint32_t）；
            // 参数 3: press_count（对应 %" PRIu32 "）；参数 4: 三目表达式结果 "ON"/"OFF"（对应 %s）
            ESP_LOGI(TAG, "press=%" PRIu32 ", LED=%s",
                     press_count, led_on ? "ON" : "OFF");
        }                                          // 事件处理分支结束
    }                                              // 任务主循环结束
}                                                  // led_task 函数体结束

/*
 * ESP-IDF 应用程序主入口函数（系统初始化完成后自动在 main 任务中调用）
 * 参数: void（无参数）
 */
void app_main(void)
{                                                  // app_main 函数体开始
    gpio_config_t led_config = {                   // 定义并初始化 LED 引脚配置结构体（未显式赋值的成员默认清零）
        .pin_bit_mask = 1ULL << LED_GPIO,          // 引脚位掩码：将第 LED_GPIO(18) 位置 1（1ULL 为 64 位无符号常量防溢出）
        .mode = GPIO_MODE_OUTPUT,                  // 引脚模式：设为输出模式
        .intr_type = GPIO_INTR_DISABLE,            // 中断类型：禁用 GPIO 中断
    };                                             // led_config 结构体初始化结束
    gpio_config_t button_config = {                // 定义并初始化按键引脚配置结构体（未显式赋值的成员默认清零）
        .pin_bit_mask = 1ULL << BUTTON_GPIO,       // 引脚位掩码：将第 BUTTON_GPIO(19) 位置 1
        .mode = GPIO_MODE_INPUT,                   // 引脚模式：设为输入模式
        .pull_up_en = GPIO_PULLUP_ENABLE,          // 内部上拉：使能上拉电阻（按键未按下时默认高电平，按下接地为低电平）
        .intr_type = GPIO_INTR_DISABLE,            // 中断类型：禁用中断（本程序采用任务定时轮询读取按键）
    };                                             // button_config 结构体初始化结束
    ESP_ERROR_CHECK(gpio_config(&led_config));     // 应用 LED GPIO 配置；参数 pGPIOConfig=&led_config（配置结构体指针），并用 ESP_ERROR_CHECK 校验返回值
    ESP_ERROR_CHECK(gpio_config(&button_config));  // 应用按键 GPIO 配置；参数 pGPIOConfig=&button_config（配置结构体指针），并校验返回值
    ESP_ERROR_CHECK(gpio_set_level(LED_GPIO, 0));  // 初始化 LED 引脚为低电平(灭)；参数 1: LED_GPIO(GPIO18)，参数 2: 0(低电平)，并校验返回值

    /*
     * 创建 FreeRTOS 消息队列
     * 参数 1 (uxQueueLength): 8                      —— 队列容量，最多缓存 8 个事件元素
     * 参数 2 (uxItemSize):    sizeof(button_event_t) —— 单个队列元素的字节大小
     * 返回值: 成功返回队列句柄，内存不足返回 NULL
     */
    button_queue = xQueueCreate(8, sizeof(button_event_t));
    ESP_ERROR_CHECK(button_queue != NULL ? ESP_OK : ESP_ERR_NO_MEM); // 校验队列创建结果：非 NULL 则通过(ESP_OK)，否则按内存不足(ESP_ERR_NO_MEM)报错
    /*
     * 创建按键检测任务
     * 参数 1 (pxTaskCode):    button_task —— 任务入口函数指针
     * 参数 2 (pcName):        "button"    —— 任务名称字符串（便于调试与追踪）
     * 参数 3 (usStackDepth):  3072        —— 任务栈大小（ESP-IDF 中单位为字节，此处 3072 字节）
     * 参数 4 (pvParameters):  NULL        —— 传给任务函数的参数指针（此处不传参）
     * 参数 5 (uxPriority):    5           —— 任务优先级（数值越大优先级越高，0 最低）
     * 参数 6 (pxCreatedTask): NULL        —— 用于接收新任务句柄的指针（不需要保存故传 NULL）
     * 返回值: pdPASS 表示创建成功
     */
    BaseType_t ret = xTaskCreate(button_task, "button", 3072, NULL, 5, NULL);
    ESP_ERROR_CHECK(ret == pdPASS ? ESP_OK : ESP_ERR_NO_MEM); // 校验 button_task 是否创建成功（pdPASS 对应 ESP_OK）
    /*
     * 创建 LED 控制任务
     * 参数 1 (pxTaskCode):    led_task —— 任务入口函数指针
     * 参数 2 (pcName):        "led"    —— 任务名称字符串
     * 参数 3 (usStackDepth):  3072     —— 任务栈大小（3072 字节）
     * 参数 4 (pvParameters):  NULL     —— 传给任务函数的参数指针（不传参）
     * 参数 5 (uxPriority):    5        —— 任务优先级（与按键任务同级）
     * 参数 6 (pxCreatedTask): NULL     —— 不需要保存任务句柄
     */
    ret = xTaskCreate(led_task, "led", 3072, NULL, 5, NULL);
    ESP_ERROR_CHECK(ret == pdPASS ? ESP_OK : ESP_ERR_NO_MEM); // 校验 led_task 是否创建成功
    ESP_LOGI(TAG, "Button and LED tasks started"); // 打印启动成功信息日志；参数 1: 日志标签 TAG，参数 2: 提示文本
}                                                  // app_main 函数体结束
