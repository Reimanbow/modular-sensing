/**
 * @file transducer_services/comm_module.h
 * @brief Registered communication module entry (shared by TIM/NCAP)
 */
#ifndef IEEE1451_TRANSDUCER_SERVICES_COMM_MODULE_H
#define IEEE1451_TRANSDUCER_SERVICES_COMM_MODULE_H

#include <cstddef>
#include <ieee1451_config.h>
#include <args/basic_types.h>
#include <module_comm/comm.h>
#include <module_comm/net_comm.h>

namespace IEEE1451Dot0 {

/**
 * @brief Entry of a registered communication module
 */
struct CommModuleEntry {
    bool                                    isActive;
    Args::UInt8                             moduleId;
    ModuleCommunication::LogicalType        logicalType;
    ModuleCommunication::TechnologyId       technologyId;
    ModuleCommunication::Comm              *lifecycle;
    ModuleCommunication::NetComm           *commInterface;
};

/** @brief Return a free entry, or nullptr if none */
inline CommModuleEntry *findFreeEntry(CommModuleEntry *registry, std::size_t count) {
    for (std::size_t i = 0; i < count; ++i) {
        if (!registry[i].isActive) return &registry[i];
    }
    return nullptr;
}

/** @brief Return the active entry with matching moduleId, or nullptr */
inline CommModuleEntry *findEntry(CommModuleEntry *registry, std::size_t count, Args::UInt8 moduleId) {
    for (std::size_t i = 0; i < count; ++i) {
        if (registry[i].isActive && registry[i].moduleId == moduleId) return &registry[i];
    }
    return nullptr;
}

} // namespace IEEE1451Dot0

#endif /* IEEE1451_TRANSDUCER_SERVICES_COMM_MODULE_H */