/**
 * @file tim_task.cpp
 * @brief TIM main task
 *
 * Start-up sequence:
 *   load UUID -> scan sensor modules (I2C, SCRIPT_INIT) -> TimServices
 *   -> join Thread -> register the NCAP (parent) as destination
 *   -> TimAnnouncement -> command loop
 */
#include <esp_log.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <sdkconfig.h>
#if CONFIG_IEEE1451_TIM_LED_ENABLE
#include <driver/gpio.h>
#endif

#include <args/error_codes.h>
#include <args/uuid.h>
#include <ieee1451_config.h>
#include <thread_comm.h>
#include <transducer_services/dest_id.h>
#include <transducer_services/tim/tim_services.h>

#include "sensor_backend.h"
#include "tim_uuid.h"

using namespace IEEE1451Dot0;
using namespace IEEE1451Dot0::Args;
using namespace IEEE1451Dot0::ModuleCommunication;

static const char *TAG = "tim_task";

/* Heartbeat interval; also the TimAnnouncement retry interval until the
 * NCAP has sent the first command. */
static constexpr uint32_t HEARTBEAT_INTERVAL_MS = 30000;
static constexpr uint32_t RECV_TIMEOUT_MS       = 5000;

/* TIM name sent in TimAnnouncement / Heartbeat and returned by fn=13 (TIM Discovery).
 * Fixed: TIMs are told apart by UUID. A per-device name belongs in the
 * User's Transducer Name TEDS, which is not implemented. */
static constexpr char TIM_NAME_STR[] = "WTIM";
static const _String TIM_NAME = { sizeof(TIM_NAME_STR) - 1, TIM_NAME_STR };

#if CONFIG_IEEE1451_TIM_LED_ENABLE
/* Keeps blinking after the TIM has joined the network (liveness indicator). */
static void led_blink_task(void *)
{
    gpio_config_t io_conf = {};
    io_conf.pin_bit_mask = (1ULL << CONFIG_IEEE1451_TIM_LED_GPIO);
    io_conf.mode         = GPIO_MODE_OUTPUT;
    gpio_config(&io_conf);

    bool level = false;
    while (true) {
        level = !level;
        gpio_set_level((gpio_num_t)CONFIG_IEEE1451_TIM_LED_GPIO, level);
        vTaskDelay(pdMS_TO_TICKS(500));
    }
}
#endif

void tim_task(void *arg)
{
    /* 1. UUID from NVS (generated from the MAC and stored on first boot) */
    UUID tim_id = {};
    load_or_generate_tim_uuid(&tim_id);

    /* 2. Sensor modules: scan, load TEDS, run SCRIPT_INIT */
    TimSensorBackendConfig sensor_backend = {};
    if (!tim_sensor_backend_init(&sensor_backend)) {
        ESP_LOGE(TAG, "Sensor backend initialization failed. Halt.");
        vTaskDelete(NULL);
        return;
    }

    /* 3. TimServices */
    TimServices::Config config = {
        .tedsStore        = sensor_backend.tedsStore,
        .timName          = TIM_NAME,
        .numChannels      = sensor_backend.numChannels,
        .channelIds       = sensor_backend.channelIds,
        .channelNames     = sensor_backend.channelNames,
        .runSelfTest      = nullptr,
        .readChannel      = tim_sensor_read_channel,
        .operateChannel   = tim_sensor_operate_channel,
        .idleChannel      = tim_sensor_idle_channel,
        .timVersion       = 1,
        .timId            = tim_id,
        .addressType      = 0,
        .timAddress       = { 0, nullptr },
        .storeSetup       = nullptr,
        .recallSetup      = nullptr,
        .reset            = nullptr,
    };
    static TimServices timServices(config);

    NetComm *net  = thread_comm_get_net_comm();
    UInt8 moduleId = 0;
    timServices.registerModule(thread_comm_get_comm(), net, TechnologyId::IEEE1451_5,
                               TIM_NAME, &moduleId);

    /* 4. Wait until the TIM has joined the Thread network. The SED poll
     *    period is applied by thread_comm when the TIM becomes a Child. */
    if (get_error_enum(thread_comm_wait_attached(0)) != ErrorEnum::NO_ERROR) {
        ESP_LOGE(TAG, "Network attachment failed");
        vTaskDelete(NULL);
        return;
    }

#if CONFIG_IEEE1451_TIM_LED_ENABLE
    xTaskCreate(led_blink_task, "led_blink", 2048, nullptr, 1, nullptr);
#endif

    /* 5. Register the parent (NCAP) link-local address as DEST_UUID_NCAP so
     *    that the TimAnnouncement reaches the NCAP by unicast. Multicast from
     *    an MTD may not reach the application socket on the FTD. */
    if (get_error_enum(thread_comm_register_parent(DEST_UUID_NCAP)) != ErrorEnum::NO_ERROR) {
        ESP_LOGW(TAG, "Cannot register NCAP parent, using broadcast");
    }

    /* 6. TimAnnouncement */
    timServices.sendTimAnnouncement();
    ESP_LOGI(TAG, "TimAnnouncement sent");

    /* 7. Command loop
     *    A Heartbeat is sent every 30 s so that the NCAP can re-discover the
     *    TIM. Until the first command arrives, the start-up TimAnnouncement
     *    (the only message that carries the UUID) may have been lost, so the
     *    TimAnnouncement is re-sent instead of the Heartbeat. */
    TickType_t last_beat  = xTaskGetTickCount();
    bool       discovered = false;
    while (true) {
        UInt16 commId = 0;
        UInt16 rc = thread_comm_recv_commid(&commId, RECV_TIMEOUT_MS);

        if (get_error_enum(rc) == ErrorEnum::NO_ERROR) {
            discovered = true;
            timServices.notifyMsg(commId, true, 0, 0, IEEE1451_MAX_PAYLOAD_SIZE, 0);
            /* Release the channel, otherwise the channel table runs out. */
            net->close(commId);
        }

        /* Measure real time: a received command also ends the wait early. */
        if (xTaskGetTickCount() - last_beat >= pdMS_TO_TICKS(HEARTBEAT_INTERVAL_MS)) {
            if (discovered) {
                timServices.sendTimHeartbeat();
            } else {
                ESP_LOGW(TAG, "not yet discovered by NCAP, re-sending TimAnnouncement");
                timServices.sendTimAnnouncement();
            }
            last_beat = xTaskGetTickCount();
        }
    }
}
