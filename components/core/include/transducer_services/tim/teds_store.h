/**
 * @file transducer_services/tim/teds_store.h
 * @brief TEDS store interface
 *
 * Pure virtual class abstracting access to TEDS data.
 * The library uses only this interface; the implementation
 * (EEPROM / flash / RAM, ...) is provided by the user.
 *
 * @see IEEE 1451.0-2024 Section 11.2.1 (CommonCmd fn=1-4)
 */
#ifndef IEEE1451_TEDS_STORE_H
#define IEEE1451_TEDS_STORE_H

#include <args/basic_types.h>

namespace IEEE1451Dot0 {

/**
 * @brief Abstract TEDS store interface
 *
 * Backs CommonCmd fn=1-4 (Query / Read / Write / Update TEDS).
 * Injected through the TimServices constructor and called by the command handlers.
 *
 * Example implementations:
 *   - EepromTedsStore reading an AT24C32E EEPROM
 *   - FlashTedsStore reading flash (NVS)
 *   - StubTedsStore for tests
 */
class TedsStore {
public:
    virtual ~TedsStore() = default;

    /**
     * @brief Query TEDS attributes, status and size (CommonCmd fn=1, fn=4)
     *
     * @param tedsAccessCode  Kind of TEDS (Table 72: TedsAccessCode)
     * @param channelId       Target TransducerChannel ID (0 = whole TIM)
     * @param[out] attrib     TEDS attribute flags (Table 74: TEDS_ATTRIB_*)
     * @param[out] status     TEDS status flags (Table 75: TEDS_STATUS_*)
     * @param[out] size       Current TEDS size (bytes)
     * @param[out] cksum      TEDS checksum
     * @param[out] maxSize    Maximum size allocated to this TEDS (bytes)
     * @return                Error code
     */
    virtual Args::UInt16 queryTeds(
        Args::UInt8   tedsAccessCode,
        Args::UInt16  channelId,
        Args::UInt8  *attrib,
        Args::UInt8  *status,
        Args::UInt32 *size,
        Args::UInt16 *cksum,
        Args::UInt32 *maxSize) = 0;

    /**
     * @brief Read a TEDS segment (CommonCmd fn=2)
     *
     * @param tedsAccessCode  Kind of TEDS (Table 72)
     * @param channelId       Target TransducerChannel ID
     * @param offset          Start offset (bytes)
     * @param[in,out] block   Output buffer (call with block.length = requested bytes;
     *                        on return it holds the bytes actually read)
     * @return                Error code
     */
    virtual Args::UInt16 readTedsSegment(
        Args::UInt8       tedsAccessCode,
        Args::UInt16      channelId,
        Args::UInt32      offset,
        Args::OctetArray *block) = 0;

    /**
     * @brief Write a TEDS segment (CommonCmd fn=3)
     *
     * @param tedsAccessCode  Kind of TEDS (Table 72)
     * @param channelId       Target TransducerChannel ID
     * @param offset          Start offset (bytes)
     * @param block           Data to write
     * @return                Error code
     */
    virtual Args::UInt16 writeTedsSegment(
        Args::UInt8      tedsAccessCode,
        Args::UInt16     channelId,
        Args::UInt32     offset,
        Args::OctetArray block) = 0;
};

} // namespace IEEE1451Dot0

#endif /* IEEE1451_TEDS_STORE_H */