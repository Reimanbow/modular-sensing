/**
 * @file thread_comm.h
 * @brief IEEE 1451.5 Thread/6LoWPAN implementation
 *
 * IEEE 1451.5 Comm/NetComm interface implementation on OpenThread.
 */
#ifndef THREAD_COMM_H
#define THREAD_COMM_H

#include <module_comm/comm.h>
#include <module_comm/net_comm.h>
#include <esp_openthread_types.h>
#include <openthread/ip6.h>
#include <args/basic_types.h>
#include <args/uuid.h>

/**
 * @brief Configuration of the Thread communication module
 *
 * The UDP port is set in Kconfig (CONFIG_THREAD_COMM_UDP_PORT).
 */
typedef struct {
    const esp_openthread_platform_config_t *platform_config;
} thread_comm_config_t;

/**
 * @brief Runtime link configuration of a Thread End Device
 *
 * Keeps the OpenThread-specific otLinkModeConfig out of the application.
 * If csl_period_us is 0, the CSL period is not changed.
 */
typedef struct {
    uint8_t  rx_on_when_idle;
    uint32_t poll_period_ms;
    uint32_t csl_period_us;
} thread_comm_link_config_t;

/**
 * @brief Role on the Thread network
 */
typedef enum {
    THREAD_COMM_DEVICE_ROLE_DISABLED = 0,
    THREAD_COMM_DEVICE_ROLE_DETACHED,
    THREAD_COMM_DEVICE_ROLE_CHILD,
    THREAD_COMM_DEVICE_ROLE_ROUTER,
    THREAD_COMM_DEVICE_ROLE_LEADER,
} thread_comm_device_role_t;

/**
 * @brief Callback called when the role changes
 *
 * Called from the OpenThread main loop. Must not block and must return quickly.
 */
typedef void (*thread_comm_role_cb_t)(thread_comm_device_role_t role);

/**
 * @brief Register the role change callback (call before init())
 *
 * @param cb Callback. NULL to unregister.
 */
void thread_comm_set_role_callback(thread_comm_role_cb_t cb);

/**
 * @brief Configure the Thread communication module
 *
 * Pass the configuration before calling init().
 *
 * @param config Pointer to the configuration (the caller must keep it alive)
 */
void thread_comm_set_config(const thread_comm_config_t *config);

/**
 * @brief Get the Comm interface (lifecycle management)
 *
 * @return Comm* Pointer to the lifecycle interface
 */
IEEE1451Dot0::ModuleCommunication::Comm *thread_comm_get_comm(void);

/**
 * @brief Get the NetComm interface (network communication)
 *
 * @return NetComm* Pointer to the network communication interface
 */
IEEE1451Dot0::ModuleCommunication::NetComm *thread_comm_get_net_comm(void);

/**
 * @brief Wait until the device has joined the Thread network
 *
 * @param timeout_ms Timeout (milliseconds). 0 waits forever.
 * @return UInt16 NO_ERROR or TIMEOUT/NETWORK_FAILURE
 */
IEEE1451Dot0::Args::UInt16 thread_comm_wait_attached(uint32_t timeout_ms);

/**
 * @brief Set the receive mode, poll period and CSL period of an End Device
 *
 * In MTD builds the Kconfig values (CONFIG_THREAD_COMM_POLL_PERIOD_MS, ...)
 * are applied automatically when the device joins the network.
 * Call this only to change the values at run time.
 */
IEEE1451Dot0::Args::UInt16 thread_comm_configure_link(
    const thread_comm_link_config_t *config);

/**
 * @brief Register the current parent as the destination with the given UUID
 *
 * Builds the link-local IPv6 address from the parent's Extended Address and
 * registers it in the destination table. Returns NETWORK_FAILURE if there is no parent.
 */
IEEE1451Dot0::Args::UInt16 thread_comm_register_parent(
    IEEE1451Dot0::Args::UUID dest_id);

/**
 * @brief Block until discovery is complete
 *
 * Used on the TIM. Waits until a DISC_REQ from the NCAP arrives
 * and the peer is registered.
 *
 * @param timeout_ms Timeout (milliseconds). 0 waits forever.
 * @return UInt16 Error code (NO_ERROR or TIMEOUT)
 */
IEEE1451Dot0::Args::UInt16 thread_comm_wait_discovery(uint32_t timeout_ms);

/**
 * @brief Get the commId of the next incoming message
 *
 * Used on the TIM. When a command arrives from the NCAP, the 1451.5 layer
 * allocates a new channel and queues its commId. Dequeue it with this API
 * and read the data with net->readMsg(commId, ...).
 *
 * @param out_commId commId of the incoming channel (output)
 * @param timeout_ms Timeout (milliseconds). 0 waits forever.
 * @return UInt16 Error code (NO_ERROR or TIMEOUT)
 */
IEEE1451Dot0::Args::UInt16 thread_comm_recv_commid(
    IEEE1451Dot0::Args::UInt16 *out_commId,
    uint32_t timeout_ms);

/**
 * @brief Get the peer IPv6 address of the channel for a commId
 *
 * Used by the NCAP to get commId -> IPv6 when a TimAnnouncement arrives
 * and associate it with the TIM UUID.
 *
 * @param commId    Channel ID
 * @param out_addr  Output IPv6 address
 * @return UInt16 Error code
 */
IEEE1451Dot0::Args::UInt16 thread_comm_get_peer_addr(
    IEEE1451Dot0::Args::UInt16  commId,
    otIp6Address               *out_addr);

/**
 * @brief Register a destination (TIM) with a given UUID
 *
 * After a TimAnnouncement arrives, writes the TIM UUID known to the
 * IEEE 1451.0 layer into the UUID mapping table of the Thread layer.
 *
 * @param addr     IPv6 address of the TIM
 * @param dest_id  UUID of the TIM (IEEE 1451.0 timId)
 * @return UInt16 Error code
 */
IEEE1451Dot0::Args::UInt16 thread_comm_register_dest_with_uuid(
    const otIp6Address         *addr,
    IEEE1451Dot0::Args::UUID    dest_id);

/**
 * @brief Look up the registered TIM UUID from an IPv6 address
 *
 * Used when a TimHeartbeat arrives to find the UUID of the sending TIM
 * from its address (the Heartbeat message itself carries no
 * UUID).
 *
 * @param addr      IPv6 address of the TIM
 * @param out_uuid  Output UUID
 * @return UInt16 Error code
 */
IEEE1451Dot0::Args::UInt16 thread_comm_lookup_uuid_by_addr(
    const otIp6Address       *addr,
    IEEE1451Dot0::Args::UUID *out_uuid);

#endif /* THREAD_COMM_H */