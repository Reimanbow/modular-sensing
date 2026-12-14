/**
 * @file transducer_services/messages.h
 * @brief IEEE 1451.0-2024 Transducer Services message types
 *
 * Defines the message structure of Clause 11.
 * Conversion to bytes is done by Util::Codec; command-dependent
 * fields are handled as an ArgumentArray.
 *
 * @see IEEE 1451.0-2024 Section 11.1
 */
#ifndef IEEE1451_MESSAGES_H
#define IEEE1451_MESSAGES_H

#include <args/basic_types.h>
#include <args/uuid.h>

namespace IEEE1451Dot0 {

/**
 * @brief Transducer message type
 *
 * Stored in the xdcrMsgType field of the message header.
 * COMMAND/REPLY are client-server request and response;
 * TIM_ANNOUNCEMENT/TIM_NOTIFICATION are asynchronous notifications from the TIM.
 *
 * @see IEEE 1451.0-2024 Table 64
 */
enum class XdcrMsgType : Args::UInt8 {
    COMMAND             = 1,    ///< NCAP to TIM command request
    REPLY               = 2,    ///< TIM to NCAP command reply
    TIM_ANNOUNCEMENT    = 3,    ///< TIM to NCAP presence announcement (AnyState fn=2)
    TIM_NOTIFICATION    = 4,    ///< TIM to NCAP asynchronous notification (AnyState fn=3-6)
    // 5-127: Reserved
    // 128-255: Open to Manufacturer
};

/**
 * @brief Layout of the message body (for reference)
 *
 * The caller packs every body field into an ArgumentArray and passes it
 * to Util::Codec::encodeXdcrMsgHeader(). On decode,
 * Util::Codec::decodeXdcrMsgHeader() expands it into an ArgumentArray
 * from which each command handler reads its fields.
 *
 * Order of the leading ArgumentArray elements:
 *   [0] timId               (OctetArray 16byte) UUID of the sending TIM
 *   [1] transducerChannelId (UInt16)            target channel ID (0 = whole TIM)
 *   [2] errorCode           (UInt16)            REPLY only; omitted otherwise
 *   [3+] command-specific data
 *
 * @see IEEE 1451.0-2024 Section 11.1.2, Table 65
 */
struct MessageBody {
    Args::UUID      timId;                  ///< UUID of the sending TIM
    Args::UInt16    transducerChannelId;    ///< Target TransducerChannel ID (0 = whole TIM)
    // REPLY only: errorCode (UInt16) comes here
    // Then: command-specific data (remaining ArgumentArray elements)
};

/**
 * @brief Message header
 *
 * Fixed header occupying the first 5 bytes.
 * length is the number of body octets, excluding the header.
 * Converted to/from an OctetArray with
 * Util::Codec::encodeXdcrMsgHeader() / decodeXdcrMsgHeader().
 *
 * @see IEEE 1451.0-2024 Section 11.1.1, Table 64
 */
struct MessageHeader {
    Args::UInt8     cmdClassId;     ///< Command class ID (Table 66)
    Args::UInt8     cmdFunctionId;  ///< Command number within the class (Table 67 onward)
    XdcrMsgType     xdcrMsgType;    ///< Message type (Table 64)
    Args::UInt16    length;         ///< Number of body bytes (excluding the header)
};

} // namespace IEEE1451Dot0

#endif /* IEEE1451_MESSAGES_H */