/**
 * @file ncap_events.cpp
 * @brief NCAP state-change event queue
 */
#include "ncap_events.h"

#include <string.h>

#include <freertos/queue.h>

using namespace IEEE1451Dot0::Args;

static constexpr UBaseType_t QUEUE_LEN = 16;
static QueueHandle_t s_queue = nullptr;

void ncap_events_init(void)
{
    if (s_queue == nullptr) {
        s_queue = xQueueCreate(QUEUE_LEN, sizeof(NcapEvent));
    }
}

static void post(const NcapEvent &ev)
{
    if (s_queue != nullptr) {
        xQueueSend(s_queue, &ev, 0);
    }
}

void ncap_event_post_role(uint8_t role)
{
    NcapEvent ev = {};
    ev.type  = NcapEventType::NetworkRole;
    ev.value = role;
    post(ev);
}

void ncap_event_post_tim(NcapEventType type, const UUID *timId,
                         const char *name, size_t nameLen, uint8_t value)
{
    NcapEvent ev = {};
    ev.type  = type;
    ev.value = value;
    if (timId != nullptr) {
        memcpy(&ev.timId, timId, sizeof(UUID));
    }
    if (name != nullptr) {
        size_t n = nameLen < NCAP_EVENT_NAME_LEN - 1 ? nameLen : NCAP_EVENT_NAME_LEN - 1;
        memcpy(ev.name, name, n);
        ev.name[n] = '\0';
    }
    post(ev);
}

bool ncap_event_receive(NcapEvent *event, TickType_t wait)
{
    if (s_queue == nullptr || event == nullptr) {
        return false;
    }
    return xQueueReceive(s_queue, event, wait) == pdTRUE;
}
