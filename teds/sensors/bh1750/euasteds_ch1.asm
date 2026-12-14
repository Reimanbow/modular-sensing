# BH1750FVI, ADDR=GND, continuous high resolution mode 1.
INIT:
    WRITE 0x23, 0x10
    WAIT 0xc8
    END none

OPERATE:
    END none

IDLE:
    END none

READ:
    READ buffer, 0x23, 0x2
    END buffer
