/**
 * @file transducer_services/tim/cmd_handlers_discovery.cpp
 * @brief TIM / Transducer discovery handlers (IEEE 1451.0-2024, fn=13-14)
 *
 * CommonCmd class (classId=1):
 *   fn=13: TIM discovery
 *   fn=14: Transducer discovery
 */
#include "cmd_handlers_internal.h"

namespace IEEE1451Dot0 {

using namespace Args;

/*============================================================================
 * fn=13: TIM discovery
 *
 * Reply body: outArgs[0] String timName
 *============================================================================*/
UInt16 handleTimDiscovery(
    const HandlerContext *ctx,
    UInt16                /*channelId*/,
    const ArgumentArray  *,
    ArgumentArray        *outArgs)
{
    if (outArgs == nullptr || outArgs->data == nullptr || outArgs->capacity < 1) return ERR_MEMORY;
    outArgs->data[0] = makeStringArg(0, ctx->timName);
    outArgs->length  = 1;
    return ERR_NONE;
}

/*============================================================================
 * fn=14: Transducer discovery
 *
 * Reply body (Table 71):
 *   outArgs[0] UInt8       numOfTransducerChannels
 *   outArgs[1] UInt8Array  transducerChannelIds
 *   outArgs[2] StringArray transducerChannelNames
 *============================================================================*/
UInt16 handleXdcrDiscovery(
    const HandlerContext *ctx,
    UInt16                /*channelId*/,
    const ArgumentArray  *,
    ArgumentArray        *outArgs)
{
    if (outArgs == nullptr || outArgs->data == nullptr || outArgs->capacity < 3) return ERR_MEMORY;

    outArgs->data[0] = makeUInt8Arg(0, ctx->numChannels);

    Argument &ids   = outArgs->data[1];
    ids.index       = 1;
    ids.name        = { 0, nullptr };
    ids.type        = TypeCode::UINT8_ARRAY_TC;
    ids.valueUInt8Array = { ctx->numChannels, ctx->channelIds };

    Argument &names = outArgs->data[2];
    names.index     = 2;
    names.name      = { 0, nullptr };
    names.type      = TypeCode::STRING_ARRAY_TC;
    names.valueStringArray = { ctx->numChannels, ctx->channelNames };

    outArgs->length = 3;
    return ERR_NONE;
}

} // namespace IEEE1451Dot0