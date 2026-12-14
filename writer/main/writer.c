/**
 * @file writer.c
 * @brief Sensor module EEPROM writer
 *
 * Writes the EEPROM image of one sensor module (TEDS + sensor scripts) to the
 * AT24C32E at I2C address 0x50, then reads it back to verify.
 *
 * The image is not built into the firmware. It is read from the "teds" data
 * partition, which `python tools/dev.py writer image <sensor>` fills with the
 * output of teds/build.py, so changing the sensor needs no rebuild:
 *   [magic "TEDS"][length: u16 LE][reserved: u16][CRC-32 of the image: u32 LE][image]
 *
 * The module may be connected directly to the I2C bus or through a TCA9548A
 * multiplexer (0x70-0x77). At boot the writer:
 *   1. finds the multiplexers and disables all their ports,
 *   2. looks for 0x50 directly on the bus,
 *   3. otherwise opens each multiplexer port in turn and looks for 0x50.
 * It writes only if 0x50 is found in exactly one place, so that it never
 * overwrites a module it was not meant to.
 */
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "driver/i2c_master.h"
#include "esp_log.h"
#include "esp_partition.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "sdkconfig.h"

static const char *TAG = "writer";

#define EEPROM_ADDR      0x50
#define EEPROM_SIZE      4096   /* AT24C32E */
#define EEPROM_PAGE      32
#define WRITE_CYCLE_MS   10     /* t_WR is 5 ms max */
#define MUX_ADDR_FIRST   0x70
#define MUX_ADDR_LAST    0x77
#define MUX_PORTS        8
#define MAX_MUXES        (MUX_ADDR_LAST - MUX_ADDR_FIRST + 1)
#define I2C_TIMEOUT_MS   50

#define IMAGE_PARTITION  "teds"
#define IMAGE_SUBTYPE    0x40
#define IMAGE_MAGIC      "TEDS"
#define IMAGE_HEADER     12

static uint8_t  s_image[EEPROM_SIZE];
static uint16_t s_image_len;

typedef struct {
    uint8_t                 addr;
    i2c_master_dev_handle_t dev;
} mux_t;

static i2c_master_bus_handle_t s_bus;
static mux_t                   s_muxes[MAX_MUXES];
static int                     s_mux_count;

/* CRC-32 (IEEE 802.3, same as zlib.crc32) */
static uint32_t crc32(const uint8_t *data, size_t len)
{
    uint32_t crc = 0xFFFFFFFFu;
    for (size_t i = 0; i < len; i++) {
        crc ^= data[i];
        for (int b = 0; b < 8; b++) crc = (crc >> 1) ^ (0xEDB88320u & -(crc & 1u));
    }
    return ~crc;
}

/* Read and check the image in the "teds" partition. */
static bool load_image(void)
{
    const esp_partition_t *part = esp_partition_find_first(
        ESP_PARTITION_TYPE_DATA, (esp_partition_subtype_t)IMAGE_SUBTYPE, IMAGE_PARTITION);
    if (part == NULL) {
        ESP_LOGE(TAG, "partition \"%s\" not found", IMAGE_PARTITION);
        return false;
    }
    uint8_t hdr[IMAGE_HEADER];
    if (esp_partition_read(part, 0, hdr, sizeof(hdr)) != ESP_OK) return false;
    if (memcmp(hdr, IMAGE_MAGIC, 4) != 0) {
        ESP_LOGE(TAG, "no image in the \"%s\" partition; "
                      "run `python tools/dev.py writer image <sensor>`", IMAGE_PARTITION);
        return false;
    }
    uint16_t len = (uint16_t)(hdr[4] | (hdr[5] << 8));
    uint32_t crc = (uint32_t)hdr[8] | ((uint32_t)hdr[9] << 8) |
                   ((uint32_t)hdr[10] << 16) | ((uint32_t)hdr[11] << 24);
    if (len == 0 || len > EEPROM_SIZE || IMAGE_HEADER + len > part->size) {
        ESP_LOGE(TAG, "bad image length %u", (unsigned)len);
        return false;
    }
    if (esp_partition_read(part, IMAGE_HEADER, s_image, len) != ESP_OK) return false;
    if (crc32(s_image, len) != crc) {
        ESP_LOGE(TAG, "image CRC mismatch");
        return false;
    }
    s_image_len = len;
    return true;
}

static esp_err_t add_device(uint8_t addr, i2c_master_dev_handle_t *dev)
{
    i2c_device_config_t cfg = {};
    cfg.dev_addr_length = I2C_ADDR_BIT_LEN_7;
    cfg.device_address  = addr;
    cfg.scl_speed_hz    = CONFIG_WRITER_I2C_FREQ_HZ;
    return i2c_master_bus_add_device(s_bus, &cfg, dev);
}

static bool probe(uint8_t addr)
{
    return i2c_master_probe(s_bus, addr, I2C_TIMEOUT_MS) == ESP_OK;
}

static esp_err_t mux_set(const mux_t *mux, uint8_t mask)
{
    return i2c_master_transmit(mux->dev, &mask, 1, I2C_TIMEOUT_MS);
}

static void mux_disable_all(void)
{
    for (int i = 0; i < s_mux_count; i++) mux_set(&s_muxes[i], 0x00);
}

/* Find TCA9548A multiplexers and disable all their ports.
 * A device in 0x70-0x77 counts as a multiplexer only if its control register
 * reads back 0x00 after writing 0x00, so that a sensor at one of these
 * addresses is not mistaken for one. */
static void find_muxes(void)
{
    for (uint8_t addr = MUX_ADDR_FIRST; addr <= MUX_ADDR_LAST; addr++) {
        if (!probe(addr)) continue;
        mux_t mux = { addr, NULL };
        if (add_device(addr, &mux.dev) != ESP_OK) continue;
        uint8_t ctrl = 0xFF;
        if (mux_set(&mux, 0x00) == ESP_OK &&
            i2c_master_receive(mux.dev, &ctrl, 1, I2C_TIMEOUT_MS) == ESP_OK &&
            ctrl == 0x00) {
            s_muxes[s_mux_count++] = mux;
            ESP_LOGI(TAG, "TCA9548A found at 0x%02X", addr);
        } else {
            i2c_master_bus_rm_device(mux.dev);
            ESP_LOGW(TAG, "device at 0x%02X is not a TCA9548A, ignored", addr);
        }
    }
}

/* Where the EEPROM was found: mux < 0 means directly on the bus. */
typedef struct {
    int     mux;
    uint8_t port;
} location_t;

static int find_eeproms(location_t *found, int max)
{
    int n = 0;
    if (probe(EEPROM_ADDR)) {
        found[n++] = (location_t){ -1, 0 };
        if (s_mux_count > 0) {
            ESP_LOGW(TAG, "0x%02X is on the bus directly; multiplexer ports not scanned",
                     EEPROM_ADDR);
        }
        return n;
    }
    for (int m = 0; m < s_mux_count; m++) {
        for (uint8_t port = 0; port < MUX_PORTS; port++) {
            if (mux_set(&s_muxes[m], (uint8_t)(1u << port)) != ESP_OK) continue;
            if (probe(EEPROM_ADDR)) {
                if (n < max) found[n] = (location_t){ m, port };
                n++;
            }
        }
        mux_set(&s_muxes[m], 0x00);
    }
    return n;
}

static void log_location(const char *prefix, const location_t *loc)
{
    if (loc->mux < 0) {
        ESP_LOGI(TAG, "%s0x%02X on the bus", prefix, EEPROM_ADDR);
    } else {
        ESP_LOGI(TAG, "%s0x%02X behind TCA9548A 0x%02X port %u", prefix, EEPROM_ADDR,
                 s_muxes[loc->mux].addr, (unsigned)loc->port);
    }
}

static esp_err_t eeprom_write(i2c_master_dev_handle_t dev, const uint8_t *data, uint16_t len)
{
    uint8_t buf[2 + EEPROM_PAGE];
    uint16_t done = 0;
    while (done < len) {
        /* A page write must not cross a page boundary. */
        uint16_t chunk = EEPROM_PAGE - (done % EEPROM_PAGE);
        if (chunk > len - done) chunk = len - done;
        buf[0] = (uint8_t)(done >> 8);
        buf[1] = (uint8_t)(done & 0xFF);
        memcpy(&buf[2], data + done, chunk);
        esp_err_t err = i2c_master_transmit(dev, buf, 2 + chunk, I2C_TIMEOUT_MS);
        if (err != ESP_OK) return err;
        vTaskDelay(pdMS_TO_TICKS(WRITE_CYCLE_MS) + 1);
        done += chunk;
    }
    return ESP_OK;
}

static bool eeprom_verify(i2c_master_dev_handle_t dev, const uint8_t *data, uint16_t len)
{
    uint8_t buf[EEPROM_PAGE];
    for (uint16_t off = 0; off < len; off += sizeof(buf)) {
        uint16_t chunk = (len - off < sizeof(buf)) ? (uint16_t)(len - off) : (uint16_t)sizeof(buf);
        uint8_t reg[2] = { (uint8_t)(off >> 8), (uint8_t)(off & 0xFF) };
        if (i2c_master_transmit_receive(dev, reg, sizeof(reg), buf, chunk,
                                        I2C_TIMEOUT_MS) != ESP_OK) {
            ESP_LOGE(TAG, "read error at 0x%04X", off);
            return false;
        }
        for (uint16_t i = 0; i < chunk; i++) {
            if (buf[i] != data[off + i]) {
                ESP_LOGE(TAG, "mismatch at 0x%04X: wrote 0x%02X, read 0x%02X",
                         (unsigned)(off + i), data[off + i], buf[i]);
                return false;
            }
        }
    }
    return true;
}

static bool write_module(const location_t *loc)
{
    if (loc->mux >= 0) mux_set(&s_muxes[loc->mux], (uint8_t)(1u << loc->port));

    i2c_master_dev_handle_t eeprom = NULL;
    bool ok = add_device(EEPROM_ADDR, &eeprom) == ESP_OK;
    if (!ok) {
        ESP_LOGE(TAG, "cannot add the EEPROM device");
    } else if (eeprom_write(eeprom, s_image, s_image_len) != ESP_OK) {
        ESP_LOGE(TAG, "write error");
        ok = false;
    } else {
        ok = eeprom_verify(eeprom, s_image, s_image_len);
    }
    if (eeprom) i2c_master_bus_rm_device(eeprom);

    mux_disable_all();
    return ok;
}

void app_main(void)
{
    if (!load_image()) {
        ESP_LOGE(TAG, "FAIL: no valid EEPROM image");
        return;
    }
    ESP_LOGI(TAG, "image=%u bytes SDA=%d SCL=%d", (unsigned)s_image_len,
             CONFIG_WRITER_I2C_SDA_PIN, CONFIG_WRITER_I2C_SCL_PIN);

    i2c_master_bus_config_t bus_cfg = {};
    bus_cfg.i2c_port          = -1;  /* any free port */
    bus_cfg.sda_io_num        = CONFIG_WRITER_I2C_SDA_PIN;
    bus_cfg.scl_io_num        = CONFIG_WRITER_I2C_SCL_PIN;
    bus_cfg.clk_source        = I2C_CLK_SRC_DEFAULT;
    bus_cfg.glitch_ignore_cnt = 7;
#if CONFIG_WRITER_I2C_INTERNAL_PULLUP
    bus_cfg.flags.enable_internal_pullup = true;
#endif
    ESP_ERROR_CHECK(i2c_new_master_bus(&bus_cfg, &s_bus));

    find_muxes();

    location_t found[MAX_MUXES * MUX_PORTS];
    int n = find_eeproms(found, sizeof(found) / sizeof(found[0]));
    if (n == 0) {
        ESP_LOGE(TAG, "FAIL: no EEPROM at 0x%02X (check wiring and pull-ups)", EEPROM_ADDR);
        return;
    }
    if (n > 1) {
        ESP_LOGE(TAG, "FAIL: %d EEPROMs found; connect only the module to write", n);
        for (int i = 0; i < n && i < (int)(sizeof(found) / sizeof(found[0])); i++) {
            log_location("  ", &found[i]);
        }
        return;
    }

    log_location("writing to ", &found[0]);
    if (write_module(&found[0])) {
        ESP_LOGI(TAG, "PASS: %u bytes written and verified", (unsigned)s_image_len);
    } else {
        ESP_LOGE(TAG, "FAIL: EEPROM write failed");
    }
}
