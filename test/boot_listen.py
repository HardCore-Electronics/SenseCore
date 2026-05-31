"""
Firmware boot verifier for SenseCore V1 (ESP32-S3 + CP2102N).

Does an inverted HARD reset (EN pulse only, no download strap) so the chip
runs whatever firmware is flashed, then listens for the application banner.

Usage:
    python test/boot_listen.py COM10

Expected on success (proves the firmware is alive AND the console is on UART0,
i.e. CONFIG_ESP_CONSOLE_UART_DEFAULT is set, not USB_SERIAL_JTAG):

    ============================================
      SenseCore Multi-Sensor AI Dev Kit
      ESP32-S3-WROOM-1 (N16R8)
      Firmware v1.0.0
    ============================================
    ...
    I (xxx) SENSECORE: === Phase 1: Core System Init ===

If you see the ROM banner ("ESP-ROM:esp32s3...") but then SILENCE with no
SenseCore banner, the firmware likely flashed fine but the console is routed
to the native USB-Serial-JTAG (GPIO19/20), which is NOT connected on this
board. Fix: CONFIG_ESP_CONSOLE_UART_DEFAULT=y in sdkconfig.defaults, rebuild.
"""

import sys
import time

import serial

BAUD = 115200
LISTEN_SECONDS = 3


def hard_reset(s):
    """Inverted hard reset for SenseCore: pulse EN low->high via RTS, leave
    GPIO0 high (no download strap). Matches esptool.cfg custom_hard_reset."""
    s.setRTS(False)   # RTS HIGH -> Q2 ON  -> EN LOW (reset)
    time.sleep(0.1)
    s.setRTS(True)    # RTS LOW  -> Q2 OFF -> EN HIGH (release)


def main():
    port = sys.argv[1] if len(sys.argv) > 1 else "COM10"
    with serial.Serial(port, BAUD, timeout=0.2, write_timeout=1) as s:
        print(f"Opened {port} @ {BAUD} baud. Hard-resetting...")
        s.reset_input_buffer()
        hard_reset(s)

        end = time.time() + LISTEN_SECONDS
        total = bytearray()
        while time.time() < end:
            chunk = s.read(256)
            if chunk:
                total.extend(chunk)
                # Encode back to the console's codepage (GBK on this PC) and drop
                # anything it can't represent, so a stray 0xff byte from empty
                # flash never crashes the listener (GBK lesson, applied to ourselves).
                text = chunk.decode("ascii", "replace")
                enc = sys.stdout.encoding or "utf-8"
                sys.stdout.buffer.write(text.encode(enc, "replace"))
                sys.stdout.flush()

        print()
        if not total:
            print("  *** NOTHING received. See raw_listen.py to read the boot mode.")
        elif b"SenseCore" not in total:
            print("  *** ROM/boot bytes seen but no SenseCore app banner.")
            print("  *** Suspect console routed to native USB-JTAG (not wired).")
            print("  *** Set CONFIG_ESP_CONSOLE_UART_DEFAULT=y and rebuild.")


if __name__ == "__main__":
    main()
