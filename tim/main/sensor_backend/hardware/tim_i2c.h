/**
 * @file tim_i2c.h
 * @brief I2C hardware layer for the TIM
 *
 * - Initialization and access of the I2C bus, TCA9548A and AT24C32E
 * - Persistent cache of sensor device handles
 * - i2c_script_ops_t for the I2C script runtime
 */
#pragma once
#include <sdkconfig.h>
#include <stdint.h>
#include <driver/i2c_master.h>
#include <transducer_services/tim/i2c_script.h>

/**
 * @brief Operation table passed to the I2C script runtime.
 *        Bundles script_i2c_write / script_i2c_read / script_delay_ms.
 */
extern const i2c_script_ops_t g_script_ops;

/** @brief Initialize the I2C bus master (also creates the TCA9548A and AT24C32E handles). */
void tim_i2c_master_init(void);

/**
 * @brief Get the I2C bus master handle.
 *        Exposed so that drivers in other components can share the bus.
 * @return Handle (NULL before tim_i2c_master_init)
 */
i2c_master_bus_handle_t tim_i2c_bus_get(void);

/**
 * @brief Select a port on the TCA9548A.
 * @param port 0-7: enable that port. 0xFF or more: disable all ports.
 */
void tca9548a_select(uint8_t port);

/**
 * @brief Read data from the AT24C32E at the given address.
 * @param addr  Start address (0-4095)
 * @param buf   Destination buffer
 * @param len   Number of bytes
 * @return 0 = success, -1 = error
 */
int at24c32e_read(uint16_t addr, uint8_t *buf, uint16_t len);

/**
 * @brief Probe a device address on the I2C bus (ACK check only).
 * @param addr 7-bit I2C address
 * @return true = device responded, false = no response
 */
bool tim_i2c_probe(uint8_t addr);

/**
 * @brief Get the persistent handle of a registered sensor.
 * @param addr 7-bit I2C address
 * @return Handle (NULL if not registered)
 */
i2c_master_dev_handle_t sensor_handle_get(uint8_t addr);

/**
 * @brief Register a persistent handle for a sensor device.
 *        Does nothing if already registered.
 * @param addr 7-bit I2C address
 */
void sensor_handle_register(uint8_t addr);

