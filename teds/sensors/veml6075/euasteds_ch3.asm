# VEML6075 (0x10). UV_CONF = 0x0000: UV_IT 50 ms, normal dynamic, power on.
# Data registers are LSB first.
# ch3: UVCOMP1 data (0x0a).
INIT:
    WRITE 0x10, 0x00, 0x00, 0x00
    WAIT 0x3c
    END none

OPERATE:
    END none

IDLE:
    END none

READ:
    WRITE_READ buffer, 0x10, 0xa, 0x2
    BSWAP buffer, 0x2
    END buffer
