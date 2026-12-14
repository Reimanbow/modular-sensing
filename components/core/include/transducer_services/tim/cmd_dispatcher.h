/**
 * @file transducer_services/tim/cmd_dispatcher.h
 * @brief TIM command dispatcher (IEEE 1451.0-2024 Ch.11)
 *
 * Calls the handler matching cmdClassId + cmdFunctionId.
 * notifyMsg() calls dispatch() after decoding.
 */
#ifndef IEEE1451_CMD_DISPATCHER_H
#define IEEE1451_CMD_DISPATCHER_H

#include <args/basic_types.h>
#include <args/argument.h>
#include <transducer_services/tim/teds_store.h>
#include <transducer_services/tim/status_register.h>
#include <transducer_services/states.h>
#include <ieee1451_config.h>

namespace IEEE1451Dot0 {

/**
 * @brief Context of TIM internal resources used by the command handlers
 *
 * Pointers to the resources held by TimServices. Received by the
 * CmdDispatcher constructor and passed to every handler.
 */
struct HandlerContext {
    /* TEDS operations (fn=1-4) */
    TedsStore      *tedsStore;

    /* StatusRegister (fn=6-12) */
    StatusRegister *timStatus;                  ///< TIM-level StatusRegister
    StatusRegister *channelStatus;              ///< Per-channel array [0]=ch1, ...

    /* SEProtocol flag (fn=11,12) */
    bool           *sEProtocol;                 ///< Status event protocol enable flag (per TIM)

    /* TIM discovery (fn=13) */
    Args::_String   timName;                    ///< TIM name (Meta TEDS or configured value)

    /* TransducerChannel discovery (fn=14) */
    Args::UInt8     numChannels;                ///< Number of connected channels
    Args::UInt8    *channelIds;                 ///< Array of channel IDs (length = numChannels)
    Args::_String  *channelNames;               ///< Array of channel names (length = numChannels)

    /* Self-test (fn=5) */
    /** @brief Hardware-dependent self-test callback. nullptr means unsupported.
     *  @param testId  test2Run value of Table 79 (0=ConfidenceTest, 1=TestAll, 2-255=manufacturer defined)
     *  @return Error code */
    Args::UInt16  (*runSelfTest)(Args::UInt8 testId);

    /* TransducerChannel operating state (changed by XdcrOperate / XdcrEither) */
    tc_state_t    *channelStates;                ///< Array of TC operating states [0]=ch1, ... (length = numChannels)

    /* Sensor data read (XdcrOperate fn=1) */
    /** @brief Hardware-dependent sensor data read callback.
     *  @param channelId  Logical channel ID (1-based)
     *  @param dataOut    Output OctetArray (set length to the requested number of bytes)
     *  @return Error code */
    Args::UInt16  (*readChannel)(Args::UInt8 channelId, Args::OctetArray *dataOut);

    /** Run the sensor-specific lifecycle entry before changing logical state. */
    Args::UInt16  (*operateChannel)(Args::UInt8 channelId);
    Args::UInt16  (*idleChannel)(Args::UInt8 channelId);

    /* TIM version (TIMActive fn=1) */
    Args::UInt16   timVersion;     ///< Manufacturer-defined version number

    /* Store/recall the operational setup (TIMActive fn=3,4) */
    /** @brief Store the current operational state in a slot (NVS, etc.). nullptr means unsupported (ILLEGAL_MODE).
     *  @param slotId  Slot number (0 = power-on state)
     *  @param data    Serialized state data (sEProtocol followed by channelStates)
     *  @param len     Data length (bytes)
     *  @return Error code */
    Args::UInt16  (*storeSetup)(Args::UInt8 slotId, const Args::UInt8 *data, Args::UInt16 len);

    /** @brief Recall the operational state from a slot. nullptr means unsupported (ILLEGAL_MODE).
     *  @param slotId  Slot number
     *  @param data    Output buffer
     *  @param len     [in] buffer size / [out] bytes actually read
     *  @return Error code */
    Args::UInt16  (*recallSetup)(Args::UInt8 slotId, Args::UInt8 *data, Args::UInt16 *len);

    /* Hardware reset (AnyState fn=1) */
    /** @brief Hardware reset callback of the TIM (e.g. esp_restart()).
     *  If nullptr, only the software state is reset.
     *  Expected not to return, but returning is also handled. */
    void          (*reset)(void);
};

/**
 * @brief Common signature of command handlers
 *
 * Each handler reads inArgs and fills outArgs according to Table 71.
 *
 * @param ctx        Context of TIM internal resources
 * @param channelId  Target TransducerChannel ID (0 = whole TIM)
 * @param inArgs     ArgumentArray of the command body ([0]=timId [1]=chId [2+]=command specific)
 * @param outArgs    ArgumentArray of the reply body (allocated by the caller)
 * @return           Error code (becomes the errorCode field of the reply)
 */
typedef Args::UInt16 (*CmdHandler)(
    const HandlerContext      *ctx,
    Args::UInt16               channelId,
    const Args::ArgumentArray *inArgs,
    Args::ArgumentArray       *outArgs);

/**
 * @brief TIM command dispatcher
 *
 * Calls the matching handler with two-level routing by classId + fnId.
 * The handler tables are static const and placed in flash.
 */
class CmdDispatcher {
public:
    /**
     * @param ctx  Context of TIM internal resources (built and passed by TimServices)
     */
    explicit CmdDispatcher(const HandlerContext *ctx);

    /**
     * @brief Call the handler matching classId + fnId
     *
     * If there is no matching handler, CommandRejected is set in the StatusRegister
     * and ILLEGAL_MODE is returned.
     *
     * @param classId   cmdClassId (Table 69)
     * @param fnId      cmdFunctionId (table of each class)
     * @param channelId Target TransducerChannel ID
     * @param inArgs    Decoded command arguments
     * @param outArgs   ArgumentArray for the reply (allocated by the caller)
     * @return          Error code
     */
    Args::UInt16 dispatch(
        Args::UInt8                classId,
        Args::UInt8                fnId,
        Args::UInt16               channelId,
        const Args::ArgumentArray *inArgs,
        Args::ArgumentArray       *outArgs);

private:
    const HandlerContext *ctx_;
};

} // namespace IEEE1451Dot0

#endif /* IEEE1451_CMD_DISPATCHER_H */