/**
 * @file args/argument.h
 */
#ifndef ARGUMENT_H
#define ARGUMENT_H

#include <args/basic_types.h>
#include <args/qos.h>
#include <args/uuid.h>

namespace IEEE1451Dot0 {
namespace Args {

/**
 * @brief Type code identifying the data type of an Argument
 *
 * @see IEEE 1451.0-2024 Section 12.3.1.4 TypeCode
 */
enum class TypeCode : UInt8 {
    UNKNOWN_TC,

    // Basic data types
    UINT8_TC,
    UINT16_TC,
    UINT32_TC,
    UINT48_TC,
    FLOAT32_TC,
    FLOAT64_TC,
    STRING_TC,
    OCTET_TC,
    BOOLEAN_TC,
    TIME_REPRESENTATION_TC,
    TIME_INSTANCE_TC,
    TIME_DURATION_TC,
    QOS_PARAMS_TC,

    // Variable-length arrays
    UINT8_ARRAY_TC,
    UINT16_ARRAY_TC,
    UINT32_ARRAY_TC,
    FLOAT32_ARRAY_TC,
    FLOAT64_ARRAY_TC,
    STRING_ARRAY_TC,
    OCTET_ARRAY_TC,
    BOOLEAN_ARRAY_TC,
    TIME_REPRESENTATION_ARRAY_TC,
    TIME_INSTANCE_ARRAY_TC,
    TIME_DURATION_ARRAY_TC,
};

/**
 * @brief Generic data container used by the IEEE 1451.0 API
 *
 * index: sparse key matching the TEDS Field Type number (e.g. 10 = timeout)
 * name:  human-readable label matching the TEDS Field Name (nullptr = unnamed)
 *
 * @see IEEE 1451.0-2024 Section 12.3.1.5 Argument
 */
struct Argument {
    UInt16   index;  // Sparse key (TEDS Field Type number, etc.)
    _String  name;   // nullptr = unnamed entry
    TypeCode type;

    union {
        UInt8                   valueUInt8;
        UInt16                  valueUInt16;
        UInt32                  valueUInt32;
        UInt48                  valueUInt48;
        Float32                 valueFloat32;
        Float64                 valueFloat64;
        _String                 valueString;
        Octet                   valueOctet;
        _Boolean                valueBoolean;
        TimeRepresentation      valueTimeRepresentation;
        TimeInstance            valueTimeInstance;
        TimeDuration            valueTimeDuration;
        QoSParam                valueQosParams;
        UInt8Array              valueUInt8Array;
        UInt16Array             valueUInt16Array;
        UInt32Array             valueUInt32Array;
        Float32Array            valueFloat32Array;
        Float64Array            valueFloat64Array;
        StringArray             valueStringArray;
        OctetArray              valueOctetArray;
        BooleanArray            valueBooleanArray;
        TimeRepresentationArray valueTimeRepresentationArray;
        TimeInstanceArray       valueTimeInstanceArray;
        TimeDurationArray       valueTimeDurationArray;
    };
};

/**
 * @brief Sparse array of Arguments
 *
 * Physically a dense array (data[0] .. data[length-1]), but each Argument
 * carries its own index, so sparse logical indices are supported.
 * putByIndex/getByIndex scan data[i].index linearly.
 *
 * @see IEEE 1451.0-2024 Section 12.3.1.6 ArgumentArray
 */
class ArgumentArray {
public:
    UInt16   capacity;  // Number of allocated slots (set by the caller)
    UInt16   length;    // Number of stored elements (incremented by put)
    Argument *data;

    /** @see IEEE 1451.0-2024 Section 12.3.1.7 */
    UInt16 getByName(_String name, Argument *reference) const;

    /** @see IEEE 1451.0-2024 Section 12.3.1.8 */
    UInt16 getByIndex(UInt16 index, Argument *reference) const;

    /** @see IEEE 1451.0-2024 Section 12.3.1.9 */
    UInt16 putByName(_String name, Argument value);

    /** @see IEEE 1451.0-2024 Section 12.3.1.10 */
    UInt16 putByIndex(UInt16 index, Argument value);

    /** @see IEEE 1451.0-2024 Section 12.3.1.11 */
    UInt16 stringToIndex(_String name, UInt16 *index) const;

    /** @see IEEE 1451.0-2024 Section 12.3.1.12 */
    UInt16 getNames(StringArray *names) const;

    /** @see IEEE 1451.0-2024 Section 12.3.1.13 */
    UInt16 getIndexes(UInt16Array *indexes) const;

    /** @see IEEE 1451.0-2024 Section 12.3.1.14 */
    UInt16 size() const;
};

} // namespace Args
} // namespace IEEE1451Dot0

#endif /* ARGUMENT_H */