"""
Calibration TEDS builder (IEEE 1451.0-2024 Section 6.6)

Minimal form supporting only linear correction (LinOnly method):
  physical_value = intercept + slope * raw_value

Calibration TEDS structure:
  [TEDS length: 4B]
  [T=3 ][L=5][TEDSID]           TEDS identifier (class=5: CalTEDS)
  [T=20][L=N][LinOnly]          Linear correction field (6.6.3.24)
    [T=51][L=8][CoefSet]          Float32Array: [intercept, slope]
  [checksum: 2B]

YAML schema:
  calibration:
    intercept: 228.15        # a0
    slope: 0.0026703         # a1

Usage:
    python3 build_cal_teds.py sensors/sht30/cal_teds_ch1.yaml [-o output.bin]

Requires PyYAML (pip install pyyaml).
"""

import argparse

import yaml  # PyYAML

from teds_common import tlv, tedsid_tlv, finalize_teds, f32, TEDS_CAL

# Calibration TEDS field types (6.6.3)
FIELD_LIN_ONLY = 20   # LinOnly: linear correction
FIELD_COEF_SET = 51   # CoefSet: Float32Array [intercept, slope]


def build(cfg: dict) -> bytes:
    cal = cfg.get('calibration', {})
    intercept = float(cal.get('intercept', 0.0))
    slope     = float(cal.get('slope', 1.0))

    # CoefSet is intercept, then slope (6.6.3.24)
    coef_set = f32(intercept) + f32(slope)
    lin_only = tlv(FIELD_COEF_SET, coef_set)

    data = b''
    data += tedsid_tlv(TEDS_CAL)
    data += tlv(FIELD_LIN_ONLY, lin_only)

    return finalize_teds(data)


def main():
    parser = argparse.ArgumentParser(
        description='Build Calibration TEDS binary from YAML'
    )
    parser.add_argument('yaml_file', help='Input YAML file')
    parser.add_argument('-o', '--output', default='cal_teds.bin', help='Output binary file')
    args = parser.parse_args()

    with open(args.yaml_file, 'r', encoding='utf-8') as f:
        cfg = yaml.safe_load(f)

    binary = build(cfg)

    with open(args.output, 'wb') as f:
        f.write(binary)

    print(f"Calibration TEDS: {len(binary)} bytes -> {args.output}")
    print("  " + binary.hex(' ').upper())


if __name__ == '__main__':
    main()
