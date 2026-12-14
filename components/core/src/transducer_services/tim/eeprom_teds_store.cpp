/**
 * @file transducer_services/tim/eeprom_teds_store.cpp
 * @brief TedsStore for the sequential EEPROM layout
 */
#include "eeprom_teds_store.h"
#include <args/error_codes.h>
#include <cstring>

namespace IEEE1451Dot0 {

using namespace Args;

static constexpr ErrorCode ERR_NONE    = make_error_code(ErrorSource::LOCAL_0, ErrorEnum::NO_ERROR);
static constexpr ErrorCode ERR_ILLEGAL = make_error_code(ErrorSource::LOCAL_0, ErrorEnum::ILLEGAL_MODE);
static constexpr ErrorCode ERR_MEMORY  = make_error_code(ErrorSource::LOCAL_0, ErrorEnum::MEMORY);

/* Field sizes of the envelope */
static constexpr uint16_t ENV_CHANNEL_ID_SIZE = 1u;
static constexpr uint16_t ENV_TEDS_TYPE_SIZE  = 1u;
static constexpr uint16_t ENV_LENGTH_SIZE     = 2u;
static constexpr uint16_t ENV_HEADER_SIZE     = ENV_CHANNEL_ID_SIZE
                                              + ENV_TEDS_TYPE_SIZE
                                              + ENV_LENGTH_SIZE; /* 4B */

/* End marker */
static constexpr uint8_t TERMINATOR = 0xFFu;

/* ============================================================
 * Constructor
 * ============================================================ */

EEPROMTedsStore::EEPROMTedsStore(EEPROMReadFn read_fn, void *user, uint16_t eeprom_size)
    : read_fn_(read_fn), user_(user), eeprom_size_(eeprom_size),
      index_count_(0), index_built_(false)
{}

/* ============================================================
 * buildIndex: scan the whole EEPROM once and load the index into RAM
 *
 * The TEDS never change while running, so one scan at start-up is enough.
 * This avoids I2C header reads in findEntry() that grow with the channel
 * position (later channels would take longer to process on the TIM).
 * ============================================================ */

void EEPROMTedsStore::buildIndex()
{
    index_built_ = true;
    index_count_ = 0;

    uint16_t pos = 0;
    uint8_t  hdr[ENV_HEADER_SIZE];

    while (pos + ENV_HEADER_SIZE <= eeprom_size_) {
        if (read_fn_(pos, hdr, ENV_HEADER_SIZE, user_) != 0)
            break;

        /* End marker */
        if (hdr[0] == TERMINATOR && hdr[1] == TERMINATOR)
            break;

        uint16_t length = ((uint16_t)hdr[2] << 8) | hdr[3];

        if (index_count_ < MAX_INDEX_ENTRIES) {
            index_[index_count_].channelId = hdr[0];
            index_[index_count_].tedsType  = hdr[1];
            index_[index_count_].addr      = (uint16_t)(pos + ENV_HEADER_SIZE);
            index_[index_count_].len       = length;
            ++index_count_;
        }

        /* Prevent uint16_t wrap-around */
        uint32_t next = (uint32_t)pos + ENV_HEADER_SIZE + length;
        if (next > eeprom_size_) break;
        pos = (uint16_t)next;
    }
}

/* ============================================================
 * findEntry: resolve through the index (RAM)
 * ============================================================ */

bool EEPROMTedsStore::findEntry(UInt8     channelId,
                                 UInt8     tedsType,
                                 uint16_t *entry_addr,
                                 uint16_t *entry_len)
{
    if (!index_built_)
        buildIndex();

    for (uint8_t i = 0; i < index_count_; ++i) {
        if (index_[i].channelId == channelId && index_[i].tedsType == tedsType) {
            *entry_addr = index_[i].addr;
            *entry_len  = index_[i].len;
            return true;
        }
    }
    return false;
}

/* ============================================================
 * calcChecksum: for TEDS checksum verification
 *
 * IEEE 1451.0 6.1.2: the last 2 bytes hold the 16-bit ones' complement
 * of the sum of all bytes except the checksum.
 * ============================================================ */

UInt16 EEPROMTedsStore::calcChecksum(uint16_t entry_addr, uint16_t entry_len)
{
    if (entry_len < 2u) return 0;

    uint32_t  sum      = 0;
    uint16_t  data_len = entry_len - 2u; /* Excluding the 2 checksum bytes */

    /* Reading one byte at a time would cost data_len I2C transactions and be very slow.
     * Read in 256-byte chunks instead. */
    static constexpr uint16_t CHUNK = 256u;
    uint8_t buf[CHUNK];

    for (uint16_t offset = 0; offset < data_len; offset += CHUNK) {
        uint16_t chunk_len = ((data_len - offset) < CHUNK)
                           ? (data_len - offset) : CHUNK;
        if (read_fn_(entry_addr + offset, buf, chunk_len, user_) != 0) {
            return 0; /* Return 0 if the read fails (treated as a verification failure) */
        }
        for (uint16_t i = 0; i < chunk_len; ++i) {
            sum += buf[i];
        }
    }

    return static_cast<UInt16>(~sum & 0xFFFFu);
}

/* ============================================================
 * queryTeds
 * ============================================================ */

UInt16 EEPROMTedsStore::queryTeds(
    UInt8   tedsAccessCode,
    UInt16  channelId,
    UInt8  *attrib,
    UInt8  *status,
    UInt32 *size,
    UInt16 *cksum,
    UInt32 *maxSize)
{
    uint16_t entry_addr = 0, entry_len = 0;

    if (!findEntry(static_cast<UInt8>(channelId),
                   tedsAccessCode, &entry_addr, &entry_len)) {
        /* Unsupported TEDS: set attrib.NotAvail */
        *attrib  = 0x02u; /* bit1: NotAvail */
        *status  = 0x00u;
        *size    = 0;
        *cksum   = 0;
        *maxSize = 0;
        return ERR_NONE; /* spec: every Query TEDS must be answered (return NotAvail, not an error) */
    }

    *attrib  = 0x01u; /* bit0: ReadOnly */
    *status  = 0x00u;
    *size    = entry_len;
    *cksum   = calcChecksum(entry_addr, entry_len);
    *maxSize = entry_len;
    return ERR_NONE;
}

/* ============================================================
 * readTedsSegment
 * ============================================================ */

UInt16 EEPROMTedsStore::readTedsSegment(
    UInt8       tedsAccessCode,
    UInt16      channelId,
    UInt32      offset,
    OctetArray *block)
{
    if (block == nullptr || block->data == nullptr) return ERR_MEMORY;

    uint16_t entry_addr = 0, entry_len = 0;

    if (!findEntry(static_cast<UInt8>(channelId),
                   tedsAccessCode, &entry_addr, &entry_len)) {
        /* Not found: spec 11.2.2.2 - all ones offset, 0 octets */
        block->length = 0;
        return ERR_NONE;
    }

    if (offset >= entry_len) {
        block->length = 0;
        return ERR_NONE;
    }

    /* offset is a UInt32, but the EEPROM address space must fit in uint16_t.
     * Reject access where entry_addr + offset exceeds 0xFFFF. */
    if (offset > 0xFFFFu || (uint32_t)entry_addr + offset > 0xFFFFu) {
        block->length = 0;
        return ERR_MEMORY;
    }

    uint16_t read_start = static_cast<uint16_t>(entry_addr + offset);
    uint16_t available  = static_cast<uint16_t>(entry_len - (uint16_t)offset);
    uint16_t read_len   = (block->length < available) ? block->length : available;

    if (read_fn_(read_start, block->data, read_len, user_) != 0)
        return ERR_MEMORY;

    block->length = read_len;
    return ERR_NONE;
}

/* ============================================================
 * writeTedsSegment: not supported (read only)
 * ============================================================ */

UInt16 EEPROMTedsStore::writeTedsSegment(
    UInt8      /*tedsAccessCode*/,
    UInt16     /*channelId*/,
    UInt32     /*offset*/,
    OctetArray /*block*/)
{
    return ERR_ILLEGAL;
}

} // namespace IEEE1451Dot0