/**
 * @file endian.h
 * @brief IEEE 1451.0 Big-Endian conversion utilities
 *
 * IEEE 1451.0-2024 Section 6.2 puts the most significant octet of a
 * multi-octet numeric value first, so all multi-byte numeric values in
 * TEDS and messages are stored and transmitted in Big-Endian (Network
 * Byte Order).
 */
#ifndef IEEE1451_ENDIAN_H
#define IEEE1451_ENDIAN_H

#include <stdint.h>
#include <string.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Detect system endianness at compile time
 */
#if defined(__BYTE_ORDER__) && __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
    #define IEEE1451_BIG_ENDIAN 1
#elif defined(__BYTE_ORDER__) && __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__
    #define IEEE1451_LITTLE_ENDIAN 1
#elif defined(_WIN32) || defined(__i386__) || defined(__x86_64__) || \
      defined(__arm__) || defined(__aarch64__) || defined(__XTENSA__)
    /* Most common platforms are little-endian */
    #define IEEE1451_LITTLE_ENDIAN 1
#else
    /* Default to little-endian, can be overridden */
    #define IEEE1451_LITTLE_ENDIAN 1
#endif

/*============================================================================
 * Byte swap functions
 *============================================================================*/

/**
 * @brief Swap bytes in a 16-bit value
 */
static inline uint16_t ieee1451_bswap16(uint16_t val) {
    return (uint16_t)((val >> 8) | (val << 8));
}

/**
 * @brief Swap bytes in a 32-bit value
 */
static inline uint32_t ieee1451_bswap32(uint32_t val) {
    return ((val >> 24) & 0x000000FF) |
           ((val >>  8) & 0x0000FF00) |
           ((val <<  8) & 0x00FF0000) |
           ((val << 24) & 0xFF000000);
}

/**
 * @brief Swap bytes in a 64-bit value
 */
static inline uint64_t ieee1451_bswap64(uint64_t val) {
    return ((val >> 56) & 0x00000000000000FFULL) |
           ((val >> 40) & 0x000000000000FF00ULL) |
           ((val >> 24) & 0x0000000000FF0000ULL) |
           ((val >>  8) & 0x00000000FF000000ULL) |
           ((val <<  8) & 0x000000FF00000000ULL) |
           ((val << 24) & 0x0000FF0000000000ULL) |
           ((val << 40) & 0x00FF000000000000ULL) |
           ((val << 56) & 0xFF00000000000000ULL);
}

/*============================================================================
 * Host to Big-Endian conversion (for serialization/writing)
 *============================================================================*/

#ifdef IEEE1451_BIG_ENDIAN
    #define ieee1451_htobe16(x) (x)
    #define ieee1451_htobe32(x) (x)
    #define ieee1451_htobe64(x) (x)
#else
    #define ieee1451_htobe16(x) ieee1451_bswap16(x)
    #define ieee1451_htobe32(x) ieee1451_bswap32(x)
    #define ieee1451_htobe64(x) ieee1451_bswap64(x)
#endif

/*============================================================================
 * Big-Endian to Host conversion (for deserialization/reading)
 *============================================================================*/

#define ieee1451_be16toh(x) ieee1451_htobe16(x)
#define ieee1451_be32toh(x) ieee1451_htobe32(x)
#define ieee1451_be64toh(x) ieee1451_htobe64(x)

/*============================================================================
 * Write functions (Host -> Big-Endian -> Buffer)
 *============================================================================*/

/**
 * @brief Write UInt16 to buffer in Big-Endian format
 */
static inline void ieee1451_write_be16(uint8_t *buf, uint16_t val) {
    uint16_t be_val = ieee1451_htobe16(val);
    memcpy(buf, &be_val, sizeof(uint16_t));
}

/**
 * @brief Write UInt32 to buffer in Big-Endian format
 */
static inline void ieee1451_write_be32(uint8_t *buf, uint32_t val) {
    uint32_t be_val = ieee1451_htobe32(val);
    memcpy(buf, &be_val, sizeof(uint32_t));
}

/**
 * @brief Write UInt64 to buffer in Big-Endian format
 */
static inline void ieee1451_write_be64(uint8_t *buf, uint64_t val) {
    uint64_t be_val = ieee1451_htobe64(val);
    memcpy(buf, &be_val, sizeof(uint64_t));
}

/**
 * @brief Write Float32 to buffer in Big-Endian format
 *
 * IEEE 754 float is treated as a 32-bit value for byte ordering.
 */
static inline void ieee1451_write_be_float32(uint8_t *buf, float val) {
    uint32_t tmp;
    memcpy(&tmp, &val, sizeof(float));
    ieee1451_write_be32(buf, tmp);
}

/**
 * @brief Write Float64 to buffer in Big-Endian format
 *
 * IEEE 754 double is treated as a 64-bit value for byte ordering.
 */
static inline void ieee1451_write_be_float64(uint8_t *buf, double val) {
    uint64_t tmp;
    memcpy(&tmp, &val, sizeof(double));
    ieee1451_write_be64(buf, tmp);
}

/*============================================================================
 * Read functions (Buffer -> Big-Endian -> Host)
 *============================================================================*/

/**
 * @brief Read UInt16 from buffer in Big-Endian format
 */
static inline uint16_t ieee1451_read_be16(const uint8_t *buf) {
    uint16_t be_val;
    memcpy(&be_val, buf, sizeof(uint16_t));
    return ieee1451_be16toh(be_val);
}

/**
 * @brief Read UInt32 from buffer in Big-Endian format
 */
static inline uint32_t ieee1451_read_be32(const uint8_t *buf) {
    uint32_t be_val;
    memcpy(&be_val, buf, sizeof(uint32_t));
    return ieee1451_be32toh(be_val);
}

/**
 * @brief Read UInt64 from buffer in Big-Endian format
 */
static inline uint64_t ieee1451_read_be64(const uint8_t *buf) {
    uint64_t be_val;
    memcpy(&be_val, buf, sizeof(uint64_t));
    return ieee1451_be64toh(be_val);
}

/**
 * @brief Read Float32 from buffer in Big-Endian format
 */
static inline float ieee1451_read_be_float32(const uint8_t *buf) {
    uint32_t tmp = ieee1451_read_be32(buf);
    float val;
    memcpy(&val, &tmp, sizeof(float));
    return val;
}

/**
 * @brief Read Float64 from buffer in Big-Endian format
 */
static inline double ieee1451_read_be_float64(const uint8_t *buf) {
    uint64_t tmp = ieee1451_read_be64(buf);
    double val;
    memcpy(&val, &tmp, sizeof(double));
    return val;
}

#ifdef __cplusplus
}
#endif

#endif /* IEEE1451_ENDIAN_H */