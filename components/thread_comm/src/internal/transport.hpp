#ifndef THREAD_COMM_INTERNAL_TRANSPORT_HPP
#define THREAD_COMM_INTERNAL_TRANSPORT_HPP

#include "internal/common.hpp"

#include <openthread/ip6.h>

UInt16 thread_comm_udp_open(void);
void thread_comm_udp_close(void);
UInt16 thread_comm_udp_send(const otIp6Address *dest, const void *data, uint16_t len);

#endif /* THREAD_COMM_INTERNAL_TRANSPORT_HPP */