/**
 * @file transducer_services/tim/euasteds.h
 * @brief End-Users' Application-Specific TEDS parser
 *
 * Parses the EUASTEDS bytes read from the EEPROM and extracts
 * the I2C script of the requested kind.
 *
 * ## EUASTEDS structure (IEEE 1451.0-2024 6.10)
 *
 * ```
 * [TEDS length: 4B]
 * [T=3 ][L=5][TEDSID 5B]          <- standard TEDS identifier
 * [T=10][L=N][EndUserData N bytes] <- field holding the scripts
 *   [T=SCRIPT_INIT][L=M][script]
 *   [T=SCRIPT_READ][L=K][script]
 * [checksum: 2B]
 * ```
 *
 * ## Script kinds (type values inside EndUserData)
 *
 * | type | name            | when it runs (TIM firmware)               |
 * |------|-----------------|-------------------------------------------|
 * | 0x01 | SCRIPT_INIT     | once when the module is loaded at boot    |
 * | 0x02 | SCRIPT_OPERATE  | XdcrEither fn=1 (channel Operate)         |
 * | 0x03 | SCRIPT_IDLE     | XdcrEither fn=2 (channel Idle)            |
 * | 0x10 | SCRIPT_CONFIG   | reserved (not used)                       |
 * | 0x20 | SCRIPT_READ     | every XdcrOperate fn=1 (read data)        |
 * | 0xFF | SCRIPT_RESET    | reserved (only scanned for I2C addresses) |
 */
#ifndef IEEE1451_EUASTEDS_H
#define IEEE1451_EUASTEDS_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ============================================================
 * Script kinds
 * ============================================================ */

#define EUASTEDS_SCRIPT_INIT 0x01u
#define EUASTEDS_SCRIPT_OPERATE 0x02u
#define EUASTEDS_SCRIPT_IDLE 0x03u
#define EUASTEDS_SCRIPT_CONFIG 0x10u
#define EUASTEDS_SCRIPT_READ 0x20u
#define EUASTEDS_SCRIPT_RESET 0xFFu

/* ============================================================
 * TEDS field type values (IEEE 1451.0 6.10 Table 43)
 * ============================================================ */

#define EUASTEDS_FIELD_TEDSID 3u         /**< TEDS identifier field */
#define EUASTEDS_FIELD_END_USER_DATA 10u /**< User-defined data field */

/* ============================================================
 * Error codes
 * ============================================================ */

#define EUASTEDS_OK 0
#define EUASTEDS_ERR_NULL -1      /**< NULL pointer */
#define EUASTEDS_ERR_TOO_SHORT -2 /**< Buffer too short */
#define EUASTEDS_ERR_NO_DATA -3   /**< EndUserData field not found */
#define EUASTEDS_ERR_NO_SCRIPT -4 /**< No script of the requested kind \
                                   */
#define EUASTEDS_ERR_FORMAT -5    /**< Invalid 2-byte length TLV */

/* ============================================================
 * Parser
 * ============================================================ */

/**
 * @brief Extract the script of the requested kind from EUASTEDS
 *
 * Zero-copy: script_out points into teds_buf,
 * so teds_buf must outlive script_out.
 *
 * @param teds_buf       EUASTEDS bytes read from the EEPROM
 * @param teds_len       Length of teds_buf (bytes)
 * @param script_type    Kind of script (EUASTEDS_SCRIPT_*)
 * @param script_out     [out] Pointer to the start of the script (inside teds_buf)
 * @param script_len_out [out] Script size in bytes
 * @return EUASTEDS_OK or EUASTEDS_ERR_*
 */
int euasteds_get_script(const uint8_t *teds_buf, uint16_t teds_len,
                        uint8_t script_type, const uint8_t **script_out,
                        uint16_t *script_len_out);

#ifdef __cplusplus
}
#endif

#endif /* IEEE1451_EUASTEDS_H */