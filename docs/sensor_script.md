# Sensor script

English | [日本語](sensor_script.ja.md)

A sensor script is the sequence of I2C operations for reading a sensor. It is stored in the EEPROM of the sensor module (in the End-Users' Application-Specific TEDS), and the TIM runs it. No sensor-specific code is needed on the TIM.

Scripts are written as text (`.asm`). `teds/build.py` converts them to bytes and puts them into the EEPROM image.

## Execution model

- **Registers**: four, `r0` to `r3`. Each is a 64-bit unsigned integer.
- **Buffer**: `buffer`. Up to 8192 bytes; data that is read is appended to the end.
- Each run starts from a clean state (registers 0, buffer empty). A value read in INIT cannot be used in READ.
- A script always ends with `END`. The register or buffer given to `END` becomes the raw data the TIM returns to the NCAP.
- I2C addresses are written as 7-bit addresses (0x00–0x7F).

The TIM opens the TCA9548A port before running the script, so the script does not need to touch the multiplexer.

## Syntax

```
# comment
INIT:
    WRITE 0x44, 0x30, 0xa2
    WAIT 2
    END none

READ:
    WRITE 0x44, 0x24, 0x00
    WAIT 15
    READ r0, 0x44, 6
    VERIFY r0, crc, 2, 1, 0x00, 8, 0x31, 0xff, 0x00
    LOAD r1, 0xffff
    AND r0, r1
    END r0
```

- Write each script under a heading `INIT:`, `OPERATE:`, `IDLE:` or `READ:` (case does not matter). Unused headings can be left out.
- One instruction per line. Operands are separated by commas or spaces.
- Numbers can be decimal or hexadecimal with `0x`.
- Everything from `#` to the end of the line is a comment.

For when each heading is run, see [eeprom_layout.md](eeprom_layout.md).

## Instructions

### Registers

- `LOAD rN, value` — put a 64-bit constant into rN.
- `MOV rD, rS` — rD = rS
- `AND rD, rS` — rD = rD AND rS
- `OR rD, rS` — rD = rD OR rS
- `XOR rD, rS` — rD = rD XOR rS
- `NOT rD, rS` — rD = NOT rS
- `SHL rD, n` / `SHR rD, n` — shift rD left / right by n bits (also written `SHIFT_L` / `SHIFT_R`). If n is 64 or more, the result is 0.
- `BSWAP target, n` — reverse the byte order.
  - Target is a register: reverse the order of the low n bytes (1–8). Higher bits become 0.
  - Target is `buffer`: split the whole buffer into n-byte pieces and reverse each. The buffer length must be a multiple of n. Used to fix little-endian data.

### I2C

- `WRITE address, byte, byte, ...` — write bytes.
- `READ dest, address, length` — read length bytes.
- `WRITE_READ dest, address, byte, ..., length` — write bytes, then (with a repeated start) read length bytes. Used for sensors where a register is selected before reading.

The destination is one of:

- `r0`–`r3`: the bytes read (1–8) are stored as an integer with the first byte as the most significant.
- `buffer`: the bytes read are appended to the buffer.

### Waiting

- `WAIT ms` — wait for the given time (also written `DELAY_MS`). Used to wait for a measurement to finish.
- `POLL condition, interval_ms, timeout_ms, [condition values], I2C instruction, address, [byte, ...], length` — repeat an I2C read until the condition holds. Used to wait for a ready bit.
  - `mask_eq mask, expected`: until (value read AND mask) = expected
  - `greater_equal expected`: until value read ≥ expected
  - `ack`: until the I2C transfer succeeds (an ACK is returned). No condition values
  - The I2C instruction is `read` or `write_read`. The read length is 1–8 bytes, and the value read is kept neither in a register nor in the buffer.
  - If the condition does not hold before the timeout, the script ends with an error.

Example: read register 0x00 every 10 ms, for up to 100 ms, until bit 7 is set.

```
POLL mask_eq, 10, 100, 0x80, 0x80, write_read, 0x40, 0x00, 1
```

### Checking

- `VERIFY target, method, data_len, check_len, flags, bit_width, parameters...`

Checks the data read by the preceding `READ` or `WRITE_READ`. The target must be the same as the destination of that read. If a `WRITE` comes in between, the check cannot be done.

The data read is split into pieces of "data_len + check_len" bytes. For each piece a check value is computed from the data part and compared with the check part. If all match, the check parts are removed and only the data parts remain. If any does not match, the script ends with an error.

For example, the SHT30 returns 6 bytes: "temperature 2 bytes + CRC 1 byte + humidity 2 bytes + CRC 1 byte". Checking with data_len 2 and check_len 1 leaves 4 bytes (temperature 2 + humidity 2).

Methods and their parameters:

- `crc`: polynomial, initial value, final XOR value
- `sum`: initial value (sum of bytes)
- `xor`: initial value (XOR of bytes)
- `fletcher`: initial value 1, initial value 2

bit_width is the number of bits of the check value (1–64). flags is the sum of the following values:

- 0x01: reflect each input byte before computing (crc only)
- 0x02: reflect the result (crc only)
- 0x04: read the check part as little-endian
- 0x08: include the I2C address byte in the computation
- 0x10: include the bytes written just before (the write part of WRITE_READ) in the computation
- 0x20: a 4-bit CRC is in the upper 4 bits of the check byte (crc only)
- 0x40: take the ones' complement of the sum (sum only)
- 0x80: take the two's complement of the sum (sum only)

### End

- `END target` — end the script.
  - `r0`–`r3`: return the 64 bits of the register as 8 bytes, most significant first.
  - `buffer`: return the buffer content as is.
  - `none`: return nothing (used for INIT, OPERATE and IDLE).

`END r0` always returns 8 bytes, so set ModLenth in the TransducerChannel TEDS of that channel to 8. The NCAP can convert at most 8 bytes to a physical value.

## Errors

When a script ends with an error, the TIM returns the following error code to the NCAP:

- POLL timeout: TIMEOUT
- buffer overflow: MEMORY_RESOURCE_EXCEEDED
- malformed instruction, missing END: FATAL_TEDS_ERROR
- I2C transfer failure, VERIFY mismatch: 4096 (in the manufacturer-defined range; means communication with the sensor failed)

## Byte format

The instruction format output by `build.py`. All numbers are big-endian. Operand numbers: 0–3 are registers, 4 is buffer, 5 is none.

- `00` LOAD: `[00][register][value 8B]`
- `01`–`05` MOV / AND / OR / XOR / NOT: `[op][rD][rS]`
- `06` / `07` SHL / SHR: `[op][rD][n]`
- `08` BSWAP: `[08][target][n]`
- `20` WRITE: `[20][address][length 2B][data]`
- `21` READ: `[21][dest][address][length 2B]`
- `22` WRITE_READ: `[22][dest][address][write length 2B][data][read length 2B]`
- `40` VERIFY: `[40][target][method][data_len 2B][check_len][flags][bit_width][parameters]`
  - crc: `[polynomial 8B][initial 8B][XOR value 8B]`
  - sum / xor: `[initial 8B]`
  - fletcher: `[initial1 8B][initial2 8B]`
- `60` WAIT: `[60][ms 2B]`
- `61` POLL: `[61][condition][interval 2B][timeout 2B][condition values][I2C instruction (without dest)]`
  - condition values: `[mask 8B][expected 8B]` for mask_eq, `[expected 8B]` for greater_equal, none for ack
- `FF` END: `[FF][target]`
