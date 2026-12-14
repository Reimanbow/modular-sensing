/**
 * @file transducer_services/ncap/ncap_services.cpp
 * @brief NCAP-side Transducer Services (IEEE 1451.0-2024 Ch.11)
 */
#include "ncap_services.h"

#include <cstring>
#include <new>
#include <atomic>
#include <memory>
#include <util/codec.h>
#include <args/argument.h>
#include <transducer_services/messages.h>
#include <transducer_services/cmd_class.h>
#include <ieee1451_config.h>

namespace IEEE1451Dot0 {

using namespace Args;
using namespace ModuleCommunication;

static constexpr ErrorCode ERR_NONE          = make_error_code(ErrorSource::LOCAL_0, ErrorEnum::NO_ERROR);
static constexpr ErrorCode ERR_MEMORY        = make_error_code(ErrorSource::LOCAL_0, ErrorEnum::MEMORY_RESOURCE_EXCEEDED);
static constexpr ErrorCode ERR_MCAST_NOT_SUP = make_error_code(ErrorSource::LOCAL_0, ErrorEnum::MCAST_NOT_SUPPORTED);
static constexpr ErrorCode ERR_ILLEGAL       = make_error_code(ErrorSource::LOCAL_0, ErrorEnum::ILLEGAL_MODE);

/* ------------------------------------------------------------------ */
/* Static buffers */
/* ------------------------------------------------------------------ */

/* notifyMsg()/notifyRsp() are called only from the single receive loop of
 * ncap_task (never re-entered), so sharing static buffers is safe. */
static UInt8    s_recvBuf[IEEE1451_MAX_PAYLOAD_SIZE];
static Argument s_inArgData[IEEE1451_MAX_ARGS + 3]; /* REPLY is [timId, chId, errCode, data...] */

/* Work area for sendCommand().
 * It is called concurrently from several tasks (e.g. one polling task per TIM),
 * so a shared static buffer would get mixed up. Allocate it from the heap on
 * every call and free it with std::unique_ptr on every return path. */
struct SendCommandWorkspace {
    UInt8    sendBuf [IEEE1451_MAX_PAYLOAD_SIZE];
    UInt8    rspBuf  [IEEE1451_MAX_PAYLOAD_SIZE];
    UInt8    timIdBuf[sizeof(UUID)];               /* Copy of the timId bytes */
    Argument cmdArgData[IEEE1451_MAX_ARGS + 2];    /* [timId, channelId, cmdArgs...] */
    Argument rspArgData[IEEE1451_MAX_ARGS + 3];    /* [timId, channelId, errCode, data...] */
    UInt8    outValueBuf[IEEE1451_MAX_PAYLOAD_SIZE]; /* Copy of variable-length values returned by sendCommand() */
};

/* Request identifier issued by sendCommand(). Incremented on every call and
 * passed to both writeMsg and readRsp, so that the NetComm implementation does
 * not mistake a late reply to another request. 0 means "unused" and is skipped.
 * Atomic because it can be called from several tasks at once. */
static std::atomic<UInt16> s_nextMsgId{1};

/* ------------------------------------------------------------------ */

static bool copyValueArg(Argument *dst, const Argument *src, UInt8 *buf,
                         UInt16 buf_len, UInt16 *pos)
{
    *dst = *src;

    auto copy_bytes = [&](const UInt8 *data, UInt16 len, UInt8 **out) -> bool {
        if (len == 0) {
            *out = nullptr;
            return true;
        }
        if (data == nullptr || *pos > buf_len || len > static_cast<UInt16>(buf_len - *pos)) {
            return false;
        }
        std::memcpy(buf + *pos, data, len);
        *out = buf + *pos;
        *pos = static_cast<UInt16>(*pos + len);
        return true;
    };

    switch (src->type) {
        case TypeCode::STRING_TC: {
            UInt8 *copied = nullptr;
            if (!copy_bytes(reinterpret_cast<const UInt8 *>(src->valueString.data),
                            src->valueString.length, &copied)) return false;
            dst->valueString.data = reinterpret_cast<const char *>(copied);
            break;
        }
        case TypeCode::OCTET_ARRAY_TC: {
            UInt8 *copied = nullptr;
            if (!copy_bytes(src->valueUInt8Array.data,
                            src->valueUInt8Array.length, &copied)) return false;
            dst->valueUInt8Array.data = copied;
            break;
        }
        case TypeCode::UINT8_ARRAY_TC: {
            UInt8 *copied = nullptr;
            if (!copy_bytes(src->valueUInt8Array.data,
                            src->valueUInt8Array.length, &copied)) return false;
            dst->valueUInt8Array.data = copied;
            break;
        }
        default:
            break;
    }
    return true;
}

NcapServices::NcapServices(const Config &config)
    : cfg_(config)
    , nextDestId_(DEST_ID_TIM_FIRST)
{
    std::memset(registry_,     0, sizeof(registry_));
    std::memset(destinations_, 0, sizeof(destinations_));
}

/* ------------------------------------------------------------------ */
/* Registration (base of NetRegistration, Ch.14.4) */
/* ------------------------------------------------------------------ */

UInt16 NcapServices::unRegisterModule(UInt8 moduleId) {
    CommModuleEntry *entry = findEntry(registry_, IEEE1451_MAX_COMM_MODULES, moduleId);
    if (entry == nullptr) {
        return make_error_code(ErrorSource::LOCAL_0, ErrorEnum::UNKNOWN_MODULEID);
    }
    entry->isActive = false;
    return ERR_NONE;
}

UInt16 NcapServices::reportModules(UInt16 maxLen, UInt16 offset, UInt8Array *moduleIds) {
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

UInt16 NcapServices::getCommModule(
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

UInt16 NcapServices::registerModule(
    Comm        *lifecycle,
    NetComm     *commInterface,
    TechnologyId technologyId,
    _String      /*name*/,
    UInt8       *moduleId)
{
    CommModuleEntry *entry = findFreeEntry(registry_, IEEE1451_MAX_COMM_MODULES);
    if (entry == nullptr) {
        return ERR_MEMORY;
    }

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

UInt16 NcapServices::registerDestination(UInt8 moduleId, UUID *destId) {
    DestEntry *entry = nullptr;
    for (auto &e : destinations_) {
        if (!e.isActive) { entry = &e; break; }
    }
    if (entry == nullptr) {
        return ERR_MEMORY;
    }
    entry->moduleId  = moduleId;
    entry->destId    = makeDestId(nextDestId_++);
    entry->isActive  = true;
    *destId = entry->destId;
    return ERR_NONE;
}

UInt16 NcapServices::unRegisterDestination(UInt8 moduleId, UUID destId) {
    for (auto &e : destinations_) {
        if (e.isActive && e.moduleId == moduleId &&
            std::memcmp(&e.destId, &destId, sizeof(UUID)) == 0) {
            e.isActive = false;
            return ERR_NONE;
        }
    }
    return make_error_code(ErrorSource::LOCAL_0, ErrorEnum::UNKNOWN_DESTID);
}

UInt16 NcapServices::reportDestinations(UInt8 moduleId, UInt16 maxLen, UInt16 offset, UUIDArray *destinations) {
    UInt16 skip  = 0;
    UInt16 count = 0;
    for (const auto &e : destinations_) {
        if (!e.isActive || e.moduleId != moduleId) continue;
        if (skip < offset) { ++skip; continue; }
        if (count >= maxLen) break;
        destinations->data[count++] = e.destId;
    }
    destinations->length = count;
    return ERR_NONE;
}

UInt16 NcapServices::reportGroups(UInt8 /*moduleId*/, UInt16 /*maxLen*/, UInt16 /*offset*/, UInt16Array * /*groups*/) {
    return ERR_MCAST_NOT_SUP;
}

UInt16 NcapServices::reportGroupMembers(UInt8 /*moduleId*/, UInt16 /*groupId*/, UInt16 /*maxLen*/, UInt16 /*offset*/, UUIDArray * /*members*/) {
    return ERR_MCAST_NOT_SUP;
}

/* ------------------------------------------------------------------ */
/* NetReceive                                                           */
/* ------------------------------------------------------------------ */

UInt16 NcapServices::abort(UInt16 /*commId*/, UInt16 /*status*/) {
    return ERR_NONE;
}

UInt16 NcapServices::linkStatus(UInt16 /*commId*/, UInt8 /*errorCode*/) {
    /* Notification of a QoS violation or link failure (9.2.9.4).
     * The current UDP transport is best effort without QoS guarantees. Stub only. */
    return ERR_NONE;
}

/* ------------------------------------------------------------------ */
/* notifyMsg - handle messages sent by a TIM (AnyState fn=2/3/4) */
/*                                                                      */
/* Receive flow: */
/*   1451.X -> notifyMsg() -> readMsg() -> decode -> callback */
/* ------------------------------------------------------------------ */

UInt16 NcapServices::notifyMsg(
    UInt16   rcvCommId,
    _Boolean /*twoWay*/,
    UInt32   /*payloadLen*/,
    UInt32   /*cacheLen*/,
    UInt16   /*maxPayloadLen*/,
    UInt16   /*status*/)
{
    /* ----------------------------------------------------------------
     * 1. Get the communication interface
     * ---------------------------------------------------------------- */
    UInt8    moduleId = 0;
    NetComm *comm     = findActiveComm(&moduleId);
    if (comm == nullptr) return ERR_MEMORY;

    /* ----------------------------------------------------------------
     * 2. Receive the payload
     * ---------------------------------------------------------------- */
    OctetArray recvPayload = { sizeof(s_recvBuf), s_recvBuf };
    UInt32   actualLen = sizeof(s_recvBuf); /* IN/OUT of readMsg: in = maximum bytes to read */
    _Boolean last      = 0;

    UInt16 rc = comm->readMsg(rcvCommId, 0, &actualLen, &recvPayload, &last);
    if (get_error_enum(rc) != ErrorEnum::NO_ERROR) return rc;

    recvPayload.length = static_cast<UInt16>(actualLen);

    /* ----------------------------------------------------------------
     * 3. Decode the header and arguments
     * ---------------------------------------------------------------- */
    ArgumentArray inArgs = { IEEE1451_MAX_ARGS + 3, 0, s_inArgData };
    UInt8 classId = 0, fnId = 0, msgType = 0;
    Util::Codec codec;

    rc = codec.decodeXdcrMsgHeader(&recvPayload, &classId, &fnId, &msgType, &inArgs);
    if (get_error_enum(rc) != ErrorEnum::NO_ERROR) return rc;

    /* Handle notifications from TIMs only */
    if (classId != static_cast<UInt8>(CmdClass::ANY_STATE)) return ERR_ILLEGAL;
    if (msgType != static_cast<UInt8>(XdcrMsgType::TIM_ANNOUNCEMENT) &&
        msgType != static_cast<UInt8>(XdcrMsgType::TIM_NOTIFICATION)) {
        return ERR_ILLEGAL;
    }

    /* ----------------------------------------------------------------
     * 4. Route by fnId
     * ---------------------------------------------------------------- */
    switch (static_cast<AnyStateFn>(fnId)) {

    /* ----------------------------------------------------------------
     * AnyState fn=2 TIM Announcement
     * inArgs: [0]=timName, [1]=addressType, [2]=address, [3]=timId(OctetArray)
     * ---------------------------------------------------------------- */
    case AnyStateFn::TIM_ANNOUNCEMENT: {
        if (inArgs.length < 4) return ERR_ILLEGAL;

        /* Check the type of each field before reading its value */
        if (inArgs.data[0].type != TypeCode::STRING_TC)       return ERR_ILLEGAL;
        if (inArgs.data[1].type != TypeCode::UINT8_TC)        return ERR_ILLEGAL;
        if (inArgs.data[2].type != TypeCode::OCTET_ARRAY_TC)  return ERR_ILLEGAL;
        if (inArgs.data[3].type != TypeCode::OCTET_ARRAY_TC)  return ERR_ILLEGAL;

        const _String timName     = inArgs.data[0].valueString;
        const UInt8   addressType = inArgs.data[1].valueUInt8;
        const OctetArray address  = { inArgs.data[2].valueUInt8Array.length,
                                      inArgs.data[2].valueUInt8Array.data };
        const OctetArray timIdRaw = { inArgs.data[3].valueUInt8Array.length,
                                      inArgs.data[3].valueUInt8Array.data };

        if (timIdRaw.length < sizeof(UUID)) return ERR_ILLEGAL;

        UUID timId;
        std::memcpy(&timId, timIdRaw.data, sizeof(UUID));

        autoRegisterTim(timId, moduleId);

        if (cfg_.onTimAnnouncement) {
            cfg_.onTimAnnouncement(rcvCommId, &timId, timName, addressType, &address);
        }
        break;
    }

    /* ----------------------------------------------------------------
     * AnyState fn=3 TIM Heartbeat
     * inArgs: [0]=timName
     * ---------------------------------------------------------------- */
    case AnyStateFn::TIM_HEARTBEAT: {
        if (inArgs.length < 1) return ERR_ILLEGAL;

        const _String timName = inArgs.data[0].valueString;

        if (cfg_.onTimHeartbeat) {
            cfg_.onTimHeartbeat(rcvCommId, timName);
        }
        break;
    }

    /* ----------------------------------------------------------------
     * AnyState fn=4 TIM Departure
     * inArgs: [0]=timName, [1]=timId(OctetArray)
     * ---------------------------------------------------------------- */
    case AnyStateFn::TIM_DEPARTURE: {
        if (inArgs.length < 2) return ERR_ILLEGAL;

        const _String    timName  = inArgs.data[0].valueString;
        const OctetArray timIdRaw = { inArgs.data[1].valueUInt8Array.length,
                                      inArgs.data[1].valueUInt8Array.data };

        if (timIdRaw.length < sizeof(UUID)) return ERR_ILLEGAL;

        UUID timId;
        std::memcpy(&timId, timIdRaw.data, sizeof(UUID));

        autoUnregisterTim(timId);

        if (cfg_.onTimDeparture) {
            cfg_.onTimDeparture(&timId, timName);
        }
        break;
    }

    default:
        return ERR_ILLEGAL;
    }

    return ERR_NONE;
}

/* ------------------------------------------------------------------ */
/* notifyRsp - handle replies to commands sent by the NCAP */
/*                                                                      */
/* Receive flow: */
/*   1451.X -> notifyRsp() -> readRsp() -> decode -> onReply callback */
/* ------------------------------------------------------------------ */

UInt16 NcapServices::notifyRsp(
    UInt16   rcvCommId,
    UInt16   msgId,
    UInt32   /*payloadLen*/,
    UInt32   /*cacheLen*/,
    UInt16   /*maxPayloadLen*/,
    UInt16   /*status*/)
{
    /* ----------------------------------------------------------------
     * 1. Get the communication interface
     * ---------------------------------------------------------------- */
    NetComm *comm = findActiveComm(nullptr);
    if (comm == nullptr) return ERR_MEMORY;

    /* ----------------------------------------------------------------
     * 2. Receive the reply payload
     * ---------------------------------------------------------------- */
    OctetArray recvPayload = { sizeof(s_recvBuf), s_recvBuf };
    _Boolean last = 0;

    UInt16 rc = comm->readRsp(rcvCommId, 0, msgId,
                               sizeof(s_recvBuf), &recvPayload, &last);
    if (get_error_enum(rc) != ErrorEnum::NO_ERROR) return rc;

    /* ----------------------------------------------------------------
     * 3. Decode the header and arguments
     *    Reply MessageBody:
     *      [0] OctetArray timId
     *      [1] UInt16     channelId
     *      [2] UInt16     errorCode
     *      [3+] command-specific reply data
     * ---------------------------------------------------------------- */
    ArgumentArray rspArgs = { IEEE1451_MAX_ARGS + 3, 0, s_inArgData };
    UInt8 classId = 0, fnId = 0, msgType = 0;
    Util::Codec codec;

    rc = codec.decodeXdcrMsgHeader(&recvPayload, &classId, &fnId, &msgType, &rspArgs);
    if (get_error_enum(rc) != ErrorEnum::NO_ERROR) return rc;

    if (msgType != static_cast<UInt8>(XdcrMsgType::REPLY)) return ERR_ILLEGAL;
    if (rspArgs.length < 3) return ERR_ILLEGAL;

    const UInt16 errorCode = rspArgs.data[2].valueUInt16;

    /* ----------------------------------------------------------------
     * 4. Call the onReply callback
     * ---------------------------------------------------------------- */
    if (cfg_.onReply) {
        cfg_.onReply(classId, fnId, errorCode, &rspArgs);
    }

    return ERR_NONE;
}

/* ------------------------------------------------------------------ */
/* sendCommand - send a command to a TIM and wait for the reply */
/* ------------------------------------------------------------------ */

UInt16 NcapServices::sendCommand(
    UUID                     timId,
    UInt8                    classId,
    UInt8                    fnId,
    UInt16                   channelId,
    const ArgumentArray     *inArgs,
    ArgumentArray           *outArgs,
    UInt8                   *valueBuf,
    UInt16                   valueBufLen)
{
    /* ----------------------------------------------------------------
     * 1. Get the NetComm for timId
     *    Look up the moduleId of timId in destinations_ and
     *    get the commInterface from registry_.
     * ---------------------------------------------------------------- */
    UInt8 moduleId = 0;
    bool found = false;
    for (const auto &e : destinations_) {
        if (e.isActive &&
            std::memcmp(&e.destId, &timId, sizeof(UUID)) == 0) {
            moduleId = e.moduleId;
            found = true;
            break;
        }
    }
    if (!found) return make_error_code(ErrorSource::LOCAL_0, ErrorEnum::UNKNOWN_DESTID);

    NetComm *comm = nullptr;
    for (const auto &r : registry_) {
        if (r.isActive && r.moduleId == moduleId) {
            comm = r.commInterface;
            break;
        }
    }
    if (comm == nullptr) return ERR_MEMORY;

    /* Allocate the per-call work area from the heap. The unique_ptr destructor
     * frees it on every return path (so that concurrent calls from several
     * tasks do not mix up their buffers). */
    std::unique_ptr<SendCommandWorkspace> ws(new (std::nothrow) SendCommandWorkspace());
    if (!ws) return ERR_MEMORY;

    /* ----------------------------------------------------------------
     * 2. Open a communication channel
     * ---------------------------------------------------------------- */
    UInt16 maxPayload = 0, commId = 0;
    UInt16 rc = comm->open(timId, true, &maxPayload, &commId);
    if (get_error_enum(rc) != ErrorEnum::NO_ERROR) return rc;

    /* ----------------------------------------------------------------
     * 3. Build the ArgumentArray of the message body
     *    [0] OctetArray timId (16B UUID)
     *    [1] UInt16     channelId
     *    [2+] command-specific arguments
     * ---------------------------------------------------------------- */
    std::memcpy(ws->timIdBuf, &timId, sizeof(UUID));

    ArgumentArray msgArgs = { IEEE1451_MAX_ARGS + 2, 0, ws->cmdArgData };

    ws->cmdArgData[0] = Argument{};
    ws->cmdArgData[0].index           = 0;
    ws->cmdArgData[0].name            = { 0, nullptr };
    ws->cmdArgData[0].type            = TypeCode::OCTET_ARRAY_TC;
    ws->cmdArgData[0].valueUInt8Array = { sizeof(UUID), ws->timIdBuf };

    ws->cmdArgData[1] = Argument{};
    ws->cmdArgData[1].index      = 1;
    ws->cmdArgData[1].name       = { 0, nullptr };
    ws->cmdArgData[1].type       = TypeCode::UINT16_TC;
    ws->cmdArgData[1].valueUInt16 = channelId;

    UInt16 extraCount = 0;
    if (inArgs && inArgs->length > 0) {
        extraCount = (inArgs->length < IEEE1451_MAX_ARGS) ? inArgs->length
                                                          : IEEE1451_MAX_ARGS;
        for (UInt16 i = 0; i < extraCount; ++i) {
            ws->cmdArgData[2 + i]       = inArgs->data[i];
            ws->cmdArgData[2 + i].index = static_cast<UInt16>(2 + i);
        }
    }
    msgArgs.length = static_cast<UInt16>(2 + extraCount);

    /* ----------------------------------------------------------------
     * 4. Encode the message and send it
     * ---------------------------------------------------------------- */
    OctetArray payload = { sizeof(ws->sendBuf), ws->sendBuf };
    Util::Codec codec;

    rc = codec.encodeXdcrMsgHeader(classId, fnId,
                                    static_cast<UInt8>(XdcrMsgType::COMMAND),
                                    &msgArgs, &payload);
    if (get_error_enum(rc) != ErrorEnum::NO_ERROR) { comm->close(commId); return rc; }

    /* Issue a msgId for this request. The same value is passed to writeMsg and
     * readRsp so that the NetComm implementation (dispatch) accepts only the reply
     * with this msgId. fetch_add is atomic, so concurrent callers never get the same value. */
    UInt16 msgId = s_nextMsgId.fetch_add(1, std::memory_order_relaxed);
    if (msgId == 0) {  /* 0 means "unused" and is skipped; only happens on wrap-around */
        msgId = s_nextMsgId.fetch_add(1, std::memory_order_relaxed);
    }

    rc = comm->writeMsg(commId, 0, payload, true, msgId);
    if (get_error_enum(rc) != ErrorEnum::NO_ERROR) { comm->close(commId); return rc; }

    /* ----------------------------------------------------------------
     * 5. Receive the reply (blocking)
     * ---------------------------------------------------------------- */
    OctetArray rspPayload = { sizeof(ws->rspBuf), ws->rspBuf };
    _Boolean last = 0;

    /* timeout = 10000 ms. The longest script, SCD41 measure_single_shot, takes 1350 ms
     * (datasheet Table 28), which leaves enough margin including the radio round trip.
     * Some communication modules treat 0 as "wait forever", which risks hanging. */
    rc = comm->readRsp(commId, 10000, msgId, sizeof(ws->rspBuf), &rspPayload, &last);
    if (get_error_enum(rc) != ErrorEnum::NO_ERROR) {
        comm->close(commId);
        return rc;
    }
    /* Close after decoding.
     * payload->data returned by readRsp points into ch->rx_buf, so decoding after
     * close() -> free(rx_buf) would be a use-after-free. */

    /* ----------------------------------------------------------------
     * 6. Decode the reply
     *    [0] timId, [1] channelId, [2] errorCode, [3+] data
     * ---------------------------------------------------------------- */
    ArgumentArray rspArgs = { IEEE1451_MAX_ARGS + 3, 0, ws->rspArgData };
    UInt8 rClassId = 0, rFnId = 0, rMsgType = 0;

    rc = codec.decodeXdcrMsgHeader(&rspPayload, &rClassId, &rFnId,
                                    &rMsgType, &rspArgs);
    /* Decoding is zero-copy, so pointers in rspArgs still point into rx_buf.
     * Freeing rx_buf with close() is delayed until the copy to outArgs is done. */
    if (get_error_enum(rc) != ErrorEnum::NO_ERROR) { comm->close(commId); return rc; }

    if (rMsgType != static_cast<UInt8>(XdcrMsgType::REPLY)) { comm->close(commId); return ERR_ILLEGAL; }
    if (rspArgs.length < 3) { comm->close(commId); return ERR_ILLEGAL; }

    const UInt16 errorCode = rspArgs.data[2].valueUInt16;
    if (get_error_enum(errorCode) != ErrorEnum::NO_ERROR) { comm->close(commId); return errorCode; }

    /* ----------------------------------------------------------------
     * 7. Copy the command-specific reply data to outArgs
     * ---------------------------------------------------------------- */
    if (outArgs && outArgs->data && rspArgs.length > 3) {
        UInt16 count = static_cast<UInt16>(rspArgs.length - 3);
        if (count > outArgs->capacity) count = outArgs->capacity;
        /* If valueBuf is given, variable-length values are copied to the caller's buffer.
         * Without it, ws->outValueBuf is freed on return, so a caller that reads
         * variable-length values after the call must pass valueBuf. */
        UInt8 *const vbuf    = valueBuf ? valueBuf : ws->outValueBuf;
        const UInt16 vbufLen = valueBuf ? valueBufLen
                                        : static_cast<UInt16>(sizeof(ws->outValueBuf));
        UInt16 value_pos = 0;
        for (UInt16 i = 0; i < count; ++i) {
            if (!copyValueArg(&outArgs->data[i], &rspArgs.data[3 + i],
                              vbuf, vbufLen, &value_pos)) {
                outArgs->length = 0;
                comm->close(commId);
                return ERR_MEMORY;
            }
            outArgs->data[i].index = i;
        }
        outArgs->length = count;
    }

    /* Release only after every reference into rx_buf has been copied to outArgs */
    comm->close(commId);
    return ERR_NONE;
}

/* ------------------------------------------------------------------ */
/* private helpers                                                      */
/* ------------------------------------------------------------------ */

NetComm *NcapServices::findActiveComm(UInt8 *moduleIdOut) {
    for (int i = 0; i < IEEE1451_MAX_COMM_MODULES; ++i) {
        if (registry_[i].isActive) {
            if (moduleIdOut) *moduleIdOut = registry_[i].moduleId;
            return registry_[i].commInterface;
        }
    }
    return nullptr;
}

void NcapServices::autoRegisterTim(const UUID &timId, UInt8 moduleId) {
    /* Already registered: update moduleId and return */
    for (auto &e : destinations_) {
        if (e.isActive && std::memcmp(&e.destId, &timId, sizeof(UUID)) == 0) {
            e.moduleId = moduleId;
            return;
        }
    }
    /* Register in a free slot.
     * sendCommand() reads destinations_ concurrently from other tasks, so set
     * isActive last. Setting it first could expose an entry whose moduleId/destId
     * are still being written. */
    for (auto &e : destinations_) {
        if (!e.isActive) {
            e.moduleId = moduleId;
            e.destId   = timId;
            e.isActive = true;
            return;
        }
    }
    /* No free slot: ignore (destinations_ is full) */
}

void NcapServices::autoUnregisterTim(const UUID &timId) {
    for (auto &e : destinations_) {
        if (e.isActive && std::memcmp(&e.destId, &timId, sizeof(UUID)) == 0) {
            e.isActive = false;
            return;
        }
    }
}

} // namespace IEEE1451Dot0