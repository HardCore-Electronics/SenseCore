"""
Raw byte listener for SenseCore V1 bring-up diagnosis (ESP32-S3 + CP2102N).

This is the KEY diagnostic from the OneStat bring-up (see
26_OneStat/test/doc/V1_bringup_resolution.md, Step 6). It reads the boot
mode the ROM reports on the wire, which unambiguously tells you whether the
auto-reset circuit is putting the chip into download mode or not - BEFORE
anyone blames silicon, solder, or JLCPCB.

Usage:
    python test/raw_listen.py COM10            # default: esptool classic_reset (exposes the bug)
    python test/raw_listen.py COM10 download   # inverted sequence (should enter download mode)

Interpreting the output:
  (a) "...SPI_FAST_FLASH_BOOT" / "boot:0x8" + app banner or "invalid header"
        -> chip reset in NORMAL boot. Auto-reset polarity is WRONG for this
           reset sequence. With 'classic' this is the expected SenseCore bug.
  (b) "...DOWNLOAD(USB/UART0)" / "waiting for download"
        -> chip IS in download mode. The reset sequence is correct.
  (c) Total silence
        -> chip not booting OR CP2102N RX path dead OR wrong COM port.
           Check the host stack first (driver vintage, selective suspend).
  (d) Garbage bytes -> baud / signal-integrity issue, not a logic bug.

ESP32-S3 ROM prints at 115200 on UART0 (GPIO43/44 -> CP2102N), e.g.:
    ESP-ROM:esp32s3-20210327
    Build:Mar 27 2021
    rst:0x1 (POWERON),boot:0x8 (SPI_FAST_FLASH_BOOT)     <- NORMAL
    rst:0x1 (POWERON),boot:0x0 (DOWNLOAD(USB/UART0))     <- DOWNLOAD
"""

import sys
import time

import serial

BAUD = 115200
LISTEN_SECONDS = 5


def classic_reset(s):
    """esptool's DEFAULT classic_reset. On SenseCore this resets with BOOT
    HIGH -> normal boot, NOT download mode. Used to EXPOSE the polarity bug."""
    s.setDTR(False)   # DTR pin HIGH -> Q1 ON  -> GPIO0 LOW
    s.setRTS(True)    # RTS pin LOW  -> Q2 OFF -> EN HIGH (no reset yet)
    time.sleep(0.1)
    s.setDTR(True)    # DTR pin LOW  -> Q1 OFF -> GPIO0 HIGH
    s.setRTS(False)   # RTS pin HIGH -> Q2 ON  -> EN LOW  (RESET, BOOT HIGH)
    time.sleep(0.05)
    s.setDTR(False)   # DTR pin HIGH -> Q1 ON  -> GPIO0 LOW
    time.sleep(0.05)


def download_reset(s):
    """Inverted sequence matching SenseCore's circuit (== esptool.cfg).
    Resets with BOOT LOW at EN-release -> should ENTER download mode."""
    s.setDTR(True)    # DTR LOW  -> Q1 OFF -> GPIO0 HIGH
    s.setRTS(False)   # RTS HIGH -> Q2 ON  -> EN LOW (reset asserted)
    time.sleep(0.1)
    s.setDTR(False)   # DTR HIGH -> Q1 ON  -> GPIO0 LOW (download strap)
    s.setRTS(True)    # RTS LOW  -> Q2 OFF -> EN HIGH (release reset)
    time.sleep(0.05)
    s.setDTR(True)    # DTR LOW  -> Q1 OFF -> GPIO0 HIGH (release strap)
    time.sleep(0.05)


def main():
    port = sys.argv[1] if len(sys.argv) > 1 else "COM10"
    mode = sys.argv[2] if len(sys.argv) > 2 else "classic"
    seq = download_reset if mode.lower().startswith("d") else classic_reset

    with serial.Serial(port, BAUD, timeout=0.2, write_timeout=1) as s:
        print(f"Opened {port} @ {BAUD} baud")
        s.reset_input_buffer()

        print(f"Running {seq.__name__} DTR/RTS sequence...")
        seq(s)

        print(f"Listening for {LISTEN_SECONDS} s. Anything received:")
        end = time.time() + LISTEN_SECONDS
        total = bytearray()
        while time.time() < end:
            chunk = s.read(256)
            if chunk:
                total.extend(chunk)

        if not total:
            print("  *** NOTHING received. Chip not transmitting OR CP2102N RX")
            print("  *** dead OR wrong COM port. Check host stack first:")
            print("  ***   - Silicon Labs CP210x Universal driver v11.5.0+ (not inbox)")
            print("  ***   - USB Selective Suspend OFF (verify in registry)")
            return

        print(f"  Received {len(total)} bytes total.\n")
        print("  ASCII (printable bytes only, '.' for others):")
        ascii_view = "".join(
            chr(b) if 32 <= b < 127 or b in (10, 13) else "." for b in total
        )
        print("  " + ascii_view.replace("\n", "\n  "))
        print("\n  HEX dump (first 256 bytes):")
        head = total[:256]
        for i in range(0, len(head), 16):
            row = head[i:i + 16]
            hexs = " ".join(f"{b:02x}" for b in row)
            print(f"    {i:04x}  {hexs}")


if __name__ == "__main__":
    main()
