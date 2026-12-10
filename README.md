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

| M3 Config Overlay (`14` Params + Scrollbar) | Master FX Rack (`DLY · VRB · DCK · DJF`) |
| :---: | :---: |
| ![Config Menu](docs/screenshots/07_config_menu.png) | ![Master FX Rack](docs/screenshots/09_fx_rack.png) |

| Momentary Drop Mode (Invert + Melt + HPF) | |
| :---: | :---: |
| ![Drop Mode Invert](docs/screenshots/08_drop_mode.png) | |

---

## Key Features

### 1. Standalone Acid & 808 Audio Engine (`Out 4` @ `33.333 kHz`)
All synthesis runs in pure fixed-point DSP inside a deterministic **`30 µs` (`33.333 kHz`) audio timer ISR**, while SPI OLED DMA transfers stay safely interleaved every 4th tick (`120 µs` / `8.333 kHz` page rate with DMA completion guards) and `ADC0` DMA runs every 2nd tick (`60 µs` / `16.666 kHz`) so display flushing never aliases, cuts off mid-page, or starves audio:
- **Mutable Braids-Inspired 303 Voice (`src/acid_loop/acid_synth.cpp`):**
  - `32-bit` phase accumulator with **PolyBLEP** (`ThisBlepSample` / `NextBlepSample`) anti-aliased **Sawtooth** and **Square** waveforms plus a `-12 st` **Sub-Oscillator** for low-end club weight.
  - Pre/post asymmetric **diode clipping overdrive** (`DRIVE 0–100%`).
  - **4-Stage Nonlinear Diode-Ladder Filter** (`CUTOFF 10–100%`, `RESO 10–95%`) with feedback high-pass coupling to preserve bass energy at extreme liquid resonance, plus fast 303 accent snap (`flt_env_`).
  - Authentic step-to-step **slide detection** (`prev_step_slid_`) with exponential pitch glide (`GLIDE 5–250 ms`).
- **Mutable Peaks 808 `BassDrum`:**
  - Dual `DrumExcitation` triggers (`pulse_up_`, delayed `pulse_down_`) + pitch-sweep `attack_fm_` feeding a `PeaksSvf` bridged-T bandpass resonator with nonlinear `punch` and output warmth low-pass filter (`~49 Hz` tuned fundamental).
- **Mutable Peaks 808 Metallic `HighHat`:**
  - `6` inharmonic square oscillators (`phase_[0..5]` scaled cleanly for `33.333 kHz`) routed through a **2× oversampled bandpass `PeaksSvf`**, half-wave diode rectifier, snappy VCA envelope, and **2× oversampled highpass `PeaksSvf`** coloration.
- **Dedicated Master FX Rack (`src/acid_loop/master_fx.h/.cpp`):**
  - Interleaved on odd `30 µs` ticks (`16.666 kHz` FX tank) for balanced CPU headroom alongside `120 µs` SPI OLED DMA (`26 KB` total delay/verb RAM, zero ISR allocations):
  - **`DLY` — Tempo-Synced Dub Tape Delay:** `8,192`-sample interpolated ring (`16 KB`), `3/16` dotted / `1/8` / `1/4` clock-synced taps, BBD low-pass warmth, and soft-clipped feedback.
  - **`VRB` — Mutable-Inspired Dattorro Diffusion Reverb:** Compact `5,120`-sample Griesinger topology (`~10 KB`, `4` input allpasses + twin LFO-modulated `2AP+Delay` feedback loops with high-frequency damping; `WAREHSE` or `CHAMBER`).
  - **`DCK` — Kick Sidechain Ducker:** Ducks bass & FX tails cleanly on each kick hit (`1.5 ms` attack / `123 ms` pump release) so the 808 kick cuts through.
  - **`DJF` — Master DJ Wash Filter & Bogaudio-Style Bus Limiter:** Bipolar analog SVF sweep (`LPF ← 50 FLAT → HPF`, auto-sweeping upward during `▼ DROP` mode) followed by a soft-knee peak limiter + Zavalishin/Bogaudio tape saturator with live OLED gain-reduction metering.
  - **`FX CHAIN` — 4 Curated Signal Routings (`CONFIG` Row `1`):** Switch between `MASTER` (`DLY→VRB→DCK→DJF`), `PRE-FLT` (`DJF→DLY→VRB→DCK` filter sweeps into FX tails), `VRB>DLY` (`VRB→DLY→DCK→DJF` reverb into echo), and `PUMP>FX` (`DCK→DLY→VRB→DJF` sidechain dry bass only); `MASTER FX` dynamically reorders its 4 pedal cards to match.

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
| **`▼` (Top-Right)** | **Momentary `DROP` Mode** (`+12 st`, accent+slide, kick mute) | Release queues quantized **Step 1** snap-back · **Hold + Turn encoders:** sweep `CUTOFF` / `RESO` live |
| **Left Encoder** | **Click:** Kick Mute *(Live)* · Action *(Config)* · Cycle Sub-Mode / Kill Filter *(FX Rack)* | **Turn:** Mutate (`0–100%`) *(SEQ Live)* / `CUTOFF` (`10–100%`) *(FLT Live / DROP-held)* / Value *(Config/FX)* · **Hold 450 ms:** **Open / Exit Master FX Rack** |
| **Right Encoder** | **Click:** Open / Close **Config Overlay** *(or Exit FX Rack)* | **Turn:** Note Density (`0–100%`) *(SEQ Live)* / `RESO` (`10–95%`) *(FLT Live / DROP-held)* · Scroll Item / FX Pedal *(Config/FX)* · **Hold 450 ms (Visu):** Toggle `SEQ ↔ FLT` live page (`FLT` badge top-left) |

### Master FX Rack (`Hold Left Click 450 ms` or `Config -> FX RACK`)
Graphical `4`-pedal studio view (`Right Turn`: select `DLY` / `VRB` / `DCK` / `DJF` · `Left Turn`: sweep level · `Short Left Click`: cycle `3/16 ↔ 1/8 ↔ 1/4` Delay sync, toggle `WRHSE ↔ CHMBR` Reverb, cycle Duck `0/45/85%`, or **Snap DJ Filter back to `FLAT`** · live `LIMIT` GR meter on right).

### Config Menu (`Right Click`)
Scrollable modal (`R: Select`, `L: Adjust`, `L-Click: Open FX / Reload Preset / Toggle`):
`FX RACK` (`[OPEN]`) · `THEME` (`RAVER` / `HIGHWAY` / `ORBITAL` / `CLUB`) · `PRESET` (`RANDOM GEN` + `7` classics) · `SCALE` · `ROOT` (`C`–`B`) · `STEPS` (`1–32`) · `SWING` (`50–70%`) · `GLIDE` (`5–250 ms`) · `BPM` (`60–200`) · `SYNC` (`AUTO` / `EXT TR1` / `INTERNAL` / `PAUSED`) · `WAVE` (`SAW` / `SQUARE`) · `CUTOFF` (`10–100%`) · `RESO` (`10–95%`) · `DRIVE` (`0–100%`)

### Visu Live Pages (no menu dive for filter sweeps)
- **`SEQ` (default):** `Left Turn` = `MUTATE`, `Right Turn` = `DENSITY` + toast bars. `Left Click` still toggles `4/4 KICK`.
- **`FLT` (Hold Right 450 ms):** `Left Turn` = `CUTOFF 10–100%`, `Right Turn` = `RESO 10–95%` + toast bars. Inverted `FLT` badge stays top-left so you always know the page. Hold Right again to go back to `SEQ`.
- **Momentary `DROP + Turn`:** holding `▼` while turning encoders always sweeps `CUTOFF` / `RESO` even in `SEQ` mode — classic hands-on acid: hold drop for `+12st` scream + sweep filter, release for quantized Step-1 snap-back.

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

- **Hardware Layer (`src/hal/`):** `mxmxmx/temps_utile-` DMA ADC, digital inputs, SPI0 `SH1106` DMA driver (hardened with `page_dma.complete()` flush guards), and `DAC0` output routines (retains existing `CAL1` EEPROM ADC/DAC calibration!).
- **EEPROM Persistence (`src/acid_loop/acid_storage.cpp`):** Wear-leveled `PageStorage` (`'ACI6'`) saving all config + Master FX parameters + `fx_routing` + `32`-step user pattern with `2.5 s` deferred saves.
- **Memory Footprint (`teensy31`, `v2.3.0`):**
  - **RAM:** `44,788 / 65,536` bytes (**68.3%**, leaving `20,748` bytes free for stack; zero ISR heap allocation)
  - **Flash:** `79,576 / 262,144` bytes (**30.4%**)

```text
acid-loop/
├── platformio.ini                  # Teensy 3.2 @ 120 MHz + teensy-cli upload
├── README.md                       # Feature overview, OLED gallery, pinout & controls
├── CHANGELOG.md                    # Release history & memory benchmarks
├── FLASHING.md                     # Eurorack VUSB caution & CLI/GUI flashing steps
├── version.txt                     # Monotonic release version counter
├── .github/workflows/release.yml   # Automated release packager & GitHub Release CI
├── flash/
│   ├── flash.sh                    # macOS / Linux auto-reboot teensy_loader_cli flasher
│   └── flash.bat / flash.ps1       # Windows 10/11 one-click Teensy 3.2 flasher
├── scripts/
│   └── package_release.py          # Cross-platform .zip / .tar.gz / .hex packager
├── docs/
│   └── screenshots/                # Live hardware SH1106 OLED framebuffer PNG captures
└── src/
    ├── main.cpp                    # 33.333 kHz audio ISR / 8.333 kHz OLED DMA scheduler & USB tools
    ├── hal/                        # mxmxmx/temps_utile- HAL & SH1106 weegfx driver (DMA guarded)
    └── acid_loop/
        ├── acid_types.h            # Sync modes, FX structs, visual themes & snapshot structs
        ├── acid_presets.h          # 7 ML-303 pattern charts (8/10/16/32 steps)
        ├── acid_synth.h/.cpp       # PolyBLEP 303 + diode filter + Peaks 808 Kick & HighHat
        ├── master_fx.h/.cpp        # Tempo-synced Delay, Dattorro Verb, Duck, DJ Filter & Limiter
        ├── acid_engine.h/.cpp      # Sequencer, Turing mutate, Drop FSM & CV modulation
        ├── groove_outputs.h/.cpp   # Sample-accurate trigger pulses & hat swing delays
        ├── acid_storage.h/.cpp     # EEPROM wear-leveled config & pattern persistence
        ├── sarmiento_logo.h        # 96x21 PROGMEM brand wordmark bitmap
        └── ui_oled.h/.cpp          # 60 FPS OLED renderer, M3 HUD, Master FX Rack & 4 themes
```

---

## Easy Flash (Pre-Built Release — Windows, macOS & Linux)

Download the latest bundle from **[Releases](https://github.com/Funkelectric/acid-loop/releases)** (`acid-loop-vX.Y.Z-win-mac-linux.zip` / `.tar.gz`):

> [!CAUTION]
> **Always verify your Teensy 3.2 `VUSB` pad status before plugging in USB:**
> On most µTemps builds, `VUSB` is cut so USB 5V cannot back-power your Eurorack `±12V` rails — keep **Eurorack case power ON** while flashing over USB, and never bridge `VUSB` on a powered rack bus.

- **macOS / Linux:** Extract and run `./flash.sh` (auto-detects USB serial port for 134-baud soft reboot and flashes via `teensy_loader_cli`).
- **Windows 10/11:** Extract and double-click `flash.bat` (auto-triggers Teensy bootloader over COM or opens Teensy Loader GUI).
- **GUI Teensy Loader (Win / Mac / Linux):** Open `firmware.hex` in PJRC **Teensy Loader**, click **Auto**, and press the physical **PROGRAM** button on Teensy 3.2.

---

## Build & Upload (`PlatformIO`)

```bash
# Clean build
pio run -t clean && pio run

# Upload to connected µTemps / Teensy 3.2 (keep Eurorack power ON if VUSB trace is cut)
pio run -t upload

# Build cross-platform release bundle in dist/
python3 scripts/package_release.py
```

See [FLASHING.md](FLASHING.md) for **Teensy Loader GUI** and **`teensy_loader_cli`** instructions.

---

## References & Credits

- **µTemps / Temps Utile Hardware & HAL:** [`mxmxmx/temps_utile-`](https://github.com/mxmxmx/temps_utile-)
- **Drum, Oscillator & Reverb DSP Inspirations:** Mutable Instruments [`pichenettes/eurorack`](https://github.com/pichenettes/eurorack) (`peaks/drums/bass_drum`, `peaks/drums/high_hat`, `braids/analog_oscillator`, `rings/dsp/fx/reverb`) & `stmlib`, plus [`bogaudio/BogaudioModules`](https://github.com/bogaudio/BogaudioModules) (`Lmtr` / `Saturator`) (MIT License)
- **Classic Bassline Charts:** *ML-303 Famous TB-303 Pattern Charts*
- **Custom Firmware, Audio Groovebox, UI/UX & Branding:** **Sarmiento Audio Bazar** (`Funkelectric`)
