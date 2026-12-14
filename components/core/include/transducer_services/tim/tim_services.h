/**
 * @file transducer_services/tim/tim_services.h
 * @brief TIM-side Transducer Services (IEEE 1451.0-2024 Ch.11)
 *
 * TIM implementation of NetRegistration and NetReceive.
 * Called from the IEEE 1451.X layer.
 *
 * Receive flow:
 *   1451.X → notifyMsg() → readMsg() → decodeXdcrMsgHeader()
 *   → CmdDispatcher::dispatch() → encodeXdcrMsgHeader() → writeRsp()
 */
#ifndef IEEE1451_TIM_SERVICES_H
#define IEEE1451_TIM_SERVICES_H

#include <args/uuid.h>
#include <args/error_codes.h>
#include <module_comm/net_registration.h>
#include <module_comm/net_receive.h>
#include <transducer_services/comm_module.h>
#include <transducer_services/states.h>
#include "status_register.h"
#include "cmd_dispatcher.h"   /* HandlerContext, CmdDispatcher */
#include "teds_store.h"       /* TedsStore */

namespace IEEE1451Dot0 {

/**
 * @brief TIM-side Transducer Services
 *
 * Implements NetRegistration and NetReceive: registers communication
 * modules and receives messages.
 */
class TimServices
    : public ModuleCommunication::NetRegistration
    , public ModuleCommunication::NetReceive
{
public:
    /**
     * @brief Initialization parameters of TimServices
     *
     * Pointers to resources that TimServices does not own.
     * Owned by the application and must stay valid for the lifetime of TimServices.
     */
    struct Config {
        /** TEDS data access (provided by the user). Required. */
        TedsStore     *tedsStore;

        /** TIM name (returned by fn=13 TIM discovery) */
        Args::_String  timName;

        /** Number of connected TransducerChannels */
        Args::UInt8    numChannels;

        /** Array of channelIds (length = numChannels). Must not be nullptr. */
        Args::UInt8   *channelIds;

        /** Array of channel names (length = numChannels). Must not be nullptr. */
        Args::_String *channelNames;

        /**
         * @brief Self-test callback (fn=5 Run self-test)
         * Provides the hardware-dependent part.
         * If nullptr, ILLEGAL_MODE is returned.
         * @param testId  test2Run value of Table 79
         * @return Error code
         */
        Args::UInt16 (*runSelfTest)(Args::UInt8 testId);

        /**
         * @brief Sensor data read callback (XdcrOperate fn=1)
         * Hardware-dependent part: switch the I2C multiplexer and read the sensor.
         * If nullptr, ILLEGAL_MODE is returned.
         * @param channelId  Logical channel ID (1-based)
         * @param dataOut    Output OctetArray (set length to the requested number of bytes)
         * @return Error code
         */
        Args::UInt16 (*readChannel)(Args::UInt8 channelId, Args::OctetArray *dataOut);

        Args::UInt16 (*operateChannel)(Args::UInt8 channelId);
        Args::UInt16 (*idleChannel)(Args::UInt8 channelId);

        /* ---- Address information sent in the TIM Announcement ---- */

        /** Manufacturer-defined TIM version number (returned by TIMActive fn=1) */
        Args::UInt16  timVersion;

        /** UUID of the TIM (timId field of the TIM Announcement) */
        Args::UUID    timId;

        /**
         * @brief Network address type (UInt8 code depending on 1451.X)
         * For Thread/6LoWPAN, set the value that means an IPv6 address.
         */
        Args::UInt8   addressType;

        /**
         * @brief Network address of the TIM (pointer to the address buffer)
         * Bytes matching addressType. Must outlive TimServices.
         */
        Args::OctetArray timAddress;

        /**
         * @brief Store callback (TIMActive fn=3 Store operational setup)
         * If nullptr, ILLEGAL_MODE is returned.
         * @param slotId  Slot number (0 = power-on state, 1-255 = any)
         * @param data    Serialized state data
         * @param len     Data length
         */
        Args::UInt16 (*storeSetup)(Args::UInt8 slotId,
                                   const Args::UInt8 *data, Args::UInt16 len);

        /**
         * @brief Recall callback (TIMActive fn=4 Recall operational setup)
         * If nullptr, ILLEGAL_MODE is returned.
         * @param slotId  Slot number
         * @param data    Output buffer
         * @param len     [in] buffer size / [out] bytes actually read
         */
        Args::UInt16 (*recallSetup)(Args::UInt8 slotId,
                                    Args::UInt8 *data, Args::UInt16 *len);

        /**
         * @brief Hardware reset callback (AnyState fn=1 Reset)
         * On ESP32, pass a function that calls esp_restart().
         * If nullptr, only the software state is reset.
         */
        void (*reset)(void);
    };

    /**
     * @param config TIM initialization parameters (must live at least as long as TimServices)
     */
    explicit TimServices(const Config &config);

    /* ---- Registration (base of NetRegistration, Ch.14.4) ---- */

    Args::UInt16 unRegisterModule(Args::UInt8 moduleId) override;
    Args::UInt16 reportModules(Args::UInt16 maxLen, Args::UInt16 offset, Args::UInt8Array *moduleIds) override;
    Args::UInt16 getCommModule(
        Args::UInt8                       moduleId,
        ModuleCommunication::Comm       **comm,
        ModuleCommunication::LogicalType *logicalType,
        ModuleCommunication::TechnologyId *technologyId) override;

    /* ---- NetRegistration ---- */

    Args::UInt16 registerModule(
        ModuleCommunication::Comm        *lifecycle,
        ModuleCommunication::NetComm     *commInterface,
        ModuleCommunication::TechnologyId technologyId,
        Args::_String                     name,
        Args::UInt8                      *moduleId) override;

    /* Not used on the TIM (NCAP only) */
    Args::UInt16 registerDestination(Args::UInt8 moduleId, Args::UUID *destId) override;
    Args::UInt16 unRegisterDestination(Args::UInt8 moduleId, Args::UUID destId) override;
    Args::UInt16 reportDestinations(Args::UInt8 moduleId, Args::UInt16 maxLen, Args::UInt16 offset, Args::UUIDArray *destinations) override;
    Args::UInt16 reportGroups(Args::UInt8 moduleId, Args::UInt16 maxLen, Args::UInt16 offset, Args::UInt16Array *groups) override;
    Args::UInt16 reportGroupMembers(Args::UInt8 moduleId, Args::UInt16 groupId, Args::UInt16 maxLen, Args::UInt16 offset, Args::UUIDArray *members) override;

    /* ---- NetReceive ---- */

    Args::UInt16 abort(Args::UInt16 commId, Args::UInt16 status) override;

    /**
     * @brief Command receive callback
     *
     * Called by the 1451.X layer when a message arrives.
     * Internally does readMsg() -> decode -> dispatch -> encode -> writeRsp().
     *
     * @param rcvCommId    Receive channel ID
     * @param twoWay       true if a reply is required (COMMAND)
     * @param payloadLen   Received payload length (bytes)
     * @param cacheLen     Remaining cache
     * @param maxPayloadLen Maximum payload length
     * @param status       Status
     */
    Args::UInt16 notifyMsg(Args::UInt16 rcvCommId, Args::_Boolean twoWay,
                           Args::UInt32 payloadLen, Args::UInt32 cacheLen,
                           Args::UInt16 maxPayloadLen, Args::UInt16 status) override;

    Args::UInt16 notifyRsp(Args::UInt16 rcvCommId, Args::UInt16 msgId,
                           Args::UInt32 payloadLen, Args::UInt32 cacheLen,
                           Args::UInt16 maxPayloadLen, Args::UInt16 status) override;

    Args::UInt16 linkStatus(Args::UInt16 commId, Args::UInt8 errorCode) override;

    /* ---- Messages sent by the TIM itself (AnyState fn=2/3/4) ---- */

    /**
     * @brief Send a TIM Announcement (AnyState fn=2)
     *
     * Call right after the TIM has joined the network.
     * Needed for the NCAP to discover the TIM.
     * Destination: BROADCAST (the 1451.X layer maps it to a suitable multicast).
     */
    Args::UInt16 sendTimAnnouncement();

    /**
     * @brief Send a TIM Heartbeat (AnyState fn=3)
     *
     * Call periodically to tell the NCAP that the TIM is alive.
     */
    Args::UInt16 sendTimHeartbeat();

    /**
     * @brief Send a TIM Departure (AnyState fn=4)
     *
     * Call right before shutting down.
     */
    Args::UInt16 sendTimDeparture();

private:
    StatusRegister  timStatus_;
    StatusRegister  channelStatus_[IEEE1451_MAX_TRANSDUCER_CHANNELS]; /* [0]=ch1, ... */
    tc_state_t      channelStates_[IEEE1451_MAX_TRANSDUCER_CHANNELS]; /* [0]=ch1, ... */
    bool            sEProtocol_;
    CommModuleEntry registry_[IEEE1451_MAX_COMM_MODULES];

    /* Address information used in the TIM Announcement (kept from Config) */
    Args::UUID       timId_;
    Args::UInt8      addressType_;
    Args::OctetArray timAddress_;

    HandlerContext  ctx_;
    CmdDispatcher   dispatcher_;

    Args::ErrorCode rejectOnTim();
};

} // namespace IEEE1451Dot0

#endif /* IEEE1451_TIM_SERVICES_H */