# LPS33HW, SA0=VDD (0x5d). CTRL_REG1 = 0x12: continuous mode, ODR 1 Hz, BDU=1.
# Register auto-increment is on by default (CTRL_REG2 IF_ADD_INC=1).
# ch2: TEMP_OUT_L/H (0x2b-0x2c), 16-bit two's complement, LSB first.
INIT:
    WRITE 0x5d, 0x10, 0x12
    END none

OPERATE:
    END none

IDLE:
    END none

READ:
    WRITE_READ buffer, 0x5d, 0x2b, 0x2
    BSWAP buffer, 0x2
    END buffer
