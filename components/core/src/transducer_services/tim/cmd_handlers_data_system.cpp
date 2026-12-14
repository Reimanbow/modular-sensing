/**
 * @file transducer_services/tim/cmd_handlers_data_system.cpp
 * @brief Handlers for sensor data reads, TC state transitions and TIM system operations
 *
 * XdcrOperate class (classId=3):
 *   fn=1: Read TransducerChannel data-set segment
 *
 * XdcrEither class (classId=4):
 *   fn=1: TransducerChannel Operate
 *   fn=2: TransducerChannel Idle
 *   fn=4: Read TransducerChannel trigger state
 *   fn=7: Read AddressGroup assignment
 *
 * TIMActive class (classId=6):
 *   fn=1: Read TIM version
 *   fn=3: Store operational setup
 *   fn=4: Recall operational setup
 *   fn=5: Read IEEE 1451.0 Version
 *   fn=6: Transducer event notification subscription (stub)
 *   fn=7: Set transducer event threshold (stub)
 *
 * AnyState class (classId=7):
 *   fn=1: Reset
 */
#include "cmd_handlers_internal.h"

namespace IEEE1451Dot0 {

using namespace Args;

/* Sensor data buffer returned by XdcrOperate fn=1 Read data-set segment */
static UInt8 s_dataReadBuf[IEEE1451_MAX_PAYLOAD_SIZE];

/*============================================================================
 * XdcrOperate fn=1: Read TransducerChannel data-set segment
 *
 * Command body (Table 88):
 *   inArgs[2] UInt32 dataSetOffset
 *
 * Reply body (Table 89):
 *   outArgs[0] UInt32      readSensorOffset
 *   outArgs[1] UInt8       timestampFlag    (0 = no timestamp)
 *   outArgs[2] OctetArray  readSensorData
 *
 * NOTE: CommandRejected is returned if the channel is not TC_STATE_OPERATING.
 *============================================================================*/
UInt16 handleReadDataSetSeg(
    const HandlerContext *ctx,
    UInt16                channelId,
    const ArgumentArray  *inArgs,
    ArgumentArray        *outArgs)
{
    if (outArgs == nullptr || outArgs->data == nullptr || outArgs->capacity < 3) return ERR_MEMORY;

    /* Check channelId (spec: channelId > 0 required) */
    if (channelId == 0 || channelId > ctx->numChannels) {
        ctx->timStatus->setBits(STATUS_BIT_COMMAND_REJECTED);
        return ERR_ILLEGAL;
    }

    /* Reject unless TC_STATE_OPERATING */
    if (ctx->channelStates[channelId - 1] != TC_STATE_OPERATING) {
        ctx->channelStatus[channelId - 1].setBits(STATUS_BIT_COMMAND_REJECTED);
        return ERR_ILLEGAL;
    }

    if (ctx->readChannel == nullptr) return ERR_ILLEGAL;

    const UInt32 offset = (inArgs != nullptr && inArgs->length >= BODY_IDX_CMD_START + 1)
        ? inArgs->data[BODY_IDX_CMD_START].valueUInt32 : 0;

    /* This TIM always returns the whole data set at once (Unbuffered/Immediate design).
     * offset > 0 asks for a second or later segment, but the data was already returned,
     * so a zero-length segment is returned to tell the NCAP that the data set ended. */
    if (offset > 0) {
        outArgs->data[0] = makeUInt32Arg(0, offset);
        outArgs->data[1] = makeUInt8Arg (1, 0);
        Argument &empty       = outArgs->data[2];
        empty.index           = 2;
        empty.name            = { 0, nullptr };
        empty.type            = TypeCode::OCTET_ARRAY_TC;
        empty.valueUInt8Array = { 0, nullptr };
        outArgs->length = 3;
        return ERR_NONE;
    }

    OctetArray block = { sizeof(s_dataReadBuf), s_dataReadBuf };
    UInt16 result = ctx->readChannel(static_cast<UInt8>(channelId), &block);
    if (result != ERR_NONE) return result;

    outArgs->data[0] = makeUInt32Arg(0, 0);
    outArgs->data[1] = makeUInt8Arg (1, 0);     /* timestampFlag = 0 (no timestamp) */

    Argument &data       = outArgs->data[2];
    data.index           = 2;
    data.name            = { 0, nullptr };
    data.type            = TypeCode::OCTET_ARRAY_TC;
    data.valueUInt8Array = { block.length, block.data };

    outArgs->length = 3;
    return ERR_NONE;
}

/*============================================================================
 * XdcrEither fn=1: TransducerChannel Operate
 *
 * Moves the TransducerChannel from Idle to Operating.
 * Ignored if it is already Operating (no error).
 * Command/Reply body: none
 *============================================================================*/
UInt16 handleXdcrOperate(
    const HandlerContext *ctx,
    UInt16                channelId,
    const ArgumentArray  *,
    ArgumentArray        *)
{
    if (channelId == 0 || channelId > ctx->numChannels) {
        ctx->timStatus->setBits(STATUS_BIT_COMMAND_REJECTED);
        return ERR_ILLEGAL;
    }
    if (ctx->channelStates[channelId - 1] == TC_STATE_OPERATING) return ERR_NONE;
    if (ctx->operateChannel != nullptr) {
        UInt16 rc = ctx->operateChannel(static_cast<UInt8>(channelId));
        if (rc != ERR_NONE) return rc;
    }
    ctx->channelStates[channelId - 1] = TC_STATE_OPERATING;
    return ERR_NONE;
}

/*============================================================================
 * XdcrEither fn=2: TransducerChannel Idle
 *
 * Moves the TransducerChannel from Operating to Idle.
 * Ignored if it is already Idle (no error).
 * Command/Reply body: none
 *============================================================================*/
UInt16 handleXdcrIdle(
    const HandlerContext *ctx,
    UInt16                channelId,
    const ArgumentArray  *,
    ArgumentArray        *)
{
    if (channelId == 0 || channelId > ctx->numChannels) {
        ctx->timStatus->setBits(STATUS_BIT_COMMAND_REJECTED);
        return ERR_ILLEGAL;
    }
    if (ctx->channelStates[channelId - 1] == TC_STATE_IDLE) return ERR_NONE;
    if (ctx->idleChannel != nullptr) {
        UInt16 rc = ctx->idleChannel(static_cast<UInt8>(channelId));
        if (rc != ERR_NONE) return rc;
    }
    ctx->channelStates[channelId - 1] = TC_STATE_IDLE;
    return ERR_NONE;
}

/*============================================================================
 * XdcrEither fn=4: Read TransducerChannel trigger state
 *
 * Triggering is not implemented in this project, so false is always returned.
 * Reply body: outArgs[0] Boolean trigState = false
 *============================================================================*/
UInt16 handleReadTrigState(
    const HandlerContext *,
    UInt16               /*channelId*/,
    const ArgumentArray  *,
    ArgumentArray        *outArgs)
{
    if (outArgs == nullptr || outArgs->data == nullptr || outArgs->capacity < 1) return ERR_MEMORY;
    outArgs->data[0] = makeBooleanArg(0, 0);  /* triggering not supported */
    outArgs->length  = 1;
    return ERR_NONE;
}

/*============================================================================
 * XdcrEither fn=7: Read AddressGroup assignment
 *
 * AddressGroup is not used in this project, so 0 (unassigned) is always returned.
 * Reply body: outArgs[0] UInt16 grpAssignment = 0
 *============================================================================*/
UInt16 handleReadGrpAssign(
    const HandlerContext *,
    UInt16               /*channelId*/,
    const ArgumentArray  *,
    ArgumentArray        *outArgs)
{
    if (outArgs == nullptr || outArgs->data == nullptr || outArgs->capacity < 1) return ERR_MEMORY;
    outArgs->data[0] = makeUInt16Arg(0, 0);  /* not assigned to any AddressGroup */
    outArgs->length  = 1;
    return ERR_NONE;
}

/*============================================================================
 * TIMActive fn=1: Read TIM version
 *
 * Reply body (Table 96): outArgs[0] UInt16 timVersion
 *============================================================================*/
UInt16 handleReadTimVersion(
    const HandlerContext *ctx,
    UInt16                /*channelId*/,
    const ArgumentArray  *,
    ArgumentArray        *outArgs)
{
    if (outArgs == nullptr || outArgs->data == nullptr || outArgs->capacity < 1) return ERR_MEMORY;
    outArgs->data[0] = makeUInt16Arg(0, ctx->timVersion);
    outArgs->length  = 1;
    return ERR_NONE;
}

/*============================================================================
 * TIMActive fn=3: Store operational setup
 *
 * Command body (Table 96): inArgs[2] UInt8 slotId
 * Reply body: none
 *
 * Serialized state format:
 *   byte[0]    sEProtocol (0=false, 1=true)
 *   byte[1..N] channelStates[0..numChannels-1] (TC_STATE_IDLE=0, TC_STATE_OPERATING=1)
 *============================================================================*/
UInt16 handleStoreSetup(
    const HandlerContext *ctx,
    UInt16                /*channelId*/,
    const ArgumentArray  *inArgs,
    ArgumentArray        *)
{
    if (ctx->storeSetup == nullptr) return ERR_ILLEGAL;
    if (inArgs == nullptr || inArgs->length < BODY_IDX_CMD_START + 1) return ERR_MEMORY;

    const UInt8 slotId = inArgs->data[BODY_IDX_CMD_START].valueUInt8;

    /* Serialize the state */
    static UInt8 s_stateBuf[1 + IEEE1451_MAX_TRANSDUCER_CHANNELS];
    s_stateBuf[0] = *ctx->sEProtocol ? 1u : 0u;
    for (UInt8 i = 0; i < ctx->numChannels && i < IEEE1451_MAX_TRANSDUCER_CHANNELS; ++i) {
        s_stateBuf[1 + i] = (ctx->channelStates[i] == TC_STATE_OPERATING) ? 1u : 0u;
    }
    const UInt16 stateLen = static_cast<UInt16>(1 + ctx->numChannels);

    return ctx->storeSetup(slotId, s_stateBuf, stateLen);
}

/*============================================================================
 * TIMActive fn=4: Recall operational setup
 *
 * Command body (Table 96): inArgs[2] UInt8 slotId
 * Reply body: none
 *============================================================================*/
UInt16 handleRecallSetup(
    const HandlerContext *ctx,
    UInt16                /*channelId*/,
    const ArgumentArray  *inArgs,
    ArgumentArray        *)
{
    if (ctx->recallSetup == nullptr) return ERR_ILLEGAL;
    if (inArgs == nullptr || inArgs->length < BODY_IDX_CMD_START + 1) return ERR_MEMORY;

    const UInt8 slotId = inArgs->data[BODY_IDX_CMD_START].valueUInt8;

    static UInt8 s_stateBuf[1 + IEEE1451_MAX_TRANSDUCER_CHANNELS];
    UInt16 stateLen = sizeof(s_stateBuf);

    UInt16 result = ctx->recallSetup(slotId, s_stateBuf, &stateLen);
    if (result != ERR_NONE) return result;

    /* Deserialize and restore the state */
    if (stateLen >= 1) {
        *ctx->sEProtocol = (s_stateBuf[0] != 0);
    }
    for (UInt8 i = 0; i < ctx->numChannels && (1 + i) < stateLen; ++i) {
        ctx->channelStates[i] = (s_stateBuf[1 + i] != 0) ? TC_STATE_OPERATING : TC_STATE_IDLE;
    }
    return ERR_NONE;
}

/*============================================================================
 * TIMActive fn=5: Read IEEE 1451.0 Version
 *
 * Reply body (Table 96, Table 97):
 *   outArgs[0] UInt8 standardVersion = 2 (2024 edition)
 *============================================================================*/
UInt16 handleReadIeeeVersion(
    const HandlerContext *,
    UInt16                /*channelId*/,
    const ArgumentArray  *,
    ArgumentArray        *outArgs)
{
    if (outArgs == nullptr || outArgs->data == nullptr || outArgs->capacity < 1) return ERR_MEMORY;
    /* Table 97: 2 = Version 2 (2024 version) */
    static constexpr UInt8 IEEE1451_0_STD_VER = 2u;
    outArgs->data[0] = makeUInt8Arg(0, IEEE1451_0_STD_VER);
    outArgs->length  = 1;
    return ERR_NONE;
}

/*============================================================================
 * TIMActive fn=6: Transducer event notification (subscription)
 *
 * This project uses sEProtocol=false and no event notifications,
 * so this stub returns subscriptionId=0.
 *
 * Reply body: outArgs[0] UInt16 subscriptionId = 0
 *============================================================================*/
UInt16 handleEventNotifSub(
    const HandlerContext *,
    UInt16                /*channelId*/,
    const ArgumentArray  *,
    ArgumentArray        *outArgs)
{
    if (outArgs == nullptr || outArgs->data == nullptr || outArgs->capacity < 1) return ERR_MEMORY;
    outArgs->data[0] = makeUInt16Arg(0, 0);  /* subscriptionId = 0 (unused) */
    outArgs->length  = 1;
    return ERR_NONE;
}

/*============================================================================
 * TIMActive fn=7: Set transducer event threshold
 *
 * This project uses no event notifications, so this stub accepts and ignores it.
 * Reply: none
 *============================================================================*/
UInt16 handleSetEventThresh(
    const HandlerContext *,
    UInt16                /*channelId*/,
    const ArgumentArray  *,
    ArgumentArray        *)
{
    return ERR_NONE;
}

/*============================================================================
 * AnyState fn=1: Reset
 *
 * Returns the TIM and every TransducerChannel to the initial state (11.2.8.1).
 * Command/Reply body: none
 *
 * Order:
 *   1. Reset the software state (channelStates=IDLE, sEProtocol=false)
 *   2. Call the ctx->reset() callback (skipped if nullptr)
 *      It normally does not return (ESP32: esp_restart())
 *============================================================================*/
UInt16 handleReset(
    const HandlerContext *ctx,
    UInt16                /*channelId*/,
    const ArgumentArray  *,
    ArgumentArray        *)
{
    /* Reset the software state */
    *ctx->sEProtocol = false;
    for (UInt8 i = 0; i < ctx->numChannels; ++i) {
        ctx->channelStates[i] = TC_STATE_IDLE;
    }

    /* Hardware reset (normally does not return) */
    if (ctx->reset != nullptr) {
        ctx->reset();
    }

    return ERR_NONE;
}

} // namespace IEEE1451Dot0