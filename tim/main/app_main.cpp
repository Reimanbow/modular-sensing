/**
 * @file app_main.cpp
 * @brief TIM entry point (ESP32-H2, Thread Sleepy End Device)
 *
 * Initializes NVS / event loop / netif, enables automatic light sleep,
 * brings up the Thread stack through thread_comm, and starts the TIM task.
 */
#include <esp_event.h>
#include <esp_log.h>
#include <esp_netif.h>
#include <esp_openthread_types.h>
#include <esp_vfs_eventfd.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <nvs_flash.h>
#include <sdkconfig.h>
#if CONFIG_PM_ENABLE
#include <esp_pm.h>
#endif
#if CONFIG_UART_OTA_ENABLE
#include <uart_ota.h>
#endif

#include <args/error_codes.h>
#include <thread_comm.h>

using namespace IEEE1451Dot0::Args;

static const char *TAG = "app_main";

/* thread_comm keeps pointers to these, so they must stay alive. */
static esp_openthread_platform_config_t s_platform_config;
static thread_comm_config_t             s_thread_config;

/* Native 802.15.4 radio of the ESP32-H2 */
static void init_thread_config(void)
{
    s_platform_config = {};
    s_platform_config.radio_config.radio_mode               = RADIO_MODE_NATIVE;
    s_platform_config.host_config.host_connection_mode      = HOST_CONNECTION_MODE_NONE;
    s_platform_config.port_config.storage_partition_name    = "nvs";
    s_platform_config.port_config.netif_queue_size          = 32;
    s_platform_config.port_config.task_queue_size           = 32;

    s_thread_config = {};
    s_thread_config.platform_config = &s_platform_config;
}

extern void tim_task(void *arg);

extern "C" void app_main(void)
{
#if CONFIG_UART_OTA_ENABLE
    /* Start the update path first, so updates work even if later initialization fails. */
    ESP_ERROR_CHECK(uart_ota_start());
#endif

    esp_vfs_eventfd_config_t eventfd_config = { .max_fds = 3 };
    ESP_ERROR_CHECK(esp_vfs_eventfd_register(&eventfd_config));
    ESP_ERROR_CHECK(nvs_flash_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    ESP_ERROR_CHECK(esp_netif_init());

#if CONFIG_PM_ENABLE
    /* Automatic light sleep while all tasks are idle. Must be configured
     * before OpenThread starts. The CPU frequency is not scaled
     * (same as ESP-IDF ot_sleepy_device/light_sleep). */
    esp_pm_config_t pm_config = {
        .max_freq_mhz       = CONFIG_ESP_DEFAULT_CPU_FREQ_MHZ,
        .min_freq_mhz       = CONFIG_ESP_DEFAULT_CPU_FREQ_MHZ,
        .light_sleep_enable = true,
    };
    ESP_ERROR_CHECK(esp_pm_configure(&pm_config));
    ESP_LOGI(TAG, "Auto light sleep enabled");
#endif

    init_thread_config();
    thread_comm_set_config(&s_thread_config);
    UInt16 err = thread_comm_get_comm()->init();
    if (get_error_enum(err) != ErrorEnum::NO_ERROR) {
        ESP_LOGE(TAG, "Thread init failed: 0x%04x", err);
        return;
    }

    ESP_LOGI(TAG, "=== IEEE 1451.0 TIM ===");
    xTaskCreate(tim_task, "tim", 8192, nullptr, 5, nullptr);
}
