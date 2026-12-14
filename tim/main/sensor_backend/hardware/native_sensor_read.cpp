/**
 * @file native_sensor_read.cpp
 * @brief Hardcoded sensor READ, for comparison with the I2C script runtime
 *
 * Each driver mirrors the SCRIPT_READ in teds/sensors/<sensor>/euasteds_ch*.asm
 * step by step: same transactions, same 50 ms I2C timeout, same delay
 * rounding, and the same polling loop (interval, timeout, condition).
 */
#include <sdkconfig.h>
#include <stdint.h>
#include <esp_log.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <driver/i2c_master.h>

#include <transducer_services/tim/i2c_script.h>

#include "tim_i2c.h"
#include "native_sensor_read.h"

static const char *TAG = "native_read";

#define I2C_TIMEOUT_MS 50

/* ============================================================
 * Primitives (same behaviour as g_script_ops in tim_i2c.cpp)
 * ============================================================ */

[[maybe_unused]] static void delay_ms(uint16_t ms)
{
    /* Same rounding as script_delay_ms: ceil(ms / tick) + 1 ticks */
    vTaskDelay((ms + portTICK_PERIOD_MS - 1) / portTICK_PERIOD_MS + 1);
}

[[maybe_unused]] static int wr(uint8_t addr, const uint8_t *w, uint16_t wn)
{
    i2c_master_dev_handle_t dev = sensor_handle_get(addr);
    if (dev == NULL) return I2C_SCRIPT_ERR_IO;
    return i2c_master_transmit(dev, w, wn, I2C_TIMEOUT_MS) == ESP_OK
               ? I2C_SCRIPT_OK : I2C_SCRIPT_ERR_IO;
}

[[maybe_unused]] static int rd(uint8_t addr, uint8_t *r, uint16_t rn)
{
    i2c_master_dev_handle_t dev = sensor_handle_get(addr);
    if (dev == NULL) return I2C_SCRIPT_ERR_IO;
    return i2c_master_receive(dev, r, rn, I2C_TIMEOUT_MS) == ESP_OK
               ? I2C_SCRIPT_OK : I2C_SCRIPT_ERR_IO;
}

static int wrrd(uint8_t addr, const uint8_t *w, uint16_t wn, uint8_t *r, uint16_t rn)
{
    i2c_master_dev_handle_t dev = sensor_handle_get(addr);
    if (dev == NULL) return I2C_SCRIPT_ERR_IO;
    return i2c_master_transmit_receive(dev, w, wn, r, rn, I2C_TIMEOUT_MS) == ESP_OK
               ? I2C_SCRIPT_OK : I2C_SCRIPT_ERR_IO;
}

static uint64_t be(const uint8_t *p, uint16_t n)
{
    uint64_t v = 0;
    for (uint16_t i = 0; i < n; i++) v = (v << 8) | p[i];
    return v;
}

/* Same as END rN: 8 bytes, big-endian */
static int put_be64(uint64_t v, uint8_t *out, uint16_t cap, uint16_t *out_len)
{
    if (cap < 8) return I2C_SCRIPT_ERR_BUF_FULL;
    for (int i = 0; i < 8; i++) out[i] = (uint8_t)(v >> (8 * (7 - i)));
    *out_len = 8;
    return I2C_SCRIPT_OK;
}

#if CONFIG_IEEE1451_TIM_NATIVE_ADS1115_TMP36 || CONFIG_IEEE1451_TIM_NATIVE_DS2484_DS18B20
/* Same loop as POLL mask_eq: read, test (v & mask) == expected, then wait
 * min(interval, timeout - elapsed) until timeout. w == NULL means plain READ. */
static int poll_mask_eq(uint16_t interval, uint16_t timeout, uint64_t mask, uint64_t expected,
                        uint8_t addr, const uint8_t *w, uint16_t wn, uint16_t rn)
{
    uint16_t elapsed = 0;
    for (;;) {
        uint8_t r[8];
        int rc = w ? wrrd(addr, w, wn, r, rn) : rd(addr, r, rn);
        if (rc) return rc;
        if ((be(r, rn) & mask) == expected) return I2C_SCRIPT_OK;
        if (elapsed >= timeout || !interval) return I2C_SCRIPT_ERR_POLL_TIMEOUT;
        uint16_t wait = (uint16_t)((timeout - elapsed) < interval ? timeout - elapsed : interval);
        delay_ms(wait);
        elapsed = (uint16_t)(elapsed + wait);
    }
}
#endif

/* ============================================================
 * Drivers
 * ============================================================ */

#if CONFIG_IEEE1451_TIM_NATIVE_MCP9808
/* teds/sensors/mcp9808/euasteds_ch1.asm */
static int read_mcp9808(uint8_t, uint8_t *out, uint16_t cap, uint16_t *out_len)
{
    static const uint8_t reg_ta[] = { 0x05 };
    uint8_t r[2];
    int rc = wrrd(0x18, reg_ta, sizeof(reg_ta), r, sizeof(r));
    if (rc) return rc;
    return put_be64(be(r, 2) & 0xfff, out, cap, out_len);
}
#endif

#if CONFIG_IEEE1451_TIM_NATIVE_SHT30
/* CRC-8, poly 0x31, init 0xFF, no reflection, xorout 0 */
static uint8_t sht30_crc8(const uint8_t *p, uint8_t n)
{
    uint8_t crc = 0xff;
    for (uint8_t i = 0; i < n; i++) {
        crc ^= p[i];
        for (int b = 0; b < 8; b++)
            crc = (crc & 0x80) ? (uint8_t)((crc << 1) ^ 0x31) : (uint8_t)(crc << 1);
    }
    return crc;
}

/* teds/sensors/sht30/euasteds_ch1.asm (temperature), euasteds_ch2.asm (humidity) */
static int read_sht30(uint8_t local_ch_id, uint8_t *out, uint16_t cap, uint16_t *out_len)
{
    static const uint8_t meas_high_no_stretch[] = { 0x24, 0x00 };
    uint8_t r[6];
    int rc = wr(0x44, meas_high_no_stretch, sizeof(meas_high_no_stretch));
    if (rc) return rc;
    delay_ms(15);
    rc = rd(0x44, r, sizeof(r));
    if (rc) return rc;
    if (sht30_crc8(&r[0], 2) != r[2] || sht30_crc8(&r[3], 2) != r[5])
        return I2C_SCRIPT_ERR_VERIFY;
    uint16_t t = (uint16_t)be(&r[0], 2), h = (uint16_t)be(&r[3], 2);
    if (local_ch_id == 1) return put_be64(t, out, cap, out_len);
    if (local_ch_id == 2) return put_be64(h, out, cap, out_len);
    return I2C_SCRIPT_ERR_FORMAT;
}
#endif

#if CONFIG_IEEE1451_TIM_NATIVE_ADS1115_TMP36
/* teds/sensors/tmp36_ads1115/euasteds_ch1.asm */
static int read_ads1115_tmp36(uint8_t, uint8_t *out, uint16_t cap, uint16_t *out_len)
{
    /* Config: single-shot, AIN0-GND, +/-4.096 V, 128 SPS, comparator off */
    static const uint8_t start[]    = { 0x01, 0xC3, 0x83 };
    static const uint8_t reg_cfg[]  = { 0x01 };
    static const uint8_t reg_conv[] = { 0x00 };
    uint8_t r[2];
    int rc = wr(0x48, start, sizeof(start));
    if (rc) return rc;
    /* OS bit (0x8000) set = conversion done */
    rc = poll_mask_eq(1, 20, 0x8000, 0x8000, 0x48, reg_cfg, sizeof(reg_cfg), 2);
    if (rc) return rc;
    rc = wrrd(0x48, reg_conv, sizeof(reg_conv), r, sizeof(r));
    if (rc) return rc;
    return put_be64(be(r, 2), out, cap, out_len);
}
#endif

#if CONFIG_IEEE1451_TIM_NATIVE_DS2484_DS18B20
#define DS2484_ADDR 0x18

/* Wait for 1WB = 0 (status bit 0) */
static int ds2484_wait_idle(void)
{
    return poll_mask_eq(1, 10, 0x1, 0x0, DS2484_ADDR, NULL, 0, 1);
}

/* 1-Wire reset; require idle (1WB=0) and presence (PPD=1) */
static int ds2484_reset(void)
{
    static const uint8_t cmd[] = { 0xB4 };
    int rc = wr(DS2484_ADDR, cmd, sizeof(cmd));
    if (rc) return rc;
    return poll_mask_eq(1, 10, 0x3, 0x2, DS2484_ADDR, NULL, 0, 1);
}

static int ds2484_write_byte(uint8_t b)
{
    const uint8_t cmd[] = { 0xA5, b };
    int rc = wr(DS2484_ADDR, cmd, sizeof(cmd));
    if (rc) return rc;
    return ds2484_wait_idle();
}

static int ds2484_read_byte(uint8_t *b)
{
    static const uint8_t cmd[]    = { 0x96 };
    static const uint8_t rd_ptr[] = { 0xE1, 0xE1 };   /* Set Read Pointer: read data register */
    int rc = wr(DS2484_ADDR, cmd, sizeof(cmd));
    if (rc) return rc;
    rc = ds2484_wait_idle();
    if (rc) return rc;
    return wrrd(DS2484_ADDR, rd_ptr, sizeof(rd_ptr), b, 1);
}

/* teds/sensors/ds18b20_ds2484/euasteds_ch1.asm */
static int read_ds2484_ds18b20(uint8_t, uint8_t *out, uint16_t cap, uint16_t *out_len)
{
    static const uint8_t read_slot[] = { 0x87, 0x80 };  /* 1-Wire single bit: 1 */
    uint8_t lsb, msb;
    int rc;
    /* Skip ROM, Convert T */
    if ((rc = ds2484_reset()) != 0) return rc;
    if ((rc = ds2484_write_byte(0xCC)) != 0) return rc;
    if ((rc = ds2484_write_byte(0x44)) != 0) return rc;
    /* Conversion done when a read time slot returns 1 (SBR=1, 1WB=0); max 750 ms */
    rc = poll_mask_eq(10, 1000, 0x21, 0x20, DS2484_ADDR, read_slot, sizeof(read_slot), 1);
    if (rc) return rc;
    /* Skip ROM, Read Scratchpad */
    if ((rc = ds2484_reset()) != 0) return rc;
    if ((rc = ds2484_write_byte(0xCC)) != 0) return rc;
    if ((rc = ds2484_write_byte(0xBE)) != 0) return rc;
    if ((rc = ds2484_read_byte(&lsb)) != 0) return rc;
    if ((rc = ds2484_read_byte(&msb)) != 0) return rc;
    /* (MSB << 8) | LSB: signed 16-bit, 0.0625 C/LSB */
    return put_be64(((uint64_t)msb << 8) | lsb, out, cap, out_len);
}
#endif

/* ============================================================
 * Entry
 * ============================================================ */

int native_sensor_read(uint8_t local_ch_id, uint8_t *out, uint16_t cap, uint16_t *out_len)
{
    *out_len = 0;
    int rc;
#if CONFIG_IEEE1451_TIM_NATIVE_MCP9808
    rc = read_mcp9808(local_ch_id, out, cap, out_len);
#elif CONFIG_IEEE1451_TIM_NATIVE_SHT30
    rc = read_sht30(local_ch_id, out, cap, out_len);
#elif CONFIG_IEEE1451_TIM_NATIVE_ADS1115_TMP36
    rc = read_ads1115_tmp36(local_ch_id, out, cap, out_len);
#elif CONFIG_IEEE1451_TIM_NATIVE_DS2484_DS18B20
    rc = read_ds2484_ds18b20(local_ch_id, out, cap, out_len);
#else
#error "No native sensor selected"
#endif
    if (rc) ESP_LOGW(TAG, "native read error %d (local ch=%d)", rc, local_ch_id);
    return rc;
}
