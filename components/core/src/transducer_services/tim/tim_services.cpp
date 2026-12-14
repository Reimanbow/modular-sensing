/**
 * @file transducer_services/tim/tim_services.cpp
 * @brief TIM-side Transducer Services (IEEE 1451.0-2024 Ch.11)
 */
#include "tim_services.h"

#include <cstring>
#include <util/codec.h>
#include <args/argument.h>
#include <transducer_services/messages.h>
#include <transducer_services/cmd_class.h>
#include <transducer_services/dest_id.h>
#include <ieee1451_config.h>

namespace IEEE1451Dot0 {

using namespace Args;
using namespace ModuleCommunication;

static constexpr ErrorCode ERR_NONE    = make_error_code(ErrorSource::LOCAL_0, ErrorEnum::NO_ERROR);
static constexpr ErrorCode ERR_MEMORY  = make_error_code(ErrorSource::LOCAL_0, ErrorEnum::MEMORY_RESOURCE_EXCEEDED);
static constexpr ErrorCode ERR_ILLEGAL = make_error_code(ErrorSource::LOCAL_0, ErrorEnum::ILLEGAL_MODE);

/* ------------------------------------------------------------------ */
/* Static buffers (commands are handled by a single task) */
/* ------------------------------------------------------------------ */

static UInt8    s_recvBuf[IEEE1451_MAX_PAYLOAD_SIZE];     /* readMsg() receive buffer */
static UInt8    s_sendBuf[IEEE1451_MAX_PAYLOAD_SIZE];     /* writeRsp() send buffer */
static Argument s_inArgData[IEEE1451_MAX_ARGS];           /* Decoded inArgs */
static Argument s_handlerOutData[IEEE1451_MAX_ARGS];      /* Handler output outArgs */
static Argument s_replyArgData[IEEE1451_MAX_ARGS + 3];    /* Combined ArgumentArray for the reply */

/* ------------------------------------------------------------------ */

TimServices::TimServices(const Config &config)
    : sEProtocol_(false)
    , timId_(config.timId)
    , addressType_(config.addressType)
    , timAddress_(config.timAddress)
    /* ctx_ is declared after timStatus_ / channelStatus_ / channelStates_ / sEProtocol_,
     * so their addresses can be passed safely
     * (members are initialized in declaration order). */
    , ctx_{ config.tedsStore,
            &timStatus_,
            channelStatus_,
            &sEProtocol_,
            config.timName,
            config.numChannels,
            config.channelIds,
            config.channelNames,
            config.runSelfTest,
            channelStates_,
            config.readChannel,
            config.operateChannel,
            config.idleChannel,
            config.timVersion,
            config.storeSetup,
            config.recallSetup,
            config.reset }
    , dispatcher_(&ctx_)
{
    std::memset(registry_,       0, sizeof(registry_));
    std::memset(channelStates_,  0, sizeof(channelStates_)); /* TC_STATE_IDLE = 0 */
}

/* ------------------------------------------------------------------ */
/* Registration (base of NetRegistration, Ch.14.4) */
/* ------------------------------------------------------------------ */

UInt16 TimServices::unRegisterModule(UInt8 moduleId) {
    CommModuleEntry *entry = findEntry(registry_, IEEE1451_MAX_COMM_MODULES, moduleId);
    if (entry == nullptr) {
        return make_error_code(ErrorSource::LOCAL_0, ErrorEnum::UNKNOWN_MODULEID);
    }
    entry->isActive = false;
    return ERR_NONE;
}

UInt16 TimServices::reportModules(UInt16 maxLen, UInt16 offset, UInt8Array *moduleIds) {
    UInt16 skip  = 0;
    UInt16 count = 0;
    for (const auto &e : registry_) {
        if (!e.isActive) continue;
        if (skip < offset) { ++skip; continue; }
        if (count >= maxLen) break;
        moduleIds->data[count++] = e.moduleId;
    }
    moduleIds->length = count;
    return ERR_NONE;
}

UInt16 TimServices::getCommModule(
    UInt8         moduleId,
    Comm        **comm,
    LogicalType  *logicalType,
    TechnologyId *technologyId)
{
    CommModuleEntry *entry = findEntry(registry_, IEEE1451_MAX_COMM_MODULES, moduleId);
    if (entry == nullptr) {
        return make_error_code(ErrorSource::LOCAL_0, ErrorEnum::UNKNOWN_MODULEID);
    }
    *comm         = entry->lifecycle;
    *logicalType  = entry->logicalType;
    *technologyId = entry->technologyId;
    return ERR_NONE;
}

/* ------------------------------------------------------------------ */
/* NetRegistration                                                      */
/* ------------------------------------------------------------------ */

UInt16 TimServices::registerModule(
    Comm        *lifecycle,
    NetComm     *commInterface,
    TechnologyId technologyId,
    _String      /*name*/,
    UInt8       *moduleId)
{
    CommModuleEntry *entry = findFreeEntry(registry_, IEEE1451_MAX_COMM_MODULES);
    if (entry == nullptr) return ERR_MEMORY;

    UInt8 id = static_cast<UInt8>((entry - registry_) + 1);

    entry->isActive      = true;
    entry->moduleId      = id;
    entry->logicalType   = LogicalType::NET;
    entry->technologyId  = technologyId;
    entry->lifecycle     = lifecycle;
    entry->commInterface = commInterface;

    *moduleId = id;
    return ERR_NONE;
}

/* NCAP only - not supported on the TIM */
ErrorCode TimServices::rejectOnTim() {
    timStatus_.setBits(STATUS_BIT_COMMAND_REJECTED);
    return make_error_code(ErrorSource::LOCAL_0, ErrorEnum::ILLEGAL_MODE);
}

UInt16 TimServices::registerDestination(UInt8 /*moduleId*/, UUID * /*destId*/) {
    return rejectOnTim();
}
UInt16 TimServices::unRegisterDestination(UInt8 /*moduleId*/, UUID /*destId*/) {
    return rejectOnTim();
}
UInt16 TimServices::reportDestinations(UInt8 /*moduleId*/, UInt16 /*maxLen*/, UInt16 /*offset*/, UUIDArray * /*destinations*/) {
    return rejectOnTim();
}
UInt16 TimServices::reportGroups(UInt8 /*moduleId*/, UInt16 /*maxLen*/, UInt16 /*offset*/, UInt16Array * /*groups*/) {
    return rejectOnTim();
}
UInt16 TimServices::reportGroupMembers(UInt8 /*moduleId*/, UInt16 /*groupId*/, UInt16 /*maxLen*/, UInt16 /*offset*/, UUIDArray * /*members*/) {
    return rejectOnTim();
}

/* ------------------------------------------------------------------ */
/* NetReceive                                                           */
/* ------------------------------------------------------------------ */

UInt16 TimServices::abort(UInt16 /*commId*/, UInt16 /*status*/) {
    return ERR_NONE;
}

UInt16 TimServices::notifyMsg(
    UInt16   rcvCommId,
    _Boolean twoWay,
    UInt32   /*payloadLen*/,
    UInt32   /*cacheLen*/,
    UInt16   /*maxPayloadLen*/,
    UInt16   /*status*/)
{
    /* ----------------------------------------------------------------
     * 1. Get the communication interface
     *    A TIM normally has one module, so the first active entry is used
     *    instead of looking up the entry for rcvCommId.
     * ---------------------------------------------------------------- */
    NetComm *comm = nullptr;
    for (int i = 0; i < IEEE1451_MAX_COMM_MODULES; ++i) {
        if (registry_[i].isActive) {
            comm = registry_[i].commInterface;
            break;
        }
    }
    if (comm == nullptr) return ERR_MEMORY;

    /* ----------------------------------------------------------------
     * 2. Receive the payload
     * ---------------------------------------------------------------- */
    OctetArray recvPayload = { sizeof(s_recvBuf), s_recvBuf };
    UInt32 actualLen = sizeof(s_recvBuf); /* IN/OUT of readMsg: in = maximum bytes to read */
    _Boolean last = 0;

    UInt16 rc = comm->readMsg(rcvCommId, 0, &actualLen, &recvPayload, &last);
    if (get_error_enum(rc) != ErrorEnum::NO_ERROR) return rc;

    recvPayload.length = static_cast<UInt16>(actualLen);

    /* ----------------------------------------------------------------
     * 3. Decode the header and MessageBody
     *    decodeXdcrMsgHeader parses the 5-byte header and puts the rest
     *    of the ArgumentArray (timId / channelId / command arguments)
     *    into inArgs.
     * ---------------------------------------------------------------- */
    ArgumentArray inArgs = { IEEE1451_MAX_ARGS, 0, s_inArgData };
    UInt8 classId = 0, fnId = 0, msgType = 0;
    Util::Codec codec;

    rc = codec.decodeXdcrMsgHeader(&recvPayload, &classId, &fnId, &msgType, &inArgs);
    if (get_error_enum(rc) != ErrorEnum::NO_ERROR) return rc;

    /* The TIM never receives REPLY / TIM_ANNOUNCEMENT / TIM_NOTIFICATION */
    if (msgType != static_cast<UInt8>(XdcrMsgType::COMMAND)) return ERR_ILLEGAL;

    /* ----------------------------------------------------------------
     * 4. Get channelId (inArgs[1])
     *    A CommandBody always has at least [timId][channelId].
     *    Shorter packets are rejected as malformed.
     * ---------------------------------------------------------------- */
    if (inArgs.length < 2) return ERR_MEMORY;
    UInt16 channelId = inArgs.data[1].valueUInt16;

    /* ----------------------------------------------------------------
     * 5. Dispatch the command
     *    The handler puts the command-specific reply in handlerOut.data[0..n].
     *    The return value becomes the errorCode field of the reply.
     * ---------------------------------------------------------------- */
    ArgumentArray handlerOut = { IEEE1451_MAX_ARGS, 0, s_handlerOutData };
    UInt16 errorCode = dispatcher_.dispatch(classId, fnId, channelId, &inArgs, &handlerOut);

    /* twoWay=false needs no reply (in IEEE 1451 a COMMAND is in practice always twoWay) */
    if (!twoWay) return ERR_NONE;

    /* ----------------------------------------------------------------
     * 6. Build the ArgumentArray of the reply
     *
     *    ArgumentArray of the reply MessageBody (Table 65):
     *      [0] OctetArray  timId          <- copied from the request
     *      [1] UInt16      channelId      <- copied from the request
     *      [2] UInt16      errorCode      <- return value of dispatch()
     *      [3+] command-specific data     <- contents of handlerOut
     * ---------------------------------------------------------------- */
    ArgumentArray replyArgs = { IEEE1451_MAX_ARGS + 3, 0, s_replyArgData };

    /* [0] timId: copy inArgs[0] as is (its data pointer points into s_recvBuf) */
    replyArgs.data[0]       = inArgs.data[0];
    replyArgs.data[0].index = 0;

    /* [1] channelId */
    Argument &chArg    = replyArgs.data[1];
    chArg.index        = 1;
    chArg.name         = { 0, nullptr };
    chArg.type         = TypeCode::UINT16_TC;
    chArg.valueUInt16  = channelId;

    /* [2] errorCode */
    Argument &errArg   = replyArgs.data[2];
    errArg.index       = 2;
    errArg.name        = { 0, nullptr };
    errArg.type        = TypeCode::UINT16_TC;
    errArg.valueUInt16 = errorCode;

    /* [3+] Handler output */
    for (UInt16 i = 0; i < handlerOut.length; ++i) {
        replyArgs.data[3 + i]       = handlerOut.data[i];
        replyArgs.data[3 + i].index = static_cast<UInt16>(3 + i);
    }
    replyArgs.length = static_cast<UInt16>(3 + handlerOut.length);

    /* ----------------------------------------------------------------
     * 7. Encode the reply
     * ---------------------------------------------------------------- */
    OctetArray sendPayload = { sizeof(s_sendBuf), s_sendBuf };

    rc = codec.encodeXdcrMsgHeader(
        classId, fnId,
        static_cast<UInt8>(XdcrMsgType::REPLY),
        &replyArgs, &sendPayload);
    if (get_error_enum(rc) != ErrorEnum::NO_ERROR) return rc;

    /* ----------------------------------------------------------------
     * 8. Send the reply
     * ---------------------------------------------------------------- */
    return comm->writeRsp(rcvCommId, 0, sendPayload, true);
}

UInt16 TimServices::notifyRsp(UInt16 /*rcvCommId*/, UInt16 /*msgId*/,
                               UInt32 /*payloadLen*/, UInt32 /*cacheLen*/,
                               UInt16 /*maxPayloadLen*/, UInt16 /*status*/) {
    /* The minimal TIM implementation does not need to receive responses */
    return ERR_NONE;
}

UInt16 TimServices::linkStatus(UInt16 /*commId*/, UInt8 /*errorCode*/) {
    /* Notification of a QoS violation or link failure (9.2.9.4).
     * The current UDP transport is best effort without QoS guarantees. Stub only. */
    return ERR_NONE;
}

/* ------------------------------------------------------------------ */
/* Messages sent by the TIM itself */
/* ------------------------------------------------------------------ */

/**
 * @brief Return the active NetComm, or nullptr if none is registered.
 */
static NetComm *findActiveComm(CommModuleEntry *registry) {
    for (int i = 0; i < IEEE1451_MAX_COMM_MODULES; ++i) {
        if (registry[i].isActive) return registry[i].commInterface;
    }
    return nullptr;
}

/**
 * @brief Common part of sending an AnyState message
 *
 * @param comm        NetComm interface
 * @param fnId        AnyStateFn value
 * @param msgType     xdcrMsgType (TIM_ANNOUNCEMENT=3 or TIM_NOTIFICATION=4)
 * @param args        ArgumentArray to send
 * @param sendBuf     Encode buffer
 * @param sendBufLen  Buffer length
 */
static UInt16 sendAnyStateMsg(
    NetComm           *comm,
    UInt8              fnId,
    UInt8              msgType,
    ArgumentArray     *args,
    UInt8             *sendBuf,
    UInt16             sendBufLen)
{
    UInt16 maxPayload = 0, commId = 0;
    /* The transport layer (LOCAL_X) and the core layer (LOCAL_0) use different error
     * sources, so only the error kind is compared with get_error_enum().
     * If the NCAP is registered, send by unicast; otherwise fall back to broadcast. */
    UInt16 rc = comm->open(DEST_UUID_NCAP, false, &maxPayload, &commId);
    if (get_error_enum(rc) != ErrorEnum::NO_ERROR) {
        rc = comm->open(DEST_UUID_BROADCAST, false, &maxPayload, &commId);
        if (get_error_enum(rc) != ErrorEnum::NO_ERROR) return rc;
    }

    OctetArray payload = { sendBufLen, sendBuf };
    Util::Codec codec;
    rc = codec.encodeXdcrMsgHeader(
        static_cast<UInt8>(CmdClass::ANY_STATE),
        fnId,
        msgType,
        args, &payload);

    if (get_error_enum(rc) == ErrorEnum::NO_ERROR) {
        rc = comm->writeMsg(commId, 0, payload, true, 0);
    }
    comm->close(commId);
    return rc;
}

/*============================================================================
 * sendTimAnnouncement (AnyState fn=2)
 *
 * Broadcast after the TIM starts. The NCAP receives it and discovers the TIM.
 *
 * Message body (Table 99):
 *   [0] _String    timName
 *   [1] UInt8      addressType
 *   [2] OctetArray address    (network address of the TIM)
 *   [3] OctetArray timId      (UUID 16byte)
 *============================================================================*/
UInt16 TimServices::sendTimAnnouncement() {
    NetComm *comm = findActiveComm(registry_);
    if (comm == nullptr) return ERR_MEMORY;

    static Argument   s_args[4];
    static UInt8      s_buf[IEEE1451_MAX_PAYLOAD_SIZE];

    /* [0] timName */
    s_args[0] = Argument{};
    s_args[0].index       = 0;
    s_args[0].name        = { 0, nullptr };
    s_args[0].type        = TypeCode::STRING_TC;
    s_args[0].valueString = ctx_.timName;

    /* [1] addressType */
    s_args[1] = Argument{};
    s_args[1].index      = 1;
    s_args[1].name       = { 0, nullptr };
    s_args[1].type       = TypeCode::UINT8_TC;
    s_args[1].valueUInt8 = addressType_;

    /* [2] address (OctetArray) */
    s_args[2] = Argument{};
    s_args[2].index           = 2;
    s_args[2].name            = { 0, nullptr };
    s_args[2].type            = TypeCode::OCTET_ARRAY_TC;
    s_args[2].valueUInt8Array = { timAddress_.length, timAddress_.data };

    /* [3] timId (UUID as OctetArray 16byte) */
    s_args[3] = Argument{};
    s_args[3].index           = 3;
    s_args[3].name            = { 0, nullptr };
    s_args[3].type            = TypeCode::OCTET_ARRAY_TC;
    s_args[3].valueUInt8Array = { sizeof(UUID),
                                  reinterpret_cast<UInt8 *>(&timId_) };

    ArgumentArray args = { 4, 4, s_args };
    return sendAnyStateMsg(
        comm,
        static_cast<UInt8>(AnyStateFn::TIM_ANNOUNCEMENT),
        static_cast<UInt8>(XdcrMsgType::TIM_ANNOUNCEMENT),
        &args, s_buf, sizeof(s_buf));
}

/*============================================================================
 * sendTimHeartbeat (AnyState fn=3)
 *
 * Message body (Table 99): [0] _String timName
 *============================================================================*/
UInt16 TimServices::sendTimHeartbeat() {
    NetComm *comm = findActiveComm(registry_);
    if (comm == nullptr) return ERR_MEMORY;

    static Argument s_args[1];
    static UInt8    s_buf[IEEE1451_MAX_PAYLOAD_SIZE];

    s_args[0] = Argument{};
    s_args[0].index       = 0;
    s_args[0].name        = { 0, nullptr };
    s_args[0].type        = TypeCode::STRING_TC;
    s_args[0].valueString = ctx_.timName;

    ArgumentArray args = { 1, 1, s_args };
    return sendAnyStateMsg(
        comm,
        static_cast<UInt8>(AnyStateFn::TIM_HEARTBEAT),
        static_cast<UInt8>(XdcrMsgType::TIM_NOTIFICATION),
        &args, s_buf, sizeof(s_buf));
}

/*============================================================================
 * sendTimDeparture (AnyState fn=4)
 *
 * Message body: [0] _String timName, [1] OctetArray timId(16byte)
 * Including timId lets the NCAP remove the TIM from its destination table.
 *============================================================================*/
UInt16 TimServices::sendTimDeparture() {
    NetComm *comm = findActiveComm(registry_);
    if (comm == nullptr) return ERR_MEMORY;

    static Argument s_args[2];
    static UInt8    s_buf[IEEE1451_MAX_PAYLOAD_SIZE];

    /* [0] timName */
    s_args[0] = Argument{};
    s_args[0].index       = 0;
    s_args[0].name        = { 0, nullptr };
    s_args[0].type        = TypeCode::STRING_TC;
    s_args[0].valueString = ctx_.timName;

    /* [1] timId (UUID as OctetArray 16byte) */
    s_args[1] = Argument{};
    s_args[1].index           = 1;
    s_args[1].name            = { 0, nullptr };
    s_args[1].type            = TypeCode::OCTET_ARRAY_TC;
    s_args[1].valueUInt8Array = { sizeof(UUID),
                                  reinterpret_cast<UInt8 *>(&timId_) };

    ArgumentArray args = { 2, 2, s_args };
    return sendAnyStateMsg(
        comm,
        static_cast<UInt8>(AnyStateFn::TIM_DEPARTURE),
        static_cast<UInt8>(XdcrMsgType::TIM_NOTIFICATION),
        &args, s_buf, sizeof(s_buf));
}

} // namespace IEEE1451Dot0