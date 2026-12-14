# MLX90393, A0=A1=GND (0x0c). Default settings after RT (reset):
# GAIN_SEL=7, RES=0, HALLCONF=0xC. One single measurement (SM XYZ) per read.
# RM XYZ returns [status][X 2B][Y 2B][Z 2B], MSB first; the status bytes are dropped.
# ch1: X axis.
INIT:
    WRITE_READ r0, 0x0c, 0xf0, 0x1
    WAIT 0x2
    END none

OPERATE:
    END none

IDLE:
    END none

READ:
    WRITE_READ r0, 0x0c, 0x3e, 0x1
    WAIT 0x3
    WRITE_READ r0, 0x0c, 0x4e, 0x7
    SHR r0, 0x20
    LOAD r1, 0xffff
    AND r0, r1
    END r0
