/**
 * @file discovery.cpp
 * @brief IEEE 1451.5 Thread peer discovery protocol.
 */
#include "internal/context.hpp"
#include "internal/destination_registry.hpp"
#include "internal/discovery.hpp"
#include "internal/transport.hpp"

#include <esp_log.h>
#include <string.h>

static const char *TAG = "thread_comm-discovery";

/* --------------------------------------------------------
 * Discovery message handler
 *
 * Called from udp_receive_cb (runs in OT task context,
 * OT lock is already held — do NOT acquire it here).
 * -------------------------------------------------------- */
_Boolean thread_comm_discovery_handle(const otIp6Address *peer_addr,
                               const void *data, uint16_t len)
{
    const char *msg = (const char *)data;

#if CONFIG_THREAD_COMM_ROLE_NCAP
    /* NCAP side: received DISC_RSP from a TIM */
    if (len == DISC_RSP_TAG_LEN &&
        memcmp(msg, DISC_RSP_TAG, DISC_RSP_TAG_LEN) == 0) {

        char addr_str[OT_IP6_ADDRESS_STRING_SIZE];
        otIp6AddressToString(peer_addr, addr_str, sizeof(addr_str));
        ESP_LOGI(TAG, "discovery: received DISC_RSP from %s", addr_str);

        UUID dest_id;
        UInt16 err = thread_comm_register_destination(peer_addr, &dest_id);
        if (GET_ERROR_ENUM(err) == ERROR_ENUM_NO_ERROR) {
            ESP_LOGI(TAG, "discovery: registered TIM (slot %d)",
                     dest_id.manufacturer[0]);
        }

        if (g_thread_comm.disc_event_group != NULL) {
            xEventGroupSetBits(g_thread_comm.disc_event_group,
                               DISC_EVT_RESPONSE_RECEIVED);
        }
        return 1;
    }
#endif /* CONFIG_THREAD_COMM_ROLE_NCAP */

#if CONFIG_THREAD_COMM_ROLE_TIM
    /* TIM side: received DISC_REQ from NCAP */
    if (len == DISC_REQ_TAG_LEN &&
        memcmp(msg, DISC_REQ_TAG, DISC_REQ_TAG_LEN) == 0) {

        char addr_str[OT_IP6_ADDRESS_STRING_SIZE];
        otIp6AddressToString(peer_addr, addr_str, sizeof(addr_str));
        ESP_LOGI(TAG, "discovery: received DISC_REQ from %s", addr_str);

        /* Register NCAP so TIM knows where to send data */
        UUID ncap_id;
        thread_comm_register_destination(peer_addr, &ncap_id);

        if (g_thread_comm.disc_event_group != NULL) {
            xEventGroupSetBits(g_thread_comm.disc_event_group,
                               DISC_EVT_RESPONSE_RECEIVED);
        }

        /* Send unicast DISC_RSP back to NCAP (OT lock already held) */
        UInt16 err = thread_comm_udp_send(peer_addr, DISC_RSP_TAG, DISC_RSP_TAG_LEN);
        if (GET_ERROR_ENUM(err) != ERROR_ENUM_NO_ERROR) {
            ESP_LOGW(TAG, "discovery: failed to send DISC_RSP");
        }
        return 1;
    }
#endif /* CONFIG_THREAD_COMM_ROLE_TIM */

    return 0;  /* not a discovery message */
}