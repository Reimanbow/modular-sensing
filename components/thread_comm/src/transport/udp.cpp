/**
 * @file udp.c
 * @brief IEEE 1451.5 Thread - UDP socket management
 *
 * Low-level UDP open/close/send/receive over OpenThread.
 */
#include "internal/channel.hpp"
#include "internal/context.hpp"
#include "internal/discovery.hpp"
#include "internal/transport.hpp"

#include <sdkconfig.h>
#include <esp_openthread.h>
#include <esp_openthread_lock.h>

#include <string.h>
#include <esp_log.h>
#include <openthread/message.h>

static const char *TAG = "thread_comm-udp";

/* --------------------------------------------------------
 * UDP receive callback
 *
 * Called by OpenThread when a UDP packet arrives.
 * TODO: Dispatch to the appropriate channel and call
 *       NetReceive::notifyMsg() to notify the 1451.0 layer.
 * -------------------------------------------------------- */
static void udp_receive_cb(void *aContext, otMessage *aMessage,
                           const otMessageInfo *aMessageInfo)
{
    uint8_t buf[512 + THREAD_COMM_MSGID_HDR_LEN];  /* IEEE1451_MAX_PAYLOAD_SIZE + msgId header */
    uint16_t offset = otMessageGetOffset(aMessage);
    uint16_t len = otMessageGetLength(aMessage) - offset;
    if (len > sizeof(buf)) {
        len = sizeof(buf);
    }
    otMessageRead(aMessage, offset, buf, len);

    char addr_str[OT_IP6_ADDRESS_STRING_SIZE];
    otIp6AddressToString(&aMessageInfo->mPeerAddr, addr_str, sizeof(addr_str));
    ESP_LOGI(TAG, "recv from [%s]:%d (%d bytes)", addr_str,
             aMessageInfo->mPeerPort, len);

    /* Try discovery handler first */
    if (thread_comm_discovery_handle(&aMessageInfo->mPeerAddr, buf, len)) {
        return;  /* consumed by discovery */
    }

    /* Normal traffic: dispatch to the rx_buf of the matching channel */
    thread_comm_channel_dispatch(&aMessageInfo->mPeerAddr, buf, len);
}

/* --------------------------------------------------------
 * thread_comm_udp_open
 * -------------------------------------------------------- */
UInt16 thread_comm_udp_open(void)
{
    otInstance *instance = esp_openthread_get_instance();
    if (instance == NULL) {
        return MAKE_ERROR_CODE(ERROR_SOURCE_LOCAL_X, ERROR_ENUM_NETWORK_FAILURE);
    }

    otSockAddr addr;
    memset(&addr, 0, sizeof(addr));
    addr.mPort = CONFIG_THREAD_COMM_UDP_PORT;

    otError err = otUdpOpen(instance, &g_thread_comm.udp_socket, udp_receive_cb, NULL);
    if (err != OT_ERROR_NONE) {
        ESP_LOGE(TAG, "otUdpOpen failed: %d", err);
        return MAKE_ERROR_CODE(ERROR_SOURCE_LOCAL_X, ERROR_ENUM_NETWORK_FAILURE);
    }

    /* OT_NETIF_THREAD may filter unicast reception.
     * Use OT_NETIF_UNSPECIFIED (all interfaces) to receive reliably. */
    err = otUdpBind(instance, &g_thread_comm.udp_socket, &addr, OT_NETIF_UNSPECIFIED);
    if (err != OT_ERROR_NONE) {
        ESP_LOGE(TAG, "otUdpBind failed: %d", err);
        otUdpClose(instance, &g_thread_comm.udp_socket);
        return MAKE_ERROR_CODE(ERROR_SOURCE_LOCAL_X, ERROR_ENUM_NETWORK_FAILURE);
    }

    ESP_LOGI(TAG, "socket bound on port %d", CONFIG_THREAD_COMM_UDP_PORT);
    return MAKE_ERROR_CODE(ERROR_SOURCE_LOCAL_X, ERROR_ENUM_NO_ERROR);
}

/* --------------------------------------------------------
 * thread_comm_udp_close
 * -------------------------------------------------------- */
void thread_comm_udp_close(void)
{
    otInstance *instance = esp_openthread_get_instance();
    if (instance != NULL) {
        otUdpClose(instance, &g_thread_comm.udp_socket);
    }
}

/* --------------------------------------------------------
 * thread_comm_udp_send
 * -------------------------------------------------------- */
UInt16 thread_comm_udp_send(const otIp6Address *dest, const void *data, uint16_t len)
{
    otInstance *instance = esp_openthread_get_instance();
    if (instance == NULL) {
        return MAKE_ERROR_CODE(ERROR_SOURCE_LOCAL_X, ERROR_ENUM_NETWORK_FAILURE);
    }

    otMessageInfo info;
    memset(&info, 0, sizeof(info));
    info.mPeerAddr = *dest;
    info.mPeerPort = CONFIG_THREAD_COMM_UDP_PORT;

    otMessage *msg = otUdpNewMessage(instance, NULL);
    if (msg == NULL) {
        return MAKE_ERROR_CODE(ERROR_SOURCE_LOCAL_X, ERROR_ENUM_MEMORY);
    }

    otError err = otMessageAppend(msg, data, len);
    if (err != OT_ERROR_NONE) {
        otMessageFree(msg);
        return MAKE_ERROR_CODE(ERROR_SOURCE_LOCAL_X, ERROR_ENUM_MEMORY);
    }

    err = otUdpSend(instance, &g_thread_comm.udp_socket, msg, &info);
    if (err != OT_ERROR_NONE) {
        otMessageFree(msg);
        return MAKE_ERROR_CODE(ERROR_SOURCE_LOCAL_X, ERROR_ENUM_NETWORK_FAILURE);
    }

    return MAKE_ERROR_CODE(ERROR_SOURCE_LOCAL_X, ERROR_ENUM_NO_ERROR);
}