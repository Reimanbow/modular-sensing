/**
 * @file app_main.cpp
 * @brief NCAP entry point (M5Stack CoreS3 + ESP32-H2 RCP)
 *
 * Initializes NVS / event loop / netif, brings up the Thread stack through
 * thread_comm, and starts the NCAP task.
 */
#include <driver/gpio.h>
#include <esp_event.h>
#include <esp_log.h>
#include <esp_netif.h>
#include <esp_openthread_types.h>
#include <esp_vfs_eventfd.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <nvs_flash.h>
#include <sdkconfig.h>

#include <args/error_codes.h>
#include <thread_comm.h>

#include "ncap_events.h"
#if CONFIG_IEEE1451_NCAP_DISPLAY
#include "ncap_display.h"
#endif

using namespace IEEE1451Dot0::Args;

static const char *TAG = "app_main";

/* ESP32-H2 RCP connected over UART (CoreS3 Port C) */
#define RCP_UART_PORT    UART_NUM_1
#define RCP_UART_BAUD    460800
#define RCP_UART_RX_PIN  GPIO_NUM_10
#define RCP_UART_TX_PIN  GPIO_NUM_17
#define RCP_RESET_PIN    GPIO_NUM_7

/* thread_comm keeps pointers to these, so they must stay alive. */
static esp_openthread_platform_config_t s_platform_config;
static thread_comm_config_t             s_thread_config;

/* Spinel over UART to the ESP32-H2 RCP */
static void init_thread_config(void)
{
    s_platform_config = {};
    esp_openthread_radio_config_t &radio = s_platform_config.radio_config;
    radio.radio_mode                       = RADIO_MODE_UART_RCP;
    radio.radio_uart_config.port           = RCP_UART_PORT;
    radio.radio_uart_config.rx_pin         = RCP_UART_RX_PIN;
    radio.radio_uart_config.tx_pin         = RCP_UART_TX_PIN;
    uart_config_t &uart = radio.radio_uart_config.uart_config;
    uart.baud_rate  = RCP_UART_BAUD;
    uart.data_bits  = UART_DATA_8_BITS;
    uart.parity     = UART_PARITY_DISABLE;
    uart.stop_bits  = UART_STOP_BITS_1;
    uart.flow_ctrl  = UART_HW_FLOWCTRL_DISABLE;
    uart.source_clk = UART_SCLK_DEFAULT;

    s_platform_config.host_config.host_connection_mode   = HOST_CONNECTION_MODE_NONE;
    s_platform_config.port_config.storage_partition_name = "nvs";
    s_platform_config.port_config.netif_queue_size       = 32;
    s_platform_config.port_config.task_queue_size        = 32;

    s_thread_config = {};
    s_thread_config.platform_config = &s_platform_config;
}

/* Reset the external ESP32-H2 RCP before starting Spinel. */
static void reset_rcp(void)
{
    const gpio_config_t en_config = {
        .pin_bit_mask = (1ULL << RCP_RESET_PIN),
        .mode         = GPIO_MODE_OUTPUT,
        .pull_up_en   = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type    = GPIO_INTR_DISABLE,
    };
    gpio_config(&en_config);
    gpio_set_level(RCP_RESET_PIN, 0);
    vTaskDelay(pdMS_TO_TICKS(100));
    gpio_set_level(RCP_RESET_PIN, 1);
    vTaskDelay(pdMS_TO_TICKS(500));
}

extern void ncap_task(void *arg);

extern "C" void app_main(void)
{
#if CONFIG_IEEE1451_NCAP_DISPLAY
    /* Start first so that the role changes during Thread start-up are shown. */
    ncap_display_start();
#endif

    esp_vfs_eventfd_config_t eventfd_config = { .max_fds = 3 };
    ESP_ERROR_CHECK(esp_vfs_eventfd_register(&eventfd_config));
    ESP_ERROR_CHECK(nvs_flash_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    ESP_ERROR_CHECK(esp_netif_init());

    reset_rcp();

    thread_comm_set_role_callback([](thread_comm_device_role_t role) {
        ncap_event_post_role(static_cast<uint8_t>(role));
    });
    init_thread_config();
    thread_comm_set_config(&s_thread_config);
    UInt16 err = thread_comm_get_comm()->init();
    if (get_error_enum(err) != ErrorEnum::NO_ERROR) {
        ESP_LOGE(TAG, "Thread init failed: 0x%04x", err);
        return;
    }

    ESP_LOGI(TAG, "=== IEEE 1451.0 NCAP ===");
    xTaskCreate(ncap_task, "ncap", 8192, nullptr, 5, nullptr);
}
