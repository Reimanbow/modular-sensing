/**
 * @file transducer_services/ncap/ncap_services.h
 * @brief NCAP-side Transducer Services (IEEE 1451.0-2024 Ch.11)
 *
 * NCAP implementation of NetRegistration and NetReceive.
 * Called from the IEEE 1451.X layer.
 *
 * Receive flow (TIM to NCAP):
 *   1451.X -> notifyMsg()  -> readMsg()  -> decode -> callback
 *   1451.X -> notifyRsp()  -> readRsp()  -> decode -> onReply callback
 */
#ifndef IEEE1451_NCAP_SERVICES_H
#define IEEE1451_NCAP_SERVICES_H

#include <args/uuid.h>
#include <args/argument.h>
#include <args/error_codes.h>
#include <module_comm/net_registration.h>
#include <module_comm/net_receive.h>
#include <transducer_services/comm_module.h>
#include <transducer_services/dest_id.h>

namespace IEEE1451Dot0 {

/**
 * @brief NCAP-side Transducer Services
 *
 * Implements NetRegistration and NetReceive: registers communication
 * modules and receives messages sent by TIMs.
 */
class NcapServices
    : public ModuleCommunication::NetRegistration
    , public ModuleCommunication::NetReceive
{
public:
    /**
     * @brief Receive callbacks of NcapServices
     *
     * Every callback may be nullptr (ignored).
     */
    struct Config {
        /**
         * @brief Called when a TIM Announcement arrives (AnyState fn=2)
         *
         * Called when a TIM joins the network.
         * The TIM is registered in destinations_ automatically.
         *
         * @param timId       UUID of the TIM
         * @param timName     TIM name
         * @param addressType Network address type (depends on 1451.X)
         * @param address     Network address of the TIM
         */
        /**
         * @param rcvCommId  Receive commId (the application can use it to map IPv6 to UUID)
         */
        void (*onTimAnnouncement)(
            Args::UInt16            rcvCommId,
            const Args::UUID       *timId,
            Args::_String           timName,
            Args::UInt8             addressType,
            const Args::OctetArray *address);

        /**
         * @brief Called when a TIM Heartbeat arrives (AnyState fn=3)
         *
         * The Heartbeat message carries no UUID, so an application that needs the
         * sender looks up the UUID from rcvCommId -> IPv6 address.
         *
         * @param rcvCommId Receive commId
         * @param timName   TIM name
         */
        void (*onTimHeartbeat)(Args::UInt16 rcvCommId, Args::_String timName);

        /**
         * @brief Called when a TIM Departure arrives (AnyState fn=4)
         *
         * The TIM has left; it is removed from destinations_ by timId automatically.
         * @param timId   UUID of the TIM
         * @param timName TIM name
         */
        void (*onTimDeparture)(
            const Args::UUID  *timId,
            Args::_String      timName);

        /**
         * @brief Called when a command reply arrives
         *
         * Called when the reply to a command sent by the NCAP arrives.
         * Not called when sendRemoteCommand() is used.
         *
         * @param classId   cmdClassId
         * @param fnId      cmdFunctionId
         * @param errorCode errorCode of the reply (0 = OK)
         * @param replyArgs ArgumentArray of the reply ([0]=timId [1]=chId [2]=errorCode [3+]=data)
         */
        void (*onReply)(
            Args::UInt8                classId,
            Args::UInt8                fnId,
            Args::UInt16               errorCode,
            const Args::ArgumentArray *replyArgs);
    };

    /**
     * @param config  Receive callback settings
     */
    explicit NcapServices(const Config &config = {});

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

    Args::UInt16 registerDestination(Args::UInt8 moduleId, Args::UUID *destId) override;
    Args::UInt16 unRegisterDestination(Args::UInt8 moduleId, Args::UUID destId) override;
    Args::UInt16 reportDestinations(Args::UInt8 moduleId, Args::UInt16 maxLen, Args::UInt16 offset, Args::UUIDArray *destinations) override;
    Args::UInt16 reportGroups(Args::UInt8 moduleId, Args::UInt16 maxLen, Args::UInt16 offset, Args::UInt16Array *groups) override;
    Args::UInt16 reportGroupMembers(Args::UInt8 moduleId, Args::UInt16 groupId, Args::UInt16 maxLen, Args::UInt16 offset, Args::UUIDArray *members) override;

    /* ---- NetReceive ---- */

    Args::UInt16 abort(Args::UInt16 commId, Args::UInt16 status) override;

    /**
     * @brief Callback for messages sent by a TIM
     *
     * Receives and handles TIM_ANNOUNCEMENT / TIM_HEARTBEAT / TIM_DEPARTURE.
     * No reply is returned even if twoWay=true (normally not the case).
     */
    Args::UInt16 notifyMsg(Args::UInt16 rcvCommId, Args::_Boolean twoWay,
                           Args::UInt32 payloadLen, Args::UInt32 cacheLen,
                           Args::UInt16 maxPayloadLen, Args::UInt16 status) override;

    /**
     * @brief Callback for command replies
     *
     * Called when the reply to a command sent by the NCAP arrives.
     * Gets the payload with readRsp(), decodes it and passes it to onReply.
     */
    Args::UInt16 notifyRsp(Args::UInt16 rcvCommId, Args::UInt16 msgId,
                           Args::UInt32 payloadLen, Args::UInt32 cacheLen,
                           Args::UInt16 maxPayloadLen, Args::UInt16 status) override;

    Args::UInt16 linkStatus(Args::UInt16 commId, Args::UInt8 errorCode) override;

    /* ---- Sending commands ---- */

    /**
     * @brief Send a command to a TIM and wait for the reply
     *
     * Internally does open -> encode -> writeMsg -> readRsp -> decode -> close.
     *
     * inArgs holds only the command-specific arguments (timId and channelId are added internally).
     * outArgs receives the command-specific reply data (after errorCode).
     *
     * @param timId     UUID of the destination TIM
     * @param classId   cmdClassId
     * @param fnId      cmdFunctionId
     * @param channelId Target TransducerChannel ID (0 = whole TIM)
     * @param inArgs    Command-specific arguments (may be nullptr)
     * @param outArgs   Where to store the reply data (may be nullptr)
     * @param valueBuf  Where to copy variable-length values in outArgs (String, OctetArray, ...) (may be nullptr).
     *                  If nullptr, an internal work area is used, but it is freed on return,
     *                  so pass a buffer if you read variable-length values after the call
     * @param valueBufLen Size of valueBuf in bytes
     * @return          errorCode (errorCode field of the reply, or a communication error)
     */
    Args::UInt16 sendCommand(
        Args::UUID                timId,
        Args::UInt8               classId,
        Args::UInt8               fnId,
        Args::UInt16              channelId,
        const Args::ArgumentArray *inArgs,
        Args::ArgumentArray       *outArgs,
        Args::UInt8               *valueBuf    = nullptr,
        Args::UInt16               valueBufLen = 0);

private:
    Config           cfg_;
    CommModuleEntry  registry_[IEEE1451_MAX_COMM_MODULES];
    DestEntry        destinations_[IEEE1451_MAX_DESTINATIONS];
    Args::UInt16     nextDestId_; /* Sequence counter, starts at DEST_ID_TIM_FIRST (2) */

    /** @brief Return the active NetComm (nullptr if none) */
    ModuleCommunication::NetComm *findActiveComm(Args::UInt8 *moduleIdOut = nullptr);

    /** @brief Register a TIM UUID in destinations_ (update if already registered) */
    void autoRegisterTim(const Args::UUID &timId, Args::UInt8 moduleId);

    /** @brief Remove a TIM UUID from destinations_ */
    void autoUnregisterTim(const Args::UUID &timId);
};

} // namespace IEEE1451Dot0

#endif /* IEEE1451_NCAP_SERVICES_H */