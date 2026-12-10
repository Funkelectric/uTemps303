# Changelog

All notable changes to **ACID-LOOP (Sarmiento Audio Bazar)** for **µTemps (Teensy 3.2)** are documented in this file.

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.1.0/).

---

## [2.3.0] — 2026-12-11

**Memory (`teensy31`):** `44,788 / 65,536 B` RAM (**68.3%**) · `79,576 / 262,144 B` Flash (**30.4%**)

### Added
- **Visu Filter-Live Page (`SEQ ↔ FLT`, `src/main.cpp`, `src/acid_loop/ui_oled.h/.cpp`, `src/acid_loop/acid_engine.h/.cpp`):**
  - Hold **Right Encoder `450 ms`** in visu toggles `SEQ` (`L = MUTATE`, `R = DENSITY`) ↔ `FLT` (`L = CUTOFF 10–100%`, `R = RESO 10–95%`) with `CUTOFF` / `RESO` toast bars and persistent inverted `FLT` badge top-left.
  - Holding **`▼ DROP` + turning encoders** momentarily sweeps `CUTOFF` / `RESO` even in `SEQ` mode (classic acid scream + quantized Step-1 snap-back on release).
  - `Left Click` (Kick mute) and `Right Click` (Config) preserved in both pages; new `AcidEngine::adjustCutoff()` / `adjustReso()` (`±2%` per detent) with ISR-safe `synth_.setSynthParams()` and `2.5 s` EEPROM autosave.
  - Serial test hook: `C` toggles Filter-Live mode.
  - Documented in `README.md` Controls table + new `Visu Live Pages` section.

### Fixed
- **Linux case-sensitive build (`src/hal/TU_outputs.cpp`):** `#include <spififo.h>` → `#include <SPIFIFO.h>` to match `framework-arduinoteensy` (`SPIFIFO.h`); fixes `pio run` on case-sensitive filesystems, no behavior change on macOS.

---

## [2.2.0] — 2026-12-10

**Memory (`teensy31`):** `44,660 / 65,536 B` RAM (**68.1%**) · `78,992 / 262,144 B` Flash (**30.1%**)

### Added
- **Curated Master FX Chain Routing (`FxRouting` in `acid_types.h`, `master_fx.h/.cpp`, `ui_oled.cpp`):**
  - Added `FX CHAIN` row (`CONFIG` Row `1`, right below `FX RACK`) with `4` selectable signal paths:
    1. **`MASTER`** (`DLY → VRB → DCK → DJF`): Classic master bus wash.
    2. **`PRE-FLT`** (`DJF → DLY → VRB → DCK`): DJ filter sweeps the 303 dry voice into Delay + Reverb tails while keeping the kick dry.
    3. **`VRB>DLY`** (`VRB → DLY → DCK → DJF`): Diffusion reverb cloud feeding rhythmic Dub Tape Delay echoes.
    4. **`PUMP>FX`** (`DCK → DLY → VRB → DJF`): Sidechain ducks the dry bass before Delay + Reverb so FX tails stay smooth.
  - **Dynamic FX Rack Card Reordering:** `UiOled::drawFxRack()` renders and maps the `4` FX cards left-to-right to match the active signal chain and displays the active routing in the header capsule (`MASTER FX`, `FX:PREFLT`, `FX:VRB>DL`, `FX:PUMP>F`).
  - **EEPROM Persistence (`'ACI6'`):** Bumped `AcidPersistData::FOURCC` in `acid_storage.h` to persist `fx_routing` cleanly.

---

## [2.1.1] — 2026-12-10

**Memory (`teensy31`):** `44,348 / 65,536 B` RAM (**67.7%**) · `78,296 / 262,144 B` Flash (**29.9%**)

### Fixed
- **SH1106 SPI DMA Page Cutoff & Visualizer Bleed-Through (`src/hal/src/SH1106_128x64_driver.h/.cpp`, `src/hal/src/page_display_driver.h`, `src/main.cpp`):**
  - Added `IsBusy()` and `page_dma.complete()` checks in `SH1106_128x64_Driver::Flush()` and `PagedDisplayDriver::Update()` so `OLED_CS` is never deasserted mid-page before all `128` columns finish transferring.
  - Spaced `display::Flush()` / `display::Update()` in `core_timer_isr()` to every 4th `30 µs` tick (`120 µs` / `8.333 kHz` page rate, `>1,000 FPS` full-display refresh) while keeping `TU::ADC::Scan_DMA()` at `60 µs` (`16.666 kHz`), eliminating right-edge stale visualizer pixels inside `CONFIG` and `MASTER FX`.
  - Fixed `memset(empty_page, 0, sizeof(empty_page))` in `SH1106_128x64_Driver::Clear()`.
- **Overlay Framebuffer Isolation (`src/acid_loop/ui_oled.cpp`):**
  - Updated `UiOled::renderFrame()` to skip visualizer theme and playhead rendering whenever `fx_rack_open_` or `config_open_` is active.

---

## [2.1.0] — 2026-12-10

**Memory (`teensy31`):** `44,316 / 65,536 B` RAM (**67.6%**) · `78,200 / 262,144 B` Flash (**29.8%**)

### Added
- **Dedicated Master FX Section (`src/acid_loop/master_fx.h/.cpp`):**
  - Interleaved on odd `30 µs` ticks (`16.666 kHz` FX tank) opposite even-tick `SH1106` SPI DMA:
  - **Tempo-Synced Dub Tape Delay (`DLY`):** `8,192`-sample interpolated ring buffer (`16 KB` RAM), `3/16` dotted / `1/8` / `1/4` sync divisions tracking live internal/external BPM, BBD low-pass warmth, and soft saturation in feedback.
  - **Mutable-Inspired Dattorro Diffusion Reverb (`VRB`):** Compact `5,120`-sample fixed-point Griesinger tank (`~10 KB` RAM, `4` input allpasses + twin LFO-modulated `2AP+Delay` feedback loops; selectable `CHAMBER` and `WAREHSE` spaces).
  - **Kick Sidechain Ducker (`DCK`):** Triggered cleanly by `AcidSynth::triggerKick()` (`~1.5 ms` attack, `~123 ms` release) to pump Bass + FX tails underneath the 808 kick.
  - **DJ Wash Filter & Bogaudio-Style Bus Limiter (`DJF`):** Bipolar `SVF` wash (`LPF ← 50 FLAT → HPF`, auto-sweeping upward as an HPF riser during `▼ DROP` mode) followed by a peak-following soft-knee limiter + Zavalishin/Bogaudio tape clipper.
- **Tactile Master FX Rack UI (`UiOled::drawFxRack`, `docs/screenshots/09_fx_rack.png`):**
  - Accessible instantaneously via **Hold Left Encoder (`450 ms`)** or Row `0` (`FX RACK [OPEN]`) in the Config Overlay.
  - Displays `4` live graphical FX cards side-by-side (`DLY` spinning twin tape reel, `VRB` expanding acoustic rings, `DCK` kick-squishing curve, `DJF` bipolar rotary dial) plus a vertical output & `LIMIT` gain-reduction meter on the right edge.
  - Short **Left Encoder Click** inside FX Rack cycles `DLY` sync division (`3/16 ↔ 1/8 ↔ 1/4`), toggles `VRB` room (`WRHSE ↔ CHMBR`), cycles pump depth (`0/45/85%`), or instantly snaps `DJF` back to `FLAT`.
- **EEPROM Persistence (`'ACI5'`):** Saves all Master FX parameters alongside pattern & sequencer settings.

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
