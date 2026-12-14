INIT:
    WRITE 0x18, 0x08, 0x03
    END none

OPERATE:
    END none

IDLE:
    END none

READ:
    WRITE_READ r0, 0x18, 0x05, 0x2
    LOAD r1, 0xfff
    AND r0, r1
    END r0
