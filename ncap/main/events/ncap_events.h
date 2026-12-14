/**
 * @file ncap_events.h
 * @brief NCAP state-change events for status displays
 *
 * The NCAP logic posts events here without knowing who consumes them.
 * A consumer (e.g. the LCD status screen) calls ncap_events_init() and
 * reads events with ncap_event_receive(). Until ncap_events_init() is
 * called, posting is a no-op, so the NCAP works the same without a consumer.
 *
 * Posting never blocks: events are dropped when the queue is full.
 */
#pragma once

#include <stddef.h>
#include <stdint.h>

#include <freertos/FreeRTOS.h>

#include <args/uuid.h>

enum class NcapEventType : uint8_t {
    NetworkRole,         /* value = thread_comm_device_role_t */
    TimAnnounced,        /* TimAnnouncement received (name) */
    TimRestarted,        /* re-announcement while polling: TIM restarted */
    TimRecovering,       /* heartbeat from an unpolled TIM: re-discovery */
    TimDiscoveryFailed,  /* Transducer Discovery (fn=14) gave up */
    TimPolling,          /* discovery done, polling started (value = channels) */
    TimSeen,             /* a polling cycle got at least one reply */
    TimUnreachable,      /* all channels failed repeatedly, polling stopped */
    TimDeparted,         /* TimDeparture received */
};

static constexpr size_t NCAP_EVENT_NAME_LEN = 16;

struct NcapEvent {
    NcapEventType            type;
    IEEE1451Dot0::Args::UUID timId;                     /* zero for NetworkRole */
    char                     name[NCAP_EVENT_NAME_LEN]; /* empty when unknown */
    uint8_t                  value;
};

/** Create the event queue. Call once from the consumer before reading. */
void ncap_events_init(void);

/** Post a network role change. */
void ncap_event_post_role(uint8_t role);

/** Post a TIM event. name may be nullptr. */
void ncap_event_post_tim(NcapEventType type, const IEEE1451Dot0::Args::UUID *timId,
                         const char *name = nullptr, size_t nameLen = 0,
                         uint8_t value = 0);

/** Wait for the next event. Returns false on timeout or before init. */
bool ncap_event_receive(NcapEvent *event, TickType_t wait);
