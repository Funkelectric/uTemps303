# Changelog

All notable changes to **ACID-LOOP (Sarmiento Audio Bazar)** for **µTemps (Teensy 3.2)** are documented in this file.

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.1.0/).

---

## [2.0.0] — 2026-12-10

**Memory (`teensy31`):** `15,348 / 65,536 B` RAM (**23.4%**) · `46,072 / 262,144 B` Flash (**17.6%**)

### Added
- **33.333 kHz Standalone Audio Engine (`30 µs` ISR, `src/main.cpp`, `src/acid_loop/acid_synth.h/.cpp`):**
  - Upgraded the hardware audio ISR from `16.666 kHz` to **`33.333 kHz`** while gating SPI `SH1106` OLED DMA and `ADC0` DMA scanning strictly on even ticks (`16.666 kHz` / `60 µs`), preserving full `30 MHz` SPI OLED stability and crystal-clean high frequencies.
- **Mutable Instruments Inspired Fixed-Point DSP (`src/acid_loop/acid_synth.cpp`):**
  - **303 Bass Voice:** Braids-style **PolyBLEP** (`ThisBlepSample` / `NextBlepSample`) anti-aliased Sawtooth & Square oscillators, `-12 st` Square sub-oscillator, asymmetric diode overdrive (`DRIVE 0–100%`), and a **4-stage nonlinear diode-ladder resonant filter** with feedback high-pass coupling to keep deep bass intact at extreme resonance.
  - **808 Kick (`PeaksSvf` + `DrumExcitation`):** Ported Mutable Peaks `BassDrum` dual excitation triggers, attack FM sweep, and nonlinear `punch` bandpass resonator scaled precisely to `33.333 kHz`.
  - **808 Metallic Hi-Hat:** Ported Mutable Peaks `HighHat` (`6` metallic square oscillators, `2×` oversampled bandpass `PeaksSvf`, half-wave diode rectifier, snappy VCA decay, and `2×` oversampled highpass `PeaksSvf`) using precomputed `33.333 kHz` cutoff/damping LUTs.
  - Live `32`-sample audio waveform ring buffer (`scope_samples`) and envelope peaks streamed lock-free to the 60 FPS UI.
- **New Visualizer Theme 4 — `CLUB STAGE` (`src/acid_loop/ui_oled.cpp`):**
  - Berlin industrial club lighting rig with ceiling truss strobes, sweeping crossing volumetric laser fans reactive to filter sweep & slides, mid-stage live audio-scope ribbon, and `11` bouncing crowd silhouettes raising hands on accents and drops.
- **Explicit Clock Sync Mode (`SYNC` in `acid_types.h`, `acid_engine.cpp`):**
  - Added dedicated `AUTO` (external `TR1` with `1.5 s` internal fallback), `EXT TR1` (strict external clock slave), `INTERNAL` (internal BPM ignoring `TR1`), and `PAUSED` transport modes.
- **Hardware OLED Screenshot Gallery & USB Capture (`docs/screenshots/`, `README.md`):**
  - Added `ACIDFB` framebuffer hex-dump command over USB Serial and captured 8 real hardware screenshots (`01_splash.png` – `08_drop_mode.png`) directly from Teensy 3.2.

### Changed & Cleaned Up
- **Standalone Acid Focus:** Removed unused 1V/Oct DAC CV slew/calibration mode (`dac_slew.h/.cpp` deleted, `OUT4` & `1V/OCT` removed from Config Overlay), while continuing to load `TU::calibration_storage` (`CAL1`) on boot for accurate DAC `0.0 V` centering and ADC zero calibration.
- **M3 Dark Surface Polish (`src/acid_loop/ui_oled.cpp`):** Added `1 px` dark elevation scrims behind the Floating Toast HUD and Config Modal, inverted capsule header showing active sync lock (`EXT*LOCK` / sync mode), and right-edge scroll thumb across all `13` parameters.
- **EEPROM Persistence Bumped to `'ACI4'` (`src/acid_loop/acid_storage.h/.cpp`):** Persists `sync_mode` and `synth_drive` alongside theme, scale, presets, and `32`-step user pattern.
- Updated `ui_oled.cpp` CV modulation scans inside `AcidEngine::updateIsr()` to `4.16 kHz` (`1/8` decimation) to free extra audio ISR headroom.

---

## [1.0.0] — 2026-12-09

### Added
- **Initial ACID-LOOP Firmware for µTemps (`Teensy 3.2`):**
  - Ported intact `mxmxmx/temps_utile-` HAL (`TU_ADC` DMA fix, `TU_digital_inputs`, `TU_outputs`, `SH1106_128x64_driver` + `weegfx`) into PlatformIO (`teensy31`).
  - Added **Sarmiento Audio Bazar** `96×21` PROGMEM boot splash (`ui_oled.cpp` / `sarmiento_logo.h`).
  - Implemented `32`-step Acid Engine with `5` scales, density priority gating, Turing-style mutation, Momentary Drop Mode (`+12 st`), digital trigger outputs (`Outs 1, 2, 3, 5, 6`), standalone `16.666 kHz` synth on `Out 4`, and **7 ML-303 pattern presets** (*Fatboy Slim*, *Josh Wink*, *Christopher Just*, *The Prodigy*, *Cut & Paste*, *Public Energy*).
  - Implemented initial `MELTING RAVER`, `CYBER HIGHWAY`, and `ORBITAL PULSE` OLED visualizers, Floating Toast HUD, and `FLASHING.md`.
