# INA260, A0=A1=GND (0x40). Configuration = 0x6127: continuous shunt and bus,
# conversion time 1.1 ms each, no averaging. Registers are MSB first.
# ch2: bus voltage register (02h).
INIT:
    WRITE 0x40, 0x00, 0x61, 0x27
    WAIT 0x3
    END none

OPERATE:
    END none

IDLE:
    END none

READ:
    WRITE_READ buffer, 0x40, 0x2, 0x2
    END buffer
