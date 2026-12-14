/**
 * @file transducer_services/cmd_class.h
 * @brief IEEE 1451.0-2024 command class and command function IDs
 *
 * @see IEEE 1451.0-2024 Section 11.2
 */
#ifndef IEEE1451_CMD_CLASS_H
#define IEEE1451_CMD_CLASS_H

#include <args/basic_types.h>

namespace IEEE1451Dot0 {

/**
 * @brief Command class ID
 *
 * Stored in the cmdClassId field of the message header.
 * Each class matches an operating state of the TIM or TransducerChannel.
 *
 * @see IEEE 1451.0-2024 Table 69 — Standard Command Classes
 */
enum class CmdClass : Args::UInt8 {
    COMMON_CMD      = 1, ///< Commands common to the TIM and TransducerChannels (Table 70)
    XDCR_IDLE       = 2, ///< TransducerChannel idle state (Table 80)
    XDCR_OPERATE    = 3, ///< TransducerChannel operating state
    XDCR_EITHER     = 4, ///< TransducerChannel either idle or operating
    TIM_SLEEP       = 5, ///< TIM sleep state
    TIM_ACTIVE      = 6, ///< TIM active state
    ANY_STATE       = 7, ///< Any state (including TIM to NCAP notifications)
};

/**
 * @brief Command function IDs of the CommonCmd class (classId=1)
 *
 * Commands common to the TIM and TransducerChannels.
 * fn=1-12 assume TIM state Active and TransducerChannel state Any.
 * fn=13-14 are discovery broadcasts.
 *
 * Commands that require a reply block until the reply arrives.
 *
 * @see IEEE 1451.0-2024 Table 70 — Common Commands
 * @see IEEE 1451.0-2024 Table 71 - Standard Commands and Replies (arguments)
 */
enum class CommonCmdFn : Args::UInt8 {
    QUERY_TEDS                        = 1,  ///< Query TEDS attributes. Reply: tEDSAttrib, tEDSStatus, tEDSSize, tEDSCkSum, maxTEDSSize
    READ_TEDS_SEGMENT                 = 2,  ///< Read a TEDS segment. Reply: tEDSOffset, rawTEDSBlock
    WRITE_TEDS_SEGMENT                = 3,  ///< Write a TEDS segment. No reply
    UPDATE_TEDS                       = 4,  ///< Update TEDS (commit after write). Reply: tEDSAttrib, tEDSStatus, tEDSSize, tEDSCkSum, maxTEDSSize
    RUN_SELF_TEST                     = 5,  ///< Run self-test (TransducerChannel must be Idle). No reply
    WRITE_SERVICE_REQUEST_MASK        = 6,  ///< Write the service request mask. No reply
    READ_SERVICE_REQUEST_MASK         = 7,  ///< Read the service request mask. Reply: sRMask
    READ_STATUS_EVENT_REGISTER        = 8,  ///< Read the status event register. Reply: sERegister
    READ_STATUS_CONDITION_REGISTER    = 9,  ///< Read the status condition register. Reply: sCRegister
    CLEAR_STATUS_EVENT_REGISTER       = 10, ///< Clear the status event register. No reply
    WRITE_STATUS_EVENT_PROTOCOL_STATE = 11, ///< Write the status event protocol state (TransducerChannel must be Idle). No reply
    READ_STATUS_EVENT_PROTOCOL_STATE  = 12, ///< Read the status event protocol state. Reply: sEProtocol
    TIM_DISCOVERY                     = 13, ///< TIM discovery (broadcast). Reply: timName
    TRANSDUCER_DISCOVERY              = 14, ///< TransducerChannel discovery. Reply: numOfTransducerChannels, transducerChannelIds, transducerChannelNames
};

/**
 * @brief Command function IDs of the XdcrIdle class (classId=2)
 *
 * Commands accepted only while the TransducerChannel is idle.
 * Mostly configuration such as sampling mode and buffering.
 *
 * @see IEEE 1451.0-2024 Table 80 — Transducer idle state commands
 * @see IEEE 1451.0-2024 Table 81 - Transducer idle commands and replies (arguments)
 */
enum class XdcrIdleFn : Args::UInt8 {
    SET_DATA_REPETITION_COUNT           = 1,  ///< Set data repetition count
    SET_PRE_TRIGGER_COUNT               = 2,  ///< Set pre-trigger count
    ADDRESS_GROUP_DEFINITION            = 3,  ///< Address group definition. Reply: groupId
    SAMPLING_MODE                       = 4,  ///< Set sampling mode
    DATA_TRANSMISSION_MODE              = 5,  ///< Set data transmission mode
    BUFFERED_STATE                      = 6,  ///< Set buffered state
    END_OF_DATA_SET_OPERATION           = 7,  ///< Set end-of-data-set operation
    ACTUATOR_HALT_MODE                  = 8,  ///< Set actuator halt mode
    EDGE_TO_REPORT                      = 9,  ///< Set edge to report
    CALIBRATE_TRANSDUCER_CHANNEL        = 10, ///< Calibrate TransducerChannel
    ZERO_TRANSDUCER_CHANNEL             = 11, ///< Zero TransducerChannel
    WRITE_CORRECTIONS_STATE             = 12, ///< Write corrections state
    READ_CORRECTIONS_STATE              = 13, ///< Read corrections state
    WRITE_INITIATE_TRIGGER_STATE        = 14, ///< Write initiate trigger state
    WRITE_INITIATE_TRIGGER_CONFIG       = 15, ///< Write initiate trigger configuration
};

/**
 * @brief Command function IDs of the XdcrOperate class (classId=3)
 *
 * Commands accepted only while the TransducerChannel is operating.
 * Mostly reading sensor data and triggering.
 *
 * @see IEEE 1451.0-2024 Table 87 — Transducer operating state commands
 * @see IEEE 1451.0-2024 Table 88 - Transducer operating state commands and replies (arguments)
 */
enum class XdcrOperateFn : Args::UInt8 {
    READ_DATA_SET_SEGMENT               = 1,  ///< Read a data set segment. Reply: sensor data
    WRITE_DATA_SET_SEGMENT              = 2,  ///< Write a data set segment (for actuators)
    TRIGGER                             = 3,  ///< Trigger
    ABORT_TRIGGER                       = 4,  ///< Abort trigger
};

/**
 * @brief Command function IDs of the XdcrEither class (classId=4)
 *
 * Commands accepted while the TransducerChannel is either idle or operating.
 * Mostly state transitions and reading settings.
 *
 * @see IEEE 1451.0-2024 Table 91 — TransducerChannel idle or operational state commands
 * @see IEEE 1451.0-2024 Table 92 - Transducer either idle or operating commands and replies (arguments)
 */
enum class XdcrEitherFn : Args::UInt8 {
    TRANSDUCER_CHANNEL_OPERATE          = 1,  ///< Move the TransducerChannel to the operating state
    TRANSDUCER_CHANNEL_IDLE             = 2,  ///< Move the TransducerChannel to the idle state
    WRITE_TRIGGER_STATE                 = 3,  ///< Write trigger state
    READ_TRIGGER_STATE                  = 4,  ///< Read trigger state
    READ_DATA_REPETITION_COUNT          = 5,  ///< Read data repetition count
    READ_PRE_TRIGGER_COUNT              = 6,  ///< Read pre-trigger count
    READ_ADDRESS_GROUP_ASSIGNMENT       = 7,  ///< Read address group assignment
    READ_SAMPLING_MODE                  = 8,  ///< Read sampling mode
    READ_DATA_TRANSMISSION_MODE         = 9,  ///< Read data transmission mode
    READ_BUFFERED_STATE                 = 10, ///< Read buffered state
    READ_END_OF_DATA_SET_OPERATION      = 11, ///< Read end-of-data-set operation
    READ_ACTUATOR_HALT_MODE             = 12, ///< Read actuator halt mode
    READ_EDGE_TO_REPORT                 = 13, ///< Read edge to report
    READ_INITIATE_TRIGGER_STATE         = 14, ///< Read initiate trigger state
    READ_INITIATE_TRIGGER_CONFIG        = 15, ///< Read initiate trigger configuration
    DEVICE_CLEAR                        = 16, ///< Device clear (reset all settings to defaults)
};

/**
 * @brief Command function IDs of the TIMsleep class (classId=5)
 *
 * Commands accepted only while the TIM is sleeping.
 *
 * @see IEEE 1451.0-2024 Table 93 — Sleep state commands
 * @see IEEE 1451.0-2024 Table 94 - Sleep state commands and replies (arguments)
 */
enum class TIMsleepFn : Args::UInt8 {
    WAKE_UP                             = 1,  ///< Return the TIM to the active state
};

/**
 * @brief Command function IDs of the TIMActive class (classId=6)
 *
 * Commands accepted only while the TIM is active.
 * Mostly control of the whole TIM and version queries.
 *
 * @see IEEE 1451.0-2024 Table 95 — TIM active state commands
 * @see IEEE 1451.0-2024 Table 96 - TIM active state commands and replies (arguments)
 */
enum class TIMActiveFn : Args::UInt8 {
    READ_TIM_VERSION                    = 1,  ///< Read TIM firmware version
    TIM_SLEEP                           = 2,  ///< Put the TIM to sleep
    STORE_OPERATIONAL_SETUP             = 3,  ///< Store the operational setup in non-volatile memory
    RECALL_OPERATIONAL_SETUP            = 4,  ///< Recall the operational setup from non-volatile memory
    READ_IEEE1451_VERSION               = 5,  ///< Read the IEEE 1451.0 implementation version
    EVENT_NOTIFICATION                  = 6,  ///< Transducer event notification
    SET_TRANSDUCER_EVENT_THRESHOLD      = 7,  ///< Set transducer event threshold
};

/**
 * @brief Command function IDs of the AnyState class (classId=7)
 *
 * Commands accepted in any TIM state.
 * fn=1 is NCAP to TIM; fn=2-6 are asynchronous TIM to NCAP notifications (TIM_ANNOUNCEMENT/TIM_NOTIFICATION).
 *
 * @see IEEE 1451.0-2024 Table 98 — TIM any state commands
 * @see IEEE 1451.0-2024 Table 99 - TIM any state commands and replies (arguments)
 */
enum class AnyStateFn : Args::UInt8 {
    RESET                               = 1,  ///< TIM reset (NCAP to TIM)
    TIM_ANNOUNCEMENT                    = 2,  ///< TIM presence announcement (TIM to NCAP, xdcrMsgType=TIM_ANNOUNCEMENT)
    TIM_HEARTBEAT                       = 3,  ///< TIM periodic notification (TIM to NCAP, xdcrMsgType=TIM_NOTIFICATION)
    TIM_DEPARTURE                       = 4,  ///< TIM departure (TIM to NCAP, xdcrMsgType=TIM_NOTIFICATION)
    TRANSDUCER_ANNOUNCEMENT             = 5,  ///< TransducerChannel added (TIM to NCAP, xdcrMsgType=TIM_NOTIFICATION)
    TRANSDUCER_DEPARTURE                = 6,  ///< TransducerChannel removed (TIM to NCAP, xdcrMsgType=TIM_NOTIFICATION)
};

} // namespace IEEE1451Dot0

#endif /* IEEE1451_CMD_CLASS_H */