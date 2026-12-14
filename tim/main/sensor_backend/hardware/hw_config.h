/**
 * @file hw_config.h
 * @brief Hardware constants (pins, addresses, sizes)
 *
 * Pin, frequency and multiplexer address come from menuconfig; the rest are fixed.
 */
#pragma once

#include <sdkconfig.h>

/* ============================================================
 * I2C bus settings (menuconfig: TIM application -> I2C bus)
 * ============================================================ */
#define I2C_SCL_PIN         CONFIG_IEEE1451_TIM_I2C_SCL_PIN
#define I2C_SDA_PIN         CONFIG_IEEE1451_TIM_I2C_SDA_PIN
#define I2C_PORT            I2C_NUM_0
#define I2C_FREQ_HZ         CONFIG_IEEE1451_TIM_I2C_FREQ_HZ

/* ============================================================
 * I2C device addresses
 * ============================================================ */
#define TCA9548A_ADDR       CONFIG_IEEE1451_TIM_TCA9548A_ADDR  /* TCA9548A I2C multiplexer */
#define AT24C32E_ADDR       0x50    /* Sensor module EEPROM (fixed) */
#define EEPROM_SIZE         4096    /* AT24C32E: 4KB */

/* ============================================================
 * Maximum number of modules
 * Matches the number of TCA9548A ports.
 * ============================================================ */
#define MAX_SENSOR_MODULES  8
