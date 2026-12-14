/**
 * @file transducer_services/tim/status_register.cpp
 * @brief TIM Status Register implementation (IEEE 1451.0-2024 Ch.5.16)
 */
#include "status_register.h"

namespace IEEE1451Dot0 {

StatusRegister::StatusRegister()
    : condition_(STATUS_BIT_POWER_ON)
    , event_(STATUS_BIT_POWER_ON)
    , srvReqMask_(0)
{}

void StatusRegister::setBits(Args::UInt32 bits) {
    condition_ |= bits;
    event_     |= bits;
}

void StatusRegister::clearBits(Args::UInt32 bits) {
    condition_ &= ~bits;
}

Args::UInt32 StatusRegister::readEvent() {
    Args::UInt32 out = event_;
    event_ = 0;       /* Read-clear: clear the event register after reading */
    evaluateSrvReq(); /* event_ is cleared, so the SRQ is cleared too (as specified) */
    return out;
}

Args::UInt32 StatusRegister::readCondition() const {
    return condition_;
}

void StatusRegister::clearEvent() {
    event_ = 0;
}

void StatusRegister::writeSrvReqMask(Args::UInt32 mask) {
    srvReqMask_ = mask;
    evaluateSrvReq();
}

Args::UInt32 StatusRegister::readSrvReqMask() const {
    return srvReqMask_;
}

bool StatusRegister::evaluateSrvReq() {
    if ((event_ & srvReqMask_) != 0) {
        condition_ |= STATUS_BIT_SERVICE_REQUEST;
        return true;
    } else {
        condition_ &= ~STATUS_BIT_SERVICE_REQUEST;
        return false;
    }
}

} // namespace IEEE1451Dot0