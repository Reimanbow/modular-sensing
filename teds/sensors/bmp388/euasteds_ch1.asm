# BMP388 ch1 = temperature (DATA_3-5: temp_xlsb, temp_lsb, temp_msb)
# I2C address 0x77 (SDO=VDDIO). Datasheet: BST-BMP388-DS001
# Forced mode, OSR pressure x4 / temperature x1, IIR off. Max measurement time 12.48 ms.
# The 24-bit value is little-endian; BSWAP 3 makes it big-endian in R0 (unsigned raw).
# No Calibration TEDS: the physical value needs the per-device NVM coefficients and a
# temperature-dependent polynomial, which a linear Calibration TEDS cannot express.
INIT:
    WRITE 0x77, 0x7E, 0xB6      # CMD: soft reset
    WAIT 0x2                    # start-up time max 2 ms
    WRITE 0x77, 0x1C, 0x02      # OSR: osr_p=x4, osr_t=x1
    WRITE 0x77, 0x1F, 0x00      # CONFIG: IIR filter off
    END none

OPERATE:
    END none

IDLE:
    END none

READ:
    WRITE 0x77, 0x1B, 0x13      # PWR_CTRL: press_en=1, temp_en=1, forced mode
    WAIT 0xd                    # max 12.48 ms
    WRITE_READ r0, 0x77, 0x07, 0x3
    BSWAP r0, 0x3
    END r0
