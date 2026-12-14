/**
 * @file module_comm/net_comm.h
 * @brief Module Communications API - NetComm (IEEE 1451.0-2024 14.3)
 */
#ifndef IEEE1451_0_NET_COMM_H
#define IEEE1451_0_NET_COMM_H

#include <args/basic_types.h>
#include <args/uuid.h>
#include <args/qos.h>
#include <args/argument.h>

namespace IEEE1451Dot0 {
namespace ModuleCommunication {

/**
 * @brief NetComm interface (IEEE 1451.0-2024 Table 122)
 *
 * Network communication interface.
 * Provided by the IEEE 1451.X layer and called by the IEEE 1451.0 layer.
 */
class NetComm {
public:
    virtual ~NetComm() = default;

    /** @brief Open a communication channel (14.3.1) */
    virtual Args::UInt16 open(
        Args::UUID      destId,
        Args::_Boolean  twoWay,
        Args::UInt16   *maxPayloadLen,
        Args::UInt16   *commId) = 0;

    /** @brief Open a communication channel with QoS parameters (14.3.2) */
    virtual Args::UInt16 openQoS(
        Args::UUID      destId,
        Args::_Boolean  twoWay,
        Args::UInt16   *maxPayloadLen,
        Args::UInt16   *commId,
        Args::QoSParam *qosParams) = 0;

    /** @brief Close a communication channel (14.3.3) */
    virtual Args::UInt16 close(Args::UInt16 commId) = 0;

    /** @brief Read a message (14.3.4) */
    virtual Args::UInt16 readMsg(
        Args::UInt16        commId,
        Args::TimeDuration  timeout,
        Args::UInt32       *len,
        Args::OctetArray   *payload,
        Args::_Boolean     *last) = 0;

    /** @brief Read a response (14.3.5) */
    virtual Args::UInt16 readRsp(
        Args::UInt16        commId,
        Args::TimeDuration  timeout,
        Args::UInt16        msgId,
        Args::UInt32        maxLen,
        Args::OctetArray   *payload,
        Args::_Boolean     *last) = 0;

    /** @brief Write a message (14.3.6) */
    virtual Args::UInt16 writeMsg(
        Args::UInt16        commId,
        Args::TimeDuration  timeout,
        Args::OctetArray    payload,
        Args::_Boolean      last,
        Args::UInt16        msgId) = 0;

    /** @brief Write a response (14.3.7) */
    virtual Args::UInt16 writeRsp(
        Args::UInt16        commId,
        Args::TimeDuration  timeout,
        Args::OctetArray    payload,
        Args::_Boolean      last) = 0;

    /** @brief Flush the cache to the remote side (14.3.8) */
    virtual Args::UInt16 flush(Args::UInt16 commId) = 0;

    /** @brief Get the number of octets readable immediately (14.3.9) */
    virtual Args::UInt16 readSize(
        Args::UInt16  commId,
        Args::UInt32 *cacheSize) = 0;

    /** @brief Set the size of the whole payload (14.3.10) */
    virtual Args::UInt16 setPayloadSize(
        Args::UInt16 commId,
        Args::UInt32 size) = 0;

    /** @brief Abort or reset a communication channel (14.3.11) */
    virtual Args::UInt16 abort(Args::UInt16 commId) = 0;

    /** @brief Get the state of a communication channel (14.3.12) */
    virtual Args::UInt16 commStatus(
        Args::UInt16  commId,
        Args::UInt16  msgId,
        Args::UInt16 *statusCode) = 0;

    /** @brief Discover all registered TIMs (14.3.13) */
    virtual Args::UInt16 discoverDestinations() = 0;

    /** @brief Add a destination TIM to a multicast group (14.3.14) */
    virtual Args::UInt16 joinGroup(
        Args::UInt16 groupId,
        Args::UUID   destId) = 0;

    /** @brief Remove a destination from a multicast group (14.3.15) */
    virtual Args::UInt16 leaveGroup(
        Args::UInt16 groupId,
        Args::UUID   destId) = 0;

    /** @brief Look up the destId of a commId (14.3.16) */
    virtual Args::UInt16 lookupDestId(
        Args::UInt16  commId,
        Args::UUID   *destId) = 0;

    /** @brief Configure a remote destination (14.3.17) */
    virtual Args::UInt16 setRemoteConfiguration(
        Args::UInt16        commId,
        Args::TimeDuration  timeout,
        Args::ArgumentArray params) = 0;

    /** @brief Get the configuration of a remote destination (14.3.18) */
    virtual Args::UInt16 getRemoteConfiguration(
        Args::UInt16         commId,
        Args::TimeDuration   timeout,
        Args::ArgumentArray *params) = 0;

    /** @brief Send a command to the remote side (14.3.19) */
    virtual Args::UInt16 sendRemoteCommand(
        Args::UInt16        commId,
        Args::TimeDuration  timeout,
        Args::UInt8         cmdClassId,
        Args::UInt8         cmdFunctionId,
        Args::UInt8         xdcrMsgType,
        Args::ArgumentArray inArgs,
        Args::OctetArray   *outArgs) = 0;
};

}
}

#endif /* IEEE1451_0_NET_COMM_H */