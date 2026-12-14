/**
 * @file ncap_decode.h
 * @brief TC TEDS / Calibration TEDS parser
 *
 * Parses the TC TEDS binary read with fn=2 (Read TEDS segment) and returns
 * the SI unit notation of PhysicalUnits and the sample size in bytes (mod_lenth).
 * Physical quantity names (temperature, humidity, ...) are not in the TEDS and are not guessed.
 * The linear correction coefficients (a0, a1) come from the Calibration TEDS (accessCode=5).
 * With this information the NCAP decodes and converts data without knowing the sensor model.
 */
#pragma once
#include <sdkconfig.h>

#include <stddef.h>
#include <stdint.h>

/** Maximum length of the SI unit notation (including the terminator) */
static constexpr size_t SI_UNIT_STR_LEN = 48;

/**
 * @brief Information on one channel taken from the TC TEDS / Calibration TEDS.
 */
struct ChanInfo {
    /* TransducerChannel ID. IDs need not be contiguous, so the TIM is queried
     * with this value (channelIds of fn=14), not with the array position. */
    uint8_t  ch_id     = 0;
    /* SI unit notation of TC TEDS PhysicalUnits (e.g. "K", "m^-1.kg.s^-2").
     * "unknown" if UnitType is not SI or every exponent is 0. */
    char     unit[SI_UNIT_STR_LEN] = "unknown";
    uint8_t  mod_lenth = 0;     /* TC TEDS Sample.ModLenth (raw data size in bytes) */
    uint8_t  dat_model = 0;     /* TC TEDS Sample.DatModel (0=signed, 1=unsigned, 2=float) */
    uint16_t sig_bits  = 0;     /* TC TEDS Sample.SigBits (significant bits; 0 = not read -> mod_lenth*8 is used) */
    float    a0        = 0.0f;  /* Calibration TEDS LinOnly intercept */
    float    a1        = 1.0f;  /* Calibration TEDS LinOnly slope */
    bool     cal_valid = false; /* Calibration TEDS read successfully (false = identity coefficients) */
};

/**
 * @brief Parse a TC TEDS binary and return the SI unit notation and mod_lenth.
 *
 * @param buf TC TEDS binary (valueUInt8Array.data of fn=2 outArgs[1])
 * @param len Binary length
 * @return ChanInfo (on failure unit="unknown", mod_lenth=0; a0/a1 stay identity)
 */
ChanInfo parse_tc_teds(const uint8_t *buf, uint16_t len);

/**
 * @brief Get the linear correction coefficients from a Calibration TEDS binary.
 *
 * TLV format (IEEE 1451.0-2024 6.6.3):
 *   sub-TLV of Type 20 (LinOnly):
 *     Type 51 (CoefSet): Float32Array [intercept, slope] (big-endian, 8 bytes)
 *
 * @param buf Calibration TEDS binary
 * @param len Binary length
 * @param a0  [out] intercept
 * @param a1  [out] slope
 * @return true on success (a0/a1 are unchanged on failure)
 */
bool parse_cal_teds(const uint8_t *buf, uint16_t len, float *a0, float *a1);

/**
 * @brief Convert the raw bytes of fn=1 to a physical value.
 *
 * Folds the raw data into a big-endian integer (sign-extended by SigBits if DatModel is signed)
 * and computes value = a0 + a1 * raw with the linear coefficients of the Calibration TEDS.
 *
 * @param ci      Channel information
 * @param raw     Raw bytes (big-endian, up to 8 bytes)
 * @param len     Length of the raw bytes
 * @param raw_out [out] Integer after SigBits masking and sign extension (may be nullptr)
 * @return Physical value
 */
float chan_raw_to_value(const ChanInfo &ci, const uint8_t *raw, uint16_t len,
                        int64_t *raw_out);

