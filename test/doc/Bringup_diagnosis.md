# SenseCore V1 Bring-up Diagnosis

**Date:** 2026-05-31
**Board:** SenseCore V1 (ESP32-S3-WROOM-1 N16R8), JLCPCB SMT-assembled
**Status:** ROOT CAUSE FOUND AND FIXED — **bench-verified 2026-05-31 on COM11.** The
board hardware is GOOD; the flash failure was caused entirely by the auto-reset line
polarity (Finding 1). With `firmware/esptool.cfg` in place, esptool connects and the
stub flasher runs. **No respin.** Remaining: the app firmware has never been flashed
(flash is empty), so flash it (needs `idf.py`, see §6) and then verify Finding 2.

> **Correction note (2026-05-31):** an earlier draft of Finding 1 gave the WRONG
> mechanism ("chip never enters download mode / boots normal"). Bench testing showed
> the chip DOES reach download mode under esptool's default reset, but the default
> sequence leaves EN held LOW at the end, so the chip sits in reset during the SYNC
> loop and never replies. The fix (inverted `esptool.cfg`) is unchanged and is now
> verified; only the explanation below was corrected. This is itself the OneStat
> lesson #1 — the bytes on the wire overruled the static theory.

This document applies the diagnostic method from
`26_OneStat/test/doc/V1_bringup_resolution.md` to SenseCore. That method's first
principle: **trace the bytes on the wire and exhaust software/host/design-config
causes before suspecting silicon or solder.** A respin is EUR 200-500 + 4-8 weeks; the
two faults below cost a config file and a one-line sdkconfig change.

---

## 1. Why SenseCore is a near-exact replay of OneStat

| Trait | OneStat V1 | SenseCore V1 |
|---|---|---|
| MCU | ESP32 (WROOM-32E) | ESP32-S3-WROOM-1 |
| USB bridge | CP2102N-A02-GQFN28R (C964632) | CP2102N-A02-GQFN28R (C964632) - same part |
| Auto-reset | 2x 2N7002 NMOS, single inverting stage/line | 2x SS8050 NPN, single inverting stage/line |
| BOOT button | none (removed) | none (removed) |
| Native-USB flash fallback | n/a | none (USB-C wired only to CP2102) |
| Original (wrong) conclusion | "CP2102N defective, respin V2" | "failed on bring-up" (cause TBD) |

SenseCore is actually **more exposed** than OneStat: with the BOOT button removed AND
the single USB-C routed only through the CP2102 (native USB GPIO19/20 left
unconnected), there is no hardware way to force download mode if the reset sequence is
wrong. The `esptool.cfg` fix below is effectively the only non-invasive recovery path.

---

## 2. Failure symptom (expected, matching OneStat)

`idf.py flash` / esptool over the CP2102 COM port:
- Chip enumerates as a COM port.
- esptool prints `Connecting....` then fails with
  `Failed to connect to ESP32-S3: No serial data received` (or `...Wrong boot mode
  detected`). The SYNC packets go out; nothing comes back.
- Recovers only on USB replug.

If flashing happened to succeed by luck/manual strapping, the second fault appears: the
CP2102 COM port shows the ROM banner then goes **silent** - no SenseCore application
banner, no logs - which reads like a dead board.

---

## 3. Diagnostic ladder (cheap-first, do not skip ahead)

Default suspect order, per the OneStat lesson: (1) firmware/tool config -> (2) host OS
environment -> (3) PCB design (polarity, missing pulls) -> (4) silicon/solder. Only
escalate when (1)-(3) are exhausted.

### Step 1 - host environment (zero cost)
- Device Manager: is the CP2102N actually under **Ports (COM & LPT)**, not "Other
  devices"? Confirm which COMx it is - do not assume.
- Driver: **Silicon Labs CP210x Universal Windows Driver v11.5.0.417 or later**, NOT the
  Windows inbox/legacy driver. Older CP210x drivers (MCUSW-1436 etc.) hang under
  sustained TX and mimic a hardware fault. Verify:
  ```powershell
  Get-PnpDevice -Class Ports | ? FriendlyName -match 'CP210' |
    ForEach-Object { Get-PnpDeviceProperty -InstanceId $_.InstanceId `
      -KeyName DEVPKEY_Device_DriverVersion }
  ```

### Step 2 - USB Selective Suspend OFF (verify in registry, not just the checkbox)
```
HKLM\SYSTEM\CurrentControlSet\Enum\USB\VID_10C4&PID_EA60\<...>\Device Parameters
    DeviceSelectiveSuspended  REG_DWORD  must be 0x0
```
Force off and cycle the device (`pnputil /disable-device; /enable-device`). The CP2102N
clock stops in USB suspend.

### Step 3 - read the wire, then test SYNC (THE key steps)
```
python test/raw_listen.py COMnn classic     # esptool default reset
python test/raw_listen.py COMnn download     # inverted (== esptool.cfg)
```
On SenseCore BOTH print `... (DOWNLOAD(USB/UART0))` + "waiting for download" — reaching
download mode is NOT the discriminator here (this was the trap in the first draft). The
discriminator is whether a SYNC gets answered:
```
python test/sync_probe.py COMnn              # inverted reset + manual SYNC frames
```
- Writes complete AND a SYNC ack comes back (`c0 01 08 04 ...`) -> UART good both ways,
  hardware healthy; the only problem is esptool's default leaving EN held low.
- Writes time out -> CP2102N USB-OUT stuck (host/driver/suspend) - back to Steps 1-2.
- Then confirm the real fix: run esptool FROM `firmware/` (loads esptool.cfg) ->
  `python -m esptool --chip esp32s3 -p COMnn chip-id` should connect. (Verified on COM11.)

---

## 4. Finding 1 - auto-reset polarity inverted vs esptool default

### Circuit (CONFIRMED against the live schematic netlist, 2026-05-31)
Verified in EasyEDA via the MCP bridge - this is the actual netlist, not the worknote:
```
DTR --+--[C19 100nF]----------------> EN (RESET)        ; CP_DTR = U9.28
      +--[R12 10k]--> Q1(SS8050) base; collector -> GPIO0(BOOT); emitter -> GND
RTS --+--[C20 100nF]----------------> GPIO0 (BOOT)       ; CP_RTS = U9.24
      +--[R13 10k]--> Q2(SS8050) base; collector -> EN(RESET);   emitter -> GND
EN: R9 10k pull-up to 3V3 + C10 100nF.   GPIO0: R14 10k pull-up to 3V3.
```
Net membership confirmed:
  BOOT(GPIO0)=U1.27 -> Q1.3, R14, C20   (NO switch - no BOOT button exists)
  RESET(EN)=U1.3    -> SW2.1, R9, C10, Q2.3, C19
  USER_BTN=U1.5(GPIO5) -> SW1.1, R15
Buttons present: SW1=USER (GPIO5), SW2=RESET (EN). No BOOT button - manual
download-mode entry is impossible, so esptool.cfg is the only recovery path.

### The worknote claim is wrong
The worknote says this "matches Espressif DevKitC-1 reference." The actual DevKitC-1
schematic (`hardware/datasheet/SCH_ESP32-S3-DevKitC-1_V1.1_20220413.pdf`, p.2 "Auto
program") is:

| | DTR transistor controls | RTS transistor controls | Coupling caps |
|---|---|---|---|
| DevKitC-1 (works w/ esptool default) | **EN** | **GPIO0** | none |
| SenseCore V1 | **GPIO0** | **EN** | C19, C20 added |

SenseCore's DTR/RTS-to-net mapping is the **swap** of the reference, and it adds
coupling caps the reference doesn't have. It does not behave like the DevKitC.

### Why esptool's default fails (BENCH-VERIFIED mechanism, 2026-05-31)
NPN: base HIGH -> ON -> collector LOW. CP2102N RS-232 polarity: `setDTR(True)` -> DTR
pin LOW; `setRTS(True)` -> RTS pin LOW.

esptool's `classic_reset` ends with `setDTR(False)` + `setRTS(False)` and then runs its
SYNC loop **without touching the lines again**. On THIS circuit the final state is:

| final line | pin | transistor | net |
|---|---|---|---|
| RTS=False | RTS pin **HIGH** | Q2 **ON** | **EN held LOW** |
| DTR=False | DTR pin HIGH | Q1 ON | GPIO0 LOW |

So after the reset pulse the chip is **held in reset (EN LOW) for the entire SYNC loop**
and never answers -> `no sync reply: serial TX path seems to be down`. The chip *does*
momentarily reach download mode (the coupling cap C19 briefly pulses EN high while GPIO0
is low, long enough for the ROM to print the "waiting for download" banner — which is why
esptool reports "Download mode successfully detected"), but EN drops low again
immediately. This is why `raw_listen.py` (read-only) sees the banner yet esptool cannot
sync.

**Bench evidence:**
- `raw_listen.py COM11 classic`  -> `boot:0x2 (DOWNLOAD(USB/UART0))`, banner seen.
- `esptool ... chip-id` (default reset, neutral cwd) -> "Download mode detected, no sync reply".
- `sync_probe.py COM11` (inverted reset, manual SYNC) -> chip returns a valid SYNC ack
  (`c0 01 08 04 00 07 07 12 20 ... c0`). Proves UART works BOTH directions; the hardware
  is good and the only variable is the reset line steady-state.
- This differs from OneStat (whose chip truly never entered download, `boot:0x13`). Same
  family of bug (reset-line polarity vs esptool default), different exact mechanism.

### Fix - `firmware/esptool.cfg` (already added, ASCII-only)
```ini
[esptool]
custom_reset_sequence = D1|R0|W0.1|D0|R1|W0.05|D1
custom_hard_reset_sequence = R0|W0.1|R1
```
This sequence ends with `D1`+`R1` -> RTS pin LOW -> Q2 OFF -> **EN released (HIGH)** with
GPIO0 latched LOW during the EN-release edge -> chip stays in download mode AND is free to
sync. **VERIFIED 2026-05-31:** with this file in `firmware/`, esptool connected:
```
Loaded custom configuration from ...\firmware\esptool.cfg
Connected to ESP32-S3 on COM11:  rev v0.2, 8MB PSRAM, MAC 3c:dc:75:fc:51:f0
Stub flasher running.   Hard resetting via RTS pin...
```
esptool/idf.py auto-discover `esptool.cfg` from the project cwd (run `idf.py flash` from
`firmware/`). If your esptool predates v4.5 or the file is not picked up, set
`ESPTOOL_CFGFILE=<abs path>\firmware\esptool.cfg`. (esptool 5.2.0 on this PC reads it.)

**ASCII-only gotcha:** esptool reads the cfg with the system codepage (GBK on this PC).
Any non-ASCII byte -> `UnicodeDecodeError`. Keep it `-` and `"` only.

---

## 5. Finding 2 - console on disconnected native USB-Serial-JTAG

`firmware/sdkconfig.defaults` had `CONFIG_ESP_CONSOLE_USB_SERIAL_JTAG=y`. That routes all
`printf`/`ESP_LOG` to the ESP32-S3 native USB-Serial-JTAG on GPIO19/20 - **not connected
on this board** (USB-C goes only to the CP2102; native USB pins freed). Even after a
clean flash, the CP2102 COM port would show ROM bootloader bytes then go silent.

### Fix (applied) - VERIFIED 2026-05-31
```
CONFIG_ESP_CONSOLE_UART_DEFAULT=y    # UART0 = GPIO43/44 = CP2102 + J4 header
```
**Confirmed:** after the first successful flash, the full `SenseCore Multi-Sensor AI Dev
Kit` banner and all `I (...) SENSECORE:` logs appear on the CP2102 COM port (COM11). With
the original USB-Serial-JTAG console they would have gone to the unconnected GPIO19/20.
Boot logs also appear on the J4 UART header (GPIO43/44) - standard, harmless to a host MCU.

---

## 6. Verification - DONE so far, and what remains

**Done 2026-05-31 on COM11 (this is the SenseCore board; MAC 3c:dc:75:fc:51:f0):**
- Host: CP210x driver v11.5.0.417 (good); USB Selective Suspend was ON, set to 0 and
  device cycled. (Suspend was NOT the cause - failure persisted after; root cause is
  Finding 1.)
- `raw_listen` classic -> `boot:0x2 DOWNLOAD`; download -> `boot:0x0 DOWNLOAD`.
- esptool default reset -> "no sync reply" (Finding 1 reproduced).
- esptool WITH `firmware/esptool.cfg` -> **connected, stub flasher ran.** Fix verified.
- `boot_listen` (hard reset) -> `boot:0xa SPI_FAST_FLASH_BOOT` then `invalid header:
  0xffffffff` repeating == **flash is empty, chip healthy.** This is why the board "did
  nothing" last week: it was never successfully flashed.

**Built + flashed + booted 2026-05-31 (PlatformIO espidf, idf.py not on PATH):**
- `idf.py` is absent, so the firmware was built with PlatformIO Core 6.1.18 (framework
  = espidf, ESP-IDF 5.5.0). See `firmware/platformio.ini`. Build required fixing several
  errors that had kept this firmware from ever compiling (consistent with the empty flash):
  - `main/idf_component.yml` ADDED - declared led_strip + mdns (were undeclared managed
    components; project could not configure without it). led_strip pinned `^2.5.0` because
    ws2812.c uses the v2 API (v3.x renamed `led_pixel_format`).
  - `<stdbool.h>` added to `pdm_mic.h` and `app/app_modes.h`.
  - `main.c` switch given a `default:` (`-Werror=switch`).
  - `web_server.c`: `#include <math.h>` (sqrtf) and reworded a comment containing `/*`.
  - `ws_publisher.c`: `#include <unistd.h>` (close()).
- Flash via PlatformIO upload (auto-loads esptool.cfg): wrote 1.19 MB at 0x10000, hash
  verified, hard reset. **End-to-end flash path PROVEN.**
- Boot captured to `test/results/boot_capture.txt`. Functional results:
  - **IMU ICM-42688-P: WHO_AM_I = 0x47** (SPI OK).
  - **BME280: chip ID 0x60 @ 0x76** (I2C OK).
  - PDM mic, WS2812B LED (LED flash seen on the bench), user button: init OK.
  - **VEML7700:** initially failed with a masked error. FIXED the firmware I2C
    driver-install conflict (BME280 and VEML7700 both used legacy `driver/i2c.h` and each
    called `i2c_param_config`+`i2c_driver_install` on I2C_NUM_0; the 2nd reconfigured a bus
    the 1st owned). Gave veml7700.c the same probe-first `ensure_i2c_installed` helper as
    bme280.c (commit: veml7700.c). After reflash the install error is GONE and the code
    path is clean - but VEML7700 now reports a clean **`Device not responding at 0x10`**.
  - SPIFFS: empty partition -> auto-format on first boot (expected; web UI not uploaded).

### VEML7700 (U8) - was a FIRMWARE first-read transient, NOT hardware (corrected)
An interim note here wrongly called this a likely U8 hardware fault. **An on-board I2C
bus scan refuted that:** U8 ACKs at 0x10 (and BME280 at 0x76) - 2 devices respond. The
part is present and good. The real cause was that VEML7700's *first* register read, issued
microseconds after the bus driver comes up, can NACK even though an address probe ~10 ms
later ACKs. Fix: retry the device-verification read in veml7700_init (up to 8x, 5 ms
apart - veml7700.c). After reflash:
```
I VEML7700: VEML7700 initialized (Gain=x1, IT=100ms, res=0.0576 lux/count)
I SENSECORE: I2C bus scan ...  ACK at 0x10   ACK at 0x76   scan done: 2 device(s) responded
```
(This was the 3rd time this bring-up that reading the wire overruled a static theory -
see also Finding 1's mechanism correction. Default to measuring, not theorizing.)

**All onboard sensors now initialize cleanly: IMU 0x47, BME280 0x76, VEML7700 0x10,
PDM mic, WS2812 LED, button.** The I2C scan routine (main.c i2c_bus_scan) is kept as a
permanent bring-up diagnostic.

**Remaining (optional / functional):**
1. Upload SPIFFS image for the web dashboard: `platformio run -t uploadfs` (or flash a
   spiffs image of `firmware/spiffs_data/` to the `storage` partition at 0x310000).
2. Functional checks per mode (DEMO gesture/LED, STREAM, web UI at sensecore.local).

---

## 7. Doc/BOM corrections to make
- `docs/en/01_Hardware_Reference.md:17` says "CP2102-GMR". Actual part is
  **CP2102N-A02-GQFN28R (LCSC C964632)**. Fix the doc.
- `hardware/doc/worknote_sch_V1.0.md` and `SenseCore_Design_Review_V1.0.md` claim the
  auto-reset "matches Espressif DevKitC-1 reference" / "cross-coupled topology
  confirmed." It is NOT the DevKitC topology (mapping swapped, caps added). Annotate with
  this finding so the next reviewer is not misled. The `esptool.cfg` makes it work as-is;
  a true DevKitC cross-coupled circuit (no caps, DTR->EN, RTS->GPIO0) is the recommended
  change for any V1.1/V2 so esptool's default works with no config file.

## 8. If a V1.1/V2 is ever cut (not now)
- Adopt the exact DevKitC-1 auto-program circuit (DTR->Q1->EN, RTS->Q2->GPIO0, no coupling
  caps) so esptool's default classic_reset works out of the box.
- Either keep a BOOT button OR wire the USB-C to the ESP32-S3 native USB (GPIO19/20) as a
  flash fallback, so a reset-sequence mistake can never brick the only flash path again.
- Re-verify against the substitution gate: SS8050 (C22458785) vs the reference transistor,
  base-resistor values, and pull-up values.

---

## 9. Files added/modified by this session
| File | Purpose |
|---|---|
| `firmware/esptool.cfg` | The flash fix. Inverted reset sequence, ASCII-only. |
| `firmware/sdkconfig.defaults` | Console moved from USB-JTAG to UART0 (Finding 2). |
| `test/raw_listen.py` | Boot-mode-on-the-wire diagnostic (classic vs download). |
| `test/boot_listen.py` | Post-flash app-banner verifier. |
| `test/doc/Bringup_diagnosis.md` | This document. |
