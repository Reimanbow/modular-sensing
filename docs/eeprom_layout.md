# Sensor module EEPROM contents

English | [日本語](eeprom_layout.ja.md)

The EEPROM of a sensor module (AT24C32E, 4 KB, I2C address 0x50) holds TEDS for each channel. Two kinds are required, three when a Calibration TEDS is used. The EEPROM image is made with `teds/build.py` and written with the writer ([adding_a_sensor.md](adding_a_sensor.md)).

## Overall layout

Entries follow one another from the start of the EEPROM. The end marker `FF FF` comes last.

```
[channel number 1B][TEDS type 1B][length 2B][TEDS body ...]
[channel number 1B][TEDS type 1B][length 2B][TEDS body ...]
...
[FF][FF]
```

- **Channel number**: the number within the module, starting at 1. The TIM renumbers it to a channel number that is unique across the TIM.
- **TEDS type**: the IEEE 1451.0 TEDS access code.
  - 3: TransducerChannel TEDS (required)
  - 5: Calibration TEDS (optional)
  - 7: End-Users' Application-Specific TEDS (sensor script, required)
- **Length**: the number of bytes of the TEDS body (big-endian).

`build.py` places the TEDS that exist in channel order. The TIM reads the whole EEPROM from the start, so the order does not matter.

TIM-wide TEDS (channel 0) such as the Meta TEDS, PHY TEDS and User's Transducer Name TEDS are not stored on the sensor module.

## TEDS body

Each TEDS has the IEEE 1451.0 TEDS form.

```
[TEDS length 4B][fields (TLV) ...][checksum 2B]
```

- **TEDS length**: the number of bytes of the fields and the checksum (big-endian).
- **Fields**: a sequence of Type, Length and Value. The first field is the TEDS identifier (Type 3).
- **Checksum**: the sum of all bytes of the leading TEDS length and the fields, as the 16-bit ones' complement.

### TransducerChannel TEDS (type 3)

Describes what the channel returns. Length is 1 byte. The NCAP mainly uses these fields:

- PhysicalUnits (Type 12): the unit of the physical quantity, given as exponents of each SI base unit.
- Sample (Type 18): the form of the raw data
  - DatModel (Type 40): 0 = signed integer, 1 = unsigned integer
  - ModLenth (Type 41): number of bytes per sample
  - SigBits (Type 42): number of significant bits

Other fields (range, uncertainty, timing, ...) are also included, but the NCAP does not use them for display or conversion.

### Calibration TEDS (type 5)

Coefficients for converting raw data to physical values. Length is 1 byte. This implementation uses only linear correction (LinOnly).

```
[TEDS length][identifier (Type 3)][LinOnly (Type 20) [CoefSet (Type 51): Float32 × 2 = offset a0, slope a1]][checksum]
```

The NCAP computes `value = a0 + a1 × raw`. For a channel without a Calibration TEDS, a0 = 0 and a1 = 1 are used.

### End-Users' Application-Specific TEDS (type 7)

Holds the sensor script. In IEEE 1451.0 the content of this TEDS is left to the user; this implementation uses it as the container for the sensor script.

**In this TEDS only, the field Length is 2 bytes (big-endian),** so that scripts longer than 255 bytes fit. This is indicated by setting the last byte of the identifier (Type 3), TupleLength, to 2.

```
[TEDS length 4B]
[Type 3 ][Length 2B][identifier: 00 FF 07 02 02]
[Type 10][Length 2B][EndUserData]
    [script type 1B][Length 2B][script body]
    [script type 1B][Length 2B][script body]
    ...
[checksum 2B]
```

Script types and when the TIM runs them:

- 0x01 INIT: once at TIM startup. Only the INIT of channel 1 of the module is run.
- 0x02 OPERATE: when the NCAP puts the channel into the Operating state (XdcrEither fn=1)
- 0x03 IDLE: when the NCAP puts the channel into the Idle state (XdcrEither fn=2)
- 0x20 READ: each time the NCAP reads data (XdcrOperate fn=1)
- 0x10 CONFIG, 0xFF RESET: reserved (not run)

For the instructions of the script body, see [sensor_script.md](sensor_script.md).

## Example: MCP9808 (1 channel)

The start of the image made with `python3 teds/build.py mcp9808`:

```
01 03 00 65  00 00 00 61  03 05 00 FF 03 02 01  0A 01 01  ...
│  │  └───┘  └─────────┘  └──────────────────┘  └──────┘
│  │  length TEDS length  identifier (TC TEDS)  CalKey = 1
│  └ type 3 (TransducerChannel TEDS)
└ channel 1
```

It is followed by the entries for the Calibration TEDS (type 5) and the End-Users' Application-Specific TEDS (type 7) of channel 1, and finally `FF FF`.
