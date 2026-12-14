/**
 * @file esp_openthread.cpp
 * @brief ESP-IDF/OpenThread lifecycle implementation
 *
 * Lifecycle management: init, shutdown, sleep, wakeup, describe
 */
#include "internal/channel.hpp"
#include "internal/context.hpp"
#include "internal/destination_registry.hpp"
#include "internal/transport.hpp"

#include <string.h>
#include <esp_log.h>
#include <esp_netif.h>
#include <esp_openthread.h>
#include <esp_openthread_lock.h>
#include <esp_openthread_netif_glue.h>
#include <openthread/link.h>
#include <openthread/thread.h>
#include <openthread/logging.h>

static const char *TAG = "thread_comm-platform";

/* --------------------------------------------------------
 * Global context
 * -------------------------------------------------------- */
thread_comm_ctx_t g_thread_comm;

/* --------------------------------------------------------
 * Mainloop task
 * -------------------------------------------------------- */
static void mainloop_task(void *arg)
{
    esp_openthread_launch_mainloop();
    vTaskDelete(NULL);
}

/* --------------------------------------------------------
 * Link configuration
 * -------------------------------------------------------- */
/* The caller must hold the OpenThread lock. */
static otError apply_link_config(otInstance *instance,
                                 const thread_comm_link_config_t *config)
{
    otLinkModeConfig mode = otThreadGetLinkMode(instance);
    mode.mRxOnWhenIdle = config->rx_on_when_idle != 0;
    otError err = otThreadSetLinkMode(instance, mode);
    if (err == OT_ERROR_NONE && !mode.mRxOnWhenIdle) {
        otLinkSetPollPeriod(instance, config->poll_period_ms);
    }
#if CONFIG_OPENTHREAD_CSL_ENABLE
    if (err == OT_ERROR_NONE && config->csl_period_us != 0) {
        err = otLinkSetCslPeriod(instance, config->csl_period_us);
    }
#endif
    if (err != OT_ERROR_NONE) {
        ESP_LOGE(TAG, "link configuration failed (err=%d)", (int)err);
        return err;
    }
    mode = otThreadGetLinkMode(instance);
    ESP_LOGI(TAG, "LinkMode: rxOnWhenIdle=%d deviceType=%d networkData=%d",
             (int)mode.mRxOnWhenIdle, (int)mode.mDeviceType, (int)mode.mNetworkData);
    return err;
}

#if CONFIG_OPENTHREAD_MTD
/* Link configuration from Kconfig, applied automatically when joining as a child. */
static const thread_comm_link_config_t s_default_link_config = {
#if CONFIG_OPENTHREAD_RX_ON_WHEN_IDLE
    .rx_on_when_idle = 1,
#else
    .rx_on_when_idle = 0,
#endif
    .poll_period_ms = CONFIG_THREAD_COMM_POLL_PERIOD_MS,
#if CONFIG_OPENTHREAD_CSL_ENABLE
    .csl_period_us = CONFIG_THREAD_COMM_CSL_PERIOD_US,
#else
    .csl_period_us = 0,
#endif
};
#endif

/* --------------------------------------------------------
 * State change callback
 * -------------------------------------------------------- */
static thread_comm_role_cb_t s_role_cb = NULL;

void thread_comm_set_role_callback(thread_comm_role_cb_t cb)
{
    s_role_cb = cb;
}

static void ot_state_changed_cb(otChangedFlags aFlags, void *aContext)
{
    otInstance *instance = (otInstance *)aContext;

    if (aFlags & OT_CHANGED_THREAD_ROLE) {
        otDeviceRole role = otThreadGetDeviceRole(instance);
        const char *role_str;
        thread_comm_device_role_t pub_role;
        switch (role) {
        case OT_DEVICE_ROLE_DETACHED: role_str = "detached"; pub_role = THREAD_COMM_DEVICE_ROLE_DETACHED; break;
        case OT_DEVICE_ROLE_CHILD:    role_str = "child";    pub_role = THREAD_COMM_DEVICE_ROLE_CHILD;    break;
        case OT_DEVICE_ROLE_ROUTER:   role_str = "router";   pub_role = THREAD_COMM_DEVICE_ROLE_ROUTER;   break;
        case OT_DEVICE_ROLE_LEADER:   role_str = "leader";   pub_role = THREAD_COMM_DEVICE_ROLE_LEADER;   break;
        default:                      role_str = "disabled"; pub_role = THREAD_COMM_DEVICE_ROLE_DISABLED; break;
        }
        ESP_LOGI(TAG, "Thread role changed: %s", role_str);
        if (s_role_cb != NULL) {
            s_role_cb(pub_role);
        }

#if CONFIG_OPENTHREAD_MTD
        /* The callback runs inside the OpenThread main loop (lock held) */
        if (role == OT_DEVICE_ROLE_CHILD) {
            apply_link_config(instance, &s_default_link_config);
        }
#endif
    }
}

/* --------------------------------------------------------
 * Internal cleanup
 * -------------------------------------------------------- */
static void cleanup(void)
{
    if (g_thread_comm.mainloop_task != NULL) {
        vTaskDelete(g_thread_comm.mainloop_task);
        g_thread_comm.mainloop_task = NULL;
    }

    thread_comm_udp_close();

    /* Free all channels */
    for (int i = 0; i < MAX_COMM_CHANNELS; i++) {
        thread_comm_channel_free(i + 1);
    }
    thread_comm_channel_pool_deinit();

    if (g_thread_comm.channel_mutex != NULL) {
        vSemaphoreDelete(g_thread_comm.channel_mutex);
        g_thread_comm.channel_mutex = NULL;
    }

    if (g_thread_comm.disc_event_group != NULL) {
        vEventGroupDelete(g_thread_comm.disc_event_group);
        g_thread_comm.disc_event_group = NULL;
    }

    if (g_thread_comm.rx_queue != NULL) {
        vQueueDelete(g_thread_comm.rx_queue);
        g_thread_comm.rx_queue = NULL;
    }

    if (g_thread_comm.netif != NULL) {
        esp_netif_destroy(g_thread_comm.netif);
        g_thread_comm.netif = NULL;
    }

    esp_openthread_netif_glue_deinit();
    esp_openthread_deinit();

    g_thread_comm.initialized = 0;
    ESP_LOGI(TAG, "cleanup done");
}

/* --------------------------------------------------------
 * Comm::init() - 9.2.1.1
 * -------------------------------------------------------- */
UInt16 thread_comm_platform_init(void)
{
    if (g_thread_comm.config == NULL) {
        ESP_LOGE(TAG, "config not set, call thread_comm_set_config() first");
        return MAKE_ERROR_CODE(ERROR_SOURCE_LOCAL_X, ERROR_ENUM_FATAL_TEDS_ERROR);
    }

    /* If already initialized, reset to power-on state */
    if (g_thread_comm.initialized) {
        ESP_LOGI(TAG, "re-initializing (reset to power-on state)");
        cleanup();
    }

    /* Initialize OpenThread stack */
    esp_err_t err = esp_openthread_init(g_thread_comm.config->platform_config);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "esp_openthread_init failed: %s", esp_err_to_name(err));
        return MAKE_ERROR_CODE(ERROR_SOURCE_LOCAL_X, ERROR_ENUM_NETWORK_FAILURE);
    }

    otInstance *instance = esp_openthread_get_instance();
    /* The DYNAMIC log level is enabled, so lower it to WARN right after start-up.
     * Lots of INFO logs overflow the USB-CDC buffer and cause frequent disconnects. */
    otLoggingSetLevel(OT_LOG_LEVEL_WARN);
    otSetStateChangedCallback(instance, ot_state_changed_cb, instance);

    /* Network interface */
    esp_netif_config_t cfg = ESP_NETIF_DEFAULT_OPENTHREAD();
    g_thread_comm.netif = esp_netif_new(&cfg);
    if (g_thread_comm.netif == NULL) {
        ESP_LOGE(TAG, "esp_netif_new failed");
        esp_openthread_deinit();
        return MAKE_ERROR_CODE(ERROR_SOURCE_LOCAL_X, ERROR_ENUM_MEMORY);
    }

    err = esp_netif_attach(g_thread_comm.netif,
        esp_openthread_netif_glue_init(g_thread_comm.config->platform_config));
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "esp_netif_attach failed: %s", esp_err_to_name(err));
        esp_netif_destroy(g_thread_comm.netif);
        g_thread_comm.netif = NULL;
        esp_openthread_deinit();
        return MAKE_ERROR_CODE(ERROR_SOURCE_LOCAL_X, ERROR_ENUM_NETWORK_FAILURE);
    }

    /* Start Thread network (role-dependent) */
#if CONFIG_THREAD_COMM_ROLE_NCAP
    /* NCAP: runs as an FTD. If NVS holds no dataset, it forms a new network and becomes the Leader */
    esp_openthread_auto_start(NULL);
#else
    /* TIM: built as an MTD/SED, so router eligibility is not needed */
    esp_openthread_auto_start(NULL);
#endif

    /* Initialize the mutex of the registration table (exactly once, before other tasks run) */
    thread_comm_reg_init();

    /* Create channel mutex */
    g_thread_comm.channel_mutex = xSemaphoreCreateMutex();
    if (g_thread_comm.channel_mutex == NULL) {
        ESP_LOGE(TAG, "failed to create channel_mutex");
        esp_netif_destroy(g_thread_comm.netif);
        g_thread_comm.netif = NULL;
        esp_openthread_netif_glue_deinit();
        esp_openthread_deinit();
        return MAKE_ERROR_CODE(ERROR_SOURCE_LOCAL_X, ERROR_ENUM_MEMORY);
    }

    /* Allocate the rx_ready semaphores of all channels up front (so they are not
     * recreated on every alloc/free; see the comment in net_comm.cpp) */
    thread_comm_channel_pool_init();

    /* Create discovery event group */
    g_thread_comm.disc_event_group = xEventGroupCreate();
    if (g_thread_comm.disc_event_group == NULL) {
        ESP_LOGE(TAG, "failed to create discovery event group");
        vSemaphoreDelete(g_thread_comm.channel_mutex);
        g_thread_comm.channel_mutex = NULL;
        esp_netif_destroy(g_thread_comm.netif);
        g_thread_comm.netif = NULL;
        esp_openthread_netif_glue_deinit();
        esp_openthread_deinit();
        return MAKE_ERROR_CODE(ERROR_SOURCE_LOCAL_X, ERROR_ENUM_MEMORY);
    }

    /* Create inbound commId queue */
    g_thread_comm.rx_queue = xQueueCreate(MAX_COMM_CHANNELS, sizeof(UInt16));
    if (g_thread_comm.rx_queue == NULL) {
        ESP_LOGE(TAG, "failed to create rx_queue");
        vEventGroupDelete(g_thread_comm.disc_event_group);
        g_thread_comm.disc_event_group = NULL;
        esp_netif_destroy(g_thread_comm.netif);
        g_thread_comm.netif = NULL;
        esp_openthread_netif_glue_deinit();
        esp_openthread_deinit();
        return MAKE_ERROR_CODE(ERROR_SOURCE_LOCAL_X, ERROR_ENUM_MEMORY);
    }

    /* Open UDP socket */
    UInt16 udp_err = thread_comm_udp_open();
    if (udp_err != MAKE_ERROR_CODE(ERROR_SOURCE_LOCAL_X, ERROR_ENUM_NO_ERROR)) {
        ESP_LOGE(TAG, "UDP open failed");
        vQueueDelete(g_thread_comm.rx_queue);
        g_thread_comm.rx_queue = NULL;
        vEventGroupDelete(g_thread_comm.disc_event_group);
        g_thread_comm.disc_event_group = NULL;
        vSemaphoreDelete(g_thread_comm.channel_mutex);
        g_thread_comm.channel_mutex = NULL;
        esp_netif_destroy(g_thread_comm.netif);
        g_thread_comm.netif = NULL;
        esp_openthread_netif_glue_deinit();
        esp_openthread_deinit();
        return udp_err;
    }

    /* Launch mainloop in a separate task.
     * OpenThread crypto (DTLS/ECDSA, ...) uses a lot of stack, so 8192 B or more is needed. */
    BaseType_t ret = xTaskCreate(mainloop_task, "ot_mainloop", 8192, NULL, 5,
                                 &g_thread_comm.mainloop_task);
    if (ret != pdPASS) {
        ESP_LOGE(TAG, "failed to create mainloop task");
        cleanup();
        return MAKE_ERROR_CODE(ERROR_SOURCE_LOCAL_X, ERROR_ENUM_MEMORY);
    }

    g_thread_comm.initialized = 1;
    ESP_LOGI(TAG, "init done");
    return MAKE_ERROR_CODE(ERROR_SOURCE_LOCAL_X, ERROR_ENUM_NO_ERROR);
}

/* --------------------------------------------------------
 * Comm::shutdown() - 9.2.1.2
 * -------------------------------------------------------- */
UInt16 thread_comm_platform_shutdown(void)
{
    if (!g_thread_comm.initialized) {
        return MAKE_ERROR_CODE(ERROR_SOURCE_LOCAL_X, ERROR_ENUM_NO_ERROR);
    }
    cleanup();
    return MAKE_ERROR_CODE(ERROR_SOURCE_LOCAL_X, ERROR_ENUM_NO_ERROR);
}

UInt16 thread_comm_wait_attached(uint32_t timeout_ms)
{
    if (!g_thread_comm.initialized) {
        return MAKE_ERROR_CODE(ERROR_SOURCE_LOCAL_X, ERROR_ENUM_NETWORK_FAILURE);
    }

    const TickType_t start = xTaskGetTickCount();
    const TickType_t timeout_ticks = pdMS_TO_TICKS(timeout_ms);
    while (true) {
        esp_openthread_lock_acquire(portMAX_DELAY);
        otDeviceRole role = otThreadGetDeviceRole(esp_openthread_get_instance());
        esp_openthread_lock_release();
        if (role >= OT_DEVICE_ROLE_CHILD) {
            ESP_LOGI(TAG, "Thread attached (role=%d)", (int)role);
            return MAKE_ERROR_CODE(ERROR_SOURCE_LOCAL_X, ERROR_ENUM_NO_ERROR);
        }
        if (timeout_ms != 0 && (xTaskGetTickCount() - start) >= timeout_ticks) {
            return MAKE_ERROR_CODE(ERROR_SOURCE_LOCAL_X, ERROR_ENUM_TIMEOUT);
        }
        vTaskDelay(pdMS_TO_TICKS(200));
    }
}

UInt16 thread_comm_configure_link(
    const thread_comm_link_config_t *config)
{
    if (!g_thread_comm.initialized || config == NULL) {
        return MAKE_ERROR_CODE(ERROR_SOURCE_LOCAL_X, ERROR_ENUM_NETWORK_FAILURE);
    }

    esp_openthread_lock_acquire(portMAX_DELAY);
    otError err = apply_link_config(esp_openthread_get_instance(), config);
    esp_openthread_lock_release();

    if (err != OT_ERROR_NONE) {
        return MAKE_ERROR_CODE(ERROR_SOURCE_LOCAL_X, ERROR_ENUM_NETWORK_FAILURE);
    }
    return MAKE_ERROR_CODE(ERROR_SOURCE_LOCAL_X, ERROR_ENUM_NO_ERROR);
}

UInt16 thread_comm_register_parent(UUID dest_id)
{
    if (!g_thread_comm.initialized) {
        return MAKE_ERROR_CODE(ERROR_SOURCE_LOCAL_X, ERROR_ENUM_NETWORK_FAILURE);
    }

    esp_openthread_lock_acquire(portMAX_DELAY);
    otRouterInfo parent = {};
    otError err = otThreadGetParentInfo(esp_openthread_get_instance(), &parent);
    esp_openthread_lock_release();
    if (err != OT_ERROR_NONE) {
        ESP_LOGW(TAG, "cannot get parent info (err=%d)", (int)err);
        return MAKE_ERROR_CODE(ERROR_SOURCE_LOCAL_X, ERROR_ENUM_NETWORK_FAILURE);
    }

    otIp6Address parent_addr = {};
    parent_addr.mFields.m8[0] = 0xfe;
    parent_addr.mFields.m8[1] = 0x80;
    memcpy(&parent_addr.mFields.m8[8], parent.mExtAddress.m8, 8);
    parent_addr.mFields.m8[8] ^= 0x02u;
    return thread_comm_register_destination_with_uuid(&parent_addr, dest_id);
}