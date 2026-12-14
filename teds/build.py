#!/usr/bin/env python3
"""Build the EEPROM image of a sensor module.

Collects sensors/<sensor>/tc_teds_chN.yaml, cal_teds_chN.yaml (optional)
and euasteds_chN.asm for N = 1, 2, ... and runs tools/bundle_eeprom.py.

Usage:
    python3 teds/build.py <sensor>     # e.g. sht30
    python3 teds/build.py --list

Output (teds/build/<sensor>/, or --out-dir):
    eeprom.bin      EEPROM image
    eeprom_data.h   the same image as a C array, for the module writer

Requires PyYAML (pip install pyyaml).
"""

import argparse
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent
SENSORS = ROOT / "sensors"


def sensors():
    return sorted(p.name for p in SENSORS.iterdir()
                  if p.is_dir() and any(p.glob("tc_teds_ch*.yaml")))


def channels(sensor_dir):
    nums = []
    for p in sensor_dir.glob("tc_teds_ch*.yaml"):
        m = re.fullmatch(r"tc_teds_ch(\d+)\.yaml", p.name)
        if m:
            nums.append(int(m.group(1)))
    nums.sort()
    if nums != list(range(1, len(nums) + 1)):
        sys.exit(f"error: {sensor_dir.name}: channels must be numbered 1..N (found {nums})")
    return nums


def main():
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("sensor", nargs="?", help="directory name under teds/sensors/")
    parser.add_argument("--list", action="store_true", help="list the available sensors")
    parser.add_argument("--out-dir", type=Path, help="output directory (default: teds/build/<sensor>)")
    args = parser.parse_args()

    if args.list or not args.sensor:
        print("\n".join(sensors()))
        return

    sensor_dir = SENSORS / args.sensor
    if not sensor_dir.is_dir():
        sys.exit(f"error: unknown sensor '{args.sensor}' (see --list)")

    cmd = [sys.executable, str(ROOT / "tools" / "bundle_eeprom.py")]
    for n in channels(sensor_dir):
        eua = sensor_dir / f"euasteds_ch{n}.asm"
        if not eua.exists():
            sys.exit(f"error: {eua} not found")
        cal = sensor_dir / f"cal_teds_ch{n}.yaml"
        cmd += ["--channel", str(sensor_dir / f"tc_teds_ch{n}.yaml"),
                "--cal", str(cal) if cal.exists() else "-",
                "--euasteds", str(eua)]

    out = args.out_dir or ROOT / "build" / args.sensor
    out.mkdir(parents=True, exist_ok=True)
    cmd += ["-o", str(out / "eeprom.bin"), "-H", str(out / "eeprom_data.h")]
    sys.exit(subprocess.call(cmd))


if __name__ == "__main__":
    main()
