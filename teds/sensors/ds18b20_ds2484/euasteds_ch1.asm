# DS18B20 (1-Wire temperature) read through DS2484 (I2C-1-Wire bridge, fixed 0x18).
# DS18B20 is externally powered (VDD=3V3). The module has no 1-Wire pull-up resistor,
# so INIT enables the DS2484 active pull-up (APU).
# DS2484 commands: 0xF0 device reset, 0xD2 write configuration, 0xB4 1-Wire reset,
#   0xA5 1-Wire write byte, 0x96 1-Wire read byte, 0x87 1-Wire single bit,
#   0xE1 0xE1 set read pointer to the read data register.
# Status register (read pointer after each 1-Wire command):
#   bit0 1WB (busy), bit1 PPD (presence), bit5 SBR (single bit result).
# The scratchpad CRC is not verified: the DS2484 returns one byte per I2C read and
# VERIFY covers only the previous I2C read.
INIT:
    WRITE 0x18, 0xF0
    WAIT 0x1
    WRITE 0x18, 0xD2, 0xE1
    END none

OPERATE:
    END none

IDLE:
    END none

READ:
    # 1-Wire reset; require idle (1WB=0) and presence (PPD=1)
    WRITE 0x18, 0xB4
    POLL mask_eq, 0x1, 0xa, 0x3, 0x2, READ, 0x18, 0x1
    # Skip ROM, Convert T
    WRITE 0x18, 0xA5, 0xCC
    POLL mask_eq, 0x1, 0xa, 0x1, 0x0, READ, 0x18, 0x1
    WRITE 0x18, 0xA5, 0x44
    POLL mask_eq, 0x1, 0xa, 0x1, 0x0, READ, 0x18, 0x1
    # Conversion done when a read time slot returns 1 (SBR=1, 1WB=0); max 750 ms
    POLL mask_eq, 0xa, 0x3e8, 0x21, 0x20, WRITE_READ, 0x18, 0x87, 0x80, 0x1
    # 1-Wire reset, Skip ROM, Read Scratchpad
    WRITE 0x18, 0xB4
    POLL mask_eq, 0x1, 0xa, 0x3, 0x2, READ, 0x18, 0x1
    WRITE 0x18, 0xA5, 0xCC
    POLL mask_eq, 0x1, 0xa, 0x1, 0x0, READ, 0x18, 0x1
    WRITE 0x18, 0xA5, 0xBE
    POLL mask_eq, 0x1, 0xa, 0x1, 0x0, READ, 0x18, 0x1
    # Scratchpad byte 0 (temperature LSB) -> r0
    WRITE 0x18, 0x96
    POLL mask_eq, 0x1, 0xa, 0x1, 0x0, READ, 0x18, 0x1
    WRITE_READ r0, 0x18, 0xE1, 0xE1, 0x1
    # Scratchpad byte 1 (temperature MSB) -> r1
    WRITE 0x18, 0x96
    POLL mask_eq, 0x1, 0xa, 0x1, 0x0, READ, 0x18, 0x1
    WRITE_READ r1, 0x18, 0xE1, 0xE1, 0x1
    # r0 = (MSB << 8) | LSB  (signed 16-bit, 0.0625 C/LSB)
    SHL r1, 0x8
    OR r0, r1
    END r0
