/**
 * @file args/basic_types.h
 *
 * IEEE 1451.0-2024 type definitions
 */
#ifndef TYPES_H
#define TYPES_H

#include <stdint.h>

namespace IEEE1451Dot0 {
namespace Args {

static constexpr uint64_t UINT48_MAX  = 0x0000FFFFFFFFFFFFULL;
static constexpr uint64_t UINT48_MASK = UINT48_MAX;


// -------------------------------------------------------
// 4.1 - 4.10  Basic scalar types
// -------------------------------------------------------
using Octet    = uint8_t;
using UInt8    = uint8_t;
using UInt16   = uint16_t;
using Int32    = int32_t;
using UInt32   = uint32_t;
using UInt48   = uint64_t;   // 48-bit value held in 64 bits
using Int64    = int64_t;
using Float32  = float;
using Float64  = double;
struct _String {
    UInt16      length;
    const char *data;
};
using _Boolean = uint8_t;
using Int8     = int8_t;
using Int16    = int16_t;

// -------------------------------------------------------
// 4.11  TimeRepresentation / TimeInstance / TimeDuration
// -------------------------------------------------------
struct TimeRepresentation {
    UInt48 secs;
    UInt32 nsecs;
};

using TimeInstance = TimeRepresentation;
using TimeDuration = Int64;

// -------------------------------------------------------
// 4.13  Physical Units
// -------------------------------------------------------
struct Units {
    UInt8 interpretation;
    UInt8 radians;
    UInt8 steradians;
    UInt8 meters;
    UInt8 kilograms;
    UInt8 seconds;
    UInt8 amperes;
    UInt8 kelvins;
    UInt8 moles;
    UInt8 candelas;
    UInt8 UnitsExtensionTEDSAccessCode;
};

enum PhysicalUnitInterpretation : UInt8 {
    PUT_SI_UNITS             = 0,
    PUT_RATIO_SI_UNITS       = 1,
    PUT_LOG10_SI_UNITS       = 2,
    PUT_LOG10_RATIO_SI_UNITS = 3,
    PUT_DIGITAL_DATA         = 4,
    PUT_ARBITRARY            = 5,
};

// -------------------------------------------------------
// 4.14 - 4.26  Array types (length + data pointer)
// -------------------------------------------------------
struct OctetArray {
    UInt16  length;
    Octet  *data;
};

struct StringArray {
    UInt16   length;
    _String *data;
};

struct BooleanArray {
    UInt16   length;
    _Boolean *data;
};

struct Int8Array {
    UInt16 length;
    Int8  *data;
};

struct Int16Array {
    UInt16 length;
    Int16 *data;
};

struct Int32Array {
    UInt16 length;
    Int32 *data;
};

struct UInt8Array {
    UInt16 length;
    UInt8 *data;
};

struct UInt16Array {
    UInt16  length;
    UInt16 *data;
};

struct UInt32Array {
    UInt16  length;
    UInt32 *data;
};

struct Float32Array {
    UInt16  length;
    Float32 *data;
};

struct Float64Array {
    UInt16  length;
    Float64 *data;
};

struct TimeDurationArray {
    UInt16      length;
    TimeDuration *data;
};

struct TimeInstanceArray {
    UInt16        length;
    TimeInstance *data;
};

struct TimeRepresentationArray {
    UInt16              length;
    TimeRepresentation *data;
};

} // namespace Args
} // namespace IEEE1451Dot0

#endif /* TYPES_H */