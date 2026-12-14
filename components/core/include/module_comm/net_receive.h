/**
 * @file module_comm/net_receive.h
 * @brief Module Communications API - NetReceive (IEEE 1451.0-2024 14.9)
 *
 * Receive notification interface for network communication.
 * Provided by the IEEE 1451.0 layer and called by the IEEE 1451.X layer
 * to report that a message or a response has arrived.
 */
#ifndef IEEE1451_0_NET_RECEIVE_H
#define IEEE1451_0_NET_RECEIVE_H

#include <args/basic_types.h>
#include "receive.h"

namespace IEEE1451Dot0 {
namespace ModuleCommunication {

/**
 * @brief NetReceive interface (IEEE 1451.0-2024 Table 128)
 *
 * Callback interface provided by the IEEE 1451.0 layer and called by
 * the IEEE 1451.X layer to report receive events.
 */
class NetReceive : public Receive {
public:
    virtual ~NetReceive() = default;

    /**
     * @brief Abort the current operation (14.9.1)
     *
     * If commId is 0, all active transactions are aborted.
     *
     * @param commId  Communication channel ID (0 aborts all)
     * @param status  Error code giving the reason for the abort
     * @return UInt16 Error code (usually ignored)
     */
    virtual Args::UInt16 abort(
        Args::UInt16 commId,
        Args::UInt16 status) = 0;

    /**
     * @brief Notify that a message has arrived (14.9.2)
     *
     * @param rcvCommId     Receive channel ID (managed by IEEE 1451.X)
     * @param twoWay        true if a response is expected
     * @param payloadLen    Size of the whole payload
     * @param cacheLen      Number of octets readable immediately
     * @param maxPayloadLen Maximum payload accepted by the following readMsg/writeRsp
     * @param status        Error code giving the reason for the notification
     * @return UInt16 Error code (usually ignored)
     */
    virtual Args::UInt16 notifyMsg(
        Args::UInt16   rcvCommId,
        Args::_Boolean twoWay,
        Args::UInt32   payloadLen,
        Args::UInt32   cacheLen,
        Args::UInt16   maxPayloadLen,
        Args::UInt16   status) = 0;

    /**
     * @brief Notify that a response has arrived (14.9.3)
     *
     * @param rcvCommId     Receive channel ID (managed by IEEE 1451.X)
     * @param msgId         Message ID matching the writeMsg() call
     * @param payloadLen    Size of the whole payload
     * @param cacheLen      Number of octets readable immediately
     * @param maxPayloadLen Maximum payload accepted by the following readRsp
     * @param status        Error code giving the reason for the notification
     * @return UInt16 Error code (usually ignored)
     */
    virtual Args::UInt16 notifyRsp(
        Args::UInt16 rcvCommId,
        Args::UInt16 msgId,
        Args::UInt32 payloadLen,
        Args::UInt32 cacheLen,
        Args::UInt16 maxPayloadLen,
        Args::UInt16 status) = 0;

    /**
     * @brief Notify a QoS violation or link failure (9.2.9.4 of IEEE 1451.5-2007)
     *
     * Called by IEEE 1451.5 to notify the IEEE 1451.0 layer when message delivery
     * fails or a QoS violation is detected. Called on the sending node.
     *
     * @param commId     Active communication channel ID
     * @param errorCode  Error kind (QOS_VIOLATION or NETWORK_FAILURE)
     * @return UInt16 Error code (usually ignored)
     */
    virtual Args::UInt16 linkStatus(
        Args::UInt16 commId,
        Args::UInt8  errorCode) = 0;
};

}
}

#endif /* IEEE1451_0_NET_RECEIVE_H */