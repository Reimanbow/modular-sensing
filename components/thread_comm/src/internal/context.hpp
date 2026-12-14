#ifndef THREAD_COMM_INTERNAL_CONTEXT_HPP
#define THREAD_COMM_INTERNAL_CONTEXT_HPP

#include "internal/common.hpp"

#include <thread_comm.h>
#include <freertos/FreeRTOS.h>
#include <freertos/event_groups.h>
#include <freertos/queue.h>
#include <freertos/semphr.h>
#include <freertos/task.h>
#include <esp_netif.h>
#include <openthread/udp.h>

#define MAX_COMM_CHANNELS 32
#define THREAD_COMM_MSGID_HDR_LEN 2

typedef enum {
    CHANNEL_STATE_FREE = 0,
    CHANNEL_STATE_IDLE,
    CHANNEL_STATE_INITIATOR_WRITING,
    CHANNEL_STATE_INITIATOR_RECEIVE_PENDING,
    CHANNEL_STATE_INITIATOR_READING,
    CHANNEL_STATE_RECEIVER_INCOMING_MSG,
    CHANNEL_STATE_RECEIVER_READING,
    CHANNEL_STATE_RECEIVER_WRITING,
} channel_state_t;

typedef struct {
    channel_state_t   state;
    otIp6Address      peer_addr;
    _Boolean          two_way;
    uint8_t          *rx_buf;
    uint32_t          rx_len;
    uint32_t          rx_offset;
    SemaphoreHandle_t rx_ready;
    UInt16            msgId;
} comm_channel_t;

typedef struct {
    const thread_comm_config_t *config;
    esp_netif_t       *netif;
    TaskHandle_t       mainloop_task;
    otUdpSocket        udp_socket;
    _Boolean           initialized;
    comm_channel_t     channels[MAX_COMM_CHANNELS];
    SemaphoreHandle_t  channel_mutex;
    EventGroupHandle_t disc_event_group;
    QueueHandle_t      rx_queue;
} thread_comm_ctx_t;

extern thread_comm_ctx_t g_thread_comm;

#endif /* THREAD_COMM_INTERNAL_CONTEXT_HPP */