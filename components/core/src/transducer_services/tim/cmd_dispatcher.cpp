/**
 * @file transducer_services/tim/cmd_dispatcher.cpp
 * @brief TIM command dispatcher
 *
 * Two-level routing from cmdClassId + cmdFunctionId to a handler function.
 * The handler tables are static const and placed in flash.
 * The handlers are implemented in cmd_handlers_*.cpp.
 */
#include "cmd_dispatcher.h"
#include <args/error_codes.h>

namespace IEEE1451Dot0 {

using namespace Args;

/*============================================================================
 * Handler forward declarations (implemented in cmd_handlers_*.cpp)
 *============================================================================*/

/* CommonCmd (classId=1, Table 70) */
UInt16 handleQueryTeds      (const HandlerContext *, UInt16, const ArgumentArray *, ArgumentArray *);
UInt16 handleReadTedsSeg    (const HandlerContext *, UInt16, const ArgumentArray *, ArgumentArray *);
UInt16 handleWriteTedsSeg   (const HandlerContext *, UInt16, const ArgumentArray *, ArgumentArray *);
UInt16 handleUpdateTeds     (const HandlerContext *, UInt16, const ArgumentArray *, ArgumentArray *);
UInt16 handleRunSelfTest    (const HandlerContext *, UInt16, const ArgumentArray *, ArgumentArray *);
UInt16 handleWriteSRMask    (const HandlerContext *, UInt16, const ArgumentArray *, ArgumentArray *);
UInt16 handleReadSRMask     (const HandlerContext *, UInt16, const ArgumentArray *, ArgumentArray *);
UInt16 handleReadSEReg      (const HandlerContext *, UInt16, const ArgumentArray *, ArgumentArray *);
UInt16 handleReadSCReg      (const HandlerContext *, UInt16, const ArgumentArray *, ArgumentArray *);
UInt16 handleClearSEReg     (const HandlerContext *, UInt16, const ArgumentArray *, ArgumentArray *);
UInt16 handleWriteSEProto   (const HandlerContext *, UInt16, const ArgumentArray *, ArgumentArray *);
UInt16 handleReadSEProto    (const HandlerContext *, UInt16, const ArgumentArray *, ArgumentArray *);
UInt16 handleTimDiscovery   (const HandlerContext *, UInt16, const ArgumentArray *, ArgumentArray *);
UInt16 handleXdcrDiscovery  (const HandlerContext *, UInt16, const ArgumentArray *, ArgumentArray *);

/* XdcrOperate (classId=3) */
UInt16 handleReadDataSetSeg (const HandlerContext *, UInt16, const ArgumentArray *, ArgumentArray *);

/* XdcrEither (classId=4) */
UInt16 handleXdcrOperate    (const HandlerContext *, UInt16, const ArgumentArray *, ArgumentArray *);
UInt16 handleXdcrIdle       (const HandlerContext *, UInt16, const ArgumentArray *, ArgumentArray *);
UInt16 handleReadTrigState  (const HandlerContext *, UInt16, const ArgumentArray *, ArgumentArray *);
UInt16 handleReadGrpAssign  (const HandlerContext *, UInt16, const ArgumentArray *, ArgumentArray *);

/* TIMActive (classId=6) */
UInt16 handleReadTimVersion (const HandlerContext *, UInt16, const ArgumentArray *, ArgumentArray *);
UInt16 handleStoreSetup     (const HandlerContext *, UInt16, const ArgumentArray *, ArgumentArray *);
UInt16 handleRecallSetup    (const HandlerContext *, UInt16, const ArgumentArray *, ArgumentArray *);
UInt16 handleReadIeeeVersion(const HandlerContext *, UInt16, const ArgumentArray *, ArgumentArray *);
UInt16 handleEventNotifSub  (const HandlerContext *, UInt16, const ArgumentArray *, ArgumentArray *);
UInt16 handleSetEventThresh (const HandlerContext *, UInt16, const ArgumentArray *, ArgumentArray *);

/* AnyState (classId=7) */
UInt16 handleReset          (const HandlerContext *, UInt16, const ArgumentArray *, ArgumentArray *);

/*============================================================================
 * Handler tables (index = cmdFunctionId)
 * nullptr = reserved or not implemented -> dispatch() returns CommandRejected + ILLEGAL_MODE
 *============================================================================*/

/* CommonCmd (classId=1): Table 70, fn=0-14 */
static const CmdHandler commonCmdHandlers[] = {
    nullptr,               /* 0:  Reserved                          */
    handleQueryTeds,       /* 1:  Query TEDS                        */
    handleReadTedsSeg,     /* 2:  Read TEDS segment                 */
    handleWriteTedsSeg,    /* 3:  Write TEDS segment                */
    handleUpdateTeds,      /* 4:  Update TEDS                       */
    handleRunSelfTest,     /* 5:  Run self-test                     */
    handleWriteSRMask,     /* 6:  Write SRMask                      */
    handleReadSRMask,      /* 7:  Read SRMask                       */
    handleReadSEReg,       /* 8:  Read status-event register        */
    handleReadSCReg,       /* 9:  Read status-condition register    */
    handleClearSEReg,      /* 10: Clear status-event register       */
    handleWriteSEProto,    /* 11: Write SEProtocol                  */
    handleReadSEProto,     /* 12: Read SEProtocol                   */
    handleTimDiscovery,    /* 13: TIM discovery                     */
    handleXdcrDiscovery,   /* 14: Transducer discovery              */
};

/* XdcrIdle (classId=2): Table 80 - none implemented (including AddressGroup)
 * dispatch() returns CommandRejected for unsupported optional/required commands */
static const CmdHandler xdcrIdleHandlers[] = {
    nullptr,  /* 0: Reserved */
};

/* XdcrOperate (classId=3): Table 87 */
static const CmdHandler xdcrOperateHandlers[] = {
    nullptr,              /* 0: Reserved                                        */
    handleReadDataSetSeg, /* 1: Read TransducerChannel data-set segment (sensor)*/
    nullptr,              /* 2: Write data-set segment (actuator, not implemented) */
    nullptr,              /* 3: Trigger (not implemented) */
    nullptr,              /* 4: Abort Trigger (not implemented) */
};

/* XdcrEither (classId=4): Table 91 */
static const CmdHandler xdcrEitherHandlers[] = {
    nullptr,             /* 0: Reserved                                 */
    handleXdcrOperate,   /* 1: TransducerChannel Operate  [Required]    */
    handleXdcrIdle,      /* 2: TransducerChannel Idle     [Required]    */
    nullptr,             /* 3: Write trigger state        [Optional]    */
    handleReadTrigState, /* 4: Read trigger state         [Required]    */
    nullptr,             /* 5: Read data repetition count [Conditional] */
    nullptr,             /* 6: Read pre-trigger count     [Conditional] */
    handleReadGrpAssign, /* 7: Read AddressGroup assignment [Required]  */
};

/* TIMsleep (classId=5) - not implemented */
static const CmdHandler timSleepHandlers[] = {
    nullptr,
};

/* TIMActive (classId=6): Table 95 */
static const CmdHandler timActiveHandlers[] = {
    nullptr,                /* 0: Reserved                                      */
    handleReadTimVersion,   /* 1: Read TIM version           [Required]         */
    nullptr,                /* 2: TIM Sleep                  [Optional]         */
    handleStoreSetup,       /* 3: Store operational setup    [Required]         */
    handleRecallSetup,      /* 4: Recall operational setup   [Required]         */
    handleReadIeeeVersion,  /* 5: Read IEEE 1451.0 Version   [Required]         */
    handleEventNotifSub,    /* 6: Transducer event notification [Required/stub] */
    handleSetEventThresh,   /* 7: Set transducer event threshold [Required/stub]*/
};

/* AnyState (classId=7): Table 98 */
static const CmdHandler anyStateHandlers[] = {
    nullptr,       /* 0: Reserved                    */
    handleReset,   /* 1: Reset [Optional]            */
    /* fn=2-6 are sent from TIM to NCAP (not handled by the dispatcher) */
};

/*============================================================================
 * Table per class (indexed by classId, 0 is reserved)
 *============================================================================*/

struct ClassTable {
    const CmdHandler *handlers;
    UInt8             count;
};

static const ClassTable classTables[] = {
    { nullptr,             0                                                    }, /* 0: Reserved    */
    { commonCmdHandlers,   sizeof(commonCmdHandlers)   / sizeof(CmdHandler) }, /* 1: CommonCmd    */
    { xdcrIdleHandlers,    sizeof(xdcrIdleHandlers)    / sizeof(CmdHandler) }, /* 2: XdcrIdle     */
    { xdcrOperateHandlers, sizeof(xdcrOperateHandlers) / sizeof(CmdHandler) }, /* 3: XdcrOperate  */
    { xdcrEitherHandlers,  sizeof(xdcrEitherHandlers)  / sizeof(CmdHandler) }, /* 4: XdcrEither   */
    { timSleepHandlers,    sizeof(timSleepHandlers)    / sizeof(CmdHandler) }, /* 5: TIMsleep     */
    { timActiveHandlers,   sizeof(timActiveHandlers)   / sizeof(CmdHandler) }, /* 6: TIMActive    */
    { anyStateHandlers,    sizeof(anyStateHandlers)    / sizeof(CmdHandler) }, /* 7: AnyState     */
};

static constexpr UInt8 NUM_CLASSES = sizeof(classTables) / sizeof(ClassTable);

/*============================================================================
 * CmdDispatcher
 *============================================================================*/

CmdDispatcher::CmdDispatcher(const HandlerContext *ctx)
    : ctx_(ctx)
{}

UInt16 CmdDispatcher::dispatch(
    UInt8                classId,
    UInt8                fnId,
    UInt16               channelId,
    const ArgumentArray *inArgs,
    ArgumentArray       *outArgs)
{
    /* NUM_CLASSES is a constexpr UInt8, so comparing it with classId (UInt8) is safe.
     * The upper bound of NUM_CLASSES itself is checked as well. */
    static_assert(NUM_CLASSES <= 128, "NUM_CLASSES unexpectedly large");
    if (classId == 0 || classId >= NUM_CLASSES || classTables[classId].handlers == nullptr) {
        ctx_->timStatus->setBits(STATUS_BIT_COMMAND_REJECTED);
        return make_error_code(ErrorSource::LOCAL_0, ErrorEnum::ILLEGAL_MODE);
    }

    const ClassTable &table = classTables[classId];

    if (fnId == 0 || fnId >= table.count || table.handlers[fnId] == nullptr) {
        ctx_->timStatus->setBits(STATUS_BIT_COMMAND_REJECTED);
        return make_error_code(ErrorSource::LOCAL_0, ErrorEnum::ILLEGAL_MODE);
    }

    return table.handlers[fnId](ctx_, channelId, inArgs, outArgs);
}

} // namespace IEEE1451Dot0
