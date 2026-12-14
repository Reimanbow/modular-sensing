#ifndef THREAD_COMM_INTERNAL_DISCOVERY_HPP
#define THREAD_COMM_INTERNAL_DISCOVERY_HPP

#include "internal/common.hpp"

#include <freertos/FreeRTOS.h>
#include <openthread/ip6.h>

#define DISC_REQ_TAG                  "1451:DISC_REQ"
#define DISC_RSP_TAG                  "1451:DISC_RSP"
#define DISC_REQ_TAG_LEN              13
#define DISC_RSP_TAG_LEN              13
#define DISC_EVT_RESPONSE_RECEIVED    BIT0
#define DISC_TIMEOUT_MS               3000

_Boolean thread_comm_discovery_handle(const otIp6Address *peer_addr,
                               const void *data, uint16_t len);

#endif /* THREAD_COMM_INTERNAL_DISCOVERY_HPP */