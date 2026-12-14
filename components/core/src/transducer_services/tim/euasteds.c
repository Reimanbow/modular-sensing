/**
 * @file transducer_services/tim/euasteds.c
 * @brief End-Users' Application-Specific TEDS parser
 */
#include "euasteds.h"
#include <stddef.h>

/* Fixed header size at the start of a TEDS: length (4B) */
#define TEDS_HEADER_SIZE 4u

/* EUAS-TEDS only: type(1B) + big-endian length(2B). */
#define TLV_HEADER_SIZE 3u

/* Size of the checksum at the end of a TEDS */
#define TEDS_CKSUM_SIZE 2u

/**
 * @brief Scan a byte string for TLV fields and return the Value of the given type
 *
 * @param buf     Bytes to scan
 * @param buf_len Length of the bytes
 * @param target  Field type to look for
 * @param val_out [out] Pointer to the start of the Value (inside buf)
 * @param val_len [out] Size of the Value in bytes
 * @return 0 = found, -1 = not found
 */
static int tlv_find(const uint8_t *buf, uint16_t buf_len, uint8_t target,
                    const uint8_t **val_out, uint16_t *val_len) {
  uint16_t pos = 0;
  while (pos + TLV_HEADER_SIZE <= buf_len) {
    uint8_t type = buf[pos];
    uint16_t length = ((uint16_t)buf[pos + 1] << 8) | buf[pos + 2];
    uint16_t val_start = pos + TLV_HEADER_SIZE;

    if (val_start + length > buf_len)
      return -2;

    if (type == target) {
      *val_out = &buf[val_start];
      *val_len = length;
      return 0;
    }
    pos = val_start + length;
  }
  return -1;
}

int euasteds_get_script(const uint8_t *teds_buf, uint16_t teds_len,
                        uint8_t script_type, const uint8_t **script_out,
                        uint16_t *script_len_out) {
  if (!teds_buf || !script_out || !script_len_out)
    return EUASTEDS_ERR_NULL;

  /* TEDS length (4B) + minimal TLV (2B) + checksum (2B) */
  if (teds_len < TEDS_HEADER_SIZE + TLV_HEADER_SIZE + TEDS_CKSUM_SIZE)
    return EUASTEDS_ERR_TOO_SHORT;

  /* Skip the 4-byte TEDS length header and scan the TLV area
   * without the trailing checksum (2B) */
  const uint8_t *tlv_region = teds_buf + TEDS_HEADER_SIZE;
  uint16_t tlv_region_len = teds_len - TEDS_HEADER_SIZE - TEDS_CKSUM_SIZE;

  /* Find the EndUserData field (type=10) */
  const uint8_t *end_user_data = NULL;
  uint16_t end_user_data_len = 0;
  int found = tlv_find(tlv_region, tlv_region_len, EUASTEDS_FIELD_END_USER_DATA,
                       &end_user_data, &end_user_data_len);
  if (found == -2)
    return EUASTEDS_ERR_FORMAT;
  if (found != 0) {
    return EUASTEDS_ERR_NO_DATA;
  }

  /* Find the script kind inside EndUserData */
  found = tlv_find(end_user_data, end_user_data_len, script_type, script_out,
                   script_len_out);
  if (found == -2)
    return EUASTEDS_ERR_FORMAT;
  if (found != 0) {
    return EUASTEDS_ERR_NO_SCRIPT;
  }

  return EUASTEDS_OK;
}