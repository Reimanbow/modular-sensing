/**
 * @file transducer_services/teds_types.h
 * @brief IEEE 1451.0-2024 TEDS-related types
 *
 * Defines TEDS access codes, attribute flags and status flags.
 *
 * @see IEEE 1451.0-2024 Section 11.2.1 (Query TEDS, Read/Write TEDS segment)
 */
#ifndef IEEE1451_TEDS_TYPES_H
#define IEEE1451_TEDS_TYPES_H

#include <args/basic_types.h>

namespace IEEE1451Dot0 {

/**
 * @brief TEDS access code
 *
 * Selects which TEDS to operate on. Used as the tEDSAccessCode argument
 * of CommonCmd fn=1-4 (Query/Read/Write/Update TEDS).
 *
 * NOTE 1: stored in the TIM ROM or in the sensor module EEPROM
 * NOTE 2: optional TEDS
 * NOTE 3: TEDS required by this project
 *
 * @see IEEE 1451.0-2024 Table 72 — TEDS Access Codes
 */
enum class TedsAccessCode : Args::UInt8 {
    META_TEDS       = 1,  ///< Meta-TEDS (NOTE 1, Required)
    META_ID_TEDS    = 2,  ///< MetaIdentification TEDS (NOTE 2, Optional)
    CHAN_TEDS       = 3,  ///< TransducerChannel TEDS (NOTE 1, Required)
    CHAN_ID_TEDS    = 4,  ///< TransducerChannel Identification TEDS (NOTE 2, Optional)
    CAL_TEDS        = 5,  ///< Calibration TEDS (NOTE 1, Optional)
    CAL_ID_TEDS     = 6,  ///< Calibration Identification TEDS (NOTE 2, Optional)
    EUA_TEDS        = 7,  ///< End Users' Application-Specific TEDS (NOTE 3, Required)
    FREQ_RESP_TEDS  = 8,  ///< Frequency Response TEDS (NOTE 1, Optional)
    TRANSFER_TEDS   = 9,  ///< Transfer Function TEDS (NOTE 1, Optional)
    COMMAND_TEDS    = 10, ///< Commands TEDS (NOTE 2, Optional)
    LOC_TITLE_TEDS  = 11, ///< Location and Title TEDS (NOTE 2, Optional)
    XDCR_NAME       = 12, ///< User's Transducer Name TEDS (NOTE 3, Required)
    PHY_TEDS        = 13, ///< PHY TEDS (NOTE 1, Required)
    GEO_LOC_TEDS    = 14, ///< Geographic Location TEDS (NOTE 2, Optional)
    UNITS_EXT       = 15, ///< Units Extension TEDS (NOTE 2, Optional)
    SECURITY_TEDS   = 16, ///< Security TEDS (Optional)
    TIME_SYNC_TEDS  = 17, ///< Time Synchronous TEDS (Optional)
    // 18-127: Reserved
    // 128-255: Manufacturer-defined
};

/**
 * @brief TEDS attribute flags (tEDSAttrib)
 *
 * One-byte bit field in the Query TEDS / Update TEDS reply.
 * Flags are combined with OR.
 *
 * @see IEEE 1451.0-2024 Table 74 — TEDS Attributes
 */
static constexpr Args::UInt8 TEDS_ATTRIB_READ_ONLY    = (1u << 0); ///< Read only (not writable)
static constexpr Args::UInt8 TEDS_ATTRIB_NOT_AVAIL    = (1u << 1); ///< Not supported (does not exist for this TransducerChannel)
static constexpr Args::UInt8 TEDS_ATTRIB_INVALID      = (1u << 2); ///< The current TEDS image is invalid
static constexpr Args::UInt8 TEDS_ATTRIB_VIRTUAL      = (1u << 3); ///< Virtual TEDS (stored outside the TIM, managed by the NCAP/host)
static constexpr Args::UInt8 TEDS_ATTRIB_TEXT_TEDS    = (1u << 4); ///< Text-based TEDS
static constexpr Args::UInt8 TEDS_ATTRIB_ADAPTIVE     = (1u << 5); ///< The TIM/TransducerChannel may change the contents on its own
static constexpr Args::UInt8 TEDS_ATTRIB_MFGR_DEFINE  = (1u << 6); ///< Manufacturer defined (follows the standard structure only with TextTEDS)
// bit 7: Reserved

/**
 * @brief TEDS status flags (tEDSStatus)
 *
 * One-byte bit field in the Query TEDS / Update TEDS reply.
 *
 * @see IEEE 1451.0-2024 Table 75 — TEDS Status
 */
static constexpr Args::UInt8 TEDS_STATUS_TOO_LARGE    = (1u << 0); ///< The received TEDS image did not fit in the allocated memory
// bit 1-3: Reserved
// bit 4-7: Open to manufacturers

} // namespace IEEE1451Dot0

#endif /* IEEE1451_TEDS_TYPES_H */