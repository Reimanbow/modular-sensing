/**
 * @file util/codec.cpp
 * @brief IEEE 1451.0 Codec implementation
 *
 * Conversion between ArgumentArray and OctetArray.
 * Encoding:
 *   - Whole:        [count(2byte)] [Argument1] [Argument2] ...
 *   - Each Argument: [Index(2byte)] [TypeCode(1byte)] [NameLen(2byte)] [Name] [Value]
 *   - Multi-byte values are big-endian (IEEE 1451.0 Section 6.2)
 */
#include <util/codec.h>
#include <util/endian.h>
#include <args/error_codes.h>
#include <string.h>

using namespace IEEE1451Dot0::Args;

/*============================================================================
 * Internal helpers (file local)
 *============================================================================*/

/**
 * @brief Encoded size of a single value
 */
static UInt16 getValueSize(const Argument *arg) {
    switch (arg->type) {
        case TypeCode::UINT8_TC:
        case TypeCode::OCTET_TC:
        case TypeCode::BOOLEAN_TC:
            return 1;
        case TypeCode::UINT16_TC:
            return 2;
        case TypeCode::UINT32_TC:
        case TypeCode::FLOAT32_TC:
            return 4;
        case TypeCode::UINT48_TC:
            return 6;
        case TypeCode::FLOAT64_TC:
        case TypeCode::TIME_DURATION_TC:
            return 8;
        case TypeCode::TIME_REPRESENTATION_TC:
        case TypeCode::TIME_INSTANCE_TC:
            return 10;  // UInt48(6) + UInt32(4)
        case TypeCode::STRING_TC:
            return 2 + arg->valueString.length;
        case TypeCode::QOS_PARAMS_TC:
            return 29;  // service(1) + period(8) + transmitSize(2) + replySize(2) + accessLatency(8) + transmitLatency(8)
        // Array types
        case TypeCode::UINT8_ARRAY_TC:
        case TypeCode::OCTET_ARRAY_TC:
        case TypeCode::BOOLEAN_ARRAY_TC:
            return 2 + arg->valueUInt8Array.length;
        case TypeCode::UINT16_ARRAY_TC:
            return 2 + arg->valueUInt16Array.length * 2;
        case TypeCode::UINT32_ARRAY_TC:
            return 2 + arg->valueUInt32Array.length * 4;
        case TypeCode::FLOAT32_ARRAY_TC:
            return 2 + arg->valueFloat32Array.length * 4;
        case TypeCode::FLOAT64_ARRAY_TC:
            return 2 + arg->valueFloat64Array.length * 8;
        case TypeCode::STRING_ARRAY_TC: {
            /* data=nullptr is the "no zero-copy" state after decoding.
             * Only the array length field (2B) is counted. */
            if (arg->valueStringArray.data == nullptr) return 2;
            UInt16 size = 2;
            for (UInt16 i = 0; i < arg->valueStringArray.length; i++) {
                size += 2 + arg->valueStringArray.data[i].length;
            }
            return size;
        }
        case TypeCode::TIME_REPRESENTATION_ARRAY_TC:
        case TypeCode::TIME_INSTANCE_ARRAY_TC:
            return 2 + arg->valueTimeRepresentationArray.length * 10;
        case TypeCode::TIME_DURATION_ARRAY_TC:
            return 2 + arg->valueTimeDurationArray.length * 8;
        default:
            return 0;
    }
}

/**
 * @brief Encoded size of a single Argument
 */
static UInt16 getArgumentSize(const Argument *arg) {
    UInt16 size = 2;  // Index
    size += 1;        // TypeCode
    size += 2 + arg->name.length;  // Name length field + Name data
    size += getValueSize(arg);
    return size;
}

namespace IEEE1451Dot0 {
namespace Util {

/*============================================================================
 * encodeArgument - encode a single Argument
 *============================================================================*/

UInt16 Codec::encodeArgument(const Args::Argument *arg, Args::Octet *buffer,
                              Args::UInt16 bufferLen, Args::UInt16 *written) {
    if (arg == nullptr || buffer == nullptr || written == nullptr) {
        return make_error_code(ErrorSource::LOCAL_0, ErrorEnum::INVALID_COMMID);
    }

    UInt16 requiredSize = getArgumentSize(arg);
    if (bufferLen < requiredSize) {
        *written = requiredSize;  // Return the required size
        return make_error_code(ErrorSource::LOCAL_0, ErrorEnum::MEMORY);
    }

    UInt16 pos = 0;

    // Index (2 bytes)
    ieee1451_write_be16(&buffer[pos], arg->index);
    pos += 2;

    // TypeCode (1 byte)
    buffer[pos++] = (Octet)arg->type;

    // Name (length + string)
    UInt16 nameLen = arg->name.length;
    ieee1451_write_be16(&buffer[pos], nameLen);
    pos += 2;
    if (nameLen > 0) {
        memcpy(&buffer[pos], arg->name.data, nameLen);
        pos += nameLen;
    }

    // Value (type-dependent)
    switch (arg->type) {
        case TypeCode::UINT8_TC:
            buffer[pos++] = arg->valueUInt8;
            break;
        case TypeCode::OCTET_TC:
            buffer[pos++] = arg->valueOctet;
            break;
        case TypeCode::BOOLEAN_TC:
            buffer[pos++] = arg->valueBoolean;
            break;
        case TypeCode::UINT16_TC:
            ieee1451_write_be16(&buffer[pos], arg->valueUInt16);
            pos += 2;
            break;
        case TypeCode::UINT32_TC:
            ieee1451_write_be32(&buffer[pos], arg->valueUInt32);
            pos += 4;
            break;
        case TypeCode::UINT48_TC:
            // UInt48 is the lower 48 bits of a UInt64, written as 6 bytes big-endian
            buffer[pos++] = (Octet)(arg->valueUInt48 >> 40);
            buffer[pos++] = (Octet)(arg->valueUInt48 >> 32);
            buffer[pos++] = (Octet)(arg->valueUInt48 >> 24);
            buffer[pos++] = (Octet)(arg->valueUInt48 >> 16);
            buffer[pos++] = (Octet)(arg->valueUInt48 >> 8);
            buffer[pos++] = (Octet)(arg->valueUInt48);
            break;
        case TypeCode::FLOAT32_TC:
            ieee1451_write_be_float32(&buffer[pos], arg->valueFloat32);
            pos += 4;
            break;
        case TypeCode::FLOAT64_TC:
            ieee1451_write_be_float64(&buffer[pos], arg->valueFloat64);
            pos += 8;
            break;
        case TypeCode::STRING_TC: {
            UInt16 strLen = arg->valueString.length;
            ieee1451_write_be16(&buffer[pos], strLen);
            pos += 2;
            if (strLen > 0) {
                memcpy(&buffer[pos], arg->valueString.data, strLen);
                pos += strLen;
            }
            break;
        }
        case TypeCode::TIME_DURATION_TC:
            ieee1451_write_be64(&buffer[pos], (uint64_t)arg->valueTimeDuration);
            pos += 8;
            break;
        case TypeCode::TIME_REPRESENTATION_TC:
        case TypeCode::TIME_INSTANCE_TC:
            // UInt48 secs + UInt32 nsecs
            buffer[pos++] = (Octet)(arg->valueTimeRepresentation.secs >> 40);
            buffer[pos++] = (Octet)(arg->valueTimeRepresentation.secs >> 32);
            buffer[pos++] = (Octet)(arg->valueTimeRepresentation.secs >> 24);
            buffer[pos++] = (Octet)(arg->valueTimeRepresentation.secs >> 16);
            buffer[pos++] = (Octet)(arg->valueTimeRepresentation.secs >> 8);
            buffer[pos++] = (Octet)(arg->valueTimeRepresentation.secs);
            ieee1451_write_be32(&buffer[pos], arg->valueTimeRepresentation.nsecs);
            pos += 4;
            break;
        case TypeCode::QOS_PARAMS_TC:
            // QoSParam: service(1) + period(8) + transmitSize(2) + replySize(2) + accessLatency(8) + transmitLatency(8) = 29 bytes
            buffer[pos++] = arg->valueQosParams.service;
            ieee1451_write_be64(&buffer[pos], (uint64_t)arg->valueQosParams.period);
            pos += 8;
            ieee1451_write_be16(&buffer[pos], arg->valueQosParams.transmitSize);
            pos += 2;
            ieee1451_write_be16(&buffer[pos], arg->valueQosParams.replySize);
            pos += 2;
            ieee1451_write_be64(&buffer[pos], (uint64_t)arg->valueQosParams.accessLatency);
            pos += 8;
            ieee1451_write_be64(&buffer[pos], (uint64_t)arg->valueQosParams.transmitLatency);
            pos += 8;
            break;

        // Array types
        case TypeCode::UINT8_ARRAY_TC:
        case TypeCode::OCTET_ARRAY_TC:
        case TypeCode::BOOLEAN_ARRAY_TC:
            ieee1451_write_be16(&buffer[pos], arg->valueUInt8Array.length);
            pos += 2;
            memcpy(&buffer[pos], arg->valueUInt8Array.data, arg->valueUInt8Array.length);
            pos += arg->valueUInt8Array.length;
            break;
        case TypeCode::UINT16_ARRAY_TC:
            ieee1451_write_be16(&buffer[pos], arg->valueUInt16Array.length);
            pos += 2;
            for (UInt16 i = 0; i < arg->valueUInt16Array.length; i++) {
                ieee1451_write_be16(&buffer[pos], arg->valueUInt16Array.data[i]);
                pos += 2;
            }
            break;
        case TypeCode::UINT32_ARRAY_TC:
            ieee1451_write_be16(&buffer[pos], arg->valueUInt32Array.length);
            pos += 2;
            for (UInt16 i = 0; i < arg->valueUInt32Array.length; i++) {
                ieee1451_write_be32(&buffer[pos], arg->valueUInt32Array.data[i]);
                pos += 4;
            }
            break;
        case TypeCode::FLOAT32_ARRAY_TC:
            ieee1451_write_be16(&buffer[pos], arg->valueFloat32Array.length);
            pos += 2;
            for (UInt16 i = 0; i < arg->valueFloat32Array.length; i++) {
                ieee1451_write_be_float32(&buffer[pos], arg->valueFloat32Array.data[i]);
                pos += 4;
            }
            break;
        case TypeCode::FLOAT64_ARRAY_TC:
            ieee1451_write_be16(&buffer[pos], arg->valueFloat64Array.length);
            pos += 2;
            for (UInt16 i = 0; i < arg->valueFloat64Array.length; i++) {
                ieee1451_write_be_float64(&buffer[pos], arg->valueFloat64Array.data[i]);
                pos += 8;
            }
            break;
        case TypeCode::STRING_ARRAY_TC:
            ieee1451_write_be16(&buffer[pos], arg->valueStringArray.length);
            pos += 2;
            /* data=nullptr is the "no zero-copy" state after decoding.
             * Each element is written as a zero-length string. */
            for (UInt16 i = 0; i < arg->valueStringArray.length; i++) {
                if (arg->valueStringArray.data == nullptr) {
                    ieee1451_write_be16(&buffer[pos], 0);
                    pos += 2;
                    continue;
                }
                UInt16 sLen = arg->valueStringArray.data[i].length;
                ieee1451_write_be16(&buffer[pos], sLen);
                pos += 2;
                if (sLen > 0 && arg->valueStringArray.data[i].data != nullptr) {
                    memcpy(&buffer[pos], arg->valueStringArray.data[i].data, sLen);
                    pos += sLen;
                }
            }
            break;
        case TypeCode::TIME_REPRESENTATION_ARRAY_TC:
        case TypeCode::TIME_INSTANCE_ARRAY_TC:
            ieee1451_write_be16(&buffer[pos], arg->valueTimeRepresentationArray.length);
            pos += 2;
            for (UInt16 i = 0; i < arg->valueTimeRepresentationArray.length; i++) {
                TimeRepresentation *t = &arg->valueTimeRepresentationArray.data[i];
                buffer[pos++] = (Octet)(t->secs >> 40);
                buffer[pos++] = (Octet)(t->secs >> 32);
                buffer[pos++] = (Octet)(t->secs >> 24);
                buffer[pos++] = (Octet)(t->secs >> 16);
                buffer[pos++] = (Octet)(t->secs >> 8);
                buffer[pos++] = (Octet)(t->secs);
                ieee1451_write_be32(&buffer[pos], t->nsecs);
                pos += 4;
            }
            break;
        case TypeCode::TIME_DURATION_ARRAY_TC:
            ieee1451_write_be16(&buffer[pos], arg->valueTimeDurationArray.length);
            pos += 2;
            for (UInt16 i = 0; i < arg->valueTimeDurationArray.length; i++) {
                ieee1451_write_be64(&buffer[pos], (uint64_t)arg->valueTimeDurationArray.data[i]);
                pos += 8;
            }
            break;
        default:
            return make_error_code(ErrorSource::LOCAL_0, ErrorEnum::ILLEGAL_MODE);
    }

    *written = pos;
    return ERROR_CODE_SUCCESS;
}

/*============================================================================
 * decodeArgument - decode a single Argument
 *============================================================================*/

UInt16 Codec::decodeArgument(Args::Octet *buffer, Args::UInt16 bufferLen,
                              Args::Argument *arg, Args::UInt16 *consumed) {
    if (buffer == nullptr || arg == nullptr || consumed == nullptr) {
        return make_error_code(ErrorSource::LOCAL_0, ErrorEnum::INVALID_COMMID);
    }

    if (bufferLen < 5) {  // Minimum: Index(2) + TypeCode(1) + NameLen(2)
        return make_error_code(ErrorSource::LOCAL_0, ErrorEnum::MEMORY);
    }

    UInt16 pos = 0;

    // Index
    arg->index = ieee1451_read_be16(&buffer[pos]);
    pos += 2;

    // TypeCode
    arg->type = (TypeCode)buffer[pos++];

    // Name
    UInt16 nameLen = ieee1451_read_be16(&buffer[pos]);
    pos += 2;
    if (pos + nameLen > bufferLen) {
        return make_error_code(ErrorSource::LOCAL_0, ErrorEnum::MEMORY);
    }
    arg->name.length = nameLen;
    arg->name.data   = (const char *)&buffer[pos];  // Zero-copy
    pos += nameLen;

    // Value
    switch (arg->type) {
        case TypeCode::UINT8_TC:
            if (pos + 1 > bufferLen) return make_error_code(ErrorSource::LOCAL_0, ErrorEnum::MEMORY);
            arg->valueUInt8 = buffer[pos++];
            break;
        case TypeCode::OCTET_TC:
            if (pos + 1 > bufferLen) return make_error_code(ErrorSource::LOCAL_0, ErrorEnum::MEMORY);
            arg->valueOctet = buffer[pos++];
            break;
        case TypeCode::BOOLEAN_TC:
            if (pos + 1 > bufferLen) return make_error_code(ErrorSource::LOCAL_0, ErrorEnum::MEMORY);
            arg->valueBoolean = buffer[pos++];
            break;
        case TypeCode::UINT16_TC:
            if (pos + 2 > bufferLen) return make_error_code(ErrorSource::LOCAL_0, ErrorEnum::MEMORY);
            arg->valueUInt16 = ieee1451_read_be16(&buffer[pos]);
            pos += 2;
            break;
        case TypeCode::UINT32_TC:
            if (pos + 4 > bufferLen) return make_error_code(ErrorSource::LOCAL_0, ErrorEnum::MEMORY);
            arg->valueUInt32 = ieee1451_read_be32(&buffer[pos]);
            pos += 4;
            break;
        case TypeCode::UINT48_TC:
            if (pos + 6 > bufferLen) return make_error_code(ErrorSource::LOCAL_0, ErrorEnum::MEMORY);
            arg->valueUInt48 = ((UInt48)buffer[pos]   << 40) |
                               ((UInt48)buffer[pos+1] << 32) |
                               ((UInt48)buffer[pos+2] << 24) |
                               ((UInt48)buffer[pos+3] << 16) |
                               ((UInt48)buffer[pos+4] << 8)  |
                               ((UInt48)buffer[pos+5]);
            pos += 6;
            break;
        case TypeCode::FLOAT32_TC:
            if (pos + 4 > bufferLen) return make_error_code(ErrorSource::LOCAL_0, ErrorEnum::MEMORY);
            arg->valueFloat32 = ieee1451_read_be_float32(&buffer[pos]);
            pos += 4;
            break;
        case TypeCode::FLOAT64_TC:
            if (pos + 8 > bufferLen) return make_error_code(ErrorSource::LOCAL_0, ErrorEnum::MEMORY);
            arg->valueFloat64 = ieee1451_read_be_float64(&buffer[pos]);
            pos += 8;
            break;
        case TypeCode::STRING_TC: {
            if (pos + 2 > bufferLen) return make_error_code(ErrorSource::LOCAL_0, ErrorEnum::MEMORY);
            UInt16 strLen = ieee1451_read_be16(&buffer[pos]);
            pos += 2;
            if (pos + strLen > bufferLen) return make_error_code(ErrorSource::LOCAL_0, ErrorEnum::MEMORY);
            arg->valueString.length = strLen;
            arg->valueString.data   = (const char *)&buffer[pos];  // Zero-copy
            pos += strLen;
            break;
        }
        case TypeCode::TIME_DURATION_TC:
            if (pos + 8 > bufferLen) return make_error_code(ErrorSource::LOCAL_0, ErrorEnum::MEMORY);
            arg->valueTimeDuration = (TimeDuration)ieee1451_read_be64(&buffer[pos]);
            pos += 8;
            break;
        case TypeCode::TIME_REPRESENTATION_TC:
        case TypeCode::TIME_INSTANCE_TC:
            if (pos + 10 > bufferLen) return make_error_code(ErrorSource::LOCAL_0, ErrorEnum::MEMORY);
            arg->valueTimeRepresentation.secs =
                ((UInt48)buffer[pos]   << 40) |
                ((UInt48)buffer[pos+1] << 32) |
                ((UInt48)buffer[pos+2] << 24) |
                ((UInt48)buffer[pos+3] << 16) |
                ((UInt48)buffer[pos+4] << 8)  |
                ((UInt48)buffer[pos+5]);
            pos += 6;
            arg->valueTimeRepresentation.nsecs = ieee1451_read_be32(&buffer[pos]);
            pos += 4;
            break;
        case TypeCode::QOS_PARAMS_TC:
            if (pos + 29 > bufferLen) return make_error_code(ErrorSource::LOCAL_0, ErrorEnum::MEMORY);
            arg->valueQosParams.service = buffer[pos++];
            arg->valueQosParams.period = (TimeDuration)ieee1451_read_be64(&buffer[pos]);
            pos += 8;
            arg->valueQosParams.transmitSize = ieee1451_read_be16(&buffer[pos]);
            pos += 2;
            arg->valueQosParams.replySize = ieee1451_read_be16(&buffer[pos]);
            pos += 2;
            arg->valueQosParams.accessLatency = (TimeDuration)ieee1451_read_be64(&buffer[pos]);
            pos += 8;
            arg->valueQosParams.transmitLatency = (TimeDuration)ieee1451_read_be64(&buffer[pos]);
            pos += 8;
            break;

        // Array types: the caller must provide the data buffer
        case TypeCode::UINT8_ARRAY_TC:
        case TypeCode::OCTET_ARRAY_TC:
        case TypeCode::BOOLEAN_ARRAY_TC:
            if (pos + 2 > bufferLen) return make_error_code(ErrorSource::LOCAL_0, ErrorEnum::MEMORY);
            arg->valueUInt8Array.length = ieee1451_read_be16(&buffer[pos]);
            pos += 2;
            if (pos + arg->valueUInt8Array.length > bufferLen) {
                return make_error_code(ErrorSource::LOCAL_0, ErrorEnum::MEMORY);
            }
            arg->valueUInt8Array.data = (UInt8 *)&buffer[pos];  // Zero-copy
            pos += arg->valueUInt8Array.length;
            break;
        case TypeCode::UINT16_ARRAY_TC:
            if (pos + 2 > bufferLen) return make_error_code(ErrorSource::LOCAL_0, ErrorEnum::MEMORY);
            arg->valueUInt16Array.length = ieee1451_read_be16(&buffer[pos]);
            pos += 2;
            if (pos + arg->valueUInt16Array.length * 2 > bufferLen) {
                return make_error_code(ErrorSource::LOCAL_0, ErrorEnum::MEMORY);
            }
            /* Zero-copy: data points into buffer. Big-endian to host conversion is done in place.
             * The caller must use this pointer only while buffer is alive. */
            arg->valueUInt16Array.data = (UInt16 *)&buffer[pos];
            for (UInt16 i = 0; i < arg->valueUInt16Array.length; i++) {
                arg->valueUInt16Array.data[i] = ieee1451_read_be16(&buffer[pos + i * 2]);
            }
            pos += arg->valueUInt16Array.length * 2;
            break;
        case TypeCode::UINT32_ARRAY_TC:
            if (pos + 2 > bufferLen) return make_error_code(ErrorSource::LOCAL_0, ErrorEnum::MEMORY);
            arg->valueUInt32Array.length = ieee1451_read_be16(&buffer[pos]);
            pos += 2;
            if (pos + arg->valueUInt32Array.length * 4 > bufferLen) {
                return make_error_code(ErrorSource::LOCAL_0, ErrorEnum::MEMORY);
            }
            arg->valueUInt32Array.data = (UInt32 *)&buffer[pos];
            for (UInt16 i = 0; i < arg->valueUInt32Array.length; i++) {
                arg->valueUInt32Array.data[i] = ieee1451_read_be32(&buffer[pos + i * 4]);
            }
            pos += arg->valueUInt32Array.length * 4;
            break;
        case TypeCode::FLOAT32_ARRAY_TC:
            if (pos + 2 > bufferLen) return make_error_code(ErrorSource::LOCAL_0, ErrorEnum::MEMORY);
            arg->valueFloat32Array.length = ieee1451_read_be16(&buffer[pos]);
            pos += 2;
            if (pos + arg->valueFloat32Array.length * 4 > bufferLen) {
                return make_error_code(ErrorSource::LOCAL_0, ErrorEnum::MEMORY);
            }
            arg->valueFloat32Array.data = (Float32 *)&buffer[pos];
            for (UInt16 i = 0; i < arg->valueFloat32Array.length; i++) {
                arg->valueFloat32Array.data[i] = ieee1451_read_be_float32(&buffer[pos + i * 4]);
            }
            pos += arg->valueFloat32Array.length * 4;
            break;
        case TypeCode::FLOAT64_ARRAY_TC:
            if (pos + 2 > bufferLen) return make_error_code(ErrorSource::LOCAL_0, ErrorEnum::MEMORY);
            arg->valueFloat64Array.length = ieee1451_read_be16(&buffer[pos]);
            pos += 2;
            if (pos + arg->valueFloat64Array.length * 8 > bufferLen) {
                return make_error_code(ErrorSource::LOCAL_0, ErrorEnum::MEMORY);
            }
            arg->valueFloat64Array.data = (Float64 *)&buffer[pos];
            for (UInt16 i = 0; i < arg->valueFloat64Array.length; i++) {
                arg->valueFloat64Array.data[i] = ieee1451_read_be_float64(&buffer[pos + i * 8]);
            }
            pos += arg->valueFloat64Array.length * 8;
            break;
        case TypeCode::STRING_ARRAY_TC: {
            if (pos + 2 > bufferLen) return make_error_code(ErrorSource::LOCAL_0, ErrorEnum::MEMORY);
            arg->valueStringArray.length = ieee1451_read_be16(&buffer[pos]);
            pos += 2;
            // STRING_ARRAY cannot be zero-copy (the _String array is not contiguous in the buffer).
            // Skip each string length and set only length.
            arg->valueStringArray.data = nullptr;
            for (UInt16 i = 0; i < arg->valueStringArray.length; i++) {
                if (pos + 2 > bufferLen) return make_error_code(ErrorSource::LOCAL_0, ErrorEnum::MEMORY);
                UInt16 sLen = ieee1451_read_be16(&buffer[pos]);
                pos += 2;
                if (pos + sLen > bufferLen) return make_error_code(ErrorSource::LOCAL_0, ErrorEnum::MEMORY);
                pos += sLen;
            }
            break;
        }
        case TypeCode::TIME_REPRESENTATION_ARRAY_TC:
        case TypeCode::TIME_INSTANCE_ARRAY_TC:
            if (pos + 2 > bufferLen) return make_error_code(ErrorSource::LOCAL_0, ErrorEnum::MEMORY);
            arg->valueTimeRepresentationArray.length = ieee1451_read_be16(&buffer[pos]);
            pos += 2;
            if (pos + arg->valueTimeRepresentationArray.length * 10 > bufferLen) {
                return make_error_code(ErrorSource::LOCAL_0, ErrorEnum::MEMORY);
            }
            // Wire size (10 bytes/element) and sizeof(TimeRepresentation) (UInt48 = uint64_t, 12+ bytes)
            // differ, so zero-copy is impossible. The caller must allocate beforehand.
            arg->valueTimeRepresentationArray.data = nullptr;
            pos += arg->valueTimeRepresentationArray.length * 10;
            break;
        case TypeCode::TIME_DURATION_ARRAY_TC:
            if (pos + 2 > bufferLen) return make_error_code(ErrorSource::LOCAL_0, ErrorEnum::MEMORY);
            arg->valueTimeDurationArray.length = ieee1451_read_be16(&buffer[pos]);
            pos += 2;
            if (pos + arg->valueTimeDurationArray.length * 8 > bufferLen) {
                return make_error_code(ErrorSource::LOCAL_0, ErrorEnum::MEMORY);
            }
            arg->valueTimeDurationArray.data = (TimeDuration *)&buffer[pos];
            for (UInt16 i = 0; i < arg->valueTimeDurationArray.length; i++) {
                arg->valueTimeDurationArray.data[i] = (TimeDuration)ieee1451_read_be64(&buffer[pos + i * 8]);
            }
            pos += arg->valueTimeDurationArray.length * 8;
            break;
        default:
            return make_error_code(ErrorSource::LOCAL_0, ErrorEnum::ILLEGAL_MODE);
    }

    *consumed = pos;
    return ERROR_CODE_SUCCESS;
}

/*============================================================================
 * argumentArray2OctetArray
 *============================================================================*/

Args::UInt16 Codec::argumentArray2OctetArray(const Args::ArgumentArray *inArgs,
                                              Args::OctetArray *payload) {
    if (inArgs == nullptr || payload == nullptr || payload->data == nullptr) {
        return make_error_code(ErrorSource::LOCAL_0, ErrorEnum::INVALID_COMMID);
    }

    UInt16 pos = 0;

    /* Check room for the element count field (2 bytes) */
    if (payload->length < 2) {
        return make_error_code(ErrorSource::LOCAL_0, ErrorEnum::MEMORY);
    }
    ieee1451_write_be16(&payload->data[pos], inArgs->length);
    pos += 2;

    // Encode each Argument
    for (UInt16 i = 0; i < inArgs->length; i++) {
        /* pos > payload->length guards against UInt16 underflow */
        if (pos >= payload->length) {
            return make_error_code(ErrorSource::LOCAL_0, ErrorEnum::MEMORY);
        }
        UInt16 written;
        UInt16 result = encodeArgument(&inArgs->data[i], &payload->data[pos],
                                       static_cast<UInt16>(payload->length - pos), &written);
        if (result != ERROR_CODE_SUCCESS) {
            return result;
        }
        pos += written;
    }

    payload->length = pos;
    return ERROR_CODE_SUCCESS;
}

/*============================================================================
 * octetArray2ArgumentArray
 *============================================================================*/

Args::UInt16 Codec::octetArray2ArgumentArray(Args::OctetArray *payload,
                                              Args::ArgumentArray *outArgs) {
    if (payload == nullptr || outArgs == nullptr) {
        return make_error_code(ErrorSource::LOCAL_0, ErrorEnum::INVALID_COMMID);
    }

    if (payload->length < 2) {
        return make_error_code(ErrorSource::LOCAL_0, ErrorEnum::MEMORY);
    }

    UInt16 pos = 0;

    // Read the element count
    UInt16 count = ieee1451_read_be16(&payload->data[pos]);
    pos += 2;

    if (outArgs->data == nullptr || outArgs->capacity < count) {
        return make_error_code(ErrorSource::LOCAL_0, ErrorEnum::MEMORY);
    }

    // Decode each Argument
    for (UInt16 i = 0; i < count; i++) {
        /* pos > payload->length guards against UInt16 underflow */
        if (pos > payload->length) {
            return make_error_code(ErrorSource::LOCAL_0, ErrorEnum::MEMORY);
        }
        UInt16 consumed;
        UInt16 result = decodeArgument(&payload->data[pos],
                                       static_cast<UInt16>(payload->length - pos),
                                       &outArgs->data[i], &consumed);
        if (result != ERROR_CODE_SUCCESS) {
            return result;
        }
        pos += consumed;
    }

    outArgs->length = count;
    return ERROR_CODE_SUCCESS;
}

/*============================================================================
 * encodeXdcrMsgHeader / decodeXdcrMsgHeader
 *============================================================================*/

Args::UInt16 Codec::encodeXdcrMsgHeader(Args::UInt8 cmdClassId, Args::UInt8 cmdFunctionId,
                                         Args::UInt8 xdcrMsgType,
                                         const Args::ArgumentArray *inArgs,
                                         Args::OctetArray *payload) {
    if (payload == nullptr || payload->data == nullptr) {
        return make_error_code(ErrorSource::LOCAL_0, ErrorEnum::INVALID_COMMID);
    }

    UInt16 pos = 0;

    // Write the header (argsLength is filled in after the ArgumentArray)
    payload->data[pos++] = cmdClassId;
    payload->data[pos++] = cmdFunctionId;
    payload->data[pos++] = xdcrMsgType;
    UInt16 argsLengthPos = pos;
    ieee1451_write_be16(&payload->data[pos], 0);  // Placeholder
    pos += 2;

    // Write the ArgumentArray
    UInt16 argsSize = 0;
    if (inArgs != nullptr && inArgs->length > 0) {
        OctetArray argsPayload = {
            .length = (UInt16)(payload->length - pos),
            .data   = &payload->data[pos]
        };
        UInt16 result = argumentArray2OctetArray(inArgs, &argsPayload);
        if (result != ERROR_CODE_SUCCESS) {
            return result;
        }
        argsSize = argsPayload.length;
        pos += argsSize;
    }

    // Fill in the actual argsLength
    ieee1451_write_be16(&payload->data[argsLengthPos], argsSize);

    payload->length = pos;
    return ERROR_CODE_SUCCESS;
}

Args::UInt16 Codec::decodeXdcrMsgHeader(Args::OctetArray *payload,
                                         Args::UInt8 *cmdClassId, Args::UInt8 *cmdFunctionId,
                                         Args::UInt8 *xdcrMsgType,
                                         Args::ArgumentArray *outArgs) {
    if (payload == nullptr || cmdClassId == nullptr || cmdFunctionId == nullptr
        || xdcrMsgType == nullptr) {
        return make_error_code(ErrorSource::LOCAL_0, ErrorEnum::INVALID_COMMID);
    }

    if (payload->length < 5) {
        return make_error_code(ErrorSource::LOCAL_0, ErrorEnum::MEMORY);
    }

    UInt16 pos = 0;

    // Read the header
    *cmdClassId    = payload->data[pos++];
    *cmdFunctionId = payload->data[pos++];
    *xdcrMsgType   = payload->data[pos++];
    UInt16 argsLen = ieee1451_read_be16(&payload->data[pos]);
    pos += 2;

    // Read the ArgumentArray
    if (outArgs != nullptr && argsLen > 0) {
        if (pos + argsLen > payload->length) {
            return make_error_code(ErrorSource::LOCAL_0, ErrorEnum::MEMORY);
        }
        OctetArray argsPayload = {
            .length = argsLen,
            .data   = (Octet *)&payload->data[pos]
        };
        UInt16 result = octetArray2ArgumentArray(&argsPayload, outArgs);
        if (result != ERROR_CODE_SUCCESS) {
            return result;
        }
    }

    return ERROR_CODE_SUCCESS;
}

} // namespace Util
} // namespace IEEE1451Dot0