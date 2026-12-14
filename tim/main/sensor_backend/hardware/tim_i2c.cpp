/**
 * @file tim_i2c.cpp
 * @brief I2C hardware layer for the TIM (implementation)
 */
#include <sdkconfig.h>
#include <esp_log.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <driver/i2c_master.h>
#include <transducer_services/tim/i2c_script.h>

#include "hw_config.h"
#include "tim_i2c.h"

static const char *TAG = "tim_i2c";

/* ============================================================
 * I2C bus and device handles
 * Created once at boot and reused.
 * ============================================================ */
static i2c_master_bus_handle_t g_i2c_bus    = NULL;
static i2c_master_dev_handle_t g_i2c_mux    = NULL;   /* TCA9548A */
static i2c_master_dev_handle_t g_i2c_eeprom = NULL;   /* AT24C32E */

/* ============================================================
 * Sensor device handle cache
 * Sensor addresses found by the boot-time scan are kept as persistent handles,
 * used by i2c_script_execute instead of adding/removing a device for each access.
 * ============================================================ */
#define MAX_SENSOR_ADDRS  16
static i2c_master_dev_handle_t g_sensor_handles[MAX_SENSOR_ADDRS] = {};
static uint8_t                 g_sensor_addrs[MAX_SENSOR_ADDRS]   = {};
static int                     g_sensor_handle_count               = 0;

/* ============================================================
 * Public API
 * ============================================================ */

i2c_master_dev_handle_t sensor_handle_get(uint8_t addr)
{
    for (int i = 0; i < g_sensor_handle_count; ++i) {
        if (g_sensor_addrs[i] == addr) return g_sensor_handles[i];
    }
    return NULL;
}

/* Register a device with a 7-bit address on the bus */
static esp_err_t add_device(uint8_t addr, i2c_master_dev_handle_t *dev)
{
    i2c_device_config_t cfg = {};
    cfg.dev_addr_length = I2C_ADDR_BIT_LEN_7;
    cfg.device_address  = addr;
    cfg.scl_speed_hz    = I2C_FREQ_HZ;
    return i2c_master_bus_add_device(g_i2c_bus, &cfg, dev);
}

void sensor_handle_register(uint8_t addr)
{
    if (sensor_handle_get(addr) != NULL) return;  /* Already registered */
    if (g_sensor_handle_count >= MAX_SENSOR_ADDRS) return;

    i2c_master_dev_handle_t dev;
    if (add_device(addr, &dev) == ESP_OK) {
        g_sensor_handles[g_sensor_handle_count] = dev;
        g_sensor_addrs[g_sensor_handle_count]   = addr;
        ++g_sensor_handle_count;
        ESP_LOGD(TAG, "registered persistent handle: 0x%02X", addr);
    }
}

void tim_i2c_master_init(void)
{
    i2c_master_bus_config_t cfg = {};
    cfg.i2c_port           = I2C_PORT;
    cfg.sda_io_num         = (gpio_num_t)I2C_SDA_PIN;
    cfg.scl_io_num         = (gpio_num_t)I2C_SCL_PIN;
    cfg.clk_source         = I2C_CLK_SRC_DEFAULT;
    cfg.glitch_ignore_cnt  = 7;
    cfg.flags.enable_internal_pullup = false;  /* The breakout boards have 10 kOhm pull-ups */
    ESP_ERROR_CHECK(i2c_new_master_bus(&cfg, &g_i2c_bus));

    /* TCA9548A device handle */
    ESP_ERROR_CHECK(add_device(TCA9548A_ADDR, &g_i2c_mux));

    /* AT24C32E device handle */
    ESP_ERROR_CHECK(add_device(AT24C32E_ADDR, &g_i2c_eeprom));
}

void tca9548a_select(uint8_t port)
{
    uint8_t cmd = (port < 8) ? (1u << port) : 0u;
    i2c_master_transmit(g_i2c_mux, &cmd, 1, 50);
}

int at24c32e_read(uint16_t addr, uint8_t *buf, uint16_t len)
{
    uint8_t reg[2] = { (uint8_t)(addr >> 8), (uint8_t)(addr & 0xFF) };
    esp_err_t err = i2c_master_transmit_receive(g_i2c_eeprom, reg, 2, buf, len, 50);
    return (err == ESP_OK) ? 0 : -1;
}

bool tim_i2c_probe(uint8_t addr)
{
    return (i2c_master_probe(g_i2c_bus, addr, 10) == ESP_OK);
}

i2c_master_bus_handle_t tim_i2c_bus_get(void)
{
    return g_i2c_bus;
}

/* ============================================================
 * I2C script runtime operations (passed to i2c_script_execute)
 * ============================================================ */

static int script_i2c_write(uint8_t dev_addr, const uint8_t *data, uint16_t len)
{
    i2c_master_dev_handle_t dev = sensor_handle_get(dev_addr);
    if (dev == NULL) {
        ESP_LOGW(TAG, "script_i2c_write: no persistent handle for 0x%02X", dev_addr);
        return -1;
    }
    esp_err_t err = i2c_master_transmit(dev, data, len, 50);
    return (err == ESP_OK) ? 0 : -1;
}

static int script_i2c_read(uint8_t dev_addr, uint8_t *buf, uint16_t len)
{
    i2c_master_dev_handle_t dev = sensor_handle_get(dev_addr);
    if (dev == NULL) {
        ESP_LOGW(TAG, "script_i2c_read: no persistent handle for 0x%02X", dev_addr);
        return -1;
    }
    esp_err_t err = i2c_master_receive(dev, buf, len, 50);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "i2c_read FAIL addr=0x%02X err=0x%x", dev_addr, err);
    }
    return (err == ESP_OK) ? 0 : -1;
}

static int script_i2c_write_read(uint8_t dev_addr,
                                 const uint8_t *wdata, uint16_t wlen,
                                 uint8_t *rbuf, uint16_t rlen)
{
    i2c_master_dev_handle_t dev = sensor_handle_get(dev_addr);
    if (dev == NULL) {
        ESP_LOGW(TAG, "script_i2c_write_read: no persistent handle for 0x%02X", dev_addr);
        return -1;
    }
    esp_err_t err = i2c_master_transmit_receive(dev, wdata, wlen, rbuf, rlen, 50);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "i2c_write_read FAIL addr=0x%02X err=0x%x", dev_addr, err);
    }
    return (err == ESP_OK) ? 0 : -1;
}

static void script_delay_ms(uint16_t ms)
{
    /* Ceiling division + 1 tick gives a guaranteed minimum wait regardless of HZ or ms:
     *   ticks = ceil(ms / tick_period_ms) + 1
     *         = (ms + portTICK_PERIOD_MS - 1) / portTICK_PERIOD_MS + 1   */
    TickType_t ticks = (ms + portTICK_PERIOD_MS - 1) / portTICK_PERIOD_MS + 1;
    vTaskDelay(ticks);
}

const i2c_script_ops_t g_script_ops = {
    .i2c_write      = script_i2c_write,
    .i2c_read       = script_i2c_read,
    .i2c_write_read = script_i2c_write_read,
    .delay_ms       = script_delay_ms,
};

