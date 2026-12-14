# AS5600 angle register 0x0e-0x0f, 12 useful bits.
INIT:
    WAIT 0xf
    END none

OPERATE:
    END none

IDLE:
    END none

READ:
    WRITE_READ r0, 0x36, 0x0e, 0x2
    LOAD r1, 0xfff
    AND r0, r1
    END r0
