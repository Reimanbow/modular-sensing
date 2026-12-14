# LPS33HW, SA0=VDD (0x5d). CTRL_REG1 = 0x12: continuous mode, ODR 1 Hz, BDU=1.
# Register auto-increment is on by default (CTRL_REG2 IF_ADD_INC=1).
# ch1: PRESS_OUT_XL/L/H (0x28-0x2a), 24-bit two's complement, LSB first.
INIT:
    WRITE 0x5d, 0x10, 0x12
    END none

OPERATE:
    END none

IDLE:
    END none

READ:
    WRITE_READ buffer, 0x5d, 0x28, 0x3
    BSWAP buffer, 0x3
    END buffer
