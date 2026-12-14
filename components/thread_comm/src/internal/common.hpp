#ifndef THREAD_COMM_INTERNAL_COMMON_HPP
#define THREAD_COMM_INTERNAL_COMMON_HPP

#include <args/basic_types.h>
#include <args/error_codes.h>

using namespace IEEE1451Dot0;
using namespace IEEE1451Dot0::Args;

/* Compatibility names used by the current implementation. */
#define ERROR_SOURCE_LOCAL_X             ErrorSource::LOCAL_X
#define ERROR_ENUM_NO_ERROR              ErrorEnum::NO_ERROR
#define ERROR_ENUM_INVALID_COMMID        ErrorEnum::INVALID_COMMID
#define ERROR_ENUM_UNKNOWN_DESTID        ErrorEnum::UNKNOWN_DESTID
#define ERROR_ENUM_TIMEOUT               ErrorEnum::TIMEOUT
#define ERROR_ENUM_NETWORK_FAILURE       ErrorEnum::NETWORK_FAILURE
#define ERROR_ENUM_NETWORK_CORRUPTION    ErrorEnum::NETWORK_CORRUPTION
#define ERROR_ENUM_MEMORY                ErrorEnum::MEMORY
#define ERROR_ENUM_NETWORK_RESOURCE_EXCEEDED ErrorEnum::NETWORK_RESOURCE_EXCEEDED
#define ERROR_ENUM_FATAL_TEDS_ERROR      ErrorEnum::FATAL_TEDS_ERROR
#define MAKE_ERROR_CODE(src, error)       make_error_code((src), (error))
#define GET_ERROR_ENUM(code)              get_error_enum(code)

#endif /* THREAD_COMM_INTERNAL_COMMON_HPP */