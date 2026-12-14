/**
 * @file uart_ota.c
 * @brief Receive an application image over UART while the app runs (protocol v1)
 *
 * Frame (little-endian):
 *   magic(0xA5 0x51) | ver(1) | type(1) | seq(2) | len(2) | payload(len) | crc32(4)
 *   crc32 covers magic .. end of payload (compatible with zlib.crc32).
 *
 * A response has type|0x80 and the same seq; its payload starts with
 * status(1) | esp_err(4). Every command gives the same result when resent.
 *
 * Checks:
 *   - BEGIN: the image fits in the inactive slot
 *   - DATA : offsets are contiguous; a duplicate frame is re-ACKed if its content matches
 *   - END  : received length, SHA-256 of the received data, esp_ota_end() image check,
 *            SHA-256 read back from flash, project name (CONFIG_UART_OTA_PROJECT_NAME),
 *            and the receiver marker inside the new image
 *   - After reboot: the host sends CONFIRM once it can talk to the new app
 *     (a reboot before that makes the bootloader roll back to the old slot)
 *
 * Host tool and usage: tools/uart_ota.py, docs/ota.md
 */
#include <string.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include "sdkconfig.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "driver/uart.h"
#include "esp_log.h"
#include "esp_ota_ops.h"
#include "esp_partition.h"
#include "esp_app_desc.h"
#include "esp_rom_crc.h"
#include "esp_system.h"
#include "mbedtls/sha256.h"
#include "uart_ota.h"
#if CONFIG_PM_ENABLE
#include "driver/uart_wakeup.h"
#include "esp_pm.h"
#include "esp_sleep.h"
#endif

#if !CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE
#error "uart_ota requires CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE=y"
#endif
#if CONFIG_PM_ENABLE && CONFIG_PM_POWER_DOWN_PERIPHERAL_IN_LIGHT_SLEEP
#error "uart_ota needs UART wakeup, which is unavailable with PM_POWER_DOWN_PERIPHERAL_IN_LIGHT_SLEEP"
#endif
#if CONFIG_PM_ENABLE && !SOC_UART_SUPPORT_WAKEUP_INT
#error "uart_ota with PM_ENABLE needs the UART_WAKEUP event (SOC_UART_SUPPORT_WAKEUP_INT)"
#endif

static const char *TAG = "uart_ota";

#define OTA_UART            ((uart_port_t)CONFIG_UART_OTA_UART_NUM)
#define OTA_MAGIC0          0xA5
#define OTA_MAGIC1          0x51
#define OTA_PROTO_VERSION   1
#define OTA_HDR_LEN         8
#define OTA_CRC_LEN         4
#define OTA_MAX_PAYLOAD     1024
#define OTA_MAX_DATA        (OTA_MAX_PAYLOAD - 4)
#define OTA_RESP_MAX        160
#define OTA_RX_BUF_SIZE     4096
#define OTA_INTERBYTE_MS    1000
/* With auto light sleep: how long to stay awake after a UART wakeup. Covers the
 * host resending the frame lost to the wakeup (HELLO is resent every 2 s). */
#define OTA_WAKE_HOLD_MS    5000

enum {
    T_HELLO   = 0x01,
    T_BEGIN   = 0x02,
    T_DATA    = 0x03,
    T_END     = 0x04,
    T_ABORT   = 0x05,
    T_REBOOT  = 0x06,
    T_CONFIRM = 0x07,
    T_RESP    = 0x80,
};

enum {
    ST_OK               = 0,
    ST_BAD_STATE        = 1,
    ST_BAD_PARAM        = 2,
    ST_TOO_LARGE        = 3,
    ST_SEQ_ERROR        = 4,
    ST_FLASH_ERROR      = 5,
    ST_VERIFY_FAIL      = 6,
    ST_HASH_MISMATCH    = 7,
    ST_READBACK_FAIL    = 8,
    ST_PROJECT_MISMATCH = 9,
    ST_MARKER_MISSING   = 10,
    ST_ROLLBACK_PENDING = 11,
    ST_NO_SLOT          = 12,
    ST_UNKNOWN_CMD      = 13,
};

typedef enum {
    SESSION_IDLE,
    SESSION_RECEIVING,
    SESSION_FINALIZED,
} session_state_t;

/* Used to check that a new image contains this receiver.
 * The host tool (tools/uart_ota.py) looks for the same string. */
#define OTA_MARKER_LEN (sizeof(k_marker) - 1)
static const char k_marker[] __attribute__((used)) = "IEEE1451-UART-OTA-RECEIVER-v1";

static struct {
    QueueHandle_t   queue;
    bool            started;

    /* log muting */
    bool            muted;
    vprintf_like_t  prev_vprintf;
    TickType_t      last_activity;

    /* update session */
    session_state_t state;
    const esp_partition_t *target;
    esp_ota_handle_t handle;
    bool            handle_open;
    uint32_t        image_size;
    uint32_t        received;
    uint8_t         expected_sha[32];
    mbedtls_sha256_context sha;
    bool            sha_open;
    bool            has_last;
    uint32_t        last_offset;
    uint32_t        last_len;
    uint32_t        last_crc;
    uint8_t         marker_tail[OTA_MARKER_LEN];
    size_t          tail_len;
    bool            marker_found;

    /* SHA-256 of the running image (computed on the first HELLO, then cached) */
    bool            running_sha_valid;
    uint8_t         running_sha[32];

    /* frame parser */
    uint8_t         rx[OTA_HDR_LEN + OTA_MAX_PAYLOAD + OTA_CRC_LEN];
    size_t          rx_idx;
    size_t          rx_need;
    TickType_t      rx_last_byte;

#if CONFIG_PM_ENABLE
    /* keep awake so frames are not lost to auto light sleep */
    esp_pm_lock_handle_t pm_lock;
    bool            pm_held;
    TickType_t      wake_tick;
#endif
} s;

static uint8_t s_tx[OTA_HDR_LEN + OTA_RESP_MAX + OTA_CRC_LEN];
static uint8_t s_readback[1024];
static uint8_t s_scan[OTA_MARKER_LEN + OTA_MAX_DATA];

/* ------------------------------------------------------------------ */
/* helpers                                                            */
/* ------------------------------------------------------------------ */

static inline uint16_t rd16(const uint8_t *p) { return (uint16_t)(p[0] | (p[1] << 8)); }
static inline uint32_t rd32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}
static inline void wr16(uint8_t *p, uint16_t v) { p[0] = v & 0xFF; p[1] = v >> 8; }
static inline void wr32(uint8_t *p, uint32_t v)
{
    p[0] = v & 0xFF; p[1] = (v >> 8) & 0xFF; p[2] = (v >> 16) & 0xFF; p[3] = (v >> 24) & 0xFF;
}

static int null_vprintf(const char *fmt, va_list ap)
{
    (void)fmt; (void)ap;
    return 0;
}

static void log_mute(bool mute)
{
    if (mute && !s.muted) {
        s.prev_vprintf = esp_log_set_vprintf(null_vprintf);
        s.muted = true;
    } else if (!mute && s.muted) {
        esp_log_set_vprintf(s.prev_vprintf);
        s.muted = false;
    }
}

static void send_resp(uint8_t type, uint16_t seq, uint8_t status, esp_err_t err,
                      const uint8_t *extra, size_t extra_len)
{
    if (extra_len > OTA_RESP_MAX - 5) extra_len = OTA_RESP_MAX - 5;
    size_t plen = 5 + extra_len;
    uint8_t *p = s_tx;
    p[0] = OTA_MAGIC0;
    p[1] = OTA_MAGIC1;
    p[2] = OTA_PROTO_VERSION;
    p[3] = type | T_RESP;
    wr16(&p[4], seq);
    wr16(&p[6], (uint16_t)plen);
    p[8] = status;
    wr32(&p[9], (uint32_t)err);
    if (extra_len) memcpy(&p[13], extra, extra_len);
    uint32_t crc = esp_rom_crc32_le(0, p, OTA_HDR_LEN + plen);
    wr32(&p[OTA_HDR_LEN + plen], crc);
    uart_write_bytes(OTA_UART, p, OTA_HDR_LEN + plen + OTA_CRC_LEN);
}

static uint8_t running_img_state(void)
{
    esp_ota_img_states_t st;
    if (esp_ota_get_state_partition(esp_ota_get_running_partition(), &st) != ESP_OK) return 0xFF;
    return (st == ESP_OTA_IMG_UNDEFINED) ? 0xFF : (uint8_t)st;
}

/* Drop the current session. With revert_boot, point the boot slot back to the running one. */
static void session_reset(bool revert_boot)
{
    if (s.handle_open) {
        esp_ota_abort(s.handle);
        s.handle_open = false;
    }
    if (s.sha_open) {
        mbedtls_sha256_free(&s.sha);
        s.sha_open = false;
    }
    if (revert_boot) {
        const esp_partition_t *running = esp_ota_get_running_partition();
        const esp_partition_t *boot    = esp_ota_get_boot_partition();
        if (running && boot && boot != running) {
            esp_ota_set_boot_partition(running);
        }
    }
    s.state        = SESSION_IDLE;
    s.target       = NULL;
    s.image_size   = 0;
    s.received     = 0;
    s.has_last     = false;
    s.tail_len     = 0;
    s.marker_found = false;
}

static void marker_scan(const uint8_t *data, size_t len)
{
    if (s.marker_found) return;
    memcpy(s_scan, s.marker_tail, s.tail_len);
    memcpy(s_scan + s.tail_len, data, len);
    size_t total = s.tail_len + len;
    for (size_t i = 0; i + OTA_MARKER_LEN <= total; i++) {
        if (s_scan[i] == (uint8_t)k_marker[0] && memcmp(&s_scan[i], k_marker, OTA_MARKER_LEN) == 0) {
            s.marker_found = true;
            return;
        }
    }
    size_t keep = total < (OTA_MARKER_LEN - 1) ? total : (OTA_MARKER_LEN - 1);
    memcpy(s.marker_tail, s_scan + total - keep, keep);
    s.tail_len = keep;
}

/* SHA-256 of the written range, read back from flash */
static esp_err_t readback_sha256(const esp_partition_t *part, uint32_t size, uint8_t out[32])
{
    mbedtls_sha256_context ctx;
    mbedtls_sha256_init(&ctx);
    esp_err_t err = ESP_OK;
    if (mbedtls_sha256_starts(&ctx, 0) != 0) err = ESP_FAIL;
    for (uint32_t off = 0; err == ESP_OK && off < size; off += sizeof(s_readback)) {
        uint32_t n = size - off;
        if (n > sizeof(s_readback)) n = sizeof(s_readback);
        err = esp_partition_read(part, off, s_readback, n);
        if (err == ESP_OK && mbedtls_sha256_update(&ctx, s_readback, n) != 0) err = ESP_FAIL;
    }
    if (err == ESP_OK && mbedtls_sha256_finish(&ctx, out) != 0) err = ESP_FAIL;
    mbedtls_sha256_free(&ctx);
    return err;
}

/* ------------------------------------------------------------------ */
/* commands                                                           */
/* ------------------------------------------------------------------ */

static void handle_hello(uint16_t seq)
{
    const esp_partition_t *running = esp_ota_get_running_partition();
    const esp_partition_t *next    = esp_ota_get_next_update_partition(NULL);
    const esp_app_desc_t  *desc    = esp_app_get_description();

    if (!s.running_sha_valid && running &&
        esp_partition_get_sha256(running, s.running_sha) == ESP_OK) {
        s.running_sha_valid = true;
    }

    /* proto(1) img_state(1) session(1) rsv(1) slot_size(4) max_payload(2)
     * label(16) version(32) project(32) running_sha(32) */
    uint8_t x[4 + 4 + 2 + 16 + 32 + 32 + 32] = {0};
    x[0] = OTA_PROTO_VERSION;
    x[1] = running_img_state();
    x[2] = (uint8_t)s.state;
    wr32(&x[4], next ? next->size : 0);
    wr16(&x[8], OTA_MAX_DATA);
    if (running) strncpy((char *)&x[10], running->label, 16);
    strncpy((char *)&x[26], desc->version, 32);
    strncpy((char *)&x[58], desc->project_name, 32);
    if (s.running_sha_valid) memcpy(&x[90], s.running_sha, 32);
    send_resp(T_HELLO, seq, ST_OK, ESP_OK, x, sizeof(x));
}

static void handle_begin(uint16_t seq, const uint8_t *p, size_t len)
{
    if (len != 36) { send_resp(T_BEGIN, seq, ST_BAD_PARAM, ESP_OK, NULL, 0); return; }
    uint32_t size = rd32(p);
    const uint8_t *sha = p + 4;

    /* A resent BEGIN (same session, no DATA yet) is only re-ACKed */
    if (s.state == SESSION_RECEIVING && s.received == 0 && s.image_size == size &&
        memcmp(s.expected_sha, sha, 32) == 0) {
        send_resp(T_BEGIN, seq, ST_OK, ESP_OK, (const uint8_t *)s.target->label, 16);
        return;
    }

    /* Drop any previous session (aborted transfer or another finalized image)
     * and point the boot slot back to the running one */
    session_reset(true);

    if (running_img_state() == ESP_OTA_IMG_PENDING_VERIFY) {
        send_resp(T_BEGIN, seq, ST_ROLLBACK_PENDING, ESP_OK, NULL, 0);
        return;
    }
    const esp_partition_t *next = esp_ota_get_next_update_partition(NULL);
    if (next == NULL) { send_resp(T_BEGIN, seq, ST_NO_SLOT, ESP_OK, NULL, 0); return; }
    if (size == 0 || size > next->size) {
        send_resp(T_BEGIN, seq, ST_TOO_LARGE, ESP_OK, NULL, 0);
        return;
    }

    esp_err_t err = esp_ota_begin(next, size, &s.handle);
    if (err != ESP_OK) {
        send_resp(T_BEGIN, seq,
                  err == ESP_ERR_OTA_ROLLBACK_INVALID_STATE ? ST_ROLLBACK_PENDING : ST_FLASH_ERROR,
                  err, NULL, 0);
        return;
    }
    s.handle_open = true;

    mbedtls_sha256_init(&s.sha);
    s.sha_open = true;
    if (mbedtls_sha256_starts(&s.sha, 0) != 0) {
        session_reset(false);
        send_resp(T_BEGIN, seq, ST_FLASH_ERROR, ESP_FAIL, NULL, 0);
        return;
    }

    s.target     = next;
    s.image_size = size;
    s.received   = 0;
    memcpy(s.expected_sha, sha, 32);
    s.state      = SESSION_RECEIVING;
    send_resp(T_BEGIN, seq, ST_OK, ESP_OK, (const uint8_t *)next->label, 16);
}

static void data_resp(uint16_t seq, uint8_t status, esp_err_t err)
{
    uint8_t x[4];
    wr32(x, s.received);
    send_resp(T_DATA, seq, status, err, x, sizeof(x));
}

static void handle_data(uint16_t seq, const uint8_t *p, size_t len)
{
    if (s.state != SESSION_RECEIVING) { data_resp(seq, ST_BAD_STATE, ESP_OK); return; }
    if (len < 5) { data_resp(seq, ST_BAD_PARAM, ESP_OK); return; }

    uint32_t off = rd32(p);
    const uint8_t *data = p + 4;
    uint32_t n = (uint32_t)len - 4;
    uint32_t crc = esp_rom_crc32_le(0, data, n);

    /* The previous frame resent after a lost ACK: re-ACK without writing if identical */
    if (s.has_last && off == s.last_offset && n == s.last_len) {
        if (crc == s.last_crc) {
            data_resp(seq, ST_OK, ESP_OK);
        } else {
            session_reset(true);
            data_resp(seq, ST_SEQ_ERROR, ESP_OK);
        }
        return;
    }
    if (off != s.received) {
        session_reset(true);
        data_resp(seq, ST_SEQ_ERROR, ESP_OK);
        return;
    }
    if ((uint64_t)s.received + n > s.image_size) {
        session_reset(true);
        data_resp(seq, ST_TOO_LARGE, ESP_OK);
        return;
    }

    esp_err_t err = esp_ota_write(s.handle, data, n);
    if (err != ESP_OK) {
        session_reset(true);
        data_resp(seq, ST_FLASH_ERROR, err);
        return;
    }
    if (mbedtls_sha256_update(&s.sha, data, n) != 0) {
        session_reset(true);
        data_resp(seq, ST_FLASH_ERROR, ESP_FAIL);
        return;
    }
    marker_scan(data, n);

    s.received   += n;
    s.has_last    = true;
    s.last_offset = off;
    s.last_len    = n;
    s.last_crc    = crc;
    data_resp(seq, ST_OK, ESP_OK);
}

static void handle_end(uint16_t seq, const uint8_t *p, size_t len)
{
    if (len != 36) { send_resp(T_END, seq, ST_BAD_PARAM, ESP_OK, NULL, 0); return; }
    uint32_t size = rd32(p);
    const uint8_t *sha = p + 4;

    /* A resent END: re-ACK if the same image is already finalized */
    if (s.state == SESSION_FINALIZED) {
        bool same = (size == s.image_size) && memcmp(sha, s.expected_sha, 32) == 0;
        send_resp(T_END, seq, same ? ST_OK : ST_BAD_STATE, ESP_OK, NULL, 0);
        return;
    }
    if (s.state != SESSION_RECEIVING) { send_resp(T_END, seq, ST_BAD_STATE, ESP_OK, NULL, 0); return; }

    if (size != s.image_size || s.received != s.image_size || memcmp(sha, s.expected_sha, 32) != 0) {
        session_reset(true);
        send_resp(T_END, seq, ST_BAD_PARAM, ESP_OK, NULL, 0);
        return;
    }

    /* 1. SHA-256 of the received data */
    uint8_t got[32];
    int rc = mbedtls_sha256_finish(&s.sha, got);
    mbedtls_sha256_free(&s.sha);
    s.sha_open = false;
    if (rc != 0 || memcmp(got, s.expected_sha, 32) != 0) {
        session_reset(true);
        send_resp(T_END, seq, ST_HASH_MISMATCH, ESP_OK, NULL, 0);
        return;
    }

    /* 2. The new image contains this receiver (so the update path is not lost) */
    if (!s.marker_found) {
        session_reset(true);
        send_resp(T_END, seq, ST_MARKER_MISSING, ESP_OK, NULL, 0);
        return;
    }

    /* 3. Image check by esp_ota_end() (the handle is released either way) */
    esp_err_t err = esp_ota_end(s.handle);
    s.handle_open = false;
    if (err != ESP_OK) {
        session_reset(true);
        send_resp(T_END, seq, ST_VERIFY_FAIL, err, NULL, 0);
        return;
    }

    /* 4. SHA-256 read back from flash */
    err = readback_sha256(s.target, s.image_size, got);
    if (err != ESP_OK || memcmp(got, s.expected_sha, 32) != 0) {
        session_reset(true);
        send_resp(T_END, seq, ST_READBACK_FAIL, err, NULL, 0);
        return;
    }

    /* 5. Project name: do not boot an image of another project (e.g. the NCAP).
     * Compared with a fixed name rather than the running image's name, so an
     * image built under another name can still hand over to the TIM firmware. */
    esp_app_desc_t new_desc;
    err = esp_ota_get_partition_description(s.target, &new_desc);
    if (err != ESP_OK ||
        strncmp(new_desc.project_name, CONFIG_UART_OTA_PROJECT_NAME,
                sizeof(new_desc.project_name)) != 0) {
        session_reset(true);
        send_resp(T_END, seq, ST_PROJECT_MISMATCH, err, NULL, 0);
        return;
    }

    /* 6. Select it as the boot slot and check that it took effect */
    err = esp_ota_set_boot_partition(s.target);
    if (err != ESP_OK || esp_ota_get_boot_partition() != s.target) {
        session_reset(true);
        send_resp(T_END, seq, ST_FLASH_ERROR, err, NULL, 0);
        return;
    }

    s.state = SESSION_FINALIZED;
    send_resp(T_END, seq, ST_OK, ESP_OK, (const uint8_t *)s.target->label, 16);
}

static void handle_abort(uint16_t seq)
{
    session_reset(true);
    send_resp(T_ABORT, seq, ST_OK, ESP_OK, NULL, 0);
}

static void handle_reboot(uint16_t seq)
{
    if (s.state == SESSION_RECEIVING) session_reset(true);
    send_resp(T_REBOOT, seq, ST_OK, ESP_OK, NULL, 0);
    uart_wait_tx_done(OTA_UART, pdMS_TO_TICKS(500));
    vTaskDelay(pdMS_TO_TICKS(200));
    esp_restart();
}

static void handle_confirm(uint16_t seq)
{
    esp_err_t err = ESP_OK;
    if (running_img_state() == ESP_OTA_IMG_PENDING_VERIFY) {
        err = esp_ota_mark_app_valid_cancel_rollback();
    }
    uint8_t x[1] = { running_img_state() };
    send_resp(T_CONFIRM, seq, err == ESP_OK ? ST_OK : ST_FLASH_ERROR, err, x, sizeof(x));
}

static void dispatch(uint8_t type, uint16_t seq, const uint8_t *p, size_t len)
{
    s.last_activity = xTaskGetTickCount();
    log_mute(true);

    switch (type) {
    case T_HELLO:   handle_hello(seq);           break;
    case T_BEGIN:   handle_begin(seq, p, len);   break;
    case T_DATA:    handle_data(seq, p, len);    break;
    case T_END:     handle_end(seq, p, len);     break;
    case T_ABORT:   handle_abort(seq);           break;
    case T_REBOOT:  handle_reboot(seq);          break;
    case T_CONFIRM: handle_confirm(seq);         break;
    default:        send_resp(type & 0x7F, seq, ST_UNKNOWN_CMD, ESP_OK, NULL, 0); break;
    }
    /* Count the idle time from after long operations (erase, verify) */
    s.last_activity = xTaskGetTickCount();
}

/* ------------------------------------------------------------------ */
/* frame reception                                                    */
/* ------------------------------------------------------------------ */

static void parser_reset(void)
{
    s.rx_idx  = 0;
    s.rx_need = OTA_HDR_LEN;
}

static void parse_byte(uint8_t b)
{
    if (s.rx_idx == 0) {
        if (b == OTA_MAGIC0) s.rx[s.rx_idx++] = b;
        return;
    }
    if (s.rx_idx == 1) {
        if (b == OTA_MAGIC1) s.rx[s.rx_idx++] = b;
        else if (b != OTA_MAGIC0) s.rx_idx = 0;
        return;
    }

    s.rx[s.rx_idx++] = b;
    if (s.rx_idx == OTA_HDR_LEN) {
        uint16_t plen = rd16(&s.rx[6]);
        if (s.rx[2] != OTA_PROTO_VERSION || plen > OTA_MAX_PAYLOAD || (s.rx[3] & T_RESP)) {
            parser_reset();
            return;
        }
        s.rx_need = OTA_HDR_LEN + plen + OTA_CRC_LEN;
    }
    if (s.rx_idx < OTA_HDR_LEN || s.rx_idx < s.rx_need) return;

    size_t body = s.rx_need - OTA_CRC_LEN;
    uint32_t crc = esp_rom_crc32_le(0, s.rx, body);
    if (crc == rd32(&s.rx[body])) {
        dispatch(s.rx[3], rd16(&s.rx[4]), &s.rx[OTA_HDR_LEN], body - OTA_HDR_LEN);
    }
    /* No response on a CRC mismatch (the host resends with the same seq) */
    parser_reset();
}

/* With auto light sleep, block sleep so that no frame is lost while a
 * session is open, a frame is half received, or within OTA_WAKE_HOLD_MS of a
 * UART wakeup or data. Returns whether sleep is blocked (periodic checks needed). */
static bool pm_update(TickType_t now)
{
#if CONFIG_PM_ENABLE
    bool want = s.muted || s.rx_idx > 0 ||
                (now - s.wake_tick) < pdMS_TO_TICKS(OTA_WAKE_HOLD_MS);
    if (want && !s.pm_held) {
        esp_pm_lock_acquire(s.pm_lock);
    } else if (!want && s.pm_held) {
        esp_pm_lock_release(s.pm_lock);
    }
    s.pm_held = want;
    return want;
#else
    (void)now;
    return false;
#endif
}

static void ota_task(void *arg)
{
    (void)arg;
    static uint8_t chunk[256];
    const TickType_t session_timeout = pdMS_TO_TICKS(CONFIG_UART_OTA_SESSION_TIMEOUT_MS);
    parser_reset();
    bool holding = pm_update(xTaskGetTickCount());

    for (;;) {
        /* While receiving, in a session or blocking sleep, check timeouts every
         * 100 ms. Otherwise wait for the next UART event (no periodic wakeups). */
        TickType_t wait = (s.muted || s.rx_idx > 0 || holding) ? pdMS_TO_TICKS(100) : portMAX_DELAY;
        uart_event_t ev;
        if (xQueueReceive(s.queue, &ev, wait) == pdTRUE) {
            switch (ev.type) {
#if CONFIG_PM_ENABLE
            case UART_WAKEUP:
                /* The frame that woke us is lost. Stay awake for the resend */
                s.wake_tick = xTaskGetTickCount();
                break;
#endif
            case UART_DATA: {
#if CONFIG_PM_ENABLE
                s.wake_tick = xTaskGetTickCount();
#endif
                size_t avail = 0;
                uart_get_buffered_data_len(OTA_UART, &avail);
                while (avail > 0) {
                    int n = uart_read_bytes(OTA_UART, chunk,
                                            avail > sizeof(chunk) ? sizeof(chunk) : avail, 0);
                    if (n <= 0) break;
                    s.rx_last_byte = xTaskGetTickCount();
                    for (int i = 0; i < n; i++) parse_byte(chunk[i]);
                    avail -= (size_t)n;
                }
                break;
            }
            case UART_FIFO_OVF:
            case UART_BUFFER_FULL:
                /* Data was lost; abort a transfer in progress */
                uart_flush_input(OTA_UART);
                xQueueReset(s.queue);
                parser_reset();
                if (s.state == SESSION_RECEIVING) session_reset(true);
                break;
            default:
                break;
            }
        }

        TickType_t now = xTaskGetTickCount();
        if (s.rx_idx > 0 && (now - s.rx_last_byte) > pdMS_TO_TICKS(OTA_INTERBYTE_MS)) {
            parser_reset();
        }
        if (s.muted && (now - s.last_activity) > session_timeout) {
            /* Drop an unfinished transfer. A finalized one (END succeeded) keeps its boot slot */
            if (s.state == SESSION_RECEIVING) session_reset(true);
            log_mute(false);
            ESP_LOGW(TAG, "session timeout");
        }
        holding = pm_update(now);
    }
}

esp_err_t uart_ota_start(void)
{
    if (s.started || uart_is_driver_installed(OTA_UART)) return ESP_ERR_INVALID_STATE;

    esp_err_t err = uart_driver_install(OTA_UART, OTA_RX_BUF_SIZE, 0, 32, &s.queue, 0);
    if (err != ESP_OK) return err;

#if CONFIG_PM_ENABLE
    /* Auto light sleep: a frame arriving during sleep is lost, but RX edges
     * wake the chip (UART_WAKEUP) and it stays awake for the host's resend. */
    err = esp_pm_lock_create(ESP_PM_NO_LIGHT_SLEEP, 0, "uart_ota", &s.pm_lock);
    if (err == ESP_OK) {
        const uart_wakeup_cfg_t wk = {
            .wakeup_mode       = UART_WK_MODE_ACTIVE_THRESH,
            .rx_edge_threshold = 3,
        };
        err = uart_wakeup_setup(OTA_UART, &wk);
        if (err == ESP_OK) err = esp_sleep_enable_uart_wakeup(OTA_UART);
        if (err != ESP_OK) esp_pm_lock_delete(s.pm_lock);
    }
    if (err != ESP_OK) {
        uart_driver_delete(OTA_UART);
        return err;
    }
#endif

    if (xTaskCreate(ota_task, "uart_ota", 6144, NULL, CONFIG_UART_OTA_TASK_PRIORITY, NULL) != pdPASS) {
#if CONFIG_PM_ENABLE
        esp_pm_lock_delete(s.pm_lock);
#endif
        uart_driver_delete(OTA_UART);
        return ESP_ERR_NO_MEM;
    }
    s.started = true;

    const esp_partition_t *running = esp_ota_get_running_partition();
    ESP_LOGI(TAG, "ready on UART%d (running %s, state 0x%02x, marker %s)",
             (int)OTA_UART, running ? running->label : "?", running_img_state(), k_marker);
    if (running_img_state() == ESP_OTA_IMG_PENDING_VERIFY) {
        ESP_LOGW(TAG, "running image is pending verification; host must send CONFIRM");
    }
    return ESP_OK;
}
