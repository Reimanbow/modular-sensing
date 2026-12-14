INIT:
    WRITE 0x10, 0x00, 0x00, 0x00
    WAIT 0x6e
    END none

OPERATE:
    END none

IDLE:
    END none

READ:
    WRITE_READ buffer, 0x10, 0x05, 0x2
    BSWAP buffer, 0x2
    END buffer
