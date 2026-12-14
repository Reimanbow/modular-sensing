/** @file i2c_script.h Sensor-script bytecode runtime. */
#ifndef IEEE1451_I2C_SCRIPT_H
#define IEEE1451_I2C_SCRIPT_H
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

#define I2C_SCRIPT_BUFFER_SIZE 8192u
#define I2C_SCRIPT_REGISTER_COUNT 4u
#define I2C_SCRIPT_REGISTER_SIZE 8u

#define I2C_SCRIPT_R0 0x00u
#define I2C_SCRIPT_R1 0x01u
#define I2C_SCRIPT_R2 0x02u
#define I2C_SCRIPT_R3 0x03u
#define I2C_SCRIPT_BUFFER 0x04u
#define I2C_SCRIPT_NONE 0x05u

#define I2C_SCRIPT_OP_LOAD 0x00u
#define I2C_SCRIPT_OP_MOV 0x01u
#define I2C_SCRIPT_OP_AND 0x02u
#define I2C_SCRIPT_OP_OR 0x03u
#define I2C_SCRIPT_OP_XOR 0x04u
#define I2C_SCRIPT_OP_NOT 0x05u
#define I2C_SCRIPT_OP_SHIFT_L 0x06u
#define I2C_SCRIPT_OP_SHIFT_R 0x07u
#define I2C_SCRIPT_OP_BSWAP 0x08u
#define I2C_SCRIPT_OP_WRITE 0x20u
#define I2C_SCRIPT_OP_READ 0x21u
#define I2C_SCRIPT_OP_WRITE_READ 0x22u
#define I2C_SCRIPT_OP_VERIFY 0x40u
#define I2C_SCRIPT_OP_WAIT 0x60u
#define I2C_SCRIPT_OP_POLL 0x61u
#define I2C_SCRIPT_OP_END 0xFFu

#define I2C_SCRIPT_VERIFY_CRC 0x00u
#define I2C_SCRIPT_VERIFY_SUM 0x01u
#define I2C_SCRIPT_VERIFY_XOR 0x02u
#define I2C_SCRIPT_VERIFY_FLETCHER 0x03u
#define I2C_SCRIPT_VERIFY_REFIN 0x01u
#define I2C_SCRIPT_VERIFY_REFOUT 0x02u
#define I2C_SCRIPT_VERIFY_CHECK_LE 0x04u
#define I2C_SCRIPT_VERIFY_INCLUDE_ADDR 0x08u
#define I2C_SCRIPT_VERIFY_INCLUDE_WRITE 0x10u
#define I2C_SCRIPT_VERIFY_CRC4_HIGH 0x20u
#define I2C_SCRIPT_VERIFY_SUM_ONES_COMP 0x40u
#define I2C_SCRIPT_VERIFY_SUM_TWOS_COMP 0x80u

#define I2C_SCRIPT_POLL_MASK_EQ 0x00u
#define I2C_SCRIPT_POLL_GREATER_EQUAL 0x01u
#define I2C_SCRIPT_POLL_ACK 0x02u

#define I2C_SCRIPT_OK 0
#define I2C_SCRIPT_ERR_NULL -1
#define I2C_SCRIPT_ERR_FORMAT -2
#define I2C_SCRIPT_ERR_IO -3
#define I2C_SCRIPT_ERR_NO_END -4
#define I2C_SCRIPT_ERR_BUF_FULL -5
#define I2C_SCRIPT_ERR_UNSUPPORTED -6
#define I2C_SCRIPT_ERR_VERIFY -7
#define I2C_SCRIPT_ERR_POLL_TIMEOUT -8

typedef struct {
  uint64_t registers[I2C_SCRIPT_REGISTER_COUNT];
  uint8_t buffer[I2C_SCRIPT_BUFFER_SIZE];
  uint16_t buffer_len;
  uint16_t last_rx_offset;
  uint16_t last_rx_len;
  uint8_t last_rx_target;
  uint8_t last_dev_addr;
  const uint8_t *last_write_data;
  uint16_t last_write_len;
  uint8_t has_last_rx;
} i2c_script_context_t;

typedef struct {
  int (*i2c_write)(uint8_t, const uint8_t *, uint16_t);
  int (*i2c_read)(uint8_t, uint8_t *, uint16_t);
  int (*i2c_write_read)(uint8_t, const uint8_t *, uint16_t, uint8_t *,
                        uint16_t);
  void (*delay_ms)(uint16_t);
} i2c_script_ops_t;

int i2c_script_execute(i2c_script_context_t *, const uint8_t *, uint16_t,
                       const i2c_script_ops_t *, uint8_t *, uint16_t,
                       uint16_t *);
int i2c_script_collect_addrs(const uint8_t *, uint16_t, uint8_t *, uint8_t,
                             uint8_t *);

#ifdef __cplusplus
}
#endif
#endif