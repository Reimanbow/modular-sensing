/**
 * @file script_sensor_backend.cpp
 * @brief EEPROM TEDS and I2C script based TIM sensor backend
 *
 * Modules are managed per TCA9548A port. All ports are scanned once at boot
 * (cold plug), and channelIds are assigned sequentially in port order.
 */
#include <sdkconfig.h>
#include <new>
#include <stdio.h>
#include <string.h>
#include <esp_log.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#if CONFIG_IEEE1451_TIM_GPIO_LATENCY
#include <driver/gpio.h>
#endif

#include <ieee1451_config.h>
#include <transducer_services/tim/eeprom_teds_store.h>
#include <transducer_services/tim/euasteds.h>
#include <transducer_services/tim/i2c_script.h>
#include <args/error_codes.h>

#include "hw_config.h"
#include "tim_i2c.h"
#include "sensor_backend.h"
#if CONFIG_IEEE1451_TIM_READ_NATIVE
#include "native_sensor_read.h"
#endif

using namespace IEEE1451Dot0;
using namespace IEEE1451Dot0::Args;

static const char *TAG = "tim_channel";
static const char *EVENT_TAG = "tim_event";

/* channelId indexes the core state arrays (IEEE1451_MAX_TRANSDUCER_CHANNELS),
 * so IDs are assigned within that range. */
#define MAX_CHANNELS      IEEE1451_MAX_TRANSDUCER_CHANNELS
/* Maximum channels per sensor module. Same as the TIM-wide limit, with no
 * separate per-module limit (e.g. 6 for a 6-axis IMU). */
#define MAX_CH_PER_MODULE MAX_CHANNELS

static const UInt16 ERR_NONE = make_error_code(ErrorSource::LOCAL_0, ErrorEnum::NO_ERROR);

#if CONFIG_IEEE1451_TIM_GPIO_LATENCY
/* read_channel_cb has several early error returns, so RAII drives the pin
 * low again on every exit path. */
struct GpioLatencyGuard {
    GpioLatencyGuard() { gpio_set_level((gpio_num_t)CONFIG_IEEE1451_TIM_GPIO_LATENCY_NUM, 1); }
    ~GpioLatencyGuard() { gpio_set_level((gpio_num_t)CONFIG_IEEE1451_TIM_GPIO_LATENCY_NUM, 0); }
};
#endif

/* ============================================================
 * Channel mapping table
 * Indexed by channelId (1-based) - 1; gives the TCA port and the channel within the module.
 * ============================================================ */
struct ChannelMap {
    bool    used;
    uint8_t tca_port;     /* TCA9548A port number */
    uint8_t local_ch_id;  /* channelId within the EEPROM entry (1-based) */
};

static ChannelMap  g_ch_map[MAX_CHANNELS];
/* List passed to TimServices (fn=14), in ascending channelId order. */
static uint8_t     g_ch_count    = 0;
static uint8_t     g_ch_ids[MAX_CHANNELS];
static _String     g_ch_names[MAX_CHANNELS];

/* ============================================================
 * Modules (per TCA port)
 * ============================================================ */
struct ModuleSlot {
    bool    loaded;
    uint8_t midx;     /* Module number for logs (load order) */
    uint8_t nch;
    uint8_t ids[MAX_CH_PER_MODULE];
};
static ModuleSlot g_mod[MAX_SENSOR_MODULES];
static uint8_t    g_module_count = 0;

/* Work buffer used by readChannel */
static uint8_t g_read_buf[I2C_SCRIPT_BUFFER_SIZE];
static uint8_t g_teds_buf[EEPROM_SIZE];
/* Commands are serialized by the TIM dispatcher, so one 8 KiB VM context is shared. */
static i2c_script_context_t g_script_context;

#if CONFIG_IEEE1451_TIM_SCRIPT_CACHE
/* ============================================================
 * SCRIPT_READ cache
 *
 * The TEDS in a module do not change while running, so the same approach as
 * EEPROMTedsStore loading its index into RAM is applied to the SCRIPT_READ body.
 * When a module is loaded, each channel's script is copied into the pool at its
 * actual length, and measurements skip the EEPROM read and TLV parsing.
 *
 * The pool has a fixed size. Channels that do not fit stay uncached and are
 * read from the EEPROM on every measurement as before.
 * ============================================================ */
static uint8_t  g_script_pool[CONFIG_IEEE1451_TIM_SCRIPT_CACHE_BYTES];
static uint16_t g_script_pool_used = 0;

struct CachedScript {
    uint16_t offset;   /* Start position within g_script_pool */
    uint16_t len;      /* 0 = not cached */
};
static CachedScript g_script_cache[MAX_CHANNELS];   /* [channelId-1] */
#endif

/* ============================================================
 * EEPROM access context (for the EEPROMTedsStore callback)
 * ============================================================ */
struct EEPROMCtx {
    uint8_t tca_port;
};
static EEPROMCtx g_eeprom_ctx[MAX_SENSOR_MODULES];   /* [port] */

static int eeprom_read_cb(uint16_t addr, uint8_t *buf, uint16_t len, void *user)
{
    EEPROMCtx *ctx = (EEPROMCtx *)user;
    tca9548a_select(ctx->tca_port);
    return at24c32e_read(addr, buf, len);
}

/* Built in per-port static storage to avoid the heap. */
alignas(EEPROMTedsStore) static uint8_t g_store_mem[MAX_SENSOR_MODULES][sizeof(EEPROMTedsStore)];
static EEPROMTedsStore *g_teds_stores[MAX_SENSOR_MODULES] = {};   /* [port] */

static const ChannelMap *lookup_channel(UInt16 channelId)
{
    int idx = (int)channelId - 1;
    if (idx < 0 || idx >= MAX_CHANNELS || !g_ch_map[idx].used) return nullptr;
    return &g_ch_map[idx];
}

/* ============================================================
 * MultiChannelTedsStore
 * Converts channelId (1-based) -> (EEPROMTedsStore, local_ch_id).
 * ============================================================ */
class MultiChannelTedsStore : public TedsStore {
public:
    UInt16 queryTeds(UInt8 type, UInt16 channelId,
                     UInt8 *attrib, UInt8 *status,
                     UInt32 *size, UInt16 *cksum, UInt32 *maxSize) override {
        uint8_t local_ch = 0;
        EEPROMTedsStore *store = findStore(channelId, &local_ch);
        if (!store) {
            *attrib = 0x02; *status = 0; *size = 0; *cksum = 0; *maxSize = 0;
            return ERR_NONE;
        }
        return store->queryTeds(type, local_ch, attrib, status, size, cksum, maxSize);
    }

    UInt16 readTedsSegment(UInt8 type, UInt16 channelId,
                           UInt32 offset, OctetArray *block) override {
        uint8_t local_ch = 0;
        EEPROMTedsStore *store = findStore(channelId, &local_ch);
        if (!store) {
            block->length = 0;
            return ERR_NONE;
        }
        return store->readTedsSegment(type, local_ch, offset, block);
    }

    UInt16 writeTedsSegment(UInt8, UInt16, UInt32, OctetArray) override {
        return make_error_code(ErrorSource::LOCAL_0, ErrorEnum::ILLEGAL_MODE);
    }

private:
    EEPROMTedsStore *findStore(UInt16 channelId, uint8_t *local_ch_out) {
        const ChannelMap *m = lookup_channel(channelId);
        if (!m) return nullptr;
        *local_ch_out = m->local_ch_id;
        return g_teds_stores[m->tca_port];
    }
} g_multi_store;

/* ============================================================
 * EEPROM entry scan
 * Walks the entries in the EEPROM from the start and returns the largest channelId.
 * tca9548a_select() must have been called before.
 * ============================================================ */
static uint8_t count_eeprom_channels(void)
{
    uint8_t  max_ch = 0;
    uint16_t offset = 0;
    uint8_t  hdr[4];

    while (offset + 4 <= EEPROM_SIZE) {
        if (at24c32e_read(offset, hdr, 4) != 0) break;
        if (hdr[0] == 0xFF && hdr[1] == 0xFF) break;   /* End marker */
        uint8_t  ch  = hdr[0];
        uint16_t len = ((uint16_t)hdr[2] << 8) | hdr[3];
        if (ch > max_ch) max_ch = ch;
        offset += (uint16_t)(4 + len);
    }
    return max_ch;
}

/* ============================================================
 * Channel list and ID assignment
 * ============================================================ */
static void rebuild_channel_list(void)
{
    g_ch_count = 0;
    for (uint8_t i = 0; i < MAX_CHANNELS; ++i) {
        if (!g_ch_map[i].used) continue;
        g_ch_ids[g_ch_count]   = (uint8_t)(i + 1);
        g_ch_names[g_ch_count] = { 0, nullptr };
        ++g_ch_count;
    }
}

static uint8_t count_free_ids(void)
{
    uint8_t n = 0;
    for (auto &m : g_ch_map) if (!m.used) ++n;
    return n;
}

static uint8_t alloc_id(void)
{
    for (uint8_t i = 0; i < MAX_CHANNELS; ++i) {
        if (!g_ch_map[i].used) return (uint8_t)(i + 1);
    }
    return 0;
}

#if CONFIG_IEEE1451_TIM_SCRIPT_CACHE
/* Copy one channel's SCRIPT_READ into the pool. If it does not fit, it stays uncached. */
static bool cache_add_channel(uint8_t channelId)
{
    g_script_cache[channelId - 1] = { 0, 0 };

    OctetArray teds_block = { sizeof(g_teds_buf), g_teds_buf };
    if (g_multi_store.readTedsSegment(7 /*EUASTEDS*/, channelId, 0, &teds_block) != ERR_NONE) {
        return false;
    }
    const uint8_t *script = nullptr;
    uint16_t       slen   = 0;
    if (euasteds_get_script(g_teds_buf, teds_block.length,
                            EUASTEDS_SCRIPT_READ, &script, &slen) != EUASTEDS_OK || slen == 0) {
        return false;
    }
    if (g_script_pool_used + slen > sizeof(g_script_pool)) {
        ESP_LOGW(TAG, "script cache full: ch%d falls back to EEPROM read", channelId);
        return false;
    }
    memcpy(&g_script_pool[g_script_pool_used], script, slen);
    g_script_cache[channelId - 1] = { g_script_pool_used, slen };
    g_script_pool_used = (uint16_t)(g_script_pool_used + slen);
    return true;
}
#endif

/* ============================================================
 * Module loading
 * ============================================================ */

/* Load the module on a port and assign channelIds. SCRIPT_INIT is not run yet. */
static bool load_module(uint8_t port)
{
    uint8_t probe[1];
    ModuleSlot &mod = g_mod[port];

    tca9548a_select(port);
    vTaskDelay(pdMS_TO_TICKS(5));

    /* Check that the EEPROM at address 0x50 responds */
    if (!tim_i2c_probe(AT24C32E_ADDR) || at24c32e_read(0x0000, probe, 1) != 0) {
        tca9548a_select(0xFF);
        return false;
    }

    /* Scan the EEPROM entries to get the number of channels */
    uint8_t local_max = count_eeprom_channels();
    if (local_max == 0) {
        ESP_LOGW(TAG, "TCA port=%d: EEPROM found but no entries, skip", port);
        tca9548a_select(0xFF);
        return false;
    }
    if (local_max > MAX_CH_PER_MODULE) {
        ESP_LOGW(TAG, "TCA port=%d: %d channels, only first %d used",
                 port, local_max, MAX_CH_PER_MODULE);
        local_max = MAX_CH_PER_MODULE;
    }
    if (count_free_ids() < local_max) {
        ESP_LOGW(TAG, "TCA port=%d: no free channelId for %d channels, skip", port, local_max);
        tca9548a_select(0xFF);
        return false;
    }

    /* Create an EEPROMTedsStore per module (the index is rebuilt) */
    g_eeprom_ctx[port].tca_port = port;
    g_teds_stores[port] = new (g_store_mem[port]) EEPROMTedsStore(
        eeprom_read_cb, &g_eeprom_ctx[port], EEPROM_SIZE);

    /* Assign the smallest free channelId to each local ch=1..local_max */
    char ids_str[MAX_CH_PER_MODULE * 4 + 1] = "";
    size_t ids_len = 0;
    for (uint8_t lch = 1; lch <= local_max; ++lch) {
        uint8_t gch = alloc_id();
        g_ch_map[gch - 1] = { true, port, lch };
        mod.ids[lch - 1]  = gch;
        ids_len += (size_t)snprintf(ids_str + ids_len, sizeof(ids_str) - ids_len,
                                    "%s%u", ids_len ? "," : "", gch);
        ESP_LOGD(TAG, "ch: TCA port=%d local_ch=%d -> chId=%d", port, lch, gch);
    }
    mod.nch     = local_max;
    mod.midx    = g_module_count;
    mod.loaded  = true;

    /* Extract the I2C addresses from the EUASTEDS scripts and register device
     * handles dynamically. The EEPROM (0x50) and TCA9548A (0x70) are not script
     * targets, and are excluded even if they appear. */
    uint8_t sensor_addrs[16];
    uint8_t addr_count = 0;
    for (uint8_t lch = 1; lch <= local_max; ++lch) {
        OctetArray teds_block = { sizeof(g_teds_buf), g_teds_buf };
        if (g_teds_stores[port]->readTedsSegment(7 /*EUASTEDS*/, lch, 0, &teds_block) != ERR_NONE) {
            continue;
        }
        static const uint8_t k_script_types[] = {
            EUASTEDS_SCRIPT_INIT, EUASTEDS_SCRIPT_OPERATE,
            EUASTEDS_SCRIPT_IDLE, EUASTEDS_SCRIPT_READ,
            EUASTEDS_SCRIPT_RESET };
        for (uint8_t stype : k_script_types) {
            const uint8_t *script = nullptr;
            uint16_t       slen   = 0;
            if (euasteds_get_script(g_teds_buf, teds_block.length,
                                    stype, &script, &slen) != EUASTEDS_OK) {
                continue;
            }
            int crc = i2c_script_collect_addrs(script, slen, sensor_addrs,
                                               sizeof(sensor_addrs), &addr_count);
            if (crc != I2C_SCRIPT_OK) {
                ESP_LOGW(TAG, "collect_addrs error %d (port=%d lch=%d type=%d)",
                         crc, port, lch, stype);
            }
        }
    }

    char addr_str[16 * 5 + 1] = "";
    size_t addr_str_len = 0;
    for (uint8_t i = 0; i < addr_count; ++i) {
        uint8_t addr = sensor_addrs[i];
        if (addr == AT24C32E_ADDR || addr == TCA9548A_ADDR) continue;
        sensor_handle_register(addr);
        addr_str_len += (size_t)snprintf(addr_str + addr_str_len,
                                         sizeof(addr_str) - addr_str_len,
                                         "%s0x%02X",
                                         addr_str_len ? "," : "", addr);
    }
    ESP_LOGI(EVENT_TAG, "TIM_ADDR module=%d addrs=%s", g_module_count, addr_str);
    ESP_LOGI(EVENT_TAG, "TIM_MODULE module=%d mux_port=%d channels=%d ch_ids=%s",
             g_module_count, port, local_max, ids_str);
    ++g_module_count;

    tca9548a_select(0xFF);  /* Disable all ports */
    return true;
}

/* Run the module's SCRIPT_INIT and cache SCRIPT_READ. */
static void init_module(uint8_t port)
{
    const ModuleSlot &mod = g_mod[port];
    if (!mod.loaded) return;

    tca9548a_select(port);
    OctetArray teds_block = { sizeof(g_teds_buf), g_teds_buf };
    /* Get SCRIPT_INIT from the EUASTEDS of the module's first channel. */
    g_teds_stores[port]->readTedsSegment(7, 1 /*first local ch*/, 0, &teds_block);

    const uint8_t *script = nullptr;
    uint16_t       slen   = 0;
    if (euasteds_get_script(g_teds_buf, teds_block.length,
                            EUASTEDS_SCRIPT_INIT, &script, &slen) == EUASTEDS_OK) {
        uint16_t dummy_len = 0;
        int rc = i2c_script_execute(&g_script_context, script, slen, &g_script_ops,
                                    g_read_buf, sizeof(g_read_buf), &dummy_len);
        ESP_LOGI(EVENT_TAG, "TIM_INIT module=%d mux_port=%d status=%s", mod.midx, port,
                 rc == I2C_SCRIPT_OK ? "ok" : "fail");
    }

#if CONFIG_IEEE1451_TIM_SCRIPT_CACHE
    for (uint8_t i = 0; i < mod.nch; ++i) cache_add_channel(mod.ids[i]);
#endif
}

static UInt16 script_error_code(int rc)
{
    if (rc == I2C_SCRIPT_OK)
        return ERR_NONE;
    if (rc == I2C_SCRIPT_ERR_POLL_TIMEOUT)
        return make_error_code(ErrorSource::LOCAL_0, ErrorEnum::TIMEOUT);
    if (rc == I2C_SCRIPT_ERR_BUF_FULL)
        return make_error_code(ErrorSource::LOCAL_0, ErrorEnum::MEMORY_RESOURCE_EXCEEDED);
    if (rc == I2C_SCRIPT_ERR_FORMAT || rc == I2C_SCRIPT_ERR_NO_END)
        return make_error_code(ErrorSource::LOCAL_0, ErrorEnum::FATAL_TEDS_ERROR);
    /* 4096..8191 are manufacturer-defined; 4096 means sensor transaction failure. */
    return make_error_code(ErrorSource::LOCAL_0, static_cast<ErrorEnum>(4096));
}

static UInt16 run_lifecycle_entry(UInt8 channelId, uint8_t entry)
{
    const ChannelMap *m = lookup_channel(channelId);
    if (!m) return make_error_code(ErrorSource::LOCAL_0, ErrorEnum::ILLEGAL_MODE);
    tca9548a_select(m->tca_port);
    OctetArray block = { sizeof(g_teds_buf), g_teds_buf };
    UInt16 rc = g_multi_store.readTedsSegment(7, channelId, 0, &block);
    if (rc != ERR_NONE) return rc;
    const uint8_t *script = nullptr; uint16_t script_len = 0;
    if (euasteds_get_script(g_teds_buf, block.length, entry, &script, &script_len) != EUASTEDS_OK)
        return make_error_code(ErrorSource::LOCAL_0, ErrorEnum::FATAL_TEDS_ERROR);
    uint16_t ignored = 0;
    int ret = i2c_script_execute(&g_script_context, script, script_len,
                                 &g_script_ops, g_read_buf, sizeof(g_read_buf), &ignored);
    return script_error_code(ret);
}

UInt16 tim_sensor_operate_channel(UInt8 channelId)
{
    return run_lifecycle_entry(channelId, EUASTEDS_SCRIPT_OPERATE);
}

UInt16 tim_sensor_idle_channel(UInt8 channelId)
{
    return run_lifecycle_entry(channelId, EUASTEDS_SCRIPT_IDLE);
}

UInt16 tim_sensor_read_channel(UInt8 channelId, OctetArray *dataOut)
{
#if CONFIG_IEEE1451_TIM_GPIO_LATENCY
    GpioLatencyGuard gpio_latency_guard;
#endif

    /* 1. channelId (1-based) -> TCA port */
    const ChannelMap *m = lookup_channel(channelId);
    if (!m) {
        ESP_LOGE(TAG, "readChannel: unknown channelId=%d", channelId);
        return make_error_code(ErrorSource::LOCAL_0, ErrorEnum::ILLEGAL_MODE);
    }
    tca9548a_select(m->tca_port);

    if (!dataOut || !dataOut->data || dataOut->length == 0) {
        ESP_LOGE(TAG, "readChannel: invalid output buffer (ch=%d)", channelId);
        return make_error_code(ErrorSource::LOCAL_0, ErrorEnum::MEMORY);
    }
    uint8_t *out_buf = dataOut->data;
    uint16_t out_capacity = dataOut->length;
    uint16_t out_len = 0;

#if CONFIG_IEEE1451_TIM_READ_NATIVE
    /* 2--4. Hardcoded driver instead of SCRIPT_READ (comparison build) */
    int ret = native_sensor_read(m->local_ch_id, out_buf, out_capacity, &out_len);
    if (ret != I2C_SCRIPT_OK) {
        ESP_LOGE(TAG, "readChannel: native read error %d (ch=%d)", ret, channelId);
        return script_error_code(ret);
    }
#else
    /* 2--3. Get the script
     * If cached, use the bytes in RAM as is and skip the EEPROM read and
     * TLV parsing. Uncached channels are read from the EEPROM as before. */
    const uint8_t *script     = nullptr;
    uint16_t       script_len = 0;

#if CONFIG_IEEE1451_TIM_SCRIPT_CACHE
    if (g_script_cache[channelId - 1].len > 0) {
        script     = &g_script_pool[g_script_cache[channelId - 1].offset];
        script_len = g_script_cache[channelId - 1].len;
    }
#endif

    if (script == nullptr) {
        OctetArray teds_block = { sizeof(g_teds_buf), g_teds_buf };
        UInt16 rc = g_multi_store.readTedsSegment(7 /*EUASTEDS*/, channelId, 0, &teds_block);
        if (rc != ERR_NONE) return rc;
        int ret = euasteds_get_script(g_teds_buf, teds_block.length,
                                      EUASTEDS_SCRIPT_READ,
                                      &script, &script_len);
        if (ret != EUASTEDS_OK) {
            ESP_LOGE(TAG, "readChannel: no SCRIPT_READ in EUASTEDS (ch=%d)", channelId);
            return make_error_code(ErrorSource::LOCAL_0, ErrorEnum::FATAL_TEDS_ERROR);
        }
    }

    /* 4. Run the script */
    int ret = i2c_script_execute(&g_script_context, script, script_len, &g_script_ops,
                             out_buf, out_capacity, &out_len);
    if (ret != I2C_SCRIPT_OK) {
        ESP_LOGE(TAG, "readChannel: script error %d (ch=%d)", ret, channelId);
        return script_error_code(ret);
    }
#endif

#if CONFIG_IEEE1451_TIM_RAWDATA_LOG
    {
        char hex[3 * 32 + 1] = "";
        size_t hex_len = 0;
        uint16_t dump_len = out_len < 32 ? out_len : 32;
        for (uint16_t i = 0; i < dump_len; ++i) {
            hex_len += (size_t)snprintf(hex + hex_len, sizeof(hex) - hex_len,
                                        "%s%02X", i ? " " : "", out_buf[i]);
        }
        ESP_LOGI("RAWDATA", "ch=%d len=%d bytes=[%s]", (int)channelId, (int)out_len, hex);
    }
#endif

    dataOut->length = out_len;
    return ERR_NONE;
}

static void fill_config(TimSensorBackendConfig *config)
{
    config->tedsStore    = &g_multi_store;
    config->numChannels  = g_ch_count;
    config->channelIds   = g_ch_ids;
    config->channelNames = g_ch_names;
}

bool tim_sensor_backend_init(TimSensorBackendConfig *config)
{
    if (config == nullptr) return false;

    tim_i2c_master_init();

    for (uint8_t port = 0; port < MAX_SENSOR_MODULES; ++port) {
        g_mod[port] = {};
        load_module(port);
    }
    rebuild_channel_list();
    ESP_LOGI(EVENT_TAG, "TIM_READY modules=%d channels=%d", g_module_count, g_ch_count);

    if (g_ch_count == 0) return false;

#if CONFIG_IEEE1451_TIM_GPIO_LATENCY
    gpio_config_t io_conf = {};
    io_conf.pin_bit_mask = 1ULL << CONFIG_IEEE1451_TIM_GPIO_LATENCY_NUM;
    io_conf.mode = GPIO_MODE_OUTPUT;
    gpio_config(&io_conf);
    gpio_set_level((gpio_num_t)CONFIG_IEEE1451_TIM_GPIO_LATENCY_NUM, 0);
    /* Keep the output low during light sleep. By default the pin switches to input
     * (high impedance) while sleeping, and the logic analyzer sees a floating signal. */
    gpio_sleep_sel_dis((gpio_num_t)CONFIG_IEEE1451_TIM_GPIO_LATENCY_NUM);
#endif

    for (uint8_t port = 0; port < MAX_SENSOR_MODULES; ++port) init_module(port);

#if CONFIG_IEEE1451_TIM_SCRIPT_CACHE
    {
        uint8_t cached_n = 0;
        for (uint8_t i = 0; i < g_ch_count; ++i) {
            if (g_script_cache[g_ch_ids[i] - 1].len > 0) ++cached_n;
        }
        ESP_LOGI(EVENT_TAG, "TIM_SCRIPT_CACHE cached=%u/%u bytes=%u/%u",
                 cached_n, g_ch_count, g_script_pool_used, (unsigned)sizeof(g_script_pool));
    }
#endif

    fill_config(config);
    return true;
}

