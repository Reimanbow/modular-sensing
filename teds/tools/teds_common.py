"""
IEEE 1451.0-2024 TEDS binary encoding utilities

TEDS binary structure (Section 6.1):
  [UInt32 BE: length][TLV fields...][UInt16 BE: checksum]

  length = len(TLV data) + 2 (including the 2-byte checksum)
  checksum = 16-bit ones' complement of the sum of all bytes (length + TLV data)

TLV tuple structure (tuple_length=1):
  [type:1B][length:1B][value:N B]
"""

import math
import struct

# TEDS access codes (Table 72)
TEDS_CHAN     = 3   # TransducerChannel TEDS
TEDS_CAL      = 5   # Calibration TEDS
TEDS_EUA      = 7   # End Users' Application-Specific TEDS


def tlv(type_id: int, value: bytes) -> bytes:
    """Encode a TLV tuple: [type:1][length:1][value:N]"""
    if len(value) > 255:
        raise ValueError(f"TLV value too long: {len(value)} bytes (type={type_id})")
    return bytes([type_id, len(value)]) + bytes(value)


def tedsid_tlv(cls: int, family: int = 0x00, family_sub: int = 0xFF,
               version: int = 0x02) -> bytes:
    """Build the TEDSID TLV (Type=3, Length=5, IEEE 1451.0-2024 format)

    Args:
        cls:        TEDS class (= access code)
        family:     IEEE 1451 family number (default: 0x00 = 1451.0)
        family_sub: family sub-member (default: 0xFF)
        version:    TEDS version (default: 0x02 = 2024 edition)

    Format: [FM][FSM][class][version][tuple_length=0x01]
    """
    value = bytes([family & 0xFF, family_sub & 0xFF, cls & 0xFF,
                   version & 0xFF, 0x01])
    return tlv(0x03, value)


def finalize_teds(data: bytes) -> bytes:
    """Append the 4-byte length field and the checksum to TEDS data.

    Args:
        data: all TLV data including the TEDSID TLV

    Returns:
        Complete TEDS binary (length + data + checksum)
    """
    length = len(data) + 2  # +2 for checksum
    hdr = struct.pack('>I', length)
    total = hdr + data
    cksum = (~sum(total)) & 0xFFFF
    return total + struct.pack('>H', cksum)


# ----------------------------------------------------------------
# Primitive type encoders
# ----------------------------------------------------------------

def f32(v: float) -> bytes:
    v = float(v)
    if math.isnan(v):
        # IEEE 1451.0-2024 4.7.1: recommended NaN value for TEDS fields
        return b'\x7f\xff\xff\xff'
    return struct.pack('>f', v)


def u8(v: int) -> bytes:
    return struct.pack('B', int(v) & 0xFF)


def u16(v: int) -> bytes:
    return struct.pack('>H', int(v) & 0xFFFF)


def u32(v: int) -> bytes:
    return struct.pack('>I', int(v) & 0xFFFFFFFF)


# ----------------------------------------------------------------
# Physical units encoder
# ----------------------------------------------------------------

def encode_phy_units(pu: dict) -> bytes:
    """Build the Physical Units (Type 12) TLV.

    Exponent encoding: encoded = (exponent * 2) + 128
    Fields with exponent 0 are omitted (UnitType is always included).
    """
    inner = b''

    # UnitType (Type 50) - always included
    inner += tlv(50, u8(pu.get('unit_type', 0)))

    # Exponent fields (Types 51-59)
    exp_fields = [
        (51, 'radians'),
        (52, 'steradians'),
        (53, 'meters'),
        (54, 'kilograms'),
        (55, 'seconds'),
        (56, 'amperes'),
        (57, 'kelvins'),
        (58, 'moles'),
        (59, 'candelas'),
    ]
    for type_id, key in exp_fields:
        exp = pu.get(key, 0)
        if exp != 0:
            encoded = int(exp * 2 + 128) & 0xFF
            inner += tlv(type_id, u8(encoded))

    # UnitsExt (Type 60)
    units_ext = pu.get('units_ext', 0)
    if units_ext and units_ext != 0:
        inner += tlv(60, u8(units_ext))

    return tlv(12, inner)


# ----------------------------------------------------------------
# EEPROM layout encoder
# ----------------------------------------------------------------

EEPROM_TERMINATOR = bytes([0xFF, 0xFF])


def eeprom_entry(channel_id: int, teds_type: int, teds_body: bytes) -> bytes:
    """Encode one EEPROM entry.

    Format: [channelId:1B][tedsType:1B][length:2B][TEDS body...]

    Args:
        channel_id: channel ID (1, 2, ...)
        teds_type:  TEDS access code
        teds_body:  complete TEDS binary from finalize_teds()
    """
    length = len(teds_body)
    hdr = struct.pack('BB', channel_id & 0xFF, teds_type & 0xFF)
    hdr += struct.pack('>H', length)
    return hdr + teds_body
