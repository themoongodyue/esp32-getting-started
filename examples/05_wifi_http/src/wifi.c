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

/* 事件组标志位：第 0 位表示已连上 Wi-Fi 且成功拿到 IP 地址 */
#define WIFI_CONNECTED_BIT BIT0

static const char *TAG = "wifi";

/* FreeRTOS 事件组：用于在后台事件回调与主任务之间同步 Wi-Fi 连接状态 */
static EventGroupHandle_t wifi_events;

/* 当前获取到的 IPv4 地址；未连接或断线时为 0 */
static esp_ip4_addr_t current_ip;

/* 自旋锁：保护多任务并发读写 current_ip（事件循环任务写，业务任务读） */
static portMUX_TYPE ip_lock = portMUX_INITIALIZER_UNLOCKED;

/**
 * @brief Wi-Fi 与 IP 统一事件回调函数（运行在 ESP-IDF 默认事件循环任务中）
 *
 * 负责驱动整个连接状态机：
 *   STA 启动 -> 发起连接 -> 拿到 IP（置位已连接标志）
 *                       -> 断开连接（清零标志与 IP，并自动重连）
 */
static void on_wifi_event(void *arg, esp_event_base_t base,
                          int32_t event_id, void *event_data)
{
    (void)arg;
    if (base == WIFI_EVENT && event_id == WIFI_EVENT_STA_START) {
        /* Wi-Fi STA 模式启动完成，开始向路由器/AP 发起连接 */
        ESP_ERROR_CHECK(esp_wifi_connect());
    } else if (base == WIFI_EVENT && event_id == WIFI_EVENT_STA_DISCONNECTED) {
        /* Wi-Fi 断开（或连接失败）：清除已连接标志并清空缓存 IP */
        xEventGroupClearBits(wifi_events, WIFI_CONNECTED_BIT);
        portENTER_CRITICAL(&ip_lock);
        current_ip.addr = 0;
        portEXIT_CRITICAL(&ip_lock);
        ESP_LOGW(TAG, "Disconnected; reconnecting...");
        /* 自动触发重连 */
        ESP_ERROR_CHECK(esp_wifi_connect());
    } else if (base == IP_EVENT && event_id == IP_EVENT_STA_GOT_IP) {
        /* DHCP 成功分配到 IPv4 地址：保存 IP 并置位已连接标志，唤醒等待中的任务 */
        ip_event_got_ip_t *event = (ip_event_got_ip_t *)event_data;
        portENTER_CRITICAL(&ip_lock);
        current_ip = event->ip_info.ip;
        portEXIT_CRITICAL(&ip_lock);
        xEventGroupSetBits(wifi_events, WIFI_CONNECTED_BIT);
        ESP_LOGI(TAG, "Got IP: " IPSTR, IP2STR(&event->ip_info.ip));
    }
}

/**
 * @brief 初始化网络协议栈与 Wi-Fi（STA 模式）并启动连接流程
 * @note 只需调用一次；该函数是非阻塞的，实际连接与拿 IP 在后台事件循环中完成
 */
void wifi_start(void)
{
    /* 1. 创建事件组：必须在注册回调之前创建，避免回调触发时句柄尚未就绪 */
    wifi_events = xEventGroupCreate();
    ESP_ERROR_CHECK(wifi_events != NULL ? ESP_OK : ESP_ERR_NO_MEM);

    /* 2. 初始化 NVS 闪存：Wi-Fi 驱动依赖 NVS 存储射频校准数据与配置 */
    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        /* NVS 分区已满或版本不兼容时，擦除后重新初始化 */
        ESP_ERROR_CHECK(nvs_flash_erase());
        err = nvs_flash_init();
    }
    ESP_ERROR_CHECK(err);

    /* 3. 初始化底层 TCP/IP 协议栈（lwIP）与默认系统事件循环 */
    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());

    /* 4. 创建默认的 Wi-Fi Station 网络接口，把 Wi-Fi 驱动与 TCP/IP 栈绑定 */
    esp_netif_t *netif = esp_netif_create_default_wifi_sta();
    ESP_ERROR_CHECK(netif != NULL ? ESP_OK : ESP_ERR_NO_MEM);

    /* 5. 使用默认参数初始化 Wi-Fi 驱动 */
    wifi_init_config_t init_config = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&init_config));

    /* 6. 注册事件监听：监听所有 WIFI_EVENT，以及 IP_EVENT 中的获取 IP 事件 */
    ESP_ERROR_CHECK(esp_event_handler_register(
        WIFI_EVENT, ESP_EVENT_ANY_ID, on_wifi_event, NULL));
    ESP_ERROR_CHECK(esp_event_handler_register(
        IP_EVENT, IP_EVENT_STA_GOT_IP, on_wifi_event, NULL));

    /* 7. 配置要连接的 Wi-Fi 信息（此处为 Wokwi 仿真器的开放热点） */
    wifi_config_t config = {
        .sta = {
            .ssid = "Wokwi-GUEST",
            .password = "",
            .threshold.authmode = WIFI_AUTH_OPEN, /* 最低允许开放无密码认证 */
        },
    };
    /* 设为 Station（客户端）模式 -> 写入配置 -> 启动 Wi-Fi（会触发 WIFI_EVENT_STA_START） */
    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &config));
    ESP_ERROR_CHECK(esp_wifi_start());
}

/**
 * @brief 阻塞等待直到 Wi-Fi 连接并拿到 IP，或等待超时
 * @param timeout_ms 最长等待时间（毫秒）
 * @return true 表示已连接就绪，false 表示超时仍未连接
 */
bool wifi_wait_connected(uint32_t timeout_ms)
{
    /*
     * xEventGroupWaitBits 参数说明：
     * - xClearOnExit = pdFALSE：退出时不清除 WIFI_CONNECTED_BIT，保持“已连接”状态
     * - xWaitForAllBits = pdTRUE：等待指定的所有位都被置位（这里只有 1 位）
     */
    EventBits_t bits = xEventGroupWaitBits(wifi_events, WIFI_CONNECTED_BIT,
        pdFALSE, pdTRUE, pdMS_TO_TICKS(timeout_ms));
    return (bits & WIFI_CONNECTED_BIT) != 0;
}

/**
 * @brief 非阻塞查询当前是否已连上 Wi-Fi 并拿到 IP
 */
bool wifi_is_connected(void)
{
    return (xEventGroupGetBits(wifi_events) & WIFI_CONNECTED_BIT) != 0;
}

/**
 * @brief 线程安全地获取当前 IPv4 地址字符串（未连接时输出 "OFFLINE"）
 * @param output      输出字符串缓冲区
 * @param output_size 缓冲区大小（字节）
 */
void wifi_get_ip(char *output, size_t output_size)
{
    /* 在临界区内快速拷贝一份 IP 快照，避免格式化字符串期间长时间关中断/持锁 */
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
