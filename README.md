# ACID-LOOP — Standalone 303 Acid & Techno Groovebox Firmware (Sarmiento Audio Bazar)

A dedicated, real-time custom C++ firmware for the **µTemps (Micro Temps Utile)** Eurorack module (`Teensy 3.2` / `MK20DX256` @ `120 MHz` + `128×64` monochrome SPI `SH1106` OLED), transforming the clock utility into a **standalone Acid House & Techno groovebox** with direct audio synthesis out of **Out 4 (`A14` 12-bit DAC)**, companion digital triggers on **Outs 1, 2, 3, 5, 6**, classic **ML-303 pattern presets**, **Turing-style mutation**, and **60 FPS beat- & audio-reactive OLED visuals**.

**GitHub Short Description:** `Standalone TB-303 acid bass & 808 techno groovebox firmware for µTemps (Teensy 3.2) featuring Mutable Instruments DSP, ML-303 presets, and 60 FPS reactive OLED visuals.`

> **Version History:** See [CHANGELOG.md](CHANGELOG.md) for detailed release notes, DSP upgrades, memory footprints, and changelog entries across versions.  
> **Flashing Guide:** See [FLASHING.md](FLASHING.md) for Eurorack `VUSB` power warnings and Teensy Loader / PlatformIO flashing instructions.

---

## Screen Gallery (`128×64` Monochrome `SH1106` OLED)

Live `128×64` framebuffer captures directly from the running **Teensy 3.2** firmware (`ACIDFB` USB Serial dumps):

| Boot Splash (`sarmiento · AUDIO BAZAR`) | Theme 1 — `MELTING RAVER` |
| :---: | :---: |
| ![Boot Splash](docs/screenshots/01_splash.png) | ![Melting Raver](docs/screenshots/02_melting_raver.png) |

| Theme 2 — `CYBER HIGHWAY` | Theme 3 — `ORBITAL PULSE` |
| :---: | :---: |
| ![Cyber Highway](docs/screenshots/03_cyber_highway.png) | ![Orbital Pulse](docs/screenshots/04_orbital_pulse.png) |

| Theme 4 — `CLUB STAGE` (Berlin Rig) | M3 Floating Toast HUD |
| :---: | :---: |
| ![Club Stage](docs/screenshots/05_club_stage.png) | ![Floating Toast HUD](docs/screenshots/06_toast_hud.png) |

| M3 Config Overlay (`13` Params + Scrollbar) | Momentary Drop Mode (Invert + Melt) |
| :---: | :---: |
| ![Config Menu](docs/screenshots/07_config_menu.png) | ![Drop Mode Invert](docs/screenshots/08_drop_mode.png) |

---

## Key Features

### 1. Standalone Acid & 808 Audio Engine (`Out 4` @ `33.333 kHz`)
All synthesis runs in pure fixed-point DSP inside a deterministic **`30 µs` (`33.333 kHz`) audio timer ISR**, while SPI OLED DMA transfers stay safely interleaved on even ticks (`60 µs` / `16.666 kHz`) so display flushing never aliases or starves audio:
- **Mutable Braids-Inspired 303 Voice (`src/acid_loop/acid_synth.cpp`):**
  - `32-bit` phase accumulator with **PolyBLEP** (`ThisBlepSample` / `NextBlepSample`) anti-aliased **Sawtooth** and **Square** waveforms plus a `-12 st` **Sub-Oscillator** for low-end club weight.
  - Pre/post asymmetric **diode clipping overdrive** (`DRIVE 0–100%`).
  - **4-Stage Nonlinear Diode-Ladder Filter** (`CUTOFF 10–100%`, `RESO 10–95%`) with feedback high-pass coupling to preserve bass energy at extreme liquid resonance, plus fast 303 accent snap (`flt_env_`).
  - Authentic step-to-step **slide detection** (`prev_step_slid_`) with exponential pitch glide (`GLIDE 5–250 ms`).
- **Mutable Peaks 808 `BassDrum`:**
  - Dual `DrumExcitation` triggers (`pulse_up_`, delayed `pulse_down_`) + pitch-sweep `attack_fm_` feeding a `PeaksSvf` bridged-T bandpass resonator with nonlinear `punch` and output warmth low-pass filter (`~49 Hz` tuned fundamental).
- **Mutable Peaks 808 Metallic `HighHat`:**
  - `6` inharmonic square oscillators (`phase_[0..5]` scaled cleanly for `33.333 kHz`) routed through a **2× oversampled bandpass `PeaksSvf`**, half-wave diode rectifier, snappy VCA envelope, and **2× oversampled highpass `PeaksSvf`** coloration.

### 2. Acid Sequencer, Random Generator & Classic ML-303 Presets
- **Generative Random Engine:** Creates rhythmic 16–32 step basslines weighted toward 303 intervals across `5` scales (*Phrygian*, *Minor Pentatonic*, *Dorian*, *Whole-Half Diminished*, *Chromatic*) with non-destructive **density priority gating** and **Turing-style probability mutation** (`0–100%`).
- **7 Built-In ML-303 Classic Presets (`src/acid_loop/acid_presets.h`):**
  1. `EVERYBODY` — *Fatboy Slim – Everybody Needs a 303* (`16` steps, Square wave)
  2. `HIGHER ST` — *Josh Wink – Higher State of Consciousness* (`16` steps)
  3. `DISCO DNC` — *Christopher Just – I'm a Disco Dancer* (`32` steps)
  4. `CLAUSTRO` — *The Prodigy – Claustrophobic Sting* (`8` steps)
  5. `ARE U THR` — *Josh Wink – Are You There* (`10` steps)
  6. `FORGET IT` — *Cut & Paste – Forget It* (`32` steps)
  7. `THREE03` — *Public Energy – Three o Three* (`32` steps, Saw wave)
- **Momentary `DROP` Mode (`▼` Button):** Holds `+12 st` octave jump, forces accents & slides, mutes the 4/4 kick, inverts + flashes the OLED, and queues a clean **Downbeat Step 1** snap-back when released.
- **Flexible Clock Sync (`SYNC`):** `AUTO` (`TR1` external lock with `1.5 s` internal BPM fallback), `EXT TR1` (strict external clock slave), `INTERNAL` (ignores `TR1`), and `PAUSED` (transport stop + screensaver).

### 3. Kinetic Zero-Clutter Visualizers (`4` Hot-Swappable Themes)
Full `128×64` real-time rendering in `loop()` (`~60 FPS`) with a `2 px` bottom step/accent/playhead strip (`y = 62–63`), Material-3-inspired rounded Floating Toast HUD (`1.5 s` auto-dismiss), `13`-item Config Overlay with scrollbar, and `10 s` ambient idle slow-down:
1. **`MELTING RAVER`:** Bouncing 1-bit acid face with audio wing meters, sunglasses, accent starbursts, >60% mutate glitch rain, Drop shock expression, and **real-time horizontal scanline sine-wave melt** during 303 slides.
2. **`CYBER HIGHWAY`:** Scrolling 3D wireframe synthwave road + segmented retro sun, audio-reactive horizon mountains, slide drifting vanishing point, flying note pillars, beat camera shake, and accent lightning flash.
3. **`ORBITAL PULSE`:** Rotating fixed-point 3D wireframe octahedron whose vertices breathe with the live audio scope + accent gravity sparks inside a `16`-node orbital ring with slide chord arcs.
4. **`CLUB STAGE`:** Berlin industrial rave rig with sweeping crossing truss lasers, strobe accents, a live `32`-sample audio-scope fog ribbon across mid-stage, and `11` jumping crowd silhouettes throwing hands up on drops and accents.

---

## Faceplate Controls & Patchbay Mapping (µTemps)

### Controls
| Control | Short Action | Turn / Hold Action |
| :--- | :--- | :--- |
| **`▲` (Top-Left)** | Regenerate unlocked pattern steps | **Hold 1s:** Lock / Freeze pattern (`0%` mutate) |
| **`▼` (Top-Right)** | **Momentary `DROP` Mode** (`+12 st`, accent+slide, kick mute) | Release queues quantized **Step 1** snap-back |
| **Left Encoder** | **Click:** Toggle 4/4 Kick Mute *(or Preset/Toggle in Config)* | **Turn:** Mutate probability (`0–100%`) *(or adjust Value in Config)* |
| **Right Encoder** | **Click:** Open / Close **Config Overlay** | **Turn:** Note Density (`0–100%`) *(or scroll Item in Config)* |

### Config Menu (`Right Click`)
Scrollable modal (`R: Select`, `L: Adjust`, `L-Click: Reload Preset / Toggle`):
`THEME` (`RAVER` / `HIGHWAY` / `ORBITAL` / `CLUB`) · `PRESET` (`RANDOM GEN` + `7` classics) · `SCALE` · `ROOT` (`C`–`B`) · `STEPS` (`1–32`) · `SWING` (`50–70%`) · `GLIDE` (`5–250 ms`) · `BPM` (`60–200`) · `SYNC` (`AUTO` / `EXT TR1` / `INTERNAL` / `PAUSED`) · `WAVE` (`SAW` / `SQUARE`) · `CUTOFF` (`10–100%`) · `RESO` (`10–95%`) · `DRIVE` (`0–100%`)

### Eurorack I/O & Hardware Pinout (`TU_gpio.h`)
| Panel Jack / Peripheral | Teensy 3.2 Pin | Function in ACID-LOOP |
| :--- | :---: | :--- |
| **`OUT 4` (`DAC`)** | `A14` (`DAC0`) | **Standalone Master Audio Out** (TB-303 + 808 Kick + Metallic Hat, AC-centered on `0.0 V`) |
| **`OUT 1`** | `D5` | Acid Note Gate (`50%` duty, tied high across slides) |
| **`OUT 2`** | `D6` | Accent Trigger (`10 ms` pulse) |
| **`OUT 3`** | `D7` | `4/4` Kick Trigger (`10 ms` pulse on steps 1, 5, 9, 13; muted in Drop/Mute) |
| **`OUT 5`** | `D8` | `16th` Hi-Hat Trigger with `50–70%` Swing (`10 ms` pulse) |
| **`OUT 6`** | `D2` | End-of-Bar Reset Trigger (`10 ms` pulse on Step 1) |
| **`TR 1` / `TR 2`** | `D0` / `D1` | Master External Clock In (`TR1`) · Pattern Reset to Step 1 (`TR2`) |
| **`CV 1`–`CV 4`** | `A3, A6, A5, A4` | `CV1`: Mutate · `CV2`: Transpose · `CV3`: Density · `CV4`: Glide Time (`DMA ADC0`) |
| **`SPI OLED` (`SH1106`)** | `DC=9, RST=4, CS=10` | `30 MHz` SPI0 (`MOSI=11`, `SCK=14`) asynchronous DMA |
| **`▲` / `▼` Buttons** | `D3` / `D12` | Top faceplate buttons (active LOW pull-ups) |
| **`Enc L` / `Enc R`** | `22,21 (sw 23)` / `15,16 (sw 13)` | Dual quadrature encoders + switches |

---

## Architecture & Resource Budget (`Teensy 3.2`)

- **Intact Hardware Layer (`src/hal/`):** Original `mxmxmx/temps_utile-` DMA ADC, digital inputs, SPI0 `SH1106` DMA driver, and `DAC0` output routines left unmodified (retains existing `CAL1` EEPROM ADC/DAC calibration!).
- **EEPROM Persistence (`src/acid_loop/acid_storage.cpp`):** Wear-leveled `PageStorage` (`'ACI4'`) saving all config parameters + `32`-step user pattern with `2.5 s` deferred saves.
- **Memory Footprint (`teensy31`, `v2.0.0`):**
  - **RAM:** `15,348 / 65,536` bytes (**23.4%**, zero ISR heap allocation)
  - **Flash:** `46,072 / 262,144` bytes (**17.6%**, `.hex` `46,084` bytes)

```text
acid-loop/
├── platformio.ini                  # Teensy 3.2 @ 120 MHz + teensy-cli upload
├── README.md                       # Feature overview, OLED gallery, pinout & controls
├── CHANGELOG.md                    # Release history & memory benchmarks
├── FLASHING.md                     # Eurorack VUSB caution & CLI/GUI flashing steps
├── docs/
│   └── screenshots/                # Live hardware SH1106 OLED framebuffer PNG captures
└── src/
    ├── main.cpp                    # 33.333 kHz audio ISR / 16.666 kHz OLED scheduler & USB tools
    ├── hal/                        # Intact mxmxmx/temps_utile- HAL & SH1106 weegfx driver
    └── acid_loop/
        ├── acid_types.h            # Sync modes, visual themes, config & snapshot structs
        ├── acid_presets.h          # 7 ML-303 pattern charts (8/10/16/32 steps)
        ├── acid_synth.h/.cpp       # PolyBLEP 303 + diode filter + Peaks 808 Kick & HighHat
        ├── acid_engine.h/.cpp      # Sequencer, Turing mutate, Drop FSM & CV modulation
        ├── groove_outputs.h/.cpp   # Sample-accurate trigger pulses & hat swing delays
        ├── acid_storage.h/.cpp     # EEPROM wear-leveled config & pattern persistence
        ├── sarmiento_logo.h        # 96x21 PROGMEM brand wordmark bitmap
        └── ui_oled.h/.cpp          # 60 FPS OLED renderer, M3 HUD & 4 visual themes
```

---

## Build & Upload (`PlatformIO`)

```bash
# Clean build
pio run -t clean && pio run

# Upload to connected µTemps / Teensy 3.2 (keep Eurorack power ON if VUSB trace is cut)
pio run -t upload
```

See [FLASHING.md](FLASHING.md) for **Teensy Loader GUI** and **`teensy_loader_cli`** instructions.

---

## References & Credits

- **µTemps / Temps Utile Hardware & HAL:** [`mxmxmx/temps_utile-`](https://github.com/mxmxmx/temps_utile-)
- **Drum & Oscillator DSP Inspirations:** Mutable Instruments [`pichenettes/eurorack`](https://github.com/pichenettes/eurorack) (`peaks/drums/bass_drum`, `peaks/drums/high_hat`, `braids/analog_oscillator`) and `stmlib` (MIT License)
- **Classic Bassline Charts:** *ML-303 Famous TB-303 Pattern Charts*
- **Custom Firmware, Audio Groovebox, UI/UX & Branding:** **Sarmiento Audio Bazar** (`Funkelectric`)
