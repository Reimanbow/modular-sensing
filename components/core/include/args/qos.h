/**
 * @file args/qos.h
 */
#ifndef QOS_H
#define QOS_H

#include <args/basic_types.h>

namespace IEEE1451Dot0 {
namespace Args {

/**
 * @brief Requested quality of service
 */
struct __attribute__((packed)) QoSParam {
    _Boolean        service;            // True: guaranteed bandwidth, False: best effort
    TimeDuration    period;             // Interval for periodic transmission
    UInt16          transmitSize;       // Maximum bytes per transmission
    UInt16          replySize;          // Size of the data returned by the peer
    TimeDuration    accessLatency;      // Allowed wait for medium access
    TimeDuration    transmitLatency;    // Allowed time from start to end of transmission
};

}
}

#endif /* QOS_H */