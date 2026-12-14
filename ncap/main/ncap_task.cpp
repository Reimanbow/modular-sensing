/**
 * @file ncap_task.cpp
 * @brief NCAP main task (ESP32-S3 / M5Stack CoreS3)
 *
 * Start-up sequence:
 *   initialize NcapServices -> register NetComm
 *   -> join Thread -> TIM receive loop
 *
 * Calls ncapServices.notifyMsg() for every message received from a TIM.
 * A TimAnnouncement is handled by on_tim_announcement in ncap_poll.cpp.
 */
#include <sdkconfig.h>

#include <esp_log.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <thread_comm.h>
#include <transducer_services/ncap/ncap_services.h>
#include <args/error_codes.h>

#if CONFIG_IEEE1451_NCAP_AUTO_POLL
#include "ncap_poll.h"
#endif

using namespace IEEE1451Dot0;
using namespace IEEE1451Dot0::Args;
using namespace IEEE1451Dot0::ModuleCommunication;

static const char *TAG = "ncap_task";

void ncap_task(void *arg)
{
    /* 1. Initialize NcapServices */
    NcapServices::Config cfg = {
#if CONFIG_IEEE1451_NCAP_AUTO_POLL
        .onTimAnnouncement = on_tim_announcement,
        .onTimHeartbeat    = on_tim_heartbeat,
        .onTimDeparture    = on_tim_departure,
#else
        .onTimAnnouncement = nullptr,
        .onTimHeartbeat    = nullptr,
        .onTimDeparture    = nullptr,
#endif
        .onReply           = nullptr,
    };
    static NcapServices ncapServices(cfg);

    /* Pass NcapServices to the automatic discovery/polling. */
#if CONFIG_IEEE1451_NCAP_AUTO_POLL
    ncap_poll_init(&ncapServices);
#endif

    /* 2. Register NetComm */
    NetComm *net  = thread_comm_get_net_comm();
    Comm    *comm = thread_comm_get_comm();
    UInt8 moduleId = 0;
    ncapServices.registerModule(comm, net, TechnologyId::IEEE1451_5,
                                { 4, "NCAP" }, &moduleId);

    /* 3. Wait until the communication layer has joined the network. */
    UInt16 network_rc = thread_comm_wait_attached(0);
    if (get_error_enum(network_rc) != ErrorEnum::NO_ERROR) {
        ESP_LOGE(TAG, "Network attachment failed");
        vTaskDelete(NULL);
        return;
    }

    /* 4. TIM receive loop */
    ESP_LOGI(TAG, "NCAP: waiting for TIM announcements...");
    while (true) {
        UInt16 commId = 0;
        UInt16 rc = thread_comm_recv_commid(&commId, 0);
        if (get_error_enum(rc) != ErrorEnum::NO_ERROR) continue;

        ncapServices.notifyMsg(commId, false, 0, 0, IEEE1451_MAX_PAYLOAD_SIZE, 0);

        /* Always close after notifyMsg.
         * Otherwise a channel with the same peer remains and the reply of
         * sendCommand is routed to the wrong channel and times out. */
        thread_comm_get_net_comm()->close(commId);
    }
}

