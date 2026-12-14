/**
 * @file registration.c
 * @brief IEEE 1451.5 Thread - Destination registration management
 *
 * Manages the mapping between destId (UUID) and IPv6 addresses.
 * Called by the 1451.5 layer when TIMs are discovered or lost.
 */
#include "internal/destination_registry.hpp"

#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>

#include <string.h>
#include <esp_log.h>

static const char *TAG = "thread_comm-reg";

/* --------------------------------------------------------
 * Destination table
 * -------------------------------------------------------- */
#define MAX_DESTINATIONS  32

/* s_dest_table is accessed from both the OT task and application tasks,
 * so it is protected by a mutex. */
static SemaphoreHandle_t s_reg_mutex = NULL;

/* Initialization called from thread_comm_platform_init() (single-threaded context).
 * Call exactly once after the scheduler starts and before other tasks run. */
void thread_comm_reg_init(void)
{
    if (s_reg_mutex == NULL) {
        s_reg_mutex = xSemaphoreCreateMutex();
    }
}

static inline void reg_lock(void) {
    /* thread_comm_reg_init() must have been called by thread_comm_platform_init().
     * No lazy initialization here because it would cause a TOCTOU race. */
    configASSERT(s_reg_mutex != NULL);
    xSemaphoreTake(s_reg_mutex, portMAX_DELAY);
}
static inline void reg_unlock(void) {
    configASSERT(s_reg_mutex != NULL);
    xSemaphoreGive(s_reg_mutex);
}

typedef struct {
    _Boolean        active;
    UUID            dest_id;
    otIp6Address    addr;
} dest_entry_t;

static dest_entry_t s_dest_table[MAX_DESTINATIONS];

/* --------------------------------------------------------
 * Register a destination (TIM discovered)
 * -------------------------------------------------------- */
UInt16 thread_comm_register_destination(const otIp6Address *addr, UUID *out_dest_id)
{
    reg_lock();
    for (int i = 0; i < MAX_DESTINATIONS; i++) {
        if (s_dest_table[i].active &&
            memcmp(&s_dest_table[i].addr, addr, sizeof(otIp6Address)) == 0) {
            *out_dest_id = s_dest_table[i].dest_id;
            reg_unlock();
            return MAKE_ERROR_CODE(ERROR_SOURCE_LOCAL_X, ERROR_ENUM_NO_ERROR);
        }
    }
    for (int i = 0; i < MAX_DESTINATIONS; i++) {
        if (!s_dest_table[i].active) {
            s_dest_table[i].active = 1;
            s_dest_table[i].addr = *addr;
            memset(&s_dest_table[i].dest_id, 0, sizeof(UUID));
            s_dest_table[i].dest_id.manufacturer[0] = (uint8_t)(i + 1);
            *out_dest_id = s_dest_table[i].dest_id;
            char addr_str[OT_IP6_ADDRESS_STRING_SIZE];
            otIp6AddressToString(addr, addr_str, sizeof(addr_str));
            ESP_LOGI(TAG, "registered dest slot=%d addr=%s", i, addr_str);
            reg_unlock();
            return MAKE_ERROR_CODE(ERROR_SOURCE_LOCAL_X, ERROR_ENUM_NO_ERROR);
        }
    }
    reg_unlock();
    ESP_LOGW(TAG, "destination table full");
    return MAKE_ERROR_CODE(ERROR_SOURCE_LOCAL_X, ERROR_ENUM_NETWORK_RESOURCE_EXCEEDED);
}

/* --------------------------------------------------------
 * Reverse lookup: IPv6 address → UUID
 * -------------------------------------------------------- */
UInt16 thread_comm_reg_lookup_uuid_by_addr(const otIp6Address *addr, UUID *out_uuid)
{
    reg_lock();
    for (int i = 0; i < MAX_DESTINATIONS; i++) {
        if (s_dest_table[i].active &&
            memcmp(&s_dest_table[i].addr, addr, sizeof(otIp6Address)) == 0) {
            *out_uuid = s_dest_table[i].dest_id;
            reg_unlock();
            return MAKE_ERROR_CODE(ERROR_SOURCE_LOCAL_X, ERROR_ENUM_NO_ERROR);
        }
    }
    reg_unlock();
    return MAKE_ERROR_CODE(ERROR_SOURCE_LOCAL_X, ERROR_ENUM_UNKNOWN_DESTID);
}

/* --------------------------------------------------------
 * Unregister a destination (TIM lost)
 * -------------------------------------------------------- */
UInt16 thread_comm_unregister_destination(UUID dest_id)
{
    reg_lock();
    for (int i = 0; i < MAX_DESTINATIONS; i++) {
        if (s_dest_table[i].active &&
            memcmp(&s_dest_table[i].dest_id, &dest_id, sizeof(UUID)) == 0) {
            s_dest_table[i].active = 0;
            reg_unlock();
            ESP_LOGI(TAG, "unregistered dest slot=%d", i);
            return MAKE_ERROR_CODE(ERROR_SOURCE_LOCAL_X, ERROR_ENUM_NO_ERROR);
        }
    }
    reg_unlock();
    return MAKE_ERROR_CODE(ERROR_SOURCE_LOCAL_X, ERROR_ENUM_UNKNOWN_DESTID);
}

/* --------------------------------------------------------
 * Register a destination with a specific UUID
 * If the UUID already exists, its addr is updated.
 * -------------------------------------------------------- */
UInt16 thread_comm_register_destination_with_uuid(const otIp6Address *addr, UUID dest_id)
{
    reg_lock();
    /* 1. Same UUID already registered -> update addr and return */
    for (int i = 0; i < MAX_DESTINATIONS; i++) {
        if (s_dest_table[i].active &&
            memcmp(&s_dest_table[i].dest_id, &dest_id, sizeof(UUID)) == 0) {
            s_dest_table[i].addr = *addr;
            reg_unlock();
            return MAKE_ERROR_CODE(ERROR_SOURCE_LOCAL_X, ERROR_ENUM_NO_ERROR);
        }
    }
    /* 2. Same IPv6 already registered (slot UUID from DISC_RSP) -> overwrite with the real UUID
     *    This prevents duplicate entries for the same TIM. */
    for (int i = 0; i < MAX_DESTINATIONS; i++) {
        if (s_dest_table[i].active &&
            memcmp(&s_dest_table[i].addr, addr, sizeof(otIp6Address)) == 0) {
            s_dest_table[i].dest_id = dest_id;
            ESP_LOGI(TAG, "updated slot UUID → actual TIM UUID (slot=%d)", i);
            reg_unlock();
            return MAKE_ERROR_CODE(ERROR_SOURCE_LOCAL_X, ERROR_ENUM_NO_ERROR);
        }
    }
    /* 3. New entry */
    for (int i = 0; i < MAX_DESTINATIONS; i++) {
        if (!s_dest_table[i].active) {
            s_dest_table[i].active  = 1;
            s_dest_table[i].addr    = *addr;
            s_dest_table[i].dest_id = dest_id;
            char addr_str[OT_IP6_ADDRESS_STRING_SIZE];
            otIp6AddressToString(addr, addr_str, sizeof(addr_str));
            ESP_LOGI(TAG, "registered dest (uuid-keyed) addr=%s", addr_str);
            reg_unlock();
            return MAKE_ERROR_CODE(ERROR_SOURCE_LOCAL_X, ERROR_ENUM_NO_ERROR);
        }
    }
    reg_unlock();
    return MAKE_ERROR_CODE(ERROR_SOURCE_LOCAL_X, ERROR_ENUM_NETWORK_RESOURCE_EXCEEDED);
}

/* --------------------------------------------------------
 * Resolve destId to IPv6 address
 * -------------------------------------------------------- */
UInt16 thread_comm_resolve_dest(UUID dest_id, otIp6Address *out_addr)
{
    reg_lock();
    for (int i = 0; i < MAX_DESTINATIONS; i++) {
        if (s_dest_table[i].active &&
            memcmp(&s_dest_table[i].dest_id, &dest_id, sizeof(UUID)) == 0) {
            *out_addr = s_dest_table[i].addr;
            reg_unlock();
            return MAKE_ERROR_CODE(ERROR_SOURCE_LOCAL_X, ERROR_ENUM_NO_ERROR);
        }
    }
    reg_unlock();
    return MAKE_ERROR_CODE(ERROR_SOURCE_LOCAL_X, ERROR_ENUM_UNKNOWN_DESTID);
}