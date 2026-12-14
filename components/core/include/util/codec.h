/**
 * @file util/codec.h
 * @brief IEEE 1451.0 Codec - conversion between ArgumentArray and OctetArray
 *
 * Serializes/deserializes an ArgumentArray to/from a byte string (OctetArray),
 * used to transfer an ArgumentArray over the network or to storage.
 *
 * @see IEEE 1451.0-2024 Section 12.3.2 IEEE1451Dot0::Util::Codec
 */
#ifndef IEEE1451_CODEC_H
#define IEEE1451_CODEC_H

#include <args/argument.h>
#include <args/basic_types.h>

namespace IEEE1451Dot0 {
namespace Util {

/**
 * @brief ArgumentArray <-> OctetArray converter
 *
 * @see IEEE 1451.0-2024 Section 12.3.2
 */
class Codec {
public:
    /**
     * @brief Encode (serialize) an ArgumentArray into an OctetArray
     *
     * Encoding:
     *   - Each Argument is [Index(2byte)] [TypeCode(1byte)] [Name(length+string)] [Value(type dependent)]
     *   - Multi-byte values are big-endian
     *
     * @see IEEE 1451.0-2024 Section 12.3.2.4
     */
    Args::UInt16 argumentArray2OctetArray(const Args::ArgumentArray *inArgs,
                                          Args::OctetArray *payload);

    /**
     * @brief Decode (deserialize) an OctetArray into an ArgumentArray
     *
     * @see IEEE 1451.0-2024 Section 12.3.2.5
     */
    Args::UInt16 octetArray2ArgumentArray(Args::OctetArray *payload,
                                          Args::ArgumentArray *outArgs);

    /**
     * @brief Encode a transducer message header
     *
     * The message format follows IEEE 1451.0-2024 Section 11.1.
     *
     * @see IEEE 1451.0-2024 Section 12.3.2.2
     */
    Args::UInt16 encodeXdcrMsgHeader(Args::UInt8 cmdClassId, Args::UInt8 cmdFunctionId,
                                     Args::UInt8 xdcrMsgType,
                                     const Args::ArgumentArray *inArgs,
                                     Args::OctetArray *payload);

    /**
     * @brief Decode a transducer message header
     *
     * @see IEEE 1451.0-2024 Section 12.3.2.3
     */
    Args::UInt16 decodeXdcrMsgHeader(Args::OctetArray *payload,
                                     Args::UInt8 *cmdClassId, Args::UInt8 *cmdFunctionId,
                                     Args::UInt8 *xdcrMsgType,
                                     Args::ArgumentArray *outArgs);

private:
    /** @brief Helper that encodes a single Argument */
    Args::UInt16 encodeArgument(const Args::Argument *arg,
                                Args::Octet *buffer, Args::UInt16 bufferLen,
                                Args::UInt16 *written);

    /** @brief Helper that decodes a single Argument */
    Args::UInt16 decodeArgument(Args::Octet *buffer, Args::UInt16 bufferLen,
                                Args::Argument *arg, Args::UInt16 *consumed);
};

} // namespace Util
} // namespace IEEE1451Dot0

#endif /* IEEE1451_CODEC_H */