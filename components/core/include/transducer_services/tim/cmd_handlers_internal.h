/**
 * @file transducer_services/tim/cmd_handlers_internal.h
 * @brief Internal helpers shared by cmd_handlers_*.cpp
 *
 * Include only from the handler implementations
 * (cmd_handlers_teds/status/discovery/data_system.cpp). Not a public API.
 */
#pragma once
#include "cmd_dispatcher.h"
#include <args/error_codes.h>
#include <transducer_services/states.h>
#include <ieee1451_config.h>

namespace IEEE1451Dot0 {

using namespace Args;

/* Error code constants */
static constexpr UInt16 ERR_NONE    = make_error_code(ErrorSource::LOCAL_0, ErrorEnum::NO_ERROR);
static constexpr UInt16 ERR_MEMORY  = make_error_code(ErrorSource::LOCAL_0, ErrorEnum::MEMORY);
static constexpr UInt16 ERR_ILLEGAL = make_error_code(ErrorSource::LOCAL_0, ErrorEnum::ILLEGAL_MODE);

/* Offset into inArgs: after [0]=timId [1]=chId */
static constexpr UInt8 BODY_IDX_CMD_START = 2;

/*----------------------------------------------------------------------------
 * Helpers: build an Argument of each type
 *---------------------------------------------------------------------------*/

static inline Argument makeUInt8Arg(UInt16 index, UInt8 val) {
    Argument a{};
    a.index      = index;
    a.name       = { 0, nullptr };
    a.type       = TypeCode::UINT8_TC;
    a.valueUInt8 = val;
    return a;
}

static inline Argument makeUInt16Arg(UInt16 index, UInt16 val) {
    Argument a{};
    a.index       = index;
    a.name        = { 0, nullptr };
    a.type        = TypeCode::UINT16_TC;
    a.valueUInt16 = val;
    return a;
}

static inline Argument makeUInt32Arg(UInt16 index, UInt32 val) {
    Argument a{};
    a.index       = index;
    a.name        = { 0, nullptr };
    a.type        = TypeCode::UINT32_TC;
    a.valueUInt32 = val;
    return a;
}

static inline Argument makeBooleanArg(UInt16 index, _Boolean val) {
    Argument a{};
    a.index        = index;
    a.name         = { 0, nullptr };
    a.type         = TypeCode::BOOLEAN_TC;
    a.valueBoolean = val;
    return a;
}

static inline Argument makeStringArg(UInt16 index, _String str) {
    Argument a{};
    a.index       = index;
    a.name        = { 0, nullptr };
    a.type        = TypeCode::STRING_TC;
    a.valueString = str;
    return a;
}

/** Return the StatusRegister for channelId (0 = whole TIM) */
static inline StatusRegister *getSR(const HandlerContext *ctx, UInt16 channelId) {
    return (channelId == 0) ? ctx->timStatus : &ctx->channelStatus[channelId - 1];
}

} // namespace IEEE1451Dot0