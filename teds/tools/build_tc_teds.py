"""
TransducerChannel TEDS builder (IEEE 1451.0-2024 Section 6.5)

Usage:
    python build_tc_teds.py tc_teds.yaml [-o output.bin]
"""

import sys
import argparse
import yaml  # PyYAML
from teds_common import (
    tlv, tedsid_tlv, finalize_teds, encode_phy_units,
    f32, u8, u16, TEDS_CHAN
)


def build_sample(s: dict) -> bytes:
    """Encode the Sample sub-block (Type 18)."""
    inner = b''
    inner += tlv(40, u8(s['dat_model']))   # DatModel
    inner += tlv(41, u8(s['mod_lenth']))   # ModLenth
    inner += tlv(42, u16(s['sig_bits']))   # SigBits (UInt16)
    return tlv(18, inner)


def build_sampling(s: dict) -> bytes:
    """Encode the Sampling sub-block (Type 31)."""
    inner = b''
    inner += tlv(48, u8(s['samp_mode']))   # SampMode
    if s.get('s_default') is not None:
        inner += tlv(49, u8(s['s_default']))  # SDefault
    return tlv(31, inner)


def build(cfg: dict) -> bytes:
    data = b''

    # TEDSID (Type 3)
    data += tedsid_tlv(TEDS_CHAN)

    # CalKey (Type 10) - REQUIRED
    data += tlv(10, u8(cfg['cal_key']))

    # ChanType (Type 11) - REQUIRED
    data += tlv(11, u8(cfg['chan_type']))

    # PhyUnits (Type 12) - REQUIRED
    data += encode_phy_units(cfg['physical_units'])

    # LowLimit (Type 13) - REQUIRED(Fatal)
    if cfg.get('low_limit') is not None:
        data += tlv(13, f32(cfg['low_limit']))

    # HiLimit (Type 14) - REQUIRED(Fatal)
    if cfg.get('hi_limit') is not None:
        data += tlv(14, f32(cfg['hi_limit']))

    # OError (Type 15) - REQUIRED(Non-fatal)
    if cfg.get('o_error') is not None:
        data += tlv(15, f32(cfg['o_error']))

    # SelfTest (Type 16) - REQUIRED(Non-fatal)
    if cfg.get('self_test') is not None:
        data += tlv(16, u8(cfg['self_test']))

    # MRange (Type 17) - not supported: omitted

    # Sample (Type 18) - REQUIRED
    data += build_sample(cfg['sample'])

    # DataSet (Type 19) - not supported: omitted

    # UpdateT (Type 20) - REQUIRED
    data += tlv(20, f32(cfg['update_t']))

    # WSetupT (Type 21) - OPTIONAL
    if cfg.get('w_setup_t') is not None:
        data += tlv(21, f32(cfg['w_setup_t']))

    # RSetupT (Type 22) - REQUIRED (Fatal, sensor)
    if cfg.get('r_setup_t') is not None:
        data += tlv(22, f32(cfg['r_setup_t']))

    # SPeriod (Type 23) - REQUIRED(Fatal)
    if cfg.get('s_period') is not None:
        data += tlv(23, f32(cfg['s_period']))

    # WarmUpT (Type 24) - REQUIRED(Non-fatal)
    if cfg.get('warm_up_t') is not None:
        data += tlv(24, f32(cfg['warm_up_t']))

    # RDelayT (Type 25) - REQUIRED (Fatal, sensor)
    if cfg.get('r_delay_t') is not None:
        data += tlv(25, f32(cfg['r_delay_t']))

    # TestTime (Type 26) - OPTIONAL
    if cfg.get('test_time') is not None:
        data += tlv(26, f32(cfg['test_time']))

    # TimeSrc/InPropDl/OutPropD/TSError (Types 27-30) - not supported: omitted

    # Sampling (Type 31) - REQUIRED(Fatal)
    if cfg.get('sampling') is not None:
        data += build_sampling(cfg['sampling'])

    # DataXmit (Type 32) - OPTIONAL
    if cfg.get('data_xmit') is not None:
        data += tlv(32, u8(cfg['data_xmit']))

    # Buffered (Type 33) - OPTIONAL
    if cfg.get('buffered') is not None:
        data += tlv(33, u8(cfg['buffered']))

    # EndOfSet (Type 34) - not supported: omitted
    # EdgeRpt (Type 35) - not supported: omitted
    # ActHalt (Type 36) - not supported: omitted
    # Directon/DAngles/ESOption (Types 37-39) - not supported: omitted

    return finalize_teds(data)


def main():
    parser = argparse.ArgumentParser(description='Build TC TEDS binary from YAML')
    parser.add_argument('yaml_file', help='Input YAML file (e.g. teds/tc_teds.yaml)')
    parser.add_argument('-o', '--output', default='tc_teds.bin', help='Output binary file')
    args = parser.parse_args()

    with open(args.yaml_file, 'r', encoding='utf-8') as f:
        cfg = yaml.safe_load(f)

    binary = build(cfg)

    with open(args.output, 'wb') as f:
        f.write(binary)

    print(f"TC TEDS: {len(binary)} bytes -> {args.output}")
    print("  " + binary.hex(' ').upper())


if __name__ == '__main__':
    main()
