/**
 * @file tim_uuid.cpp
 * @brief Load the TIM UUID from NVS / generate it from the MAC address
 */
#include <sdkconfig.h>   /* Settle the CONFIG_* macros before evaluating #if */
#include <string.h>
#include <esp_log.h>
#include <esp_mac.h>
#include <nvs.h>
#include <nvs_flash.h>

#include "tim_uuid.h"

static const char *TAG = "tim_uuid";

void load_or_generate_tim_uuid(IEEE1451Dot0::Args::UUID *out)
{
    nvs_handle_t h = 0;
    esp_err_t err = nvs_open("ieee1451", NVS_READWRITE, &h);
    if (err == ESP_OK) {
        size_t len = sizeof(IEEE1451Dot0::Args::UUID);
        if (nvs_get_blob(h, "tim_uuid", out, &len) == ESP_OK &&
            len == sizeof(IEEE1451Dot0::Args::UUID)) {
            ESP_LOGI(TAG, "TIM UUID loaded from NVS");
            nvs_close(h);
            return;
        }
    }

    /* Not in NVS -> generate from the IEEE 802.15.4 MAC address */
    uint8_t mac[8] = {};
    esp_read_mac(mac, ESP_MAC_IEEE802154);
    memset(out, 0, sizeof(IEEE1451Dot0::Args::UUID));
    memcpy(out->geolocation, mac, sizeof(out->geolocation));
    out->time[3] = mac[6];
    out->time[4] = mac[7];

    if (h != 0) {
        nvs_set_blob(h, "tim_uuid", out, sizeof(IEEE1451Dot0::Args::UUID));
        nvs_commit(h);
        nvs_close(h);
    }
    ESP_LOGI(TAG, "TIM UUID generated from MAC and saved to NVS");
}

