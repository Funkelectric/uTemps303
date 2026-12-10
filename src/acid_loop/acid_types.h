#pragma once

#include <stdint.h>

namespace acid_loop {

// 33.333 kHz audio ISR rate (30 us period); OLED SPI runs at half-rate (16.666 kHz)
static constexpr uint32_t kAudioIsrFreq = 33333UL;
static constexpr uint32_t kAudioTimerUs = 30UL;

enum VisualTheme : uint8_t {
  THEME_MELTING_RAVER = 0,
  THEME_CYBER_HIGHWAY = 1,
  THEME_ORBITAL_PULSE = 2,
  THEME_CLUB_STAGE = 3,
  THEME_COUNT = 4
};

enum AcidScale : uint8_t {
  SCALE_PHRYGIAN = 0,
  SCALE_MINOR_PENT = 1,
  SCALE_DORIAN = 2,
  SCALE_WHOLE_HALF_DIM = 3,
  SCALE_CHROMATIC = 4,
  SCALE_COUNT = 5
};

enum DropState : uint8_t {
  DROP_IDLE = 0,
  DROP_ACTIVE = 1,
  DROP_PENDING_SNAP = 2
};

enum ClockSyncMode : uint8_t {
  SYNC_AUTO = 0,   // External TR1 with 1.5s internal BPM fallback
  SYNC_EXT = 1,    // Strict TR1 slave (waits when external clock stops)
  SYNC_INT = 2,    // Internal BPM only (ignores TR1)
  SYNC_PAUSED = 3, // Transport stopped (ambient screensaver-ready)
  SYNC_COUNT = 4
};

enum SynthWaveform : uint8_t {
  WAVE_SAW = 0,
  WAVE_SQUARE = 1
};

struct AcidStep {
  uint8_t note_index;    // Scale degree (0..14)
  uint8_t priority;      // 0..99 threshold for real-time density gating
  int8_t octave_offset;  // -1, 0, +1
  uint8_t flags;         // bit 0: active/gate, bit 1: accent, bit 2: slide, bit 3: locked

  static constexpr uint8_t kFlagGate   = 0x01;
  static constexpr uint8_t kFlagAccent = 0x02;
  static constexpr uint8_t kFlagSlide  = 0x04;
  static constexpr uint8_t kFlagLocked = 0x08;

  bool gate() const { return (flags & kFlagGate) != 0; }
  bool accent() const { return (flags & kFlagAccent) != 0; }
  bool slide() const { return (flags & kFlagSlide) != 0; }
  bool locked() const { return (flags & kFlagLocked) != 0; }

  void setGate(bool v)   { if (v) flags |= kFlagGate;   else flags &= ~kFlagGate; }
  void setAccent(bool v) { if (v) flags |= kFlagAccent; else flags &= ~kFlagAccent; }
  void setSlide(bool v)  { if (v) flags |= kFlagSlide;  else flags &= ~kFlagSlide; }
  void setLocked(bool v) { if (v) flags |= kFlagLocked; else flags &= ~kFlagLocked; }
};

enum DelayDivision : uint8_t {
  DLY_3_16 = 0, // Dotted 8th (3 steps)
  DLY_1_8  = 1, // Straight 8th (2 steps)
  DLY_1_4  = 2, // Quarter note (4 steps)
  DLY_COUNT = 3
};

enum ReverbMode : uint8_t {
  VERB_CHAMBER = 0, // Tight punchy room
  VERB_WAREHSE = 1, // Long dark Berlin warehouse tail
  VERB_COUNT = 2
};

enum FxBlock : uint8_t {
  FX_BLK_DLY = 0,
  FX_BLK_VRB = 1,
  FX_BLK_DCK = 2,
  FX_BLK_DJF = 3
};

enum FxRouting : uint8_t {
  FX_ROUTE_MASTER   = 0, // DLY -> VRB -> DCK -> DJF (Master bus wash)
  FX_ROUTE_PRE_DJF  = 1, // DJF -> DLY -> VRB -> DCK (Filter sweeps into Delay/Verb tails)
  FX_ROUTE_VRB_DLY  = 2, // VRB -> DLY -> DCK -> DJF (Reverb cloud into Dub Delay)
  FX_ROUTE_DRY_PUMP = 3, // DCK -> DLY -> VRB -> DJF (Sidechain pumps dry bass, smooth FX tails)
  FX_ROUTE_COUNT    = 4
};

struct AcidConfig {
  uint8_t theme;
  uint8_t preset;         // 0 = Random Gen, 1..7 = ML-303 Presets
  uint8_t scale;
  uint8_t root_note;      // 0..11 (C..B)
  uint8_t step_length;    // 1..32
  uint8_t swing_pct;      // 50..70
  uint8_t glide_ms;       // 5..250
  uint8_t internal_bpm;   // 60..200
  uint8_t mutate_prob;    // 0..100
  uint8_t density_pct;    // 0..100
  uint8_t kick_muted;     // 0 or 1
  uint8_t pattern_frozen; // 0 or 1
  uint8_t sync_mode;      // ClockSyncMode (AUTO / EXT / INT / PAUSE)
  uint8_t synth_wave;     // 0 = SAW, 1 = SQUARE
  uint8_t synth_cutoff;   // 10..100%
  uint8_t synth_reso;     // 10..95%
  uint8_t synth_drive;    // 0..100% (303 distortion + sub weight)
  // Master FX Rack params
  uint8_t fx_delay;       // 0..100% (Tape Delay wet/feedback)
  uint8_t fx_delay_div;   // DelayDivision (3/16, 1/8, 1/4)
  uint8_t fx_reverb;      // 0..100% (Mutable Dattorro Reverb mix)
  uint8_t fx_reverb_mode; // ReverbMode (CHAMBER, WAREHSE)
  uint8_t fx_duck;        // 0..100% (Kick Sidechain pump depth)
  uint8_t fx_dj_filter;   // 0..100 (0..47 LPF, 48..52 FLAT, 53..100 HPF)
  uint8_t fx_routing;     // FxRouting curated signal chain
};

struct AcidUiSnapshot {
  uint8_t current_step;
  uint8_t step_length;
  uint8_t effective_mutate;
  uint8_t effective_density;
  uint8_t effective_glide_ms;
  int8_t  effective_transpose;
  uint8_t drop_active;      // true during DROP_ACTIVE or DROP_PENDING_SNAP
  uint8_t drop_held;        // true only while button held
  uint8_t kick_muted;
  uint8_t pattern_frozen;
  uint8_t ext_clock_locked;
  uint8_t sync_mode;
  uint8_t current_slide;
  uint8_t current_accent;
  uint8_t current_gate;
  uint8_t flt_env_8;        // 0..255 filter sweep level for OLED reactivity
  uint8_t kick_env_8;       // 0..255 kick thump level for OLED reactivity
  uint8_t duck_env_8;       // 0..255 sidechain ducking gain reduction
  uint8_t limiter_gr_8;     // 0..255 master limiter activity for FX rack HUD
  uint16_t step_period_ms;
  uint32_t step_counter;
  uint32_t kick_counter;
  uint32_t accent_counter;
  uint32_t mutate_counter;
  uint32_t idle_clock_ms;
  uint32_t step_active_mask;
  uint32_t step_slide_mask;
  uint32_t step_accent_mask;
  uint8_t step_notes[32];
  int8_t  scope_samples[32]; // Downsampled audio waveform ring (-64..+63)
};

} // namespace acid_loop
