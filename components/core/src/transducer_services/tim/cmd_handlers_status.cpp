/**
 * @file transducer_services/tim/cmd_handlers_status.cpp
 * @brief Status register and SEProtocol handlers (IEEE 1451.0-2024, fn=5-12)
 *
 * CommonCmd class (classId=1):
 *   fn=5:  Run self-test
 *   fn=6:  Write Service Request Mask
 *   fn=7:  Read Service Request Mask
 *   fn=8:  Read Status-Event Register
 *   fn=9:  Read Status-Condition Register
 *   fn=10: Clear Status-Event Register
 *   fn=11: Write Status-Event Protocol State
 *   fn=12: Read Status-Event Protocol State
 */
#include "cmd_handlers_internal.h"

namespace IEEE1451Dot0 {

using namespace Args;

/*============================================================================
 * fn=5: Run self-test
 *
 * Command body (Table 71):
 *   inArgs[2] UInt8 test2Run  (Table 79: 0=ConfidenceTest, 1=TestAll, 2-255=manufacturer defined)
 *
 * Reply: none (not required)
 *
 * NOTE: the hardware-dependent part is provided by the HandlerContext::runSelfTest callback.
 *       If nullptr, ILLEGAL_MODE is returned as unsupported.
 *============================================================================*/
UInt16 handleRunSelfTest(
    const HandlerContext *ctx,
    UInt16                /*channelId*/,
    const ArgumentArray  *inArgs,
    ArgumentArray        *)
{
    if (ctx->runSelfTest == nullptr) return ERR_ILLEGAL;
    if (inArgs == nullptr || inArgs->length < BODY_IDX_CMD_START + 1) return ERR_MEMORY;

    const UInt8 testId = inArgs->data[BODY_IDX_CMD_START].valueUInt8;
    return ctx->runSelfTest(testId);
}

/*============================================================================
 * fn=6: Write Service Request Mask
 *
 * Command body: inArgs[2] UInt32 sRMask
 * Reply: none
 *============================================================================*/
UInt16 handleWriteSRMask(
    const HandlerContext *ctx,
    UInt16                channelId,
    const ArgumentArray  *inArgs,
    ArgumentArray        *)
{
    if (inArgs == nullptr || inArgs->length < BODY_IDX_CMD_START + 1) return ERR_MEMORY;
    getSR(ctx, channelId)->writeSrvReqMask(inArgs->data[BODY_IDX_CMD_START].valueUInt32);
    return ERR_NONE;
}

/*============================================================================
 * fn=7: Read Service Request Mask
 *
 * Reply body: outArgs[0] UInt32 sRMask
 *============================================================================*/
UInt16 handleReadSRMask(
    const HandlerContext *ctx,
    UInt16                channelId,
    const ArgumentArray  *,
    ArgumentArray        *outArgs)
{
    if (outArgs == nullptr || outArgs->data == nullptr || outArgs->capacity < 1) return ERR_MEMORY;
    outArgs->data[0] = makeUInt32Arg(0, getSR(ctx, channelId)->readSrvReqMask());
    outArgs->length  = 1;
    return ERR_NONE;
}

/*============================================================================
 * fn=8: Read Status-Event Register
 *
 * Reply body: outArgs[0] UInt32 sERegister
 * NOTE: reading also clears the event register (read-clear)
 *============================================================================*/
UInt16 handleReadSEReg(
    const HandlerContext *ctx,
    UInt16                channelId,
    const ArgumentArray  *,
    ArgumentArray        *outArgs)
{
    if (outArgs == nullptr || outArgs->data == nullptr || outArgs->capacity < 1) return ERR_MEMORY;
    outArgs->data[0] = makeUInt32Arg(0, getSR(ctx, channelId)->readEvent());
    outArgs->length  = 1;
    return ERR_NONE;
}

/*============================================================================
 * fn=9: Read Status-Condition Register
 *
 * Reply body: outArgs[0] UInt32 sCRegister
 *============================================================================*/
UInt16 handleReadSCReg(
    const HandlerContext *ctx,
    UInt16                channelId,
    const ArgumentArray  *,
    ArgumentArray        *outArgs)
{
    if (outArgs == nullptr || outArgs->data == nullptr || outArgs->capacity < 1) return ERR_MEMORY;
    outArgs->data[0] = makeUInt32Arg(0, getSR(ctx, channelId)->readCondition());
    outArgs->length  = 1;
    return ERR_NONE;
}

/*============================================================================
 * fn=10: Clear Status-Event Register
 *
 * Reply: none
 *============================================================================*/
UInt16 handleClearSEReg(
    const HandlerContext *ctx,
    UInt16                channelId,
    const ArgumentArray  *,
    ArgumentArray        *)
{
    getSR(ctx, channelId)->clearEvent();
    return ERR_NONE;
}

/*============================================================================
 * fn=11: Write Status-Event Protocol State
 *
 * Command body: inArgs[2] Boolean sEProtocol
 * Reply: none
 *
 * sEProtocol=true: the TIM sends notifications on status events by itself
 * sEProtocol=false: OnlyWhenCommanded (the design of this project)
 *============================================================================*/
UInt16 handleWriteSEProto(
    const HandlerContext *ctx,
    UInt16                /*channelId*/,
    const ArgumentArray  *inArgs,
    ArgumentArray        *)
{
    if (inArgs == nullptr || inArgs->length < BODY_IDX_CMD_START + 1) return ERR_MEMORY;
    *ctx->sEProtocol = (inArgs->data[BODY_IDX_CMD_START].valueBoolean != 0);
    return ERR_NONE;
}

/*============================================================================
 * fn=12: Read Status-Event Protocol State
 *
 * Reply body: outArgs[0] Boolean sEProtocol
 *============================================================================*/
UInt16 handleReadSEProto(
    const HandlerContext *ctx,
    UInt16                /*channelId*/,
    const ArgumentArray  *,
    ArgumentArray        *outArgs)
{
    if (outArgs == nullptr || outArgs->data == nullptr || outArgs->capacity < 1) return ERR_MEMORY;
    outArgs->data[0] = makeBooleanArg(0, *ctx->sEProtocol ? 1u : 0u);
    outArgs->length  = 1;
    return ERR_NONE;
}

} // namespace IEEE1451Dot0