/**
 * @file channel.cpp
 * @brief IEEE 1451.5 communication channel state and receive dispatch.
 */
#include "internal/channel.hpp"
#include "internal/context.hpp"

#include <esp_log.h>
#include <stdlib.h>
#include <string.h>

static const char *TAG = "thread_comm-channel";

/* --------------------------------------------------------
 * Mutex helpers for the channel table
 *
 * Lock order:
 *   take channel_mutex first, then the OT lock.
 *   The reverse order causes deadlocks.
 * -------------------------------------------------------- */
void thread_comm_channel_lock(void) {
    if (g_thread_comm.channel_mutex) {
        xSemaphoreTake(g_thread_comm.channel_mutex, portMAX_DELAY);
    }
}
void thread_comm_channel_unlock(void) {
    if (g_thread_comm.channel_mutex) {
        xSemaphoreGive(g_thread_comm.channel_mutex);
    }
}

/* --------------------------------------------------------
 * Channel management helpers
 * -------------------------------------------------------- */

/* Allocate the semaphores of all channels once at start-up.
 * Creating and deleting them with xSemaphoreCreateBinary()/vSemaphoreDelete() on
 * every alloc/free allows a use-after-free race where another task still holds a
 * semaphore that has been freed (thread_comm_channel_get() is called without a lock).
 * Reusing the semaphores for the whole lifetime of the program removes the deletion
 * itself. Call exactly once from thread_comm_platform_init(). */
void thread_comm_channel_pool_init(void)
{
    for (int i = 0; i < MAX_COMM_CHANNELS; i++) {
        if (g_thread_comm.channels[i].rx_ready == NULL) {
            g_thread_comm.channels[i].rx_ready = xSemaphoreCreateBinary();
        }
    }
}

/* Delete the semaphores. Call only when the program ends or re-initializes
 * (not when a channel is released). */
void thread_comm_channel_pool_deinit(void)
{
    for (int i = 0; i < MAX_COMM_CHANNELS; i++) {
        if (g_thread_comm.channels[i].rx_ready != NULL) {
            vSemaphoreDelete(g_thread_comm.channels[i].rx_ready);
            g_thread_comm.channels[i].rx_ready = NULL;
        }
    }
}

/* Version without locking: the caller must already hold thread_comm_channel_lock().
 * Used in thread_comm_channel_dispatch() to search and allocate atomically (no TOCTOU). */
static UInt16 thread_comm_channel_alloc_locked(void)
{
    for (int i = 0; i < MAX_COMM_CHANNELS; i++) {
        if (g_thread_comm.channels[i].state == CHANNEL_STATE_FREE) {
            /* rx_ready is the one allocated by thread_comm_channel_pool_init() and reused.
             * Save it before the memset and put it back. */
            SemaphoreHandle_t sem = g_thread_comm.channels[i].rx_ready;
            memset(&g_thread_comm.channels[i], 0, sizeof(comm_channel_t));
            g_thread_comm.channels[i].state    = CHANNEL_STATE_IDLE;
            g_thread_comm.channels[i].rx_ready = sem;
            /* Drain any signal left over from the previous release before use */
            if (sem != NULL) {
                xSemaphoreTake(sem, 0);
            }
            return (UInt16)(i + 1);
        }
    }
    return 0;
}

/* Public version: takes the lock itself and calls alloc_locked */
UInt16 thread_comm_channel_alloc(void)
{
    thread_comm_channel_lock();
    UInt16 id = thread_comm_channel_alloc_locked();
    thread_comm_channel_unlock();
    return id;
}

comm_channel_t *thread_comm_channel_get(UInt16 commId)
{
    if (commId == 0 || commId > MAX_COMM_CHANNELS) {
        return NULL;
    }
    comm_channel_t *ch = &g_thread_comm.channels[commId - 1];
    if (ch->state == CHANNEL_STATE_FREE) {
        return NULL;
    }
    return ch;
}

void thread_comm_channel_free(UInt16 commId)
{
    if (commId == 0 || commId > MAX_COMM_CHANNELS) {
        return;
    }
    thread_comm_channel_lock();
    comm_channel_t *ch = &g_thread_comm.channels[commId - 1];
    if (ch->rx_buf != NULL) {
        free(ch->rx_buf);
    }
    /* rx_ready is not deleted (it is reused from thread_comm_channel_pool_init()).
     * Save it before the memset and put it back. */
    SemaphoreHandle_t sem = ch->rx_ready;
    memset(ch, 0, sizeof(comm_channel_t));
    ch->rx_ready = sem;
    thread_comm_channel_unlock();
}

/* --------------------------------------------------------
 * Internal helper copying data into rx_buf
 * -------------------------------------------------------- */
static void thread_comm_channel_set_rx(comm_channel_t *ch,
                                const uint8_t *data, uint16_t len)
{
    if (ch->rx_buf != NULL) {
        free(ch->rx_buf);
        ch->rx_buf = NULL;
    }
    ch->rx_buf = (uint8_t *)malloc(len);
    if (ch->rx_buf != NULL) {
        memcpy(ch->rx_buf, data, len);
        ch->rx_len = len;
    }
    ch->rx_offset = 0;
}

/* --------------------------------------------------------
 * thread_comm_channel_dispatch
 *
 * Called from the UDP callback (OT task context).
 * The first THREAD_COMM_MSGID_HDR_LEN bytes are the msgId (big-endian UInt16). It is
 * stripped before anything else; the rest is handled as the XDCR payload as before.
 * 1. An existing channel with matching peer address + msgId -> store in rx_buf and signal
 *    (the NCAP is waiting in readRsp after writeMsg)
 * 2. No match -> allocate a new incoming channel, store in rx_buf, notify rx_queue
 *    (the TIM receives a command from the NCAP). The incoming msgId is stored in
 *    the channel so that writeRsp() can echo it.
 * -------------------------------------------------------- */
void thread_comm_channel_dispatch(const otIp6Address *peer_addr,
                           const uint8_t *data, uint16_t len)
{
    if (len < THREAD_COMM_MSGID_HDR_LEN) {
        ESP_LOGW(TAG, "dispatch: packet too short for msgId header (%d bytes)", len);
        return;
    }
    UInt16 msgId = (UInt16)(((UInt16)data[0] << 8) | data[1]);
    const uint8_t *body     = data + THREAD_COMM_MSGID_HDR_LEN;
    uint16_t       body_len = (uint16_t)(len - THREAD_COMM_MSGID_HDR_LEN);

    /* Take channel_mutex to protect the channel table.
     * thread_comm_channel_alloc() locks internally too, but taking it here makes
     * the search and the allocation atomic. */
    thread_comm_channel_lock();

    /* Only xdcrMsgType=REPLY(2) is routed to an existing channel.
     * This prevents TIM_ANNOUNCEMENT(3)/TIM_NOTIFICATION(4) from landing in a channel
     * waiting in readRsp for sendCommand, which returned ERR_ILLEGAL (0x000d).
     * Requiring a matching msgId in addition to peer_addr prevents an old reply from
     * reaching a channel that was reused after a timeout. */
    static const uint8_t XDCR_MSG_TYPE_REPLY = 2u;
    if (body_len >= 3 && body[2] == XDCR_MSG_TYPE_REPLY) {
        for (int i = 0; i < MAX_COMM_CHANNELS; i++) {
            comm_channel_t *ch = &g_thread_comm.channels[i];
            if (ch->state != CHANNEL_STATE_FREE &&
                ch->msgId == msgId &&
                memcmp(&ch->peer_addr, peer_addr, sizeof(otIp6Address)) == 0) {
                thread_comm_channel_set_rx(ch, body, body_len);
                SemaphoreHandle_t sem = ch->rx_ready;
                thread_comm_channel_unlock();
                if (sem != NULL) xSemaphoreGive(sem);
                return;
            }
        }

        /* No matching channel = a stray REPLY nobody is waiting for (e.g. it arrived
         * late after readRsp gave up on a timeout and closed the channel).
         * Treating it as a new incoming message would mix it into the command path,
         * where notifyMsg() only rejects it with ERR_ILLEGAL after wasting a channel
         * and an rx_queue slot, so drop it here. */
        thread_comm_channel_unlock();
        char addr_str[OT_IP6_ADDRESS_STRING_SIZE];
        otIp6AddressToString(peer_addr, addr_str, sizeof(addr_str));
        ESP_LOGW(TAG, "dispatch: dropping unmatched REPLY from %s msgId=%u",
                 addr_str, msgId);
        return;
    }

    /* New incoming message: allocate with alloc_locked() while holding the lock,
     * so search and allocation are atomic (no TOCTOU). */
    UInt16 commId = thread_comm_channel_alloc_locked();
    if (commId == 0) {
        thread_comm_channel_unlock();
        ESP_LOGW(TAG, "dispatch: no free channel for incoming message");
        return;
    }
    comm_channel_t *ch = &g_thread_comm.channels[commId - 1];
    ch->peer_addr = *peer_addr;
    ch->msgId     = msgId;  /* writeRsp() echoes it in the reply */
    ch->state     = CHANNEL_STATE_RECEIVER_INCOMING_MSG;
    thread_comm_channel_set_rx(ch, body, body_len);
    SemaphoreHandle_t sem = ch->rx_ready;
    thread_comm_channel_unlock();  /* Release after the channel is set up */

    if (sem != NULL) xSemaphoreGive(sem);

    /* Notify the upper layer (TIM task, etc.) of the incoming message */
    if (g_thread_comm.rx_queue != NULL) {
        xQueueSend(g_thread_comm.rx_queue, &commId, 0);
    }

    char addr_str[OT_IP6_ADDRESS_STRING_SIZE];
    otIp6AddressToString(peer_addr, addr_str, sizeof(addr_str));
    ESP_LOGI(TAG, "dispatch: new inbound commId=%d from %s", commId, addr_str);
}

/* --------------------------------------------------------
 * thread_comm_channel_get_peer_addr
 *
 * Returns the peer IPv6 address of the channel for commId.
 * Used by NcapServices to build the IPv6 -> UUID mapping when a
 * TimAnnouncement arrives.
 * -------------------------------------------------------- */
UInt16 thread_comm_channel_get_peer_addr(UInt16 commId, otIp6Address *out_addr)
{
    comm_channel_t *ch = thread_comm_channel_get(commId);
    if (ch == NULL || out_addr == NULL) {
        return MAKE_ERROR_CODE(ERROR_SOURCE_LOCAL_X, ERROR_ENUM_INVALID_COMMID);
    }
    *out_addr = ch->peer_addr;
    return MAKE_ERROR_CODE(ERROR_SOURCE_LOCAL_X, ERROR_ENUM_NO_ERROR);
}