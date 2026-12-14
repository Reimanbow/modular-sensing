#ifndef THREAD_COMM_INTERNAL_CHANNEL_HPP
#define THREAD_COMM_INTERNAL_CHANNEL_HPP

#include "internal/context.hpp"

void thread_comm_channel_lock(void);
void thread_comm_channel_unlock(void);
UInt16 thread_comm_channel_alloc(void);
comm_channel_t *thread_comm_channel_get(UInt16 commId);
void thread_comm_channel_free(UInt16 commId);
void thread_comm_channel_pool_init(void);
void thread_comm_channel_pool_deinit(void);
void thread_comm_channel_dispatch(const otIp6Address *peer_addr,
                           const uint8_t *data, uint16_t len);
UInt16 thread_comm_channel_get_peer_addr(UInt16 commId, otIp6Address *out_addr);

#endif /* THREAD_COMM_INTERNAL_CHANNEL_HPP */