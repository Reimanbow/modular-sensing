# TMP36 (analog temperature) read through ADS1115 AIN0. ADDR=GND -> 0x48.
# Config: OS=1 (start), MUX=AIN0-GND, PGA=+/-4.096 V (125 uV/LSB), single-shot,
# 128 SPS, comparator disabled. OS reads 1 again when the conversion is done.
INIT:
    END none

OPERATE:
    END none

IDLE:
    END none

READ:
    WRITE 0x48, 0x01, 0xC3, 0x83
    POLL mask_eq, 0x1, 0x14, 0x8000, 0x8000, WRITE_READ, 0x48, 0x01, 0x2
    WRITE_READ r0, 0x48, 0x00, 0x2
    END r0
