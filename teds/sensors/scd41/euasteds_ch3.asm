INIT:
    END none

OPERATE:
    END none

IDLE:
    END none

READ:
    WRITE 0x62, 0x21, 0x9D
    WAIT 0x1388
    WRITE 0x62, 0xEC, 0x05
    WAIT 0x1
    READ r0, 0x62, 0x8
    LOAD r1, 0xffff
    AND r0, r1
    END r0
