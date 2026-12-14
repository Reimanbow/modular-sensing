/**
 * @file error_codes.h
 * @brief IEEE 1451.0-2024 Common Error Codes
 *
 * Every error code is a UInt16, interpreted in two parts:
 *
 * 1. Upper 3 bits (bits 15-13): source of the error
 * 2. Lower 13 bits (bits 12-0): error enumeration
 */
#ifndef ERROR_CODES_H
#define ERROR_CODES_H

#include <args/basic_types.h>

namespace IEEE1451Dot0 {
namespace Args {
/**
 * @brief Bit masks for error code manipulation
 */
static constexpr UInt16 ERROR_SOURCE_SHIFT	= 13;
static constexpr UInt16 ERROR_SOURCE_MASK	= 0xE000U;
static constexpr UInt16 ERROR_ENUM_MASK		= 0x1FFFU;

/**
 * @brief IEEE 1451.0 Error Code (16-bit)
 *
 * Bits 15-13: Error source (error_source_t)
 * Bits 12-0:  Error enumeration (error_enumeration_t)
 */
using ErrorCode = UInt16;

/**
 * @brief Error source enumeration (bits 15-13)
 * IEEE 1451.0-2024 Table 35
 */
enum class ErrorSource : UInt8 {
	LOCAL_0			= 0,	// Local IEEE 1451.0 layer
	LOCAL_X			= 1,	// Local IEEE 1451.5 layer
	REMOTE_X		= 2,	// Remote IEEE 1451.5 layer
	REMOTE_0		= 3,	// Remote IEEE 1451.0 layer
	REMOTE_APP		= 4,	// Remote application layer
	// 5-6: Reserved
	// 7: Open to manufacturers
};

/**
 * @brief Error enumeration (bits 12-0)
 * IEEE 1451.0-2024 Table 36
 */
enum class ErrorEnum : UInt16 {
	NO_ERROR					= 0,	// No error
	INVALID_COMMID				= 1,	// The commId is invalid
	UNKNOWN_DESTID				= 2,	// The destId is invalid
	TIMEOUT						= 3,	// The operation timed out
	NETWORK_FAILURE				= 4,	// The destination is unreachable (network failure)
	NETWORK_CORRUPTION			= 5,	// The communication was corrupted (network failure)
	MEMORY						= 6,	// Out of local memory
	QOS_FAILURE					= 7,	// The network QoS requirement was violated
	MCAST_NOT_SUPPORTED			= 8,	// Multicast is not supported
	UNKNOWN_GROUPID				= 9,	// The groupId is unknown
	UNKNOWN_MODULEID			= 10,	// The moduleId is unknown
	UNKNOWN_MSGID				= 11,	// The msgId is unknown
	NOT_GROUP_MEMBER			= 12,	// The destId is not a member of the group
	ILLEGAL_MODE				= 13,	// The mode parameter is invalid
	LOCKED_RESOURCE				= 14,	// The resource being accessed is locked
	FATAL_TEDS_ERROR			= 15,	// The TEDS has an error and the device is unusable
	NON_FATAL_TEDS_ERROR		= 16,	// A TEDS field value is unusable, but the device still works with limits
	CLOSE_ON_LOCKED_RESOURCE	= 17,	// Warning: close was called on a locked resource
	LOCK_BROKEN					= 18,	// Passed to the callback while a non-blocking read/write or a measurement stream is in progress
	NETWORK_RESOURCE_EXCEEDED	= 19,	// The IEEE 1451.5 system reached a network resource limit (e.g. connections)
	MEMORY_RESOURCE_EXCEEDED	= 20,	// The IEEE 1451.5 system reached a memory resource limit
	// 21-4095: Reserved for future standardization
	// 4096-8191: Open to manufacturers
};

/**
 * @brief Create error code from source and enumeration
 */
constexpr ErrorCode make_error_code(ErrorSource src, ErrorEnum e) {
	return static_cast<ErrorCode>(
		(static_cast<UInt16>(src) << ERROR_SOURCE_SHIFT) |
		(static_cast<UInt16>(e)	  & ERROR_ENUM_MASK)
	);
}

/**
 * @brief Extract error source from error code
 */
constexpr ErrorSource get_error_source(ErrorCode code) {
	return static_cast<ErrorSource>((code & ERROR_SOURCE_MASK) >> ERROR_SOURCE_SHIFT);
}

/**
 * @brief Extract error enumeration from error code
 */
constexpr ErrorEnum get_error_enum(ErrorCode code) {
	return static_cast<ErrorEnum>(code & ERROR_ENUM_MASK);
}

/**
 * @brief Common error codes (pre-defined for convenience)
 */
static constexpr ErrorCode ERROR_CODE_SUCCESS =
	make_error_code(ErrorSource::LOCAL_0, ErrorEnum::NO_ERROR);

}
}

#endif /* ERROR_CODES_H */