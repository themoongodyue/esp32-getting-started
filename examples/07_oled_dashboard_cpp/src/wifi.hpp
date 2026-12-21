#pragma once

#include <atomic>       // std::atomic：跨 FreeRTOS 任务无锁安全读写 IPv4 地址
#include <cstdint>      // uint32_t、int32_t
#include <span>         // std::span（C++20）：安全传递“缓冲区指针+长度”，替代 (char*, size_t)
#include <string_view>  // 只读字符串视图，避免动态内存分配

#include "esp_event.h"           // ESP-IDF 事件循环与事件回调句柄
#include "esp_wifi_types.h"      // Wi-Fi 认证模式枚举 wifi_auth_mode_t
#include "freertos/FreeRTOS.h"   // FreeRTOS 基础定义（BIT0 等）
#include "freertos/event_groups.h"  // FreeRTOS 事件组（用于等待/查询联网状态）

namespace dashboard {

/**
 * @brief Wi-Fi Station（客户端）连接配置
 *
 * 默认连接到 Wokwi 仿真环境自带的开放热点 "Wokwi-GUEST"；
 * 部署到实体板时，可在调用 start() 时传入实际路由器的 SSID、密码与认证模式。
 */
struct WifiConfig {
    std::string_view ssid = "Wokwi-GUEST";          // 目标 Wi-Fi 名称
    std::string_view password = "";                 // 目标 Wi-Fi 密码（开放网络为空）
    wifi_auth_mode_t auth_mode = WIFI_AUTH_OPEN;    // 最低安全认证门槛
};

/**
 * @brief ESP32 Wi-Fi Station 管理器
 *
 * 设计要点：
 * 1. 使用 ESP-IDF 新版 `esp_event_handler_instance_register` 注册回调，并通过
 *    `static` 跳板函数 + `this` 指针把 C 风格回调桥接到 C++ 成员函数；
 * 2. 析构时自动反注册事件回调并释放 FreeRTOS 事件组（RAII）；
 * 3. 通过 `std::atomic<uint32_t>` 在事件回调任务与仪表盘刷新任务间无锁共享当前 IPv4 地址。
 */
class WifiManager {
public:
    WifiManager() = default;
    ~WifiManager();

    // 回调注册直接绑定了本对象的 `this` 指针，因此禁止拷贝与移动，避免悬垂指针
    WifiManager(const WifiManager &) = delete;
    WifiManager &operator=(const WifiManager &) = delete;
    WifiManager(WifiManager &&) = delete;
    WifiManager &operator=(WifiManager &&) = delete;

    /**
     * @brief 初始化 NVS、网络协议栈、默认事件循环与 Wi-Fi STA，并启动异步连接
     * @param config Wi-Fi 接入配置（默认连接 Wokwi-GUEST）
     * @note 仅应调用一次；对象生命周期必须覆盖整个 Wi-Fi 运行期间
     */
    void start(const WifiConfig &config = {});

    /**
     * @brief 阻塞等待直到获取 IP 地址或超时
     * @param timeout_ms 最大等待毫秒数
     * @return true 表示已连上并拿到 IP，false 表示超时未连上
     */
    bool wait_connected(uint32_t timeout_ms) const;

    /**
     * @brief 非阻塞查询当前是否已连接 Wi-Fi 并持有有效 IP
     */
    bool is_connected() const;

    /**
     * @brief 将当前 IPv4 地址格式化写入调用方提供的字符缓冲区（未联网时写入 "OFFLINE"）
     * @param output 目标字符缓冲区视图（至少 16 字节即可容纳 "255.255.255.255\0"）
     */
    void format_ip(std::span<char> output) const;

private:
    // C/C++ 桥接跳板函数：ESP-IDF C 事件接口只接收普通函数指针，
    // 注册时将 `this` 传入 arg，触发时再强转回 WifiManager* 调用成员函数
    static void event_trampoline(void *arg, esp_event_base_t base,
                                 int32_t event_id, void *event_data);

    // 实际的 Wi-Fi / IP 事件分发处理逻辑（运行在 ESP-IDF 默认事件任务上下文中）
    void handle_event(esp_event_base_t base, int32_t event_id, void *event_data);

    static constexpr EventBits_t kConnectedBit = BIT0;  // 事件组第 0 位：1=已获取 IP，0=离线

    EventGroupHandle_t events_{nullptr};                    // 同步联网状态的 FreeRTOS 事件组
    esp_event_handler_instance_t wifi_handler_{nullptr};    // WIFI_EVENT 回调注册实例句柄
    esp_event_handler_instance_t ip_handler_{nullptr};      // IP_EVENT 回调注册实例句柄
    std::atomic<uint32_t> current_ip_{0};                   // 当前 IPv4 地址（网络字节序，0 表示离线）
};

}  // namespace dashboard
