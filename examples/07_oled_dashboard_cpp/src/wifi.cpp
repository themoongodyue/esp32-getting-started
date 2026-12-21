#include "wifi.hpp"

#include <algorithm>  // std::min
#include <cstdio>     // std::snprintf
#include <cstring>    // std::memcpy

#include "esp_err.h"    // ESP_ERROR_CHECK
#include "esp_log.h"    // ESP_LOGI / ESP_LOGW
#include "esp_netif.h"  // ESP-NETIF 网络接口与 IPSTR / IP2STR 格式化宏
#include "esp_wifi.h"   // ESP-IDF Wi-Fi 驱动 API
#include "nvs_flash.h"  // Wi-Fi 射频校准参数依赖 NVS（非易失性存储）

namespace dashboard {
namespace {

constexpr const char *kTag = "wifi";  // ESP_LOG 日志模块标签

/**
 * @brief 将 std::string_view 安全拷贝到定长 uint8_t 数组并保证以 '\0' 结尾
 *
 * ESP-IDF 的 wifi_config_t 中 ssid/password 字段类型为 uint8_t[32]/uint8_t[64]，
 * 使用模板自动推导数组长度 N，可防止越界并避免手动写 sizeof。
 */
template <std::size_t N>
void copy_to_c_array(uint8_t (&dest)[N], std::string_view src) {
    const std::size_t count = std::min(src.size(), N - 1);
    std::memcpy(dest, src.data(), count);
    dest[count] = '\0';
}

}  // namespace

WifiManager::~WifiManager() {
    // 必须先注销事件回调，确保不再有异步回调访问本对象，最后再删除事件组
    if (ip_handler_ != nullptr) {
        esp_event_handler_instance_unregister(IP_EVENT, IP_EVENT_STA_GOT_IP, ip_handler_);
        ip_handler_ = nullptr;
    }
    if (wifi_handler_ != nullptr) {
        esp_event_handler_instance_unregister(WIFI_EVENT, ESP_EVENT_ANY_ID, wifi_handler_);
        wifi_handler_ = nullptr;
    }
    if (events_ != nullptr) {
        vEventGroupDelete(events_);
        events_ = nullptr;
    }
}

void WifiManager::event_trampoline(void *arg, esp_event_base_t base,
                                   int32_t event_id, void *event_data) {
    static_cast<WifiManager *>(arg)->handle_event(base, event_id, event_data);
}

void WifiManager::handle_event(esp_event_base_t base, int32_t event_id, void *event_data) {
    if (base == WIFI_EVENT && event_id == WIFI_EVENT_STA_START) {
        // Wi-Fi STA 启动完成后立即发起首次连接
        ESP_ERROR_CHECK(esp_wifi_connect());
    } else if (base == WIFI_EVENT && event_id == WIFI_EVENT_STA_DISCONNECTED) {
        // 断线时清除联网标志与 IP 缓存，并自动尝试重连
        xEventGroupClearBits(events_, kConnectedBit);
        current_ip_.store(0, std::memory_order_relaxed);
        ESP_LOGW(kTag, "Disconnected; reconnecting...");
        ESP_ERROR_CHECK(esp_wifi_connect());
    } else if (base == IP_EVENT && event_id == IP_EVENT_STA_GOT_IP) {
        // DHCP 分配到 IPv4 后，原子写入 IP 并置位联网标志
        const auto *event = static_cast<const ip_event_got_ip_t *>(event_data);
        current_ip_.store(event->ip_info.ip.addr, std::memory_order_relaxed);
        xEventGroupSetBits(events_, kConnectedBit);
        ESP_LOGI(kTag, "Got IP: " IPSTR, IP2STR(&event->ip_info.ip));
    }
}

void WifiManager::start(const WifiConfig &config) {
    // 1. 先创建事件组，保证后续事件回调一旦触发即可安全操作 events_
    events_ = xEventGroupCreate();
    ESP_ERROR_CHECK(events_ != nullptr ? ESP_OK : ESP_ERR_NO_MEM);

    // 2. 初始化 NVS（Wi-Fi PHY/RF 校准数据与配置依赖 NVS 分区）
    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        // 分区已满或格式升级时擦除后重建
        ESP_ERROR_CHECK(nvs_flash_erase());
        err = nvs_flash_init();
    }
    ESP_ERROR_CHECK(err);

    // 3. 初始化底层 TCP/IP 协议栈与系统默认事件循环，并创建默认 STA 网卡
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    esp_netif_t *netif = esp_netif_create_default_wifi_sta();
    ESP_ERROR_CHECK(netif != nullptr ? ESP_OK : ESP_ERR_NO_MEM);

    // 4. 按默认配置初始化 Wi-Fi 驱动
    wifi_init_config_t init_config = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&init_config));

    // 5. 注册 Wi-Fi 链路事件与 DHCP 获取 IP 事件回调，传入 this 作为上下文参数
    ESP_ERROR_CHECK(esp_event_handler_instance_register(
        WIFI_EVENT, ESP_EVENT_ANY_ID, &WifiManager::event_trampoline, this, &wifi_handler_));
    ESP_ERROR_CHECK(esp_event_handler_instance_register(
        IP_EVENT, IP_EVENT_STA_GOT_IP, &WifiManager::event_trampoline, this, &ip_handler_));

    // 6. 填充 STA 目标热点配置（零初始化后逐字段赋值，兼容 C++ 严格初始化规则）
    wifi_config_t wifi_cfg{};
    copy_to_c_array(wifi_cfg.sta.ssid, config.ssid);
    copy_to_c_array(wifi_cfg.sta.password, config.password);
    wifi_cfg.sta.threshold.authmode = config.auth_mode;

    // 7. 设为 STA 模式、应用配置并启动 Wi-Fi（启动成功后会触发 WIFI_EVENT_STA_START）
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &wifi_cfg));
    ESP_ERROR_CHECK(esp_wifi_start());
}

bool WifiManager::wait_connected(uint32_t timeout_ms) const {
    const EventBits_t bits = xEventGroupWaitBits(
        events_, kConnectedBit, pdFALSE, pdTRUE, pdMS_TO_TICKS(timeout_ms));
    return (bits & kConnectedBit) != 0;
}

bool WifiManager::is_connected() const {
    return (xEventGroupGetBits(events_) & kConnectedBit) != 0;
}

void WifiManager::format_ip(std::span<char> output) const {
    if (output.empty()) {
        return;
    }

    // 原子读取 32 位 IPv4 快照：因为单次读取 32 位原子值不会撕裂，
    // 无需加自旋锁（portMUX）即可避免与事件任务的数据竞争
    esp_ip4_addr_t snapshot{};
    snapshot.addr = current_ip_.load(std::memory_order_relaxed);
    if (snapshot.addr == 0) {
        std::snprintf(output.data(), output.size(), "OFFLINE");
    } else {
        std::snprintf(output.data(), output.size(), IPSTR, IP2STR(&snapshot));
    }
}

}  // namespace dashboard
