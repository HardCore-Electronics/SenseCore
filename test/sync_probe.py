"""
PC->chip TX-path probe for SenseCore bring-up.

The chip reaches download mode and its banner reaches the PC (chip->PC OK), but
esptool gets no SYNC reply (PC->chip fails). This isolates WHERE the outbound
path dies:

  - If serial.write() TIMES OUT  -> CP2102N USB-OUT endpoint not draining
                                    (host/driver/suspend = OneStat-style host bug)
  - If serial.write() COMPLETES  -> bytes left the CP2102 TXD pin; if the chip
                                    still never replies, the break is downstream
                                    (TXD->ESP32 U0RXD trace/joint, or bus contention)

Usage: python test/sync_probe.py COM11
"""
import sys, time
import serial

PORT = sys.argv[1] if len(sys.argv) > 1 else "COM11"
BAUD = 115200

# esptool's ESP_SYNC command, SLIP-framed (cmd 0x08, 36x 0x55 payload)
payload = b"\x07\x07\x12\x20" + b"\x55" * 32
pkt = bytes([0xC0, 0x00, 0x08, len(payload) & 0xFF, (len(payload) >> 8) & 0xFF,
             0,0,0,0]) + payload + bytes([0xC0])


def download_reset(s):
    s.setDTR(True); s.setRTS(False); time.sleep(0.1)
    s.setDTR(False); s.setRTS(True); time.sleep(0.05)
    s.setDTR(True); time.sleep(0.05)


with serial.Serial(PORT, BAUD, timeout=0.3, write_timeout=2) as s:
    print(f"Opened {PORT} @ {BAUD}, write_timeout=2s")
    s.reset_input_buffer()
    download_reset(s)
    time.sleep(0.2)
    banner = s.read(256)
    print(f"chip->PC banner bytes: {len(banner)}  ({'DOWNLOAD' if b'DOWNLOAD' in banner else 'no download str'})")
    s.reset_input_buffer()

    print("Sending 5 SYNC frames, measuring write time per frame...")
    for i in range(5):
        t0 = time.time()
        try:
            n = s.write(pkt)
            s.flush()
            dt = time.time() - t0
            print(f"  frame {i}: wrote {n} bytes in {dt*1000:.1f} ms (write OK)")
        except serial.SerialTimeoutException:
            print(f"  frame {i}: *** WRITE TIMEOUT -> USB-OUT endpoint stuck (host-side) ***")
            break
        time.sleep(0.05)

    reply = s.read(64)
    if reply:
        print(f"chip SYNC reply: {len(reply)} bytes -> {reply.hex()}")
        print("=> PC->chip path WORKS. Sync issue is elsewhere (timing/baud).")
    else:
        print("chip SYNC reply: NONE.")
        print("=> If writes completed above, bytes left the CP2102 TXD pin but the")
        print("   chip did not answer -> break is downstream: TXD->ESP32 U0RXD")
        print("   (GPIO44 / module pin36 / U9.26) joint/trace, or J4 contention.")
