#!/usr/bin/env python3
"""Send an application image over UART to a running ESP32-H2 TIM
(tim/components/uart_ota, protocol v1).

Usage (normally through tools/dev.py tim ota ...):
  python3 tools/uart_ota.py --port /dev/ttyUSB0 info
  python3 tools/uart_ota.py --port /dev/ttyUSB0 flash tim/build/tim.bin
  python3 tools/uart_ota.py --port /dev/ttyUSB0 confirm   # only confirm after a reboot
  python3 tools/uart_ota.py --port /dev/ttyUSB0 reboot    # an unconfirmed image rolls back

This is not esptool (ROM download mode). DTR/RTS are kept inactive when the
port is opened, so the TIM is not reset through an auto-reset circuit.
See docs/ota.md.
"""
import argparse
import hashlib
import struct
import sys
import time
import zlib

try:
    import serial
except ImportError:
    sys.exit("pyserial is required: pip install pyserial")

MAGIC = b"\xA5\x51"
PROTO_VERSION = 1
HDR = struct.Struct("<2sBBHH")
MAX_PAYLOAD = 1024

T_HELLO, T_BEGIN, T_DATA, T_END, T_ABORT, T_REBOOT, T_CONFIRM = 1, 2, 3, 4, 5, 6, 7
T_RESP = 0x80

STATUS = {
    0: "OK", 1: "BAD_STATE", 2: "BAD_PARAM", 3: "TOO_LARGE", 4: "SEQ_ERROR",
    5: "FLASH_ERROR", 6: "VERIFY_FAIL", 7: "HASH_MISMATCH", 8: "READBACK_FAIL",
    9: "PROJECT_MISMATCH", 10: "MARKER_MISSING", 11: "ROLLBACK_PENDING",
    12: "NO_SLOT", 13: "UNKNOWN_CMD",
}
IMG_STATE = {0: "NEW", 1: "PENDING_VERIFY", 2: "VALID", 3: "INVALID", 4: "ABORTED", 0xFF: "UNDEFINED"}
SESSION = {0: "IDLE", 1: "RECEIVING", 2: "FINALIZED"}
IMG_PENDING_VERIFY = 1
IMG_VALID = 2

MARKER = b"IEEE1451-UART-OTA-RECEIVER-v1"
APP_DESC_MAGIC = 0xABCD5432
CHIP_ID_ESP32H2 = 0x0010
# Project name the receiver accepts (CONFIG_UART_OTA_PROJECT_NAME)
PROJECT_NAME = "tim"


class OtaError(Exception):
    pass


def cstr(b):
    return b.split(b"\0", 1)[0].decode("ascii", "replace")


# ---------------------------------------------------------------------------
# image checks before sending
# ---------------------------------------------------------------------------
def load_image(path, chip_id):
    data = open(path, "rb").read()
    if len(data) < 256 or data[0] != 0xE9:
        raise OtaError(f"{path}: not an ESP app image (first byte is not 0xE9)")
    img_chip = struct.unpack_from("<H", data, 12)[0]
    if img_chip != chip_id:
        raise OtaError(f"{path}: chip_id=0x{img_chip:04x} (expected 0x{chip_id:04x}); image for another chip")
    magic = struct.unpack_from("<I", data, 32)[0]
    if magic != APP_DESC_MAGIC:
        raise OtaError(f"{path}: app descriptor not found (a bootloader or other image?)")
    if data[23] != 1:
        raise OtaError(f"{path}: no appended SHA-256 (the update could not be verified)")
    if MARKER not in data:
        raise OtaError(f"{path}: the UART OTA receiver is not in this image. "
                       "Writing it would end UART updates, so stopping "
                       "(use an image built with CONFIG_UART_OTA_ENABLE)")
    return {
        "data": data,
        "size": len(data),
        "sha256": hashlib.sha256(data).digest(),
        "appended_sha": data[-32:],
        "version": cstr(data[48:80]),
        "project": cstr(data[80:112]),
    }


# ---------------------------------------------------------------------------
# link
# ---------------------------------------------------------------------------
class Link:
    def __init__(self, port, baud, verbose=False):
        s = serial.Serial()
        s.port = port
        s.baudrate = baud
        s.timeout = 0.05
        s.rtscts = False
        s.dsrdtr = False
        s.xonxoff = False
        # The auto-reset circuit pulls EN low when RTS is active and DTR is not.
        # The kernel asserts DTR and RTS on open, and pyserial then sets DTR
        # before RTS, so opening with both False briefly drops EN (a reset).
        # Open with both active, then release RTS before DTR (only GPIO9 moves).
        s.dtr = True
        s.rts = True
        s.open()
        s.rts = False
        s.dtr = False
        self.s = s
        self.buf = bytearray()
        self.seq = 0
        self.verbose = verbose

    def close(self):
        self.s.close()

    def _frame(self, t, seq, payload):
        body = HDR.pack(MAGIC, PROTO_VERSION, t, seq, len(payload)) + payload
        return body + struct.pack("<I", zlib.crc32(body) & 0xFFFFFFFF)

    def _read_frame(self, deadline):
        """Take one response frame with a valid CRC from the buffer, skipping log output."""
        while True:
            while True:
                i = self.buf.find(MAGIC)
                if i < 0:
                    del self.buf[:max(0, len(self.buf) - 1)]
                    break
                if i > 0:
                    del self.buf[:i]
                if len(self.buf) < HDR.size:
                    break
                _, ver, t, seq, ln = HDR.unpack_from(self.buf, 0)
                if ver != PROTO_VERSION or ln > MAX_PAYLOAD or not (t & T_RESP):
                    del self.buf[:1]
                    continue
                total = HDR.size + ln + 4
                if len(self.buf) < total:
                    break
                body = bytes(self.buf[:total - 4])
                crc = struct.unpack_from("<I", self.buf, total - 4)[0]
                if zlib.crc32(body) & 0xFFFFFFFF != crc:
                    del self.buf[:1]
                    continue
                del self.buf[:total]
                return t, seq, body[HDR.size:]
            if time.monotonic() > deadline:
                return None
            # Read what has arrived (a fixed-size read would wait for the timeout each time)
            chunk = self.s.read(self.s.in_waiting or 1)
            if chunk:
                self.buf += chunk

    def transact(self, t, payload=b"", timeout=3.0, retries=5):
        """Send a command and wait for the response with the same seq; resend on no response."""
        seq = self.seq
        self.seq = (self.seq + 1) & 0xFFFF
        frame = self._frame(t, seq, payload)
        for attempt in range(retries + 1):
            if attempt and self.verbose:
                print(f"  retry {attempt} (type=0x{t:02x}, seq={seq})")
            self.s.write(frame)
            self.s.flush()
            deadline = time.monotonic() + timeout
            while True:
                r = self._read_frame(deadline)
                if r is None:
                    break
                rt, rseq, rp = r
                if rt == (t | T_RESP) and rseq == seq and len(rp) >= 5:
                    status = rp[0]
                    err = struct.unpack_from("<i", rp, 1)[0]
                    return status, err, rp[5:]
                # Drop responses to older resends
        raise OtaError(f"no response (type=0x{t:02x}, seq={seq}, sent {retries + 1} times)")


def expect_ok(name, status, err):
    if status != 0:
        raise OtaError(f"{name} failed: {STATUS.get(status, status)} (esp_err=0x{err & 0xFFFFFFFF:x})")


def hello(link, timeout=2.0, retries=5):
    status, err, x = link.transact(T_HELLO, b"", timeout, retries)
    expect_ok("HELLO", status, err)
    if len(x) < 122:
        raise OtaError("HELLO response too short")
    proto, state, session, _, slot, maxp = struct.unpack_from("<BBBBIH", x, 0)
    return {
        "proto": proto,
        "state": state,
        "session": session,
        "slot_size": slot,
        "max_payload": maxp,
        "label": cstr(x[10:26]),
        "version": cstr(x[26:58]),
        "project": cstr(x[58:90]),
        "sha": bytes(x[90:122]),
    }


def print_info(info):
    print(f"  running slot : {info['label']}")
    print(f"  version      : {info['version']}")
    print(f"  project      : {info['project']}")
    print(f"  image state  : {IMG_STATE.get(info['state'], info['state'])}")
    print(f"  session      : {SESSION.get(info['session'], info['session'])}")
    print(f"  update slot  : {info['slot_size']} bytes")
    print(f"  image sha256 : {info['sha'].hex()}")


def wait_hello(link, total_timeout):
    deadline = time.monotonic() + total_timeout
    while time.monotonic() < deadline:
        try:
            return hello(link, timeout=2.0, retries=0)
        except OtaError:
            continue
    raise OtaError(f"no response from the TIM within {total_timeout:.0f} s after reboot")


def confirm(link, expected_sha=None):
    info = hello(link)
    if expected_sha is not None and info["sha"] != expected_sha:
        raise OtaError("the running image is not the one sent (it may have rolled back); not confirming")
    if info["state"] != IMG_PENDING_VERIFY:
        print(f"nothing to confirm (state={IMG_STATE.get(info['state'], info['state'])})")
        return info
    status, err, x = link.transact(T_CONFIRM, b"", 5.0, 5)
    expect_ok("CONFIRM", status, err)
    info = hello(link)
    if info["state"] != IMG_VALID:
        raise OtaError(f"state after CONFIRM is not VALID: {IMG_STATE.get(info['state'], info['state'])}")
    print("confirmed (no rollback from now on)")
    return info


# ---------------------------------------------------------------------------
# subcommands
# ---------------------------------------------------------------------------
def cmd_flash(link, args):
    img = load_image(args.image, args.chip_id)
    print(f"image: {args.image}")
    print(f"  size {img['size']} bytes, version {img['version']}, project {img['project']}")
    print(f"  sha256 {img['sha256'].hex()}")

    info = hello(link, retries=10)
    print("device:")
    print_info(info)
    if info["proto"] != PROTO_VERSION:
        raise OtaError(f"protocol version differs (device={info['proto']})")
    if info["state"] == IMG_PENDING_VERIFY:
        raise OtaError("the running image is not confirmed yet. Run 'confirm', or 'reboot' to roll back, then retry")
    # Accept the TIM project, or the same project as the running image
    # (the receiver itself only boots CONFIG_UART_OTA_PROJECT_NAME images; see docs/ota.md).
    if img["project"] not in (PROJECT_NAME, info["project"]):
        raise OtaError(f"project name differs (device={info['project']}, image={img['project']})")
    if img["size"] > info["slot_size"]:
        raise OtaError(f"image does not fit in the slot ({img['size']} > {info['slot_size']})")
    if info["sha"] == img["appended_sha"] and not args.force:
        print("the same image is already running (use --force to write it again)")
        return

    chunk = min(args.chunk, info["max_payload"])
    try:
        print("BEGIN (erasing the slot; this takes a while)")
        status, err, x = link.transact(T_BEGIN, struct.pack("<I", img["size"]) + img["sha256"], 120.0, 2)
        expect_ok("BEGIN", status, err)
        print(f"  target slot: {cstr(x[:16])}")

        data = img["data"]
        off = 0
        t0 = time.monotonic()
        last_pct = -1
        while off < len(data):
            part = data[off:off + chunk]
            status, err, x = link.transact(T_DATA, struct.pack("<I", off) + part, 5.0, 10)
            expect_ok(f"DATA@{off}", status, err)
            nxt = struct.unpack_from("<I", x, 0)[0]
            if nxt != off + len(part):
                raise OtaError(f"offset mismatch (device={nxt}, host={off + len(part)})")
            off = nxt
            pct = off * 100 // len(data)
            if pct != last_pct:
                rate = off / max(time.monotonic() - t0, 1e-3)
                print(f"\r  {pct:3d}%  {off}/{len(data)} bytes  {rate / 1024:.1f} KiB/s", end="", flush=True)
                last_pct = pct
        print()

        print("END (SHA-256, image check, read-back)")
        status, err, x = link.transact(T_END, struct.pack("<I", img["size"]) + img["sha256"], 120.0, 3)
        expect_ok("END", status, err)
        print(f"  next boot slot: {cstr(x[:16])}")
    except (OtaError, KeyboardInterrupt):
        try:
            link.transact(T_ABORT, b"", 3.0, 2)
            print("sent ABORT; the TIM keeps running the current app")
        except OtaError:
            print("no response to ABORT; the session is dropped after its timeout")
        raise

    print("REBOOT")
    status, err, _ = link.transact(T_REBOOT, b"", 3.0, 3)
    expect_ok("REBOOT", status, err)
    time.sleep(1.0)
    link.buf.clear()
    link.s.reset_input_buffer()

    print("waiting for the TIM after reboot")
    info = wait_hello(link, args.boot_timeout)
    print_info(info)
    if info["sha"] != img["appended_sha"]:
        raise OtaError("the new image is not running (the bootloader may have rolled back)")
    if args.no_confirm:
        print("--no-confirm: not confirmed. A reboot before confirming rolls back to the old slot")
        return
    confirm(link, img["appended_sha"])
    print("update complete")


def cmd_info(link, args):
    print_info(hello(link, retries=10))


def cmd_confirm(link, args):
    confirm(link)


def cmd_reboot(link, args):
    status, err, _ = link.transact(T_REBOOT, b"", 3.0, 3)
    expect_ok("REBOOT", status, err)
    print("rebooted")


def cmd_abort(link, args):
    status, err, _ = link.transact(T_ABORT, b"", 3.0, 3)
    expect_ok("ABORT", status, err)
    print("aborted")


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--port", required=True)
    ap.add_argument("--baud", type=int, default=115200)
    ap.add_argument("-v", "--verbose", action="store_true")
    sub = ap.add_subparsers(dest="cmd", required=True)

    p = sub.add_parser("flash", help="send an image, reboot into it and confirm it")
    p.add_argument("image")
    p.add_argument("--chunk", type=int, default=1020, help="data bytes per frame (max 1020)")
    p.add_argument("--chip-id", type=lambda v: int(v, 0), default=CHIP_ID_ESP32H2)
    p.add_argument("--boot-timeout", type=float, default=60.0)
    p.add_argument("--no-confirm", action="store_true", help="do not CONFIRM after the reboot")
    p.add_argument("--force", action="store_true", help="write even if the same image is running")
    p.set_defaults(func=cmd_flash)

    for name, fn, h in (("info", cmd_info, "show the running slot and state"),
                        ("confirm", cmd_confirm, "confirm the running unconfirmed image"),
                        ("reboot", cmd_reboot, "reboot (an unconfirmed image rolls back)"),
                        ("abort", cmd_abort, "abort an update in progress")):
        sub.add_parser(name, help=h).set_defaults(func=fn)

    args = ap.parse_args()
    try:
        link = Link(args.port, args.baud, args.verbose)
    except serial.SerialException as e:
        sys.exit(f"cannot open the port: {e}")
    try:
        args.func(link, args)
    except OtaError as e:
        sys.exit(f"error: {e}")
    except KeyboardInterrupt:
        sys.exit("interrupted")
    finally:
        link.close()


if __name__ == "__main__":
    main()
