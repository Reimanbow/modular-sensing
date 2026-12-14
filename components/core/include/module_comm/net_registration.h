/**
 * @file module_comm/net_registration.h
 * @brief Module Communications API - NetRegistration (IEEE 1451.0-2024 14.6)
 *
 * Registration interface for network communication.
 * Provided by the IEEE 1451.0 layer and called by the IEEE 1451.X layer.
 */
#ifndef IEEE1451_0_NET_REGISTRATION_H
#define IEEE1451_0_NET_REGISTRATION_H

#include <args/basic_types.h>
#include <args/uuid.h>
#include "comm.h"
#include "net_comm.h"
#include "registration.h"

namespace IEEE1451Dot0 {
namespace ModuleCommunication {

/**
 * @brief NetRegistration interface (IEEE 1451.0-2024 Table 126)
 *
 * Provided by the IEEE 1451.0 layer and called by an IEEE 1451.X layer
 * that uses network communication. Adds network-specific registration
 * methods to the common Registration (14.4) operations.
 */
class NetRegistration : public Registration {
public:
    virtual ~NetRegistration() = default;

    /**
     * @brief Register a network communication module (14.6.1)
     *
     * @param lifecycle      Lifecycle management interface
     * @param commInterface  Network communication interface
     * @param technologyId   Communication technology identifier (TechnologyId)
     * @param name           Human-readable name
     * @param moduleId       Assigned module ID (output)
     * @return UInt16 Error code (0: success)
     */
    virtual Args::UInt16 registerModule(
        Comm          *lifecycle,
        NetComm       *commInterface,
        TechnologyId   technologyId,
        Args::_String  name,
        Args::UInt8   *moduleId) = 0;

    /**
     * @brief Register a destination (TIM) (14.6.2)
     *
     * @param moduleId  ID of the network communication module
     * @param destId    Destination ID assigned by the IEEE 1451.0 layer (output)
     * @return UInt16 Error code (0: success)
     */
    virtual Args::UInt16 registerDestination(
        Args::UInt8  moduleId,
        Args::UUID  *destId) = 0;

    /**
     * @brief Unregister a destination (TIM) (14.6.3)
     *
     * @param moduleId  ID of the network communication module
     * @param destId    Destination ID to unregister
     * @return UInt16 Error code (0: success)
     */
    virtual Args::UInt16 unRegisterDestination(
        Args::UInt8 moduleId,
        Args::UUID  destId) = 0;

    /**
     * @brief Get the list of registered destinations (14.6.4)
     *
     * @param moduleId     ID of the network communication module
     * @param maxLen       Maximum number of destinations to report
     * @param offset       Start position (0 = first)
     * @param destinations Array of destination IDs (output)
     * @return UInt16 Error code (0: success)
     */
    virtual Args::UInt16 reportDestinations(
        Args::UInt8      moduleId,
        Args::UInt16     maxLen,
        Args::UInt16     offset,
        Args::UUIDArray *destinations) = 0;

    /**
     * @brief Get the list of registered groups (14.6.5)
     *
     * @param moduleId  ID of the network communication module
     * @param maxLen    Maximum number of groups to report
     * @param offset    Start position (0 = first)
     * @param groups    Array of group IDs (output)
     * @return UInt16 Error code (0: success)
     */
    virtual Args::UInt16 reportGroups(
        Args::UInt8       moduleId,
        Args::UInt16      maxLen,
        Args::UInt16      offset,
        Args::UInt16Array *groups) = 0;

    /**
     * @brief Get the members of a group (14.6.6)
     *
     * @param moduleId  ID of the network communication module
     * @param groupId   Group ID
     * @param maxLen    Maximum number of members to report
     * @param offset    Start position (0 = first)
     * @param members   Array of member IDs (output)
     * @return UInt16 Error code (0: success)
     */
    virtual Args::UInt16 reportGroupMembers(
        Args::UInt8      moduleId,
        Args::UInt16     groupId,
        Args::UInt16     maxLen,
        Args::UInt16     offset,
        Args::UUIDArray *members) = 0;
};

}
}

#endif /* IEEE1451_0_NET_REGISTRATION_H */