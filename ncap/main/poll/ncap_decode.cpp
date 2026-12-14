/**
 * @file ncap_decode.cpp
 * @brief TC TEDS / Calibration TEDS parser
 */
#include <sdkconfig.h>

#include <stdio.h>
#include <string.h>

#include "ncap_decode.h"

/* Convert PhysicalUnits mechanically to SI unit notation (e.g. "m^-1.kg.s^-2").
 * "unknown" if UnitType is not SI_UNITS(0) or every exponent is 0. */
static void format_si_unit(uint8_t unit_type, const int exp2[9], char *out, size_t out_len)
{
    static const char *const SYMBOLS[9] = { "rad", "sr", "m", "kg", "s", "A", "K", "mol", "cd" };

    snprintf(out, out_len, "unknown");
    if (unit_type != 0) return;

    char   tmp[SI_UNIT_STR_LEN] = "";
    size_t pos = 0;
    for (int i = 0; i < 9; ++i) {
        const int e2 = exp2[i];
        if (e2 == 0) continue;
        int n;
        if (e2 == 2)          n = snprintf(tmp + pos, sizeof(tmp) - pos, "%s%s", pos ? "." : "", SYMBOLS[i]);
        else if (e2 % 2 == 0) n = snprintf(tmp + pos, sizeof(tmp) - pos, "%s%s^%d", pos ? "." : "", SYMBOLS[i], e2 / 2);
        else                  n = snprintf(tmp + pos, sizeof(tmp) - pos, "%s%s^%d/2", pos ? "." : "", SYMBOLS[i], e2);
        if (n < 0 || (size_t)n >= sizeof(tmp) - pos) return;   /* Also unknown if the notation is too long */
        pos += (size_t)n;
    }
    if (pos > 0) snprintf(out, out_len, "%s", tmp);
}

ChanInfo parse_tc_teds(const uint8_t *buf, uint16_t len)
{
    ChanInfo info;
    if (!buf || len < 6) return info;

    /* 4-byte big-endian length field (including the 2-byte checksum) -> end of data */
    uint32_t teds_total = ((uint32_t)buf[0] << 24) | ((uint32_t)buf[1] << 16)
                        | ((uint32_t)buf[2] <<  8) |  (uint32_t)buf[3];
    uint16_t data_end   = (uint16_t)(4u + teds_total - 2u);
    if (data_end > len) data_end = len;

    uint16_t pos = 4;
    while (pos + 2 <= data_end) {
        uint8_t  type = buf[pos];
        uint8_t  vlen = buf[pos + 1];
        uint16_t voff = (uint16_t)(pos + 2);
        pos = (uint16_t)(voff + vlen);
        if (pos > data_end) break;

        if (type == 12) {  /* PhysicalUnits */
            uint8_t unit_type = 0;
            /* Types 51-59: radians, steradians, meters, kilograms, seconds,
             * amperes, kelvins, moles, candelas. encoded = exp*2+128;
             * omitted (no TLV) means exponent 0. */
            int exp2[9] = {};   /* Exponent x 2 */
            uint16_t sp = voff;
            while (sp + 2 <= voff + vlen) {
                uint8_t st = buf[sp];
                uint8_t sl = buf[sp + 1];
                sp = (uint16_t)(sp + 2);
                if (st == 50 && sl == 1) unit_type = buf[sp];
                if (st >= 51 && st <= 59 && sl == 1) exp2[st - 51] = (int)buf[sp] - 128;
                sp = (uint16_t)(sp + sl);
            }
            format_si_unit(unit_type, exp2, info.unit, sizeof(info.unit));
        }
        else if (type == 18) {  /* Sample */
            uint16_t sp = voff;
            while (sp + 2 <= voff + vlen) {
                uint8_t st = buf[sp];
                uint8_t sl = buf[sp + 1];
                sp = (uint16_t)(sp + 2);
                if (st == 40 && sl == 1) info.dat_model = buf[sp];  /* DatModel */
                if (st == 41 && sl == 1) info.mod_lenth = buf[sp];  /* ModLenth */
                if (st == 42 && sl == 2) info.sig_bits  = (uint16_t)(((uint16_t)buf[sp] << 8) | buf[sp + 1]);  /* SigBits */
                sp = (uint16_t)(sp + sl);
            }
        }
    }
    return info;
}

/* Big-endian 4 bytes -> float (ESP32 is little-endian) */
static float be_to_float(const uint8_t *p)
{
    uint32_t v = ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16)
               | ((uint32_t)p[2] <<  8) |  (uint32_t)p[3];
    float f;
    memcpy(&f, &v, sizeof(f));
    return f;
}

bool parse_cal_teds(const uint8_t *buf, uint16_t len, float *a0, float *a1)
{
    if (!buf || !a0 || !a1 || len < 6) return false;

    uint32_t teds_total = ((uint32_t)buf[0] << 24) | ((uint32_t)buf[1] << 16)
                        | ((uint32_t)buf[2] <<  8) |  (uint32_t)buf[3];
    uint16_t data_end   = (uint16_t)(4u + teds_total - 2u);
    if (data_end > len) data_end = len;

    uint16_t pos = 4;
    while (pos + 2 <= data_end) {
        uint8_t  type = buf[pos];
        uint8_t  vlen = buf[pos + 1];
        uint16_t voff = (uint16_t)(pos + 2);
        pos = (uint16_t)(voff + vlen);
        if (pos > data_end) break;

        if (type != 20) continue;  /* LinOnly */

        uint16_t sp = voff;
        while (sp + 2 <= voff + vlen) {
            uint8_t st = buf[sp];
            uint8_t sl = buf[sp + 1];
            sp = (uint16_t)(sp + 2);
            if (st == 51 && sl == 8 && sp + 8 <= data_end) {  /* CoefSet */
                *a0 = be_to_float(&buf[sp]);      /* intercept */
                *a1 = be_to_float(&buf[sp + 4]);  /* slope */
                return true;
            }
            sp = (uint16_t)(sp + sl);
        }
    }
    return false;
}

float chan_raw_to_value(const ChanInfo &ci, const uint8_t *raw, uint16_t len,
                        int64_t *raw_out)
{
    /* Fold the raw data into a big-endian integer and convert it to a physical
     * value with the linear coefficients of the Calibration TEDS (the TC TEDS unit is SI).
     * Channels without a Calibration TEDS use identity coefficients, so value = raw. */
    if (!raw || len == 0 || len > 8) {
        if (raw_out) *raw_out = 0;
        return ci.a0;
    }

    uint64_t bits = 0;
    for (uint16_t i = 0; i < len; ++i)
        bits = (bits << 8) | raw[i];

    const uint16_t storage_bits = (uint16_t)(len * 8u);
    const uint16_t nbits = (ci.sig_bits > 0 && ci.sig_bits <= storage_bits)
                         ? ci.sig_bits : storage_bits;
    const uint64_t mask = nbits == 64 ? UINT64_MAX : ((UINT64_C(1) << nbits) - 1u);
    bits &= mask;

    int64_t raw_val;
    if (ci.dat_model == 0) {
        const uint64_t sign = UINT64_C(1) << (nbits - 1u);
        raw_val = (bits & sign) ? (int64_t)(bits | ~mask) : (int64_t)bits;
    } else {
        raw_val = (int64_t)bits;
    }
    if (raw_out) *raw_out = raw_val;
    return ci.a0 + ci.a1 * (float)raw_val;
}

