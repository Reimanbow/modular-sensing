import struct
import subprocess
import sys
import tempfile
from pathlib import Path


ROOT = Path(__file__).resolve().parent.parent


def _entries(image: bytes):
    """Split an EEPROM image into (channelId, tedsType) pairs up to the end marker."""
    out = []
    pos = 0
    while image[pos:pos + 2] != b"\xff\xff":
        channel_id, teds_type, length = struct.unpack(">BBH", image[pos:pos + 4])
        out.append((channel_id, teds_type))
        pos += 4 + length
    assert pos + 2 == len(image)
    return out


def test_channel_entries_only():
    sensor = ROOT / "sensors/sht30"
    with tempfile.TemporaryDirectory() as tmp:
        output = Path(tmp) / "image.bin"
        cmd = [sys.executable, str(ROOT / "tools/bundle_eeprom.py")]
        for ch in (1, 2):
            cmd += ["--channel", str(sensor / f"tc_teds_ch{ch}.yaml"),
                    "--cal", str(sensor / f"cal_teds_ch{ch}.yaml"),
                    "--euasteds", str(sensor / f"euasteds_ch{ch}.asm")]
        cmd += ["-o", str(output)]
        subprocess.run(cmd, check=True, capture_output=True, text=True, cwd=tmp)
        image = output.read_bytes()

    # TC (3), Calibration (5) and EUAS (7) TEDS per channel; nothing on channel 0.
    assert _entries(image) == [(1, 3), (1, 5), (1, 7), (2, 3), (2, 5), (2, 7)]


if __name__ == "__main__":
    test_channel_entries_only()
    print("bundle_eeprom: OK")
