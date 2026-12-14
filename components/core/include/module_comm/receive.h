/**
 * @file module_comm/receive.h
 * @brief Module Communications API - Receive interface (IEEE 1451.0-2024 14.7)
 *
 * IDL: interface Receive { }
 * Abstract interface defined for future extension.
 * It has no methods. Base of P2PReceive (14.8) and NetReceive (14.9).
 */
#ifndef IEEE1451_0_RECEIVE_H
#define IEEE1451_0_RECEIVE_H

namespace IEEE1451Dot0 {
namespace ModuleCommunication {

/**
 * @brief Receive interface (IEEE 1451.0-2024 14.7)
 *
 * Abstract receive interface. Has no methods; provided for future extension.
 * Base class of P2PReceive and NetReceive.
 */
class Receive {
public:
    virtual ~Receive() = default;
};

}
}

#endif /* IEEE1451_0_RECEIVE_H */