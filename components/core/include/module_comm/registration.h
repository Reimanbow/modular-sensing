/**
 * @file module_comm/registration.h
 * @brief Module Communications API - Registration (IEEE 1451.0-2024 14.4)
 *
 * Abstract Registration interface.
 * Provided by the IEEE 1451.0 layer and called by the IEEE 1451.X layer.
 */
#ifndef IEEE1451_0_REGISTRATION_H
#define IEEE1451_0_REGISTRATION_H

#include <args/basic_types.h>
#include <args/uuid.h>
#include <args/argument.h>
#include "comm.h"

namespace IEEE1451Dot0 {
namespace ModuleCommunication {

/**
 * @brief Registration interface (IEEE 1451.0-2024 Table 123)
 *
 * Abstract registration interface provided by the IEEE 1451.0 layer.
 * For the concrete registration methods see P2PRegistration (14.5) or
 * NetRegistration (14.6).
 */
class Registration {
public:
    virtual ~Registration() = default;

    /**
     * @brief Unregister a module (14.4.2)
     *
     * Notifies the IEEE 1451.0 layer that the IEEE 1451.X interface
     * is no longer available.
     *
     * @param moduleId ID of the module to unregister
     * @return UInt16 Error code (0: success)
     */
    virtual Args::UInt16 unRegisterModule(Args::UInt8 moduleId) = 0;

    /**
     * @brief Get the list of registered modules (14.4.3)
     *
     * @param maxLen  Maximum number of modules to report
     * @param offset  Start position (0 = first)
     * @param moduleIds Array of module IDs (output)
     * @return UInt16 Error code (0: success)
     */
    virtual Args::UInt16 reportModules(
        Args::UInt16      maxLen,
        Args::UInt16      offset,
        Args::UInt8Array *moduleIds) = 0;

    /**
     * @brief Get a communication module object (14.4.4)
     *
     * Returns the Comm object for the given module ID. Check logicalType
     * before casting it to P2PComm / NetComm.
     *
     * @param moduleId    ID of the module
     * @param comm        Comm pointer (output)
     * @param logicalType Logical type (LogicalType) (output)
     * @param technologyId Communication technology identifier (TechnologyId) (output)
     * @return UInt16 Error code (0: success)
     */
    virtual Args::UInt16 getCommModule(
        Args::UInt8   moduleId,
        Comm        **comm,
        LogicalType  *logicalType,
        TechnologyId *technologyId) = 0;
};

}
}

#endif /* IEEE1451_0_REGISTRATION_H */