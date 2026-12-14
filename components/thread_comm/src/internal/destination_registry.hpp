#ifndef THREAD_COMM_INTERNAL_DESTINATION_REGISTRY_HPP
#define THREAD_COMM_INTERNAL_DESTINATION_REGISTRY_HPP

#include "internal/common.hpp"

#include <args/uuid.h>
#include <openthread/ip6.h>

void thread_comm_reg_init(void);
UInt16 thread_comm_register_destination(const otIp6Address *addr, UUID *out_dest_id);
UInt16 thread_comm_register_destination_with_uuid(const otIp6Address *addr, UUID dest_id);
UInt16 thread_comm_unregister_destination(UUID dest_id);
UInt16 thread_comm_resolve_dest(UUID dest_id, otIp6Address *out_addr);
UInt16 thread_comm_reg_lookup_uuid_by_addr(const otIp6Address *addr, UUID *out_uuid);

#endif /* THREAD_COMM_INTERNAL_DESTINATION_REGISTRY_HPP */