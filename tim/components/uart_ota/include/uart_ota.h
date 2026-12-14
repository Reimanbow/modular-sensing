/**
 * @file uart_ota.h
 * @brief Receive an application image over UART while the app runs and write it to the inactive slot
 *
 * Protocol and host tool: tools/uart_ota.py, docs/ota.md
 */
#pragma once

#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * Install the UART driver and start the receiver task.
 * Call it first in app_main, so updates still work if later initialization fails.
 * A new image is marked valid only by CONFIRM from the host (until then it can roll back).
 *
 * @return ESP_OK / ESP_ERR_INVALID_STATE (already started or UART driver installed) / other driver errors
 */
esp_err_t uart_ota_start(void);

#ifdef __cplusplus
}
#endif
