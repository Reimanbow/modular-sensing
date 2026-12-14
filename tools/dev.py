#!/usr/bin/env python3
"""Cross-platform development helper.

Build steps run inside the official ESP-IDF Docker image, so ESP-IDF does
not need to be installed on the host. Flashing and monitoring run on the
host, because Docker Desktop (macOS / Windows) cannot pass USB serial ports
into containers.

Each firmware is a separate ESP-IDF project (ncap/, tim/, writer/) sharing
components/. Build output goes to <project>/build/.

Host requirements:
    Docker
    Python 3 (flash / monitor create .venv/ with esptool and esp-idf-monitor
    on first use)

Usage:
    python tools/dev.py <project> build
    python tools/dev.py <project> menuconfig
    python tools/dev.py <project> clean | fullclean | size
    python tools/dev.py <project> flash   [-p PORT] [-b BAUD]
    python tools/dev.py <project> monitor [-p PORT] [-b BAUD]
    python tools/dev.py <project> run     [-p PORT]   # build -> flash -> monitor
    python tools/dev.py <project> erase   [-p PORT]   # erase the whole flash (incl. NVS)
    python tools/dev.py writer image <sensor> [-p PORT] # write an EEPROM image -> monitor
    python tools/dev.py tim ota <flash|info|confirm|reboot|abort> [-p PORT]
                                                      # update over UART (docs/ota.md)
    python tools/dev.py <project> idf <args...>       # any idf.py command

    <project>: ncap | tim | writer

The writer runs on any ESP32-series chip (default esp32). Select another with
    python tools/dev.py writer idf set-target esp32h2
Flash the writer firmware once (build, flash). "writer image <sensor>" then
builds the EEPROM image from teds/sensors/<sensor>/ and writes only that to
the writer's "teds" partition; after the reset the writer copies it to the
module EEPROM. No rebuild is needed to change the sensor.
"""

import argparse
import json
import os
import re
import struct
import subprocess
import sys
import tempfile
import zlib
from pathlib import Path

# v5.5 or later: ESP32-H2 chip revision v1.x (e.g. DevKitM) is only a preview in v5.4.
IDF_VERSION = os.environ.get("IDF_VERSION", "v5.5")
IMAGE = f"espressif/idf:{IDF_VERSION}"
ROOT = Path(__file__).resolve().parent.parent
PROJECTS = ("ncap", "tim", "writer")
VENV = ROOT / ".venv"
HOST_PACKAGES = ("esptool", "esp-idf-monitor", "pyyaml")


def run(cmd, cwd=None):
    print("+ " + " ".join(str(c) for c in cmd), flush=True)
    code = subprocess.call([str(c) for c in cmd], cwd=cwd)
    if code != 0:
        sys.exit(code)


class Project:
    def __init__(self, name):
        self.name = name
        self.dir = ROOT / name
        self.build = self.dir / "build"
        if not (self.dir / "CMakeLists.txt").exists():
            sys.exit(f"error: project '{name}' not found ({self.dir})")

    def idf(self, *args, interactive=False):
        """Run idf.py for this project inside the ESP-IDF container.

        The whole repository is mounted so the project can reach ../components.
        """
        cmd = ["docker", "run", "--rm"]
        if interactive and sys.stdin.isatty():
            cmd.append("-it")
        if hasattr(os, "getuid"):  # Linux / macOS: keep file ownership on the host
            cmd += ["-u", f"{os.getuid()}:{os.getgid()}", "-e", "HOME=/tmp"]
        cmd += ["-v", f"{ROOT}:/workspace", "-w", f"/workspace/{self.name}",
                IMAGE, "idf.py", *args]
        run(cmd)

    def chip(self):
        for name in ("sdkconfig", "sdkconfig.defaults"):
            path = self.dir / name
            if path.exists():
                m = re.search(r'^CONFIG_IDF_TARGET="(.+)"', path.read_text(), re.M)
                if m:
                    return m.group(1)
        sys.exit(f"error: CONFIG_IDF_TARGET not found in {self.name}/sdkconfig(.defaults)")

    def require_build(self):
        if not (self.build / "flash_project_args").exists():
            sys.exit(f"error: build output not found. "
                     f"Run 'python tools/dev.py {self.name} build' first.")

    def flash(self, port, baud):
        self.require_build()
        run([sys.executable, "-m", "esptool", "--chip", self.chip(), "-p", find_port(port),
             "-b", baud, "--before", "default-reset", "--after", "hard-reset",
             "write-flash", "@flash_project_args"], cwd=self.build)

    def erase(self, port, baud):
        run([sys.executable, "-m", "esptool", "--chip", self.chip(), "-p", find_port(port),
             "-b", baud, "erase-flash"])

    def partition_offset(self, name):
        """Offset of a partition, read from the project's partitions.csv."""
        for line in (self.dir / "partitions.csv").read_text().splitlines():
            cols = [c.strip() for c in line.split("#", 1)[0].split(",")]
            if len(cols) >= 4 and cols[0] == name:
                return cols[3]
        sys.exit(f"error: partition '{name}' not found in {self.name}/partitions.csv")

    def write_image(self, sensor, port, baud):
        """Build the EEPROM image of a sensor and flash it to the "teds" partition.

        Partition layout (read by writer/main/writer.c):
            [magic "TEDS"][length: u16 LE][reserved: u16][CRC-32: u32 LE][image]
        """
        self.require_build()
        with tempfile.TemporaryDirectory() as tmp:
            run([sys.executable, ROOT / "teds" / "build.py", sensor, "--out-dir", tmp])
            image = (Path(tmp) / "eeprom.bin").read_bytes()
            blob = Path(tmp) / "teds_partition.bin"
            blob.write_bytes(b"TEDS" + struct.pack("<HHI", len(image), 0, zlib.crc32(image))
                             + image)
            run([sys.executable, "-m", "esptool", "--chip", self.chip(), "-p", port,
                 "-b", baud, "--before", "default-reset", "--after", "hard-reset",
                 "write-flash", self.partition_offset("teds"), blob])

    def ota(self, action, port, image=None, force=False, no_confirm=False):
        """Run tools/uart_ota.py against a running TIM (UART OTA, docs/ota.md)."""
        cmd = [sys.executable, ROOT / "tools" / "uart_ota.py", "--port", find_port(port), action]
        if action == "flash":
            if image is None:
                self.require_build()
                desc = json.loads((self.build / "project_description.json").read_text())
                image = self.build / desc["app_bin"]
            cmd.append(image)
            if force:
                cmd.append("--force")
            if no_confirm:
                cmd.append("--no-confirm")
        run(cmd)

    def monitor(self, port, baud):
        self.require_build()
        desc = json.loads((self.build / "project_description.json").read_text())
        elf = self.build / desc["app_elf"]
        run([sys.executable, "-m", "esp_idf_monitor", "-p", find_port(port),
             "-b", baud, "--target", self.chip(), str(elf)])


def ensure_host_tools():
    """Re-run this script inside .venv/, creating it on first use.

    Flashing and monitoring need esptool / esp-idf-monitor on the host.
    Installing them into a private venv avoids touching the system Python.
    """
    if Path(sys.prefix).resolve() == VENV.resolve():
        return  # already running inside the venv
    py = VENV / ("Scripts/python.exe" if os.name == "nt" else "bin/python")
    if not py.exists():
        print(f"Creating {VENV} ...", flush=True)
        if subprocess.call([sys.executable, "-m", "venv", str(VENV)]) != 0 or not py.exists():
            sys.exit("error: failed to create .venv "
                     "(on Debian/Ubuntu: sudo apt install python3-venv)")
    check = subprocess.call([str(py), "-c", "import esptool, esp_idf_monitor, yaml"],
                            stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    if check != 0:
        run([py, "-m", "pip", "install", *HOST_PACKAGES])
    sys.exit(subprocess.call([str(py), str(Path(__file__).resolve()), *sys.argv[1:]]))


def find_port(port):
    if port:
        return port
    try:
        from serial.tools import list_ports
    except ImportError:
        sys.exit("error: pyserial not found in .venv. Delete .venv/ and retry.")
    ports = [p.device for p in list_ports.comports() if p.vid is not None]
    if len(ports) != 1:
        sys.exit(f"error: specify the port with -p (detected: {ports or 'none'})")
    return ports[0]


def main():
    # Pass "idf" arguments through untouched (argparse rejects ones like "-B").
    if len(sys.argv) > 2 and sys.argv[2] == "idf":
        Project(sys.argv[1]).idf(*sys.argv[3:], interactive=True)
        return

    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("project", choices=PROJECTS)
    sub = parser.add_subparsers(dest="cmd", required=True)
    for name in ("build", "menuconfig", "clean", "fullclean", "size"):
        sub.add_parser(name)
    for name, baud in (("flash", "460800"), ("monitor", "115200"), ("run", "460800"),
                       ("erase", "460800")):
        p = sub.add_parser(name)
        p.add_argument("-p", "--port")
        p.add_argument("-b", "--baud", default=baud)
    sub.add_parser("idf", help="run any idf.py command, e.g. idf reconfigure")
    p = sub.add_parser("image", help="writer only: flash the EEPROM image of a sensor")
    p.add_argument("sensor", help="directory name under teds/sensors/")
    p.add_argument("-p", "--port")
    p.add_argument("-b", "--baud", default="460800")
    p = sub.add_parser("ota", help="tim only: update over UART while the TIM runs")
    p.add_argument("action", choices=("flash", "info", "confirm", "reboot", "abort"))
    p.add_argument("-p", "--port")
    p.add_argument("--image", help="image to send (default: the build output)")
    p.add_argument("--force", action="store_true", help="write even if the same image is running")
    p.add_argument("--no-confirm", action="store_true", help="do not confirm after the reboot")
    a = parser.parse_args()
    proj = Project(a.project)
    if a.cmd == "image" and a.project != "writer":
        sys.exit("error: 'image' is only for the writer project")
    if a.cmd == "ota" and a.project != "tim":
        sys.exit("error: 'ota' is only for the tim project")
    if a.cmd in ("flash", "monitor", "run", "image", "erase", "ota"):
        ensure_host_tools()

    if a.cmd == "menuconfig":
        proj.idf("menuconfig", interactive=True)
    elif a.cmd in ("build", "clean", "fullclean", "size"):
        proj.idf(a.cmd)
    elif a.cmd == "flash":
        proj.flash(a.port, a.baud)
    elif a.cmd == "erase":
        proj.erase(a.port, a.baud)
    elif a.cmd == "monitor":
        proj.monitor(a.port, a.baud)
    elif a.cmd == "run":
        proj.idf("build")
        port = find_port(a.port)
        proj.flash(port, a.baud)
        proj.monitor(port, "115200")
    elif a.cmd == "image":
        port = find_port(a.port)
        proj.write_image(a.sensor, port, a.baud)
        proj.monitor(port, "115200")
    elif a.cmd == "ota":
        proj.ota(a.action, a.port, a.image, a.force, a.no_confirm)


if __name__ == "__main__":
    main()
