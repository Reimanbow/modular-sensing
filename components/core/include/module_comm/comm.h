/**
 * @file module_comm/comm.h
 * @brief Module Communications API - Comm interface (IEEE 1451.0-2024 Clause 14)
 */
#ifndef IEEE1451_0_COMM_H
#define IEEE1451_0_COMM_H

#include <args/basic_types.h>
#include <args/argument.h>

namespace IEEE1451Dot0 {
namespace ModuleCommunication {

/** @brief Logical type (Table 115) */
enum class LogicalType : Args::UInt8 {
    P2P = 1,
    NET = 2,
};

/** @brief Communication technology identifier (Table 124) */
enum class TechnologyId : Args::UInt8 {
    IEEE1451_2   = 1,
    IEEE1451_5   = 4,
    P1451_5_5    = 5,
    P1451_5_6    = 6,
    P1451_5_10   = 7,
    NON_STANDARD = 255,
};

/**
 * @brief Comm interface (IEEE 1451.0-2024 Table 117)
 *
 * Pure virtual class defining the basic operations of a communication module.
 * A platform implementation derives from it and implements each method.
 */
class Comm {
public:
    virtual ~Comm() = default;

    /** @brief Initialize the communication module and power it on */
    virtual Args::UInt16 init() = 0;

    /** @brief Shut the communication module down safely */
    virtual Args::UInt16 shutdown() = 0;

    /** @brief Enter low-power mode (sleep) */
    virtual Args::UInt16 sleep(Args::TimeDuration duration) = 0;

    /** @brief Wake the module from sleep */
    virtual Args::UInt16 wakeup() = 0;

    /** @brief Run a vendor-specific operation */
    virtual Args::UInt16 performOperation(
        Args::UInt16         operationId,
        Args::TimeDuration   timeout,
        Args::ArgumentArray  inArgs,
        Args::ArgumentArray *outArgs) = 0;

    /** @brief Set the operating parameters of the communication module */
    virtual Args::UInt16 setLocalConfiguration(Args::ArgumentArray params) = 0;

    /** @brief Get the current operating parameters of the communication module */
    virtual Args::UInt16 getLocalConfiguration(Args::ArgumentArray *params) = 0;

    /** @brief Send a command to the local TIM */
    virtual Args::UInt16 sendLocalCommand(
        Args::UInt8          cmdClassId,
        Args::UInt8          cmdFunctionId,
        Args::UInt8          xdcrMsgType,
        Args::ArgumentArray  inArgs,
        Args::OctetArray    *outArgs) = 0;

    /** @brief Get the type and name of the communication module */
    virtual Args::UInt16 describe(
        Args::UInt8   *logicalType,
        Args::UInt8   *physicalType,
        Args::_String *name) = 0;
};

}
}

#endif /* IEEE1451_0_COMM_H */