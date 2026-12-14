/**
 * @file transducer_services/tim/eeprom_teds_store.h
 * @brief TedsStore for the sequential EEPROM layout
 *
 * Returns TEDS by scanning the EEPROM layout below sequentially
 * for a (channelId, tedsType) pair.
 *
 * ## EEPROM layout
 *
 * ```
 * [channelId:1B][tedsType:1B][length:2B][TEDS body...]
 * [channelId:1B][tedsType:1B][length:2B][TEDS body...]
 * ...
 * [0xFF][0xFF]  <- end marker
 * ```
 *
 * The TEDS body uses the IEEE 1451.0 standard format (TEDS length + TLV fields + checksum).
 *
 * Physical EEPROM access goes through a callback (platform independent).
 */
#ifndef IEEE1451_EEPROM_TEDS_STORE_H
#define IEEE1451_EEPROM_TEDS_STORE_H

#include <transducer_services/tim/teds_store.h>
#include <ieee1451_config.h>

namespace IEEE1451Dot0 {

/**
 * @brief TedsStore for the sequential EEPROM layout
 *
 * These TEDS are read only (the sensor module EEPROM is written at manufacturing).
 * writeTedsSegment() returns ILLEGAL_MODE.
 */
class EEPROMTedsStore : public TedsStore {
public:
    /**
     * @brief Callback that reads the EEPROM
     *
     * @param eeprom_addr  Start address (0-based)
     * @param buf          Output buffer
     * @param len          Number of bytes to read
     * @param user         User data (as passed to the constructor)
     * @return 0 = success, negative = error
     */
    typedef int (*EEPROMReadFn)(uint16_t eeprom_addr,
                                uint8_t *buf,
                                uint16_t len,
                                void    *user);

    /**
     * @param read_fn     Callback reading raw bytes from the EEPROM
     * @param user        User data passed to the callback (I2C handle, etc.)
     * @param eeprom_size Total EEPROM size in bytes (upper bound of the scan)
     */
    EEPROMTedsStore(EEPROMReadFn read_fn, void *user, uint16_t eeprom_size);

    Args::UInt16 queryTeds(
        Args::UInt8   tedsAccessCode,
        Args::UInt16  channelId,
        Args::UInt8  *attrib,
        Args::UInt8  *status,
        Args::UInt32 *size,
        Args::UInt16 *cksum,
        Args::UInt32 *maxSize) override;

    Args::UInt16 readTedsSegment(
        Args::UInt8       tedsAccessCode,
        Args::UInt16      channelId,
        Args::UInt32      offset,
        Args::OctetArray *block) override;

    /** Read only, so ILLEGAL_MODE is returned */
    Args::UInt16 writeTedsSegment(
        Args::UInt8      tedsAccessCode,
        Args::UInt16     channelId,
        Args::UInt32     offset,
        Args::OctetArray block) override;

private:
    EEPROMReadFn read_fn_;
    void        *user_;
    uint16_t     eeprom_size_;

    /**
     * @brief Cache of the entry index
     *
     * findEntry() would scan the EEPROM from the start, so the further back the
     * entry is, the more I2C header reads are needed and the read time grows with
     * the channel position. The module TEDS never change while running, so the
     * index of all entries is loaded into RAM on the first scan and used afterwards.
     */
    struct EntryIndex {
        Args::UInt8 channelId;
        Args::UInt8 tedsType;
        uint16_t    addr;   /**< Start address of the TEDS body */
        uint16_t    len;    /**< Size of the TEDS body in bytes */
    };
    static constexpr uint8_t MAX_INDEX_ENTRIES = 32;
    EntryIndex index_[MAX_INDEX_ENTRIES];
    uint8_t    index_count_;
    bool       index_built_;

    /** Scan the whole EEPROM once and build index_ */
    void buildIndex();

    /**
     * @brief Find the entry for (channelId, tedsType) by sequential scan
     *
     * @param channelId     Channel ID to look for
     * @param tedsType      TEDS access code to look for (Table 72)
     * @param entry_addr    [out] EEPROM address of the TEDS body
     * @param entry_len     [out] Size of the TEDS body in bytes
     * @return true = found, false = not found
     */
    bool findEntry(Args::UInt8   channelId,
                   Args::UInt8   tedsType,
                   uint16_t     *entry_addr,
                   uint16_t     *entry_len);

    /** Checksum of the TEDS body (16-bit ones' complement sum, IEEE 1451.0) */
    Args::UInt16 calcChecksum(uint16_t entry_addr, uint16_t entry_len);
};

} // namespace IEEE1451Dot0

#endif /* IEEE1451_EEPROM_TEDS_STORE_H */