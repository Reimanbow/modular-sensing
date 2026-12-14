/**
 * @file transducer_services/addresses.h
 *
 * TransducerChannel address class definitions (5.4, Table 4, Table 5)
 *
 * Used to interpret the destChannelId / sourceChannelId fields in messages.
 */
#ifndef TRANSDUCER_ADDRESSES_H
#define TRANSDUCER_ADDRESSES_H

#include <args/basic_types.h>

// Address class boundaries (Table 4)
#define ADDR_TIM                (0x0000U)
#define ADDR_TC_MIN             (0x0001U)
#define ADDR_TC_MAX             (0x7FFFU)
#define ADDR_GROUP_NONFUNC      (0x8000U) // Nonfunctional address
#define ADDR_BIT_MAPPED_MIN     (0x8001U)
#define ADDR_BIT_MAPPED_MAX     (0xBFFFU)
#define ADDR_BINARY_GROUP_MIN   (0xC000U)
#define ADDR_BINARY_GROUP_MAX   (0xFFFEU)
#define ADDR_GLOBAL             (0xFFFFU)

// Address class identification macros
#define ADDR_IS_TIM(a)              ((a) == ADDR_TIM)
#define ADDR_IS_TC(a)               ((a) >= ADDR_TC_MIN && (a) <= ADDR_TC_MAX)
#define ADDR_IS_GLOBAL(a)           ((a) == ADDR_GLOBAL)
#define ADDR_IS_BIT_MAPPED_GROUP(a) ((a) >= ADDR_BIT_MAPPED_MIN && (a) <= ADDR_BIT_MAPPED_MAX)
#define ADDR_IS_BINARY_GROUP(a)     ((a) >= ADDR_BINARY_GROUP_MIN && (a) <= ADDR_BINARY_GROUP_MAX)
#define ADDR_IS_GROUP(a)            (ADDR_IS_BIT_MAPPED_GROUP(a) || ADDR_IS_BINARY_GROUP(a))

/**
 * Bit Mapped AddressGroup (Table 5)
 *
 * MSB=1, next bit=0, at least one other bit set.
 * Up to 14 groups. Multiple groups can be ORed together.
 *
 * Example: Group 1 = 0x8001, Group 2 = 0x8002, Both = 0x8003
 */
#define ADDR_BIT_MAPPED_GROUP(n)  (ADDR_GROUP_NONFUNC | (1U << (n))) // n = 0..13

/**
 * Binary AddressGroup (Table 5)
 *
 * Two MSBs = 11, remaining 14 bits identify a single group.
 * Up to 16383 groups.
 */
#define ADDR_BINARY_GROUP(n)      (0xC000U | ((n) & 0x3FFFU)) // n = 0..16382

#endif /* TRANSDUCER_ADDRESSES_H */