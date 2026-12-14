/**
 * @file transducer_services/tim/status_register.h
 * @brief TIM Status Register (IEEE 1451.0-2024 Ch.5.16)
 *
 * - Status-Condition Register: current status bits
 * - Status-Event Register: events accumulated since the last clear
 * - Service Request Mask: mask deciding whether a service request is raised
 */
#ifndef IEEE1451_TIM_STATUS_REGISTER_H
#define IEEE1451_TIM_STATUS_REGISTER_H

#include <args/basic_types.h>

namespace IEEE1451Dot0 {

/**
 * @brief Status bit definitions (Table 33)
 */
enum StatusBit : Args::UInt32 {
    STATUS_BIT_SERVICE_REQUEST      = (1u << 0),  /* bit0:  Service Request */
    STATUS_BIT_TRANSDUCER_FAILURE   = (1u << 1),  /* bit1:  TransducerFailure */
    STATUS_BIT_MEMORY_FAILURE       = (1u << 2),  /* bit2:  MemoryFailure */
    STATUS_BIT_COMMAND_REJECTED     = (1u << 3),  /* bit3:  CommandRejected */
    STATUS_BIT_SELF_TEST_FAILURE    = (1u << 4),  /* bit4:  SelfTestFailure */
    STATUS_BIT_OUT_OF_LIMITS        = (1u << 5),  /* bit5:  OutOfLimits */
    STATUS_BIT_OVER_RANGE           = (1u << 6),  /* bit6:  OverRange */
    STATUS_BIT_TC_LOST              = (1u << 7),  /* bit7:  TCLost */
    STATUS_BIT_CALIBRATION_DUE      = (1u << 8),  /* bit8:  CalibrationDue */
    STATUS_BIT_SERVICE_DUE          = (1u << 9),  /* bit9:  ServiceDue */
    STATUS_BIT_AMBIENT_OUT_OF_LIMIT = (1u << 10), /* bit10: AmbientOutOfLimit */
    STATUS_BIT_TIM_FAILURE          = (1u << 30), /* bit30: TIMFailure */
    STATUS_BIT_POWER_ON             = (1u << 31), /* bit31: PowerOn */
};

/**
 * @brief TIM Status Register (IEEE 1451.0-2024 Ch.5.16)
 */
class StatusRegister {
public:
    StatusRegister();

    /** @brief Set status bits (OR into both condition and event) */
    void setBits(Args::UInt32 bits);

    /** @brief Clear status bits (condition only) */
    void clearBits(Args::UInt32 bits);

    /** @brief Read and clear the Status-Event Register (fn=8) */
    Args::UInt32 readEvent();

    /** @brief Read the Status-Condition Register (fn=9) */
    Args::UInt32 readCondition() const;

    /** @brief Clear the Status-Event Register (fn=10) */
    void clearEvent();

    /** @brief Write the Service Request Mask (fn=6) */
    void writeSrvReqMask(Args::UInt32 mask);

    /** @brief Read the Service Request Mask (fn=7) */
    Args::UInt32 readSrvReqMask() const;

    /** @brief Evaluate whether a service request is pending */
    bool evaluateSrvReq();

private:
    Args::UInt32 condition_;
    Args::UInt32 event_;
    Args::UInt32 srvReqMask_;
};

} // namespace IEEE1451Dot0

#endif /* IEEE1451_TIM_STATUS_REGISTER_H */