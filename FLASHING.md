# Flashing ACID-LOOP Firmware to µTemps (Teensy 3.2)

> [!CAUTION]
> **Hardware Power Notice (`VUSB` Trace Cut):**
> On most **µTemps (Micro Temps Utile)** builds, the Teensy 3.2 `VUSB` pad on the underside of the PCB is **cut** so USB 5V cannot back-power your Eurorack `±12V` rails.
> - **If `VUSB` is cut:** Power your µTemps from your **Eurorack case power (`+12V/-12V`)** while plugging in micro-USB to flash.
> - **Never** bridge `VUSB` when connected to a powered Eurorack bus.

---

## Option 1: Flash with PlatformIO (CLI)
From the `acid-loop` directory:
```bash
pio run -t upload
```
`platformio.ini` is configured with `upload_protocol = teensy-cli`. If automatic soft-reboot does not trigger, press the physical **PROGRAM** button on the Teensy 3.2 PCB inside µTemps.

## Option 2: Flash with Teensy Loader GUI (macOS / Windows / Linux)
1. Open **Teensy Loader** (`Teensy.app` from PJRC).
2. Choose **File → Open HEX File** and select:
   ```text
   .pio/build/teensy31/firmware.hex
   ```
3. Power your µTemps module (Eurorack case ON if `VUSB` is cut) and connect micro-USB.
4. Click **Auto** (or press the physical **PROGRAM** button on Teensy 3.2), then click **Program** and **Reboot**.

## Option 3: Flash with `teensy_loader_cli`
```bash
teensy_loader_cli --mcu=TEENSY32 -w -s -v .pio/build/teensy31/firmware.hex
```
Press the physical **PROGRAM** button on the Teensy 3.2 if HalfKay bootloader is not already active.

---

## Quick Verification After Boot
1. **Boot Splash (`1.4 s`):** OLED displays `ACID-LOOP` · `sarmiento` · `AUDIO BAZAR` · `v2.3.0 · uTEMPS 303`.
2. **Standalone Audio:** Plug **`Out 4` (`DAC`)** directly into a mixer, audio interface, or VCA/filter — even with no `TR1` clock patched, `SYNC: AUTO` runs the internal groovebox clock at `132 BPM` with TB-303 bass + 808 kick + swung metallic hi-hats through the Master FX bus.
3. **Master FX Rack (`Hold Left Encoder 450 ms`):** Jump straight into the 4-slot graphical FX Rack (`DLY`, `VRB`, `DCK`, `DJF`); scroll with Right Encoder, sweep with Left Encoder, tap Left Click for sub-mode / DJ filter kill.
4. **Config Menu (`Right Encoder Click`):** Scroll with Right Encoder, adjust with Left Encoder to try all `4` themes (`RAVER`, `HIGHWAY`, `ORBITAL`, `CLUB`), `7` ML-303 presets, or `SYNC` modes (`AUTO` / `EXT TR1` / `INTERNAL` / `PAUSED`).
