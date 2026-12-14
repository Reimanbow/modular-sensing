/**
 * @file ncap_poll.cpp
 * @brief NCAP sensor polling management
 *
 * on_tim_announcement:
 *   Only registers the peer and UUID and closes the Announcement channel;
 *   everything else is handed to discovery_task_fn right away so that the
 *   ncap_task receive loop is not blocked for long.
 *
 * discovery_task_fn (a one-shot task per TIM):
 *   1. fn=13: read the TIM name
 *   2. fn=14: read the channel IDs
 *   3. fn=2: read each channel's TC TEDS / Calibration TEDS and build ChanInfo
 *   4. switch all channels to the Operating state
 *   5. start the polling task (fn=1 every 5 s) and exit
 *
 * Polling task:
 *   Converts raw data to physical values with the Calibration TEDS coefficients and
 *   prints them with the SI unit notation of the TC TEDS. It stops after a run of
 *   cycles in which every channel failed and restarts on the next TimAnnouncement.
 */
#include <sdkconfig.h>

#include <string.h>
#include <esp_log.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <freertos/semphr.h>

#include <esp_system.h>

#if CONFIG_IEEE1451_NCAP_LATENCY_GPIO
#include <driver/gpio.h>
#endif

#include <thread_comm.h>
#include <transducer_services/ncap/ncap_services.h>
#include <args/error_codes.h>
#include <args/uuid.h>
#include <ieee1451_config.h>

#include "ncap_events.h"
#include "ncap_decode.h"
#include "ncap_poll.h"

using namespace IEEE1451Dot0;
using namespace IEEE1451Dot0::Args;
using namespace IEEE1451Dot0::ModuleCommunication;

static const char *TAG = "ncap_poll";
static const char *EVENT_TAG = "ncap_event";

/* Associate the sender of a received channel with the TIM UUID. */
static UInt16 bind_peer(UInt16 commId, UUID timId)
{
    otIp6Address peerAddress;
    UInt16 rc = thread_comm_get_peer_addr(commId, &peerAddress);
    if (get_error_enum(rc) != ErrorEnum::NO_ERROR) {
        return rc;
    }
    return thread_comm_register_dest_with_uuid(&peerAddress, timId);
}

/* Look up the TIM UUID associated with the sender of a received channel. */
static UInt16 peer_uuid(UInt16 commId, UUID *timId)
{
    otIp6Address peerAddress;
    UInt16 rc = thread_comm_get_peer_addr(commId, &peerAddress);
    if (get_error_enum(rc) != ErrorEnum::NO_ERROR) {
        return rc;
    }
    return thread_comm_lookup_uuid_by_addr(&peerAddress, timId);
}

/* NcapServices pointer set by ncap_task */
static NcapServices *s_ncap_services = nullptr;

/* Mutex protecting g_poll_slots / g_discovering_slots.
 * discovery_task_fn (per TIM), the polling tasks (per TIM) and the single NCAP receive loop
 * read and write these arrays from different tasks. Without mutual exclusion,
 * "find a free slot -> write it" can race and two tasks can take the same slot. */
static SemaphoreHandle_t g_poll_mutex = nullptr;

static inline void poll_lock(void)   { if (g_poll_mutex) xSemaphoreTake(g_poll_mutex, portMAX_DELAY); }
static inline void poll_unlock(void) { if (g_poll_mutex) xSemaphoreGive(g_poll_mutex); }

void ncap_poll_init(NcapServices *services)
{
    s_ncap_services = services;
    if (g_poll_mutex == nullptr) {
        g_poll_mutex = xSemaphoreCreateMutex();
    }
#if CONFIG_IEEE1451_NCAP_LATENCY_GPIO
    gpio_config_t io_conf = {};
    io_conf.pin_bit_mask = 1ULL << CONFIG_IEEE1451_NCAP_LATENCY_GPIO_NUM;
    io_conf.mode = GPIO_MODE_OUTPUT;
    gpio_config(&io_conf);
    gpio_set_level((gpio_num_t)CONFIG_IEEE1451_NCAP_LATENCY_GPIO_NUM, 0);
#endif
}

/* NcapServices::sendCommand() allocates its work area from the heap on every call,
 * so calling it from several tasks at once is safe. Replies are waited for
 * concurrently; there is no need to serialize them. */
static UInt16 send_command(UUID timId, UInt8 classId, UInt8 fnId,
                           UInt16 channelId, const ArgumentArray *inArgs,
                           ArgumentArray *outArgs)
{
    return s_ncap_services->sendCommand(timId, classId, fnId, channelId, inArgs, outArgs);
}

/* ============================================================
 * Sensor polling task management
 * ============================================================ */
/* Match the TIM-side limit (CONFIG_IEEE1451_MAX_TRANSDUCER_CHANNELS) */
static constexpr int MAX_TIM_CHANNELS = IEEE1451_MAX_TRANSDUCER_CHANNELS;

struct PollArg {
    UUID            timId;
    /* Channels to poll (queried by ch_id). Read and written under poll_lock(). */
    UInt8           numChannels;
    ChanInfo        chanInfo[MAX_TIM_CHANNELS];  /* Information from the TC TEDS / Calibration TEDS */
    volatile bool   stop;
};

struct TimPollSlot {
    bool     active;
    UUID     timId;
    PollArg *parg;  /* Once the task has stopped it deletes parg itself, so do not touch it */
    TickType_t startTick;  /* Polling start time (used to detect a TIM restart) */
};

/* An Announcement that arrives within this time after polling starts is treated as a
 * duplicate sent at boot and dropped. A later one means the TIM restarted (flash or reset). */
static constexpr uint32_t RESTART_GUARD_MS = 10000;
static TimPollSlot g_poll_slots[CONFIG_IEEE1451_NCAP_MAX_TIM_SLOTS];

/* Tracks TIMs whose discovery_task_fn is running (not yet in g_poll_slots),
 * so that a re-discovery triggered by a Heartbeat does not start a second
 * task for a TIM that is already being discovered. */
struct TimDiscoveringSlot {
    bool       active;
    UUID       timId;
    TickType_t startTick;  /* Time discovery started (or restarted) */
    bool       restart;    /* TIM restart detected; the discovery task starts over */
};
static TimDiscoveringSlot g_discovering_slots[CONFIG_IEEE1451_NCAP_MAX_TIM_SLOTS];

static bool is_being_polled(const UUID &timId)
{
    poll_lock();
    bool found = false;
    for (auto &slot : g_poll_slots) {
        if (slot.active && memcmp(&slot.timId, &timId, sizeof(UUID)) == 0) { found = true; break; }
    }
    poll_unlock();
    return found;
}

/* For a TIM being polled: if RESTART_GUARD_MS or more have passed since polling started,
 * stop polling and return true (TIM restart). Otherwise do nothing and return false. */
static bool stop_polling_for_restart(const UUID &timId)
{
    poll_lock();
    bool stopped = false;
    for (auto &slot : g_poll_slots) {
        if (!slot.active || memcmp(&slot.timId, &timId, sizeof(UUID)) != 0) continue;
        if (xTaskGetTickCount() - slot.startTick >= pdMS_TO_TICKS(RESTART_GUARD_MS)) {
            slot.parg->stop = true;
            slot.active = false;
            stopped = true;
        }
        break;
    }
    poll_unlock();
    return stopped;
}

static bool is_being_discovered(const UUID &timId)
{
    poll_lock();
    bool found = false;
    for (auto &slot : g_discovering_slots) {
        if (slot.active && memcmp(&slot.timId, &timId, sizeof(UUID)) == 0) { found = true; break; }
    }
    poll_unlock();
    return found;
}

/* Call from the Announcement/Heartbeat handlers right after the is_being_polled() /
 * is_being_discovered() check passes and before starting the discovery task. If called
 * after the task starts, a duplicate Announcement that arrives while the task is
 * waiting to run slips past the guard and starts a second discovery. */
static void mark_discovering(const UUID &timId)
{
    poll_lock();
    for (auto &slot : g_discovering_slots) {
        if (!slot.active) {
            slot.active    = true;
            memcpy(&slot.timId, &timId, sizeof(UUID));
            slot.startTick = xTaskGetTickCount();
            slot.restart   = false;
            break;
        }
    }
    poll_unlock();
}

/* For a TIM being discovered: if RESTART_GUARD_MS or more have passed since discovery
 * started, request a restart and return true (TIM restart). Otherwise return false
 * (duplicate Announcement at boot). */
static bool request_discovery_restart(const UUID &timId)
{
    poll_lock();
    bool requested = false;
    for (auto &slot : g_discovering_slots) {
        if (!slot.active || memcmp(&slot.timId, &timId, sizeof(UUID)) != 0) continue;
        if (xTaskGetTickCount() - slot.startTick >= pdMS_TO_TICKS(RESTART_GUARD_MS)) {
            slot.restart   = true;
            slot.startTick = xTaskGetTickCount();
            requested = true;
        }
        break;
    }
    poll_unlock();
    return requested;
}

/* Whether a restart is requested. consume=true withdraws the request (called by the side that restarts). */
static bool discovery_restart_pending(const UUID &timId, bool consume)
{
    poll_lock();
    bool pending = false;
    for (auto &slot : g_discovering_slots) {
        if (!slot.active || memcmp(&slot.timId, &timId, sizeof(UUID)) != 0) continue;
        pending = slot.restart;
        if (consume) slot.restart = false;
        break;
    }
    poll_unlock();
    return pending;
}

static void unmark_discovering(const UUID &timId)
{
    poll_lock();
    for (auto &slot : g_discovering_slots) {
        if (slot.active && memcmp(&slot.timId, &timId, sizeof(UUID)) == 0) {
            slot.active = false;
            break;
        }
    }
    poll_unlock();
}

static void bytes_to_hex(const uint8_t *bytes, size_t len, char *out, size_t out_len)
{
    static const char hex[] = "0123456789abcdef";
    if (out_len == 0) return;

    size_t pos = 0;
    for (size_t i = 0; i < len && pos + 2 < out_len; ++i) {
        out[pos++] = hex[(bytes[i] >> 4) & 0x0F];
        out[pos++] = hex[bytes[i] & 0x0F];
    }
    out[pos] = '\0';
}

static void uuid_to_hex(const UUID *uuid, char *out, size_t out_len)
{
    bytes_to_hex(reinterpret_cast<const uint8_t *>(uuid), sizeof(UUID), out, out_len);
}

static bool read_teds_segment(const UUID &timId, UInt8 channelId, UInt8 accessCode,
                              ArgumentArray *outArgs, UInt16 *lastRc)
{
    static constexpr int RETRIES = 3;

    for (int attempt = 1; attempt <= RETRIES; ++attempt) {
        Argument inBuf[2] = {};
        inBuf[0].type        = TypeCode::UINT8_TC;
        inBuf[0].valueUInt8  = accessCode;
        inBuf[1].type        = TypeCode::UINT32_TC;
        inBuf[1].valueUInt32 = 0;   /* offset */
        ArgumentArray inArgs = { 2, 2, inBuf };

        if (outArgs) {
            outArgs->length = 0;
        }

        UInt16 rc = send_command(timId, 1, 2, channelId, &inArgs, outArgs);
        if (lastRc) *lastRc = rc;

        if (get_error_enum(rc) == ErrorEnum::NO_ERROR &&
            outArgs && outArgs->length >= 2 &&
            outArgs->data[1].type == TypeCode::OCTET_ARRAY_TC) {
            return true;
        }

        ESP_LOGW(TAG, "TEDS read retry ch=%u access=%u rc=0x%04x (%d/%d)",
                 (unsigned)channelId, (unsigned)accessCode, (unsigned)rc,
                 attempt, RETRIES);
        /* If the TIM restarted, this discovery starts over, so do not retry */
        if (discovery_restart_pending(timId, false)) return false;
        vTaskDelay(pdMS_TO_TICKS(50));
    }

    return false;
}

/* Read one channel's TC TEDS (fn=2, accessCode=3) and Calibration TEDS (accessCode=5)
 * and build ChanInfo. The NCAP gets the unit and conversion without knowing the sensor model.
 * @return true if the TC TEDS was read */
static bool fetch_chan_info(const UUID &timId, UInt8 ch, ChanInfo *out)
{
    ChanInfo ci;
    bool tc_ok = false;

    Argument outBuf2[2] = {};
    ArgumentArray outArgs2 = { 2, 0, outBuf2 };
    UInt16 rc2 = 0;
    if (read_teds_segment(timId, ch, 3 /* TC TEDS */, &outArgs2, &rc2)) {
        const UInt8Array &teds = outArgs2.data[1].valueUInt8Array;
        ci    = parse_tc_teds(teds.data, teds.length);
        tc_ok = true;
    } else {
        ESP_LOGW(TAG, "ch%d TC TEDS read failed (rc=0x%04x)", ch, rc2);
    }
    ci.ch_id = ch;

    /* Get the LinOnly (a0, a1). Without a TEDS or on a parse error the identity
     * coefficients (a0=0, a1=1) remain and raw is output unchanged. */
    Argument calOutBuf[2] = {};
    ArgumentArray calOutArgs = { 2, 0, calOutBuf };
    UInt16 rc5 = 0;
    read_teds_segment(timId, ch, 5 /* Calibration TEDS */, &calOutArgs, &rc5);
    if (get_error_enum(rc5) == ErrorEnum::NO_ERROR && calOutArgs.length >= 2 &&
        calOutArgs.data[1].type == TypeCode::OCTET_ARRAY_TC &&
        calOutArgs.data[1].valueUInt8Array.length > 0) {
        const UInt8Array &cal = calOutArgs.data[1].valueUInt8Array;
        ci.cal_valid = parse_cal_teds(cal.data, cal.length, &ci.a0, &ci.a1);
        if (!ci.cal_valid) {
            ESP_LOGW(TAG, "ch%d Calibration TEDS parse failed (len=%u)",
                     ch, (unsigned)cal.length);
        }
    }
    if (!ci.cal_valid) {
        ESP_LOGW(TAG, "ch%d: no Calibration TEDS, identity coefficients", ch);
    }

    const char *ustr = ci.unit;
    ESP_LOGI(TAG, "ch%d TC TEDS → unit=%-12s mod_lenth=%d a0=%.6g a1=%.6g cal=%d",
             ch, ustr, ci.mod_lenth, (double)ci.a0, (double)ci.a1, (int)ci.cal_valid);
    ESP_LOGI(EVENT_TAG, "NCAP_CHANNEL ch=%u unit=%s sample_bytes=%u a0=%.6g a1=%.6g cal=%d",
             (unsigned)ch, ustr, (unsigned)ci.mod_lenth,
             (double)ci.a0, (double)ci.a1, (int)ci.cal_valid);
    *out = ci;
    return tc_ok;
}

/* ============================================================
 * Callback implementation
 * ============================================================ */

/* Argument passed to the task that runs Discovery (fn=13/14, TEDS reads, Operating
 * transition, polling task start). This takes seconds to tens of seconds depending on the
 * number of channels, so it runs in its own task to keep the ncap_task receive loop free.
 * Only a copy of timId is passed (everything else is either no longer needed or
 * fetched again with sendCommand inside the task). */
struct DiscoveryArg {
    UUID timId;
};

static void discovery_task_fn(void *arg)
{
    DiscoveryArg *darg = static_cast<DiscoveryArg *>(arg);
    UUID timId = darg->timId;
    delete darg;

    char uuid_hex[33];
    uuid_to_hex(&timId, uuid_hex, sizeof(uuid_hex));

    /* mark_discovering(timId) has already been called by the caller (on_tim_announcement /
     * on_tim_heartbeat) before the task was started. Calling it here would leave no guard
     * against duplicate Announcements/Heartbeats arriving before this task is scheduled. */

    /* If the TIM restarts during discovery (requested by on_tim_announcement), start over
     * from here and discard what was read from the old TIM. */
restart:
    /* TIM Discovery (fn=13) */
    Argument outBuf13[2];
    ArgumentArray outArgs13 = { 2, 0, outBuf13 };
    UInt16 rc = send_command(timId, 1, 13, 0, nullptr, &outArgs13);
    _String timName = { 0, nullptr };
    if (get_error_enum(rc) == ErrorEnum::NO_ERROR && outArgs13.length > 0) {
        timName = outArgs13.data[0].valueString;
        ESP_LOGI(TAG, "TIM name: %.*s", timName.length, timName.data);
    }
    /* Later commands overwrite the reply buffer, so copy the name for display */
    char tim_name[NCAP_EVENT_NAME_LEN] = "";
    if (timName.data != nullptr) {
        size_t n = timName.length < sizeof(tim_name) - 1 ? timName.length : sizeof(tim_name) - 1;
        memcpy(tim_name, timName.data, n);
        tim_name[n] = '\0';
    }

    /* Transducer Discovery (fn=14)
     * This can fail under congestion from the burst of simultaneous Announcements at boot.
     * Continuing with numChannels=0 would leave a zero-channel polling task waiting forever
     * without an error, so retry as for the TEDS reads and abort discovery here if it
     * still fails. */
    static constexpr int DISCOVERY_RETRIES = 3;
    UInt8 numChannels = 0;
    /* channelIds array of the reply (Table 75). IDs are not necessarily contiguous 1..N. */
    UInt8 chIds[MAX_TIM_CHANNELS] = {};
    bool discovery_ok = false;
    for (int attempt = 1; attempt <= DISCOVERY_RETRIES; ++attempt) {
        Argument discBuf[4];
        ArgumentArray discOut = { 4, 0, discBuf };
        rc = send_command(timId, 1, 14, 0, nullptr, &discOut);
        if (get_error_enum(rc) == ErrorEnum::NO_ERROR && discOut.length > 0) {
            numChannels = discOut.data[0].valueUInt8;
            if (numChannels > MAX_TIM_CHANNELS) {
                ESP_LOGW(TAG, "uuid=%s: %u channels, only first %d tracked",
                         uuid_hex, (unsigned)numChannels, MAX_TIM_CHANNELS);
                numChannels = MAX_TIM_CHANNELS;
            }
            const bool has_ids = discOut.length >= 2 &&
                                 discOut.data[1].type == TypeCode::UINT8_ARRAY_TC &&
                                 discOut.data[1].valueUInt8Array.data != nullptr;
            for (UInt8 i = 0; i < numChannels; ++i) {
                chIds[i] = (has_ids && i < discOut.data[1].valueUInt8Array.length)
                               ? discOut.data[1].valueUInt8Array.data[i]
                               : static_cast<UInt8>(i + 1);
            }
            discovery_ok = true;
            break;
        }
        ESP_LOGW(TAG, "Transducer Discovery (fn=14) failed rc=0x%04x (%d/%d)",
                 (unsigned)rc, attempt, DISCOVERY_RETRIES);
        if (discovery_restart_pending(timId, false)) break;
        vTaskDelay(pdMS_TO_TICKS(50));
    }
    if (discovery_restart_pending(timId, true)) {
        ESP_LOGI(TAG, "uuid=%s: TIM restarted during discovery, starting over", uuid_hex);
        goto restart;
    }
    if (!discovery_ok) {
        ESP_LOGW(TAG, "uuid=%s: Transducer Discovery failed after %d attempts, aborting",
                 uuid_hex, DISCOVERY_RETRIES);
        ncap_event_post_tim(NcapEventType::TimDiscoveryFailed, &timId);
        unmark_discovering(timId);
        vTaskDelete(NULL);
        return;
    }
    ESP_LOGI(TAG, "Transducer channels: %d", numChannels);
    ESP_LOGI(EVENT_TAG, "NCAP_DISCOVERY channels=%u", (unsigned)numChannels);

    /* Read each channel's TC TEDS / Calibration TEDS and build ChanInfo.
     * If any channel's TC TEDS cannot be read, do not poll with unknown units; discovery
     * fails instead (the TIM Heartbeat triggers re-discovery). */
    ChanInfo tmp_chan_info[MAX_TIM_CHANNELS] = {};
    for (UInt8 i = 0; i < numChannels; ++i) {
        const bool tc_ok = fetch_chan_info(timId, chIds[i], &tmp_chan_info[i]);
        if (discovery_restart_pending(timId, true)) {
            ESP_LOGI(TAG, "uuid=%s: TIM restarted during discovery, starting over", uuid_hex);
            goto restart;
        }
        if (!tc_ok) {
            ESP_LOGW(TAG, "uuid=%s: ch%u TC TEDS unavailable, discovery failed",
                     uuid_hex, (unsigned)chIds[i]);
            ncap_event_post_tim(NcapEventType::TimDiscoveryFailed, &timId);
            unmark_discovering(timId);
            vTaskDelete(NULL);
            return;
        }
    }

    /* After reading the TEDS, switch all channels to the Operating state. */
    for (UInt8 i = 0; i < numChannels; ++i) {
        send_command(timId, 4, 1, chIds[i], nullptr, nullptr);
    }

    /* If this is a re-announcement from the same TIM, stop the old polling task. */
    poll_lock();
    for (auto &slot : g_poll_slots) {
        if (slot.active && memcmp(&slot.timId, &timId, sizeof(UUID)) == 0) {
            slot.parg->stop = true;
            slot.active = false;
            break;
        }
    }
    poll_unlock();

    /* Start the polling task.
     * The task deletes parg itself when it exits, so do not touch it here. */
    PollArg *parg = new PollArg;
    memcpy(&parg->timId, &timId, sizeof(UUID));
    parg->numChannels = numChannels;
    memcpy(parg->chanInfo, tmp_chan_info, sizeof(tmp_chan_info));
    parg->stop = false;

    BaseType_t poll_created = xTaskCreate([](void *arg) {
        PollArg *p     = static_cast<PollArg *>(arg);
        UUID    *tid   = &p->timId;
        Argument      dataBuf[4];
        ArgumentArray dataOut = { 4, 0, dataBuf };
        /* If cycles in which every channel failed continue this many times, the TIM is
         * considered unreachable. Failures of only some channels (module removed, etc.) do not stop it. */
        static constexpr int MAX_FAIL = 3;
        int fail_count = 0;

        /* Wait for the old polling task to exit. Discovery (fn=13/14/TEDS reads) has
         * already shown that the TIM responds, so no long wait for TIM re-initialization
         * is needed. sendCommand is safe to call concurrently, so the old task sending
         * at the same time causes no conflict.
         * This wait adds directly to reconfiguration time (Announcement -> first result), so keep it minimal. */
        vTaskDelay(pdMS_TO_TICKS(100));

        while (!p->stop) {
            int ok_in_cycle = 0, fail_in_cycle = 0;
            for (UInt8 i = 0; !p->stop; ++i) {
                /* Copy one channel at a time under the lock. */
                ChanInfo ci;
                poll_lock();
                const bool have = i < p->numChannels;
                if (have) ci = p->chanInfo[i];
                poll_unlock();
                if (!have) break;
                const UInt8 ch = ci.ch_id;

                memset(dataBuf, 0, sizeof(dataBuf));
                dataOut.length = 0;

#if CONFIG_IEEE1451_NCAP_LATENCY_GPIO
                gpio_set_level((gpio_num_t)CONFIG_IEEE1451_NCAP_LATENCY_GPIO_NUM, 1);
#endif
                UInt16 rc = send_command(*tid, 3, 1, ch, nullptr, &dataOut);
#if CONFIG_IEEE1451_NCAP_LATENCY_GPIO
                gpio_set_level((gpio_num_t)CONFIG_IEEE1451_NCAP_LATENCY_GPIO_NUM, 0);
#endif
                /* If a re-Announcement started reconfiguration during the exchange, discard results
                 * based on the old ChanInfo (avoids logging with a stale unit/calibration). */
                if (p->stop) break;
                if (get_error_enum(rc) == ErrorEnum::NO_ERROR && dataOut.length >= 3) {
                    ++ok_in_cycle;
                    const UInt8Array &raw = dataOut.data[2].valueUInt8Array;

                    int64_t raw_val = 0;
                    float value = chan_raw_to_value(ci, raw.data, raw.length, &raw_val);

                    const char *ustr = ci.unit;
                    char raw_hex[65] = {};
                    bytes_to_hex(raw.data, raw.length < 32 ? raw.length : 32,
                                 raw_hex, sizeof(raw_hex));
                    ESP_LOGI(TAG, "ch%d %s: value=%.4f raw=%s (%u bytes)",
                             ch, ustr, (double)value, raw_hex, (unsigned)raw.length);
                    ESP_LOGI(EVENT_TAG, "NCAP_RESULT ch=%u unit=%s value=%.4f raw=%s cal=%d",
                             (unsigned)ch, ustr, (double)value, raw_hex,
                             (int)ci.cal_valid);
                } else {
                    ++fail_in_cycle;
                    ESP_LOGW(TAG, "ch%d: read failed 0x%04x", ch, rc);
                }
            }
            if (p->stop) break;

            if (ok_in_cycle > 0) {
                fail_count = 0;
                ncap_event_post_tim(NcapEventType::TimSeen, tid);
            } else if (fail_in_cycle > 0) {
                ++fail_count;
                ESP_LOGW(TAG, "all channels failed (%d/%d)", fail_count, MAX_FAIL);
                if (fail_count >= MAX_FAIL) {
                    ESP_LOGW(TAG, "TIM unreachable, stopping poll (waiting for re-announce)");
                    ncap_event_post_tim(NcapEventType::TimUnreachable, tid);
                    p->stop = true;
                }
            }
            if (!p->stop) vTaskDelay(pdMS_TO_TICKS(5000));
        }

        /* Clear our own slot, then delete the task. */
        poll_lock();
        for (auto &slot : g_poll_slots) {
            if (slot.parg == p) {
                slot.active = false;
                break;
            }
        }
        poll_unlock();
        delete p;
        vTaskDelete(NULL);
    }, "ncap_poll", 8192, parg, 4, nullptr);

    if (poll_created != pdPASS) {
        /* Registering in g_poll_slots without checking the return value would make
         * is_being_polled() keep returning true with no task behind it; heartbeat recovery
         * would then be blocked too and this TIM would be stranded forever. */
        ESP_LOGE(TAG, "uuid=%s: failed to start polling task", uuid_hex);
        delete parg;
        ncap_event_post_tim(NcapEventType::TimDiscoveryFailed, &timId);
    } else {
        /* Register in the tracking table */
        poll_lock();
        for (auto &slot : g_poll_slots) {
            if (!slot.active) {
                slot.active = true;
                memcpy(&slot.timId, &timId, sizeof(UUID));
                slot.parg = parg;
                slot.startTick = xTaskGetTickCount();
                break;
            }
        }
        poll_unlock();
        ncap_event_post_tim(NcapEventType::TimPolling, &timId,
                            tim_name, strlen(tim_name), numChannels);
    }

    /* Log free heap as the number of registered TIMs grows, to locate resource
     * limits (heap state just before a crash). */
    {
        poll_lock();
        int active_count = 0;
        for (auto &slot : g_poll_slots) {
            if (slot.active) ++active_count;
        }
        poll_unlock();
        ESP_LOGI(EVENT_TAG, "NCAP_HEAP active_tims=%d free=%u min_free=%u",
                 active_count,
                 (unsigned)esp_get_free_heap_size(),
                 (unsigned)esp_get_minimum_free_heap_size());
    }

    unmark_discovering(timId);
    vTaskDelete(NULL);
}

void on_tim_announcement(UInt16 rcvCommId, const UUID *timId,
                         _String timName,
                         UInt8 addressType, const OctetArray *address)
{
    (void)addressType;
    (void)address;

    ncap_event_post_tim(NcapEventType::TimAnnounced, timId, timName.data, timName.length);

    char uuid_hex[33];
    uuid_to_hex(timId, uuid_hex, sizeof(uuid_hex));

    ESP_LOGI(TAG, "TimAnnouncement: TIM='%.*s'", timName.length, timName.data);
    ESP_LOGI(EVENT_TAG, "NCAP_TIM name=%.*s uuid=%s event=announcement",
             timName.length, timName.data, uuid_hex);

    /* Associate the receiving peer with timId. Do this before closing rcvCommId. */
    {
        UInt16 rc = bind_peer(rcvCommId, *timId);
        if (get_error_enum(rc) == ErrorEnum::NO_ERROR) {
            ESP_LOGI(TAG, "Network peer registered for TIM UUID");
        }
    }

    /* Close the Announcement commId before sendCommand.
     * Otherwise a channel with the same peer remains and the fn=13/14
     * Reply is routed to this commId by mistake and times out. */
    thread_comm_get_net_comm()->close(rcvCommId);

    /* A TIM can send the same Announcement several times right after boot.
     * Starting a second discovery task for a TIM already being discovered or polled
     * makes two tasks send commands to the same TIM at once; they fight over the reply
     * channel and discovery can take abnormally long (over 90 s), so this is suppressed.
     *
     * However, an Announcement that arrives RESTART_GUARD_MS or more after polling started
     * means the TIM restarted. Stop the old polling and redo discovery at once
     * (recovering without waiting for the unreachable check and the Heartbeat). The old
     * polling is stopped first so it does not send commands alongside the new discovery. */
    if (is_being_discovered(*timId)) {
        if (request_discovery_restart(*timId)) {
            ESP_LOGI(TAG, "uuid=%s: re-announcement while discovering, treating as TIM restart",
                     uuid_hex);
            ncap_event_post_tim(NcapEventType::TimRestarted, timId, timName.data, timName.length);
        } else {
            ESP_LOGI(TAG, "uuid=%s: discovering, ignoring duplicate announcement", uuid_hex);
        }
        return;
    }
    if (is_being_polled(*timId)) {
        if (!stop_polling_for_restart(*timId)) {
            ESP_LOGI(TAG, "uuid=%s: polling just started, ignoring duplicate announcement",
                     uuid_hex);
            return;
        }
        ESP_LOGI(TAG, "uuid=%s: re-announcement while polling, treating as TIM restart",
                 uuid_hex);
        ncap_event_post_tim(NcapEventType::TimRestarted, timId, timName.data, timName.length);
    }

    /* From here on (fn=13/14, TEDS reads, Operating transition, polling task start) the
     * work takes seconds to tens of seconds depending on the number of channels. To avoid
     * blocking the ncap_task receive loop (this function's caller), it runs in its own task
     * and this returns at once, so other TIMs' Announcements/Heartbeats are still accepted.
     *
     * Call mark_discovering() here (before starting the task). Calling it inside
     * discovery_task_fn lets a duplicate Announcement that arrives while the task waits
     * to run slip past the guard above and start a second discovery task for the same TIM. */
    mark_discovering(*timId);
    DiscoveryArg *darg = new DiscoveryArg;
    darg->timId = *timId;
    BaseType_t created = xTaskCreate(discovery_task_fn, "ncap_discovery", 8192, darg, 4, nullptr);
    if (created != pdPASS) {
        /* This can fail when the heap is tight during a burst of simultaneous Announcements.
         * Ignoring the return value would make this TIM disappear without any log. */
        ESP_LOGE(TAG, "uuid=%s: failed to start discovery task, dropping announcement",
                 uuid_hex);
        delete darg;
        unmark_discovering(*timId);
    }
}

void on_tim_heartbeat(UInt16 rcvCommId, _String timName)
{
    ESP_LOGI(TAG, "TimHeartbeat: '%.*s'", timName.length, timName.data);

    /* The Heartbeat carries no UUID, so look it up from the registered peer. */
    UUID timId;
    UInt16 rc = peer_uuid(rcvCommId, &timId);
    if (get_error_enum(rc) != ErrorEnum::NO_ERROR) {
        ESP_LOGW(TAG, "TimHeartbeat: UUID not registered for peer (rc=0x%04x), ignoring", rc);
        return;
    }

    char uuid_hex[33];
    uuid_to_hex(&timId, uuid_hex, sizeof(uuid_hex));

    /* A TIM lost through a discovery failure or a task start failure does not resend its
     * Announcement (sent only once at boot), so without a re-discovery triggered by the
     * Heartbeat it has no way back. Do nothing if it is already being polled or
     * discovered (prevents duplicate starts). */
    if (is_being_polled(timId) || is_being_discovered(timId)) {
        return;
    }

    ESP_LOGW(TAG, "uuid=%s: heartbeat from unpolled TIM, re-triggering discovery", uuid_hex);
    ESP_LOGI(EVENT_TAG, "NCAP_TIM uuid=%s event=heartbeat_recover", uuid_hex);
    ncap_event_post_tim(NcapEventType::TimRecovering, &timId, timName.data, timName.length);

    /* mark_discovering() before starting the task, for the same reason as in on_tim_announcement(). */
    mark_discovering(timId);
    DiscoveryArg *darg = new DiscoveryArg;
    darg->timId = timId;
    BaseType_t created = xTaskCreate(discovery_task_fn, "ncap_discovery", 8192, darg, 4, nullptr);
    if (created != pdPASS) {
        ESP_LOGE(TAG, "uuid=%s: failed to start recovery discovery task", uuid_hex);
        delete darg;
        unmark_discovering(timId);
    }
}

void on_tim_departure(const UUID *timId, _String timName)
{
    ESP_LOGI(TAG, "TimDeparture: '%.*s'", timName.length, timName.data);
    ncap_event_post_tim(NcapEventType::TimDeparted, timId, timName.data, timName.length);

    poll_lock();
    for (auto &slot : g_poll_slots) {
        if (slot.active && memcmp(&slot.timId, timId, sizeof(UUID)) == 0) {
            slot.parg->stop = true;
            slot.active = false;
            break;
        }
    }
    poll_unlock();
}
