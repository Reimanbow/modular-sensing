/**
 * @file transducer_services/tim/cmd_handlers_teds.cpp
 * @brief TEDS handlers (IEEE 1451.0-2024 Table 70/71, fn=1-4)
 *
 * CommonCmd class (classId=1):
 *   fn=1: Query TEDS
 *   fn=2: Read TEDS segment
 *   fn=3: Write TEDS segment
 *   fn=4: Update TEDS
 */
#include "cmd_handlers_internal.h"

namespace IEEE1451Dot0 {

using namespace Args;

/* Static buffer for data returned by fn=2 Read TEDS segment (single task) */
static UInt8 s_tedsReadBuf[IEEE1451_MAX_TEDS_SIZE];

/*============================================================================
 * fn=1: Query TEDS
 *
 * Command body (Table 71):
 *   inArgs[2] UInt8 tEDSAccessCode  (Table 72)
 *
 * Reply body (Table 71 / Table 73):
 *   outArgs[0] UInt8  tEDSAttrib   (Table 74)
 *   outArgs[1] UInt8  tEDSStatus   (Table 75)
 *   outArgs[2] UInt32 tEDSSize
 *   outArgs[3] UInt16 tEDSCkSum
 *   outArgs[4] UInt32 maxTEDSSize
 *============================================================================*/
UInt16 handleQueryTeds(
    const HandlerContext *ctx,
    UInt16                channelId,
    const ArgumentArray  *inArgs,
    ArgumentArray        *outArgs)
{
    if (inArgs == nullptr || inArgs->length < BODY_IDX_CMD_START + 1) return ERR_MEMORY;
    if (outArgs == nullptr || outArgs->data == nullptr || outArgs->capacity < 5) return ERR_MEMORY;

    const UInt8 accessCode = inArgs->data[BODY_IDX_CMD_START].valueUInt8;

    UInt8  attrib = 0, status = 0;
    UInt32 size = 0, maxSize = 0;
    UInt16 cksum = 0;

    UInt16 result = ctx->tedsStore->queryTeds(
        accessCode, channelId, &attrib, &status, &size, &cksum, &maxSize);
    if (result != ERR_NONE) return result;

    outArgs->data[0] = makeUInt8Arg (0, attrib);
    outArgs->data[1] = makeUInt8Arg (1, status);
    outArgs->data[2] = makeUInt32Arg(2, size);
    outArgs->data[3] = makeUInt16Arg(3, cksum);
    outArgs->data[4] = makeUInt32Arg(4, maxSize);
    outArgs->length  = 5;
    return ERR_NONE;
}

/*============================================================================
 * fn=2: Read TEDS segment
 *
 * Command body (Table 71):
 *   inArgs[2] UInt8      tEDSAccessCode
 *   inArgs[3] UInt32     tEDSOffset
 *   inArgs[4] OctetArray rawTEDSBlock  (length = requested bytes, data empty)
 *
 * Reply body:
 *   outArgs[0] UInt32     tEDSOffset
 *   outArgs[1] OctetArray rawTEDSBlock (data actually read)
 *============================================================================*/
UInt16 handleReadTedsSeg(
    const HandlerContext *ctx,
    UInt16                channelId,
    const ArgumentArray  *inArgs,
    ArgumentArray        *outArgs)
{
    if (inArgs == nullptr || inArgs->length < BODY_IDX_CMD_START + 2) return ERR_MEMORY;
    if (outArgs == nullptr || outArgs->data == nullptr || outArgs->capacity < 2) return ERR_MEMORY;

    const UInt8  accessCode = inArgs->data[BODY_IDX_CMD_START].valueUInt8;
    const UInt32 offset     = inArgs->data[BODY_IDX_CMD_START + 1].valueUInt32;

    /* Requested bytes: the length of inArgs[4] if it is an OCTET_ARRAY_TC.
     * The type is checked; with a wrong type the default (whole buffer) is used. */
    UInt16 requestLen = sizeof(s_tedsReadBuf);
    if (inArgs->length >= BODY_IDX_CMD_START + 3 &&
        inArgs->data[BODY_IDX_CMD_START + 2].type == TypeCode::OCTET_ARRAY_TC) {
        UInt16 req = inArgs->data[BODY_IDX_CMD_START + 2].valueUInt8Array.length;
        if (req > 0 && req <= sizeof(s_tedsReadBuf)) requestLen = req;
    }

    OctetArray block = { requestLen, s_tedsReadBuf };
    UInt16 result = ctx->tedsStore->readTedsSegment(accessCode, channelId, offset, &block);
    if (result != ERR_NONE) return result;

    outArgs->data[0] = makeUInt32Arg(0, offset);

    Argument &seg       = outArgs->data[1];
    seg.index           = 1;
    seg.name            = { 0, nullptr };
    seg.type            = TypeCode::OCTET_ARRAY_TC;
    seg.valueUInt8Array = { block.length, block.data };

    outArgs->length = 2;
    return ERR_NONE;
}

/*============================================================================
 * fn=3: Write TEDS segment
 *
 * Command body (Table 71):
 *   inArgs[2] UInt8      tEDSAccessCode
 *   inArgs[3] UInt32     tEDSOffset
 *   inArgs[4] OctetArray rawTEDSBlock  (data to write)
 *
 * Reply: none
 *============================================================================*/
UInt16 handleWriteTedsSeg(
    const HandlerContext *ctx,
    UInt16                channelId,
    const ArgumentArray  *inArgs,
    ArgumentArray        *)
{
    if (inArgs == nullptr || inArgs->length < BODY_IDX_CMD_START + 3) return ERR_MEMORY;

    const UInt8  accessCode = inArgs->data[BODY_IDX_CMD_START].valueUInt8;
    const UInt32 offset     = inArgs->data[BODY_IDX_CMD_START + 1].valueUInt32;

    const UInt8Array &raw = inArgs->data[BODY_IDX_CMD_START + 2].valueUInt8Array;
    OctetArray block = { raw.length, raw.data };

    return ctx->tedsStore->writeTedsSegment(accessCode, channelId, offset, block);
}

/*============================================================================
 * fn=4: Update TEDS
 *
 * Commits what was written with Write TEDS segment and returns the latest attributes.
 * The reply body is the same as Query TEDS (Table 71).
 *
 * Command body:
 *   inArgs[2] UInt8 tEDSAccessCode
 *============================================================================*/
UInt16 handleUpdateTeds(
    const HandlerContext *ctx,
    UInt16                channelId,
    const ArgumentArray  *inArgs,
    ArgumentArray        *outArgs)
{
    /* Return the latest information from queryTeds() after committing */
    return handleQueryTeds(ctx, channelId, inArgs, outArgs);
}

} // namespace IEEE1451Dot0