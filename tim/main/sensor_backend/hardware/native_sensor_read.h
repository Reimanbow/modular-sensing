/**
 * @file native_sensor_read.h
 * @brief Hardcoded sensor READ, for comparison with the I2C script runtime
 *
 * Built only when CONFIG_IEEE1451_TIM_READ_NATIVE is set. The sensor is fixed
 * at build time (CONFIG_IEEE1451_TIM_NATIVE_*). Each driver issues the same
 * I2C transactions, waits, polling intervals and timeouts as the module's
 * SCRIPT_READ, and returns the same 8-byte big-endian raw value as END rN,
 * so the NCAP decodes it unchanged. Scan, TEDS, INIT and channel mapping are
 * shared with the script backend; only the READ body differs.
 */
#pragma once
#include <stdint.h>

/**
 * @brief Read one channel of the build-time selected sensor.
 *        The TCA9548A port must already be selected.
 * @param local_ch_id Channel within the module (1-based)
 * @param out         Destination buffer
 * @param cap         Capacity of out
 * @param out_len     Number of bytes written
 * @return I2C_SCRIPT_OK or an I2C_SCRIPT_ERR_* code
 */
int native_sensor_read(uint8_t local_ch_id, uint8_t *out, uint16_t cap,
                       uint16_t *out_len);
