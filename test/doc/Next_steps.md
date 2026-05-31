# SenseCore V1 Bring-up — Next Steps

**As of 2026-05-31.** Hardware bring-up is COMPLETE: board flashes (via `firmware/esptool.cfg`),
boots, console on UART works, and all onboard sensors enumerate (IMU 0x47, BME280 0x76,
VEML7700 0x10, PDM mic, WS2812 LED, button). Full story: `Bringup_diagnosis.md`.
Board is on COM11; build via PlatformIO (`platformio run -d firmware -e sensecore`),
flash with `... -t upload`.

## Done
- [x] Root-caused flash failure: auto-reset line polarity -> inverted `esptool.cfg`. Verified.
- [x] Console moved off the unconnected USB-JTAG to UART0 (`sdkconfig.defaults`). Verified.
- [x] Made the firmware build (it never had): added `main/idf_component.yml` (led_strip/mdns),
      `<stdbool.h>`, `<math.h>`, `<unistd.h>`, `-Werror=switch` default, led_strip pinned ^2.5.
- [x] Fixed I2C shared-bus driver conflict + VEML7700 first-read retry. All sensors up.
- [x] Kept an I2C bus-scan diagnostic in `main.c`.

## Next (in priority order)
1. **Functional sensor sanity** — stream/log live values, confirm they're physically plausible:
   BME280 temp/humidity/pressure, VEML7700 lux (cover/uncover the sensor), IMU motion,
   mic level. (~30 min on the bench.)
2. **Web dashboard** — `platformio run -d firmware -t uploadfs` to flash SPIFFS
   (`firmware/spiffs_data/`), then test WiFi provisioning AP + `http://sensecore.local`.
3. **Mode testing** — DEMO (LED/gesture), COLLECT (EI data forwarder), STREAM; verify the
   button-hold-at-boot mode selection and the LED confirmation flashes.
4. **Gesture model** — `ei_inference.c` is a STUB (returns idle). Train/export the Edge
   Impulse model and integrate to make DEMO mode actually classify.

## Loose ends / decisions
- **Build path:** PlatformIO works and is the path of record (idf.py not installed). Decide
  whether to also set up native ESP-IDF, or standardize on PlatformIO.
- **Repo not under git** here — the firmware build-fixes and `platformio.ini`/`idf_component.yml`
  are uncommitted working-tree changes; commit/back them up before they're lost.
- **Doc fixes still pending** from the bring-up review (not blocking): `01_Hardware_Reference.md`
  "CP2102-GMR" -> CP2102N-A02-GQFN28R. (Worknote/design-review already annotated.)
- **v1.1/v2 (if ever):** use the true DevKitC auto-reset topology (DTR->EN, RTS->GPIO0,
  no coupling caps) so esptool's default works without `esptool.cfg`.

## Test artifacts
- `test/raw_listen.py`, `test/boot_listen.py`, `test/sync_probe.py` — bring-up diagnostics.
- `test/results/boot_final.txt`, `i2c_scan.txt` — captured boot logs (all sensors OK).
