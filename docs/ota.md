# Updating the TIM over UART (OTA)

English | [日本語](ota.ja.md)

On this branch the TIM firmware can be updated over UART0 while it is running, without entering the ROM download mode. This is for the WTIM board v2.0, which cannot reliably enter the download mode ([hardware/wtim/ERRATA.md](../hardware/wtim/ERRATA.md), item 1). It works the same on the ESP32-H2-DevKitM-1.

The new image is written to the inactive of two OTA slots and booted after it has been checked. If anything fails, the TIM keeps running the current image.

## Setup

### Partitions

`tim/partitions.csv` has two app slots (ota_0 / ota_1, 960 KB each) and no factory partition. Rollback of the bootloader is enabled (`CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE`).

If `tim/sdkconfig` was created on another branch, delete it before building, so that these settings are applied.

### First install

The OTA receiver is part of the TIM firmware, so the first install has to be done once with esptool (download mode). Erase the whole flash, because the partition table changes.

```
python3 tools/dev.py tim build
python3 tools/dev.py tim erase -p PORT
python3 tools/dev.py tim flash -p PORT
```

On the WTIM board v2.0 the download mode may need several attempts (ERRATA item 1).

### Connection

OTA uses UART0 (115200 bps) of the ESP32-H2.

- WTIM board v2.0: a USB-UART adapter on the programming header J1. Cross TX and RX (ERRATA item 2).
- DevKitM: the USB port of the USB-UART bridge (usually `/dev/ttyUSB*`). The ESP32-H2's built-in USB (`/dev/ttyACM*`) is not UART0, so OTA does not work there.

## Usage

```
python3 tools/dev.py tim build
python3 tools/dev.py tim ota flash -p PORT
```

`ota flash` sends the build output (`tim/build/tim.bin`) and does the following:

1. Ask the TIM for its state (HELLO).
2. Erase the inactive slot and send the image (BEGIN, DATA).
3. Check the image (END). Only if every check passes, select the slot for the next boot.
4. Reboot the TIM (REBOOT) and wait until the new image answers.
5. Confirm the new image (CONFIRM). From then on it does not roll back.

It takes about 1–2 minutes. If the same image is already running, nothing is sent (`--force` writes it anyway).

Other commands:

```
python3 tools/dev.py tim ota info    -p PORT   # running slot, version, state
python3 tools/dev.py tim ota confirm -p PORT   # confirm the running unconfirmed image
python3 tools/dev.py tim ota reboot  -p PORT   # reboot (an unconfirmed image rolls back)
python3 tools/dev.py tim ota abort   -p PORT   # abort an update in progress
```

`--image PATH` sends another image file, and `--no-confirm` leaves the new image unconfirmed.

Notes:

- OTA and the monitor cannot open the same port at the same time. Close the monitor first.
- After an OTA frame arrives (including `ota info`), the TIM stops its log output on UART0 until 30 seconds after the last frame.

## Safety

- **Rollback:** a new image is confirmed only by CONFIRM from the host, after the host has talked to it over the update path. If the TIM reboots before that (including a power loss), the bootloader returns to the old slot.
- **Checks before booting:**
  - received length and SHA-256 of the received data
  - image check by ESP-IDF (`esp_ota_end()`)
  - SHA-256 read back from flash
  - the project name of the image is `tim` (`CONFIG_UART_OTA_PROJECT_NAME`), so an image of another project such as the NCAP is not booted
  - the image contains the OTA receiver, so the update path is not lost
- **Interruptions:** an interrupted transfer, a CRC error or a timeout (30 seconds without a frame) drops the session, and the TIM keeps running the current image.

## Protocol

Little-endian frames:

```
magic(A5 51) | ver(1) | type(1) | seq(2) | len(2) | payload(len) | crc32(4)
```

crc32 covers the magic to the end of the payload (same as `zlib.crc32`). A response has type | 0x80 and the same seq, and its payload starts with `status(1) | esp_err(4)`. A frame with a bad CRC gets no response, and the host resends it with the same seq. Every command gives the same result when resent.

- `01` HELLO: returns the protocol version, image state, session state, slot size, maximum data length, running slot, version, project name and SHA-256 of the running image
- `02` BEGIN: `size(4) | sha256(32)`. Erases the inactive slot
- `03` DATA: `offset(4) | data(≤1020)`
- `04` END: `size(4) | sha256(32)`. Runs the checks and selects the slot for boot
- `05` ABORT: drops the session
- `06` REBOOT: reboots after sending the response
- `07` CONFIRM: confirms the running image

The receiver is `tim/components/uart_ota/`, and the host tool is `tools/uart_ota.py`.
