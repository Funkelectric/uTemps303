#include <Arduino.h>
#include <string.h>
#include "acid_engine.h"
#include "acid_presets.h"
#include "TU_ADC.h"
#include "TU_config.h"
#include "TU_digital_inputs.h"

namespace acid_loop {

namespace {

struct ScaleDef {
  const char *name;
  uint8_t length;
  uint8_t notes[12];
};

const ScaleDef kScales[SCALE_COUNT] = {
  { "PHRYGIAN",  7, { 0, 1, 3, 5, 7, 8, 10, 0, 0, 0, 0, 0 } },
  { "MIN PENT",  5, { 0, 3, 5, 7, 10, 0, 0, 0, 0, 0, 0, 0 } },
  { "DORIAN",    7, { 0, 2, 3, 5, 7, 9, 10, 0, 0, 0, 0, 0 } },
  { "W-H DIM",   8, { 0, 2, 3, 5, 6, 8, 9, 11, 0, 0, 0, 0 } },
  { "CHROMAT",  12, { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11 } }
};

const char *const kRootNames[12] = {
  "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"
};

const char *const kThemeNames[THEME_COUNT] = {
  "MELTING RAVER",
  "CYBER HIGHWAY",
  "ORBITAL PULSE",
  "CLUB STAGE"
};

const char *const kSyncNames[SYNC_COUNT] = {
  "AUTO",
  "EXT TR1",
  "INTERNAL",
  "PAUSED"
};

// Musical 16-step rhythmic priority base (lower = activates earlier as density rises)
const uint8_t kBaseStepPriority[16] = {
  2,  68, 34, 82,
  14, 72, 42, 88,
  8,  64, 28, 78,
  18, 74, 48, 92
};

inline int32_t clampInt(int32_t v, int32_t lo, int32_t hi) {
  if (v < lo) return lo;
  if (v > hi) return hi;
  return v;
}

} // namespace

const char *AcidEngine::scaleName(uint8_t scale) {
  if (scale >= SCALE_COUNT) scale = 0;
  return kScales[scale].name;
}

const char *AcidEngine::rootName(uint8_t root) {
  if (root >= 12) root = 0;
  return kRootNames[root];
}

const char *AcidEngine::themeName(uint8_t theme) {
  if (theme >= THEME_COUNT) theme = 0;
  return kThemeNames[theme];
}

const char *AcidEngine::presetName(uint8_t preset_id) {
  if (preset_id == PRESET_RANDOM_GEN || preset_id >= PRESET_COUNT) {
    return "RANDOM GEN";
  }
  return kAcidPresets[preset_id - 1U].short_name;
}

const char *AcidEngine::syncModeName(uint8_t sync_mode) {
  if (sync_mode >= SYNC_COUNT) sync_mode = SYNC_AUTO;
  return kSyncNames[sync_mode];
}

uint32_t AcidEngine::nextRandIsr() {
  uint32_t x = rng_state_;
  x ^= x << 13;
  x ^= x >> 17;
  x ^= x << 5;
  rng_state_ = x;
  return x;
}

void AcidEngine::init(const TU::OUTPUTS::CalibrationData *cal, const AcidConfig &initial_cfg) {
  config_ = initial_cfg;
  if (config_.theme >= THEME_COUNT) config_.theme = THEME_MELTING_RAVER;
  if (config_.preset >= PRESET_COUNT) config_.preset = PRESET_RANDOM_GEN;
  if (config_.scale >= SCALE_COUNT) config_.scale = SCALE_PHRYGIAN;
  if (config_.root_note >= 12) config_.root_note = 0;
  if (config_.step_length < 1 || config_.step_length > 32) config_.step_length = 16;
  if (config_.swing_pct < 50 || config_.swing_pct > 70) config_.swing_pct = 58;
  if (config_.glide_ms < 5 || config_.glide_ms > 250) config_.glide_ms = 65;
  if (config_.internal_bpm < 60 || config_.internal_bpm > 200) config_.internal_bpm = 132;
  if (config_.mutate_prob > 100) config_.mutate_prob = 25;
  if (config_.density_pct > 100) config_.density_pct = 65;
  if (config_.sync_mode >= SYNC_COUNT) config_.sync_mode = SYNC_AUTO;
  if (config_.synth_wave > WAVE_SQUARE) config_.synth_wave = WAVE_SAW;
  if (config_.synth_cutoff < 10 || config_.synth_cutoff > 100) config_.synth_cutoff = 48;
  if (config_.synth_reso < 10 || config_.synth_reso > 95) config_.synth_reso = 76;
  if (config_.synth_drive > 100) config_.synth_drive = 35;
  if (config_.fx_delay > 100) config_.fx_delay = 28;
  if (config_.fx_delay_div >= DLY_COUNT) config_.fx_delay_div = DLY_3_16;
  if (config_.fx_reverb > 100) config_.fx_reverb = 22;
  if (config_.fx_reverb_mode >= VERB_COUNT) config_.fx_reverb_mode = VERB_WAREHSE;
  if (config_.fx_duck > 100) config_.fx_duck = 45;
  if (config_.fx_dj_filter > 100) config_.fx_dj_filter = 50;
  if (config_.fx_routing >= FX_ROUTE_COUNT) config_.fx_routing = FX_ROUTE_MASTER;

  // Seed PRNG from analog noise + micros
  rng_state_ = 0xA3C1D303UL ^ micros() ^ (TU::ADC::raw_value(ADC_CHANNEL_1) << 8) ^
               TU::ADC::raw_value(ADC_CHANNEL_2);
  if (rng_state_ == 0U) rng_state_ = 0x13572468UL;

  synth_.init(cal);
  synth_.setSynthParams(config_.synth_wave, config_.synth_cutoff, config_.synth_reso, config_.synth_drive);
  synth_.setFxParams(config_.fx_delay, config_.fx_delay_div, config_.fx_reverb,
                     config_.fx_reverb_mode, config_.fx_duck, config_.fx_dj_filter,
                     config_.fx_routing);
  outputs_.init();
  prev_gate_active_ = false;
  cv_scan_div_ = 0;

  current_step_ = 0;
  pending_reset_ = false;
  ext_clock_active_ = false;
  ext_timeout_ticks_ = kExtClockTimeoutTicks;
  ticks_since_last_ext_ = 0;
  step_period_ticks_ = computeInternalStepTicks();
  internal_tick_accum_ = 0;
  idle_ticks_ = 0;

  drop_state_ = DROP_IDLE;
  drop_held_ = false;

  effective_mutate_ = config_.pattern_frozen ? 0 : config_.mutate_prob;
  effective_density_ = config_.density_pct;
  effective_glide_ms_ = config_.glide_ms;
  effective_transpose_ = 0;

  for (uint8_t i = 0; i < 32; ++i) {
    pattern_[i].flags = 0;
  }
  if (config_.preset > PRESET_RANDOM_GEN && config_.preset < PRESET_COUNT) {
    loadPreset(config_.preset);
  } else {
    regenerateUnlocked();
  }
}

uint32_t AcidEngine::computeInternalStepTicks() const {
  const uint32_t bpm = (config_.internal_bpm < 60) ? 60U : config_.internal_bpm;
  // 16th note ticks = (15 * kAudioIsrFreq) / bpm
  return (15UL * kAudioIsrFreq) / bpm;
}

void AcidEngine::regenerateUnlocked() {
  __disable_irq();
  for (uint8_t i = 0; i < 32; ++i) {
    AcidStep &s = pattern_[i];
    if (s.locked()) continue;

    const uint32_t r = nextRandIsr();
    // Bias pitch toward root/303 intervals
    const uint32_t p_pick = r & 0xFFU;
    if (p_pick < 80U) {
      s.note_index = 0;
    } else if (p_pick < 130U) {
      s.note_index = 1;
    } else if (p_pick < 180U) {
      s.note_index = 4;
    } else {
      s.note_index = static_cast<uint8_t>((r >> 8) % 12U);
    }

    const uint32_t oct_r = (r >> 16) & 0x0FU;
    if (oct_r < 3U)       s.octave_offset = 1;
    else if (oct_r == 3U) s.octave_offset = -1;
    else                  s.octave_offset = 0;

    int32_t jitter = static_cast<int32_t>(((r >> 20) & 0x1FU)) - 15;
    int32_t prio = static_cast<int32_t>(kBaseStepPriority[i & 0x0FU]) + jitter;
    s.priority = static_cast<uint8_t>(clampInt(prio, 0, 99));

    s.setGate(s.priority < effective_density_);
    s.setAccent(((r >> 25) & 0x07U) < 2U); // ~25% accent
    s.setSlide(((r >> 28) & 0x07U) < 2U);  // ~25% slide
  }
  __enable_irq();
}

void AcidEngine::loadPreset(uint8_t preset_id) {
  if (preset_id == PRESET_RANDOM_GEN || preset_id >= PRESET_COUNT) {
    __disable_irq();
    config_.preset = PRESET_RANDOM_GEN;
    if (config_.step_length > 16U) {
      config_.step_length = 16U;
    }
    __enable_irq();
    regenerateUnlocked();
    return;
  }

  const AcidPresetDef &def = kAcidPresets[preset_id - 1U];
  __disable_irq();
  config_.preset = preset_id;
  config_.scale = SCALE_CHROMATIC;
  config_.root_note = 0;
  config_.step_length = def.length;
  if (preset_id == PRESET_EVERYBODY_303) {
    config_.synth_wave = WAVE_SQUARE;
  } else if (preset_id == PRESET_THREE_O_THREE) {
    config_.synth_wave = WAVE_SAW;
  }
  synth_.setSynthParams(config_.synth_wave, config_.synth_cutoff, config_.synth_reso, config_.synth_drive);
  pending_reset_ = true;

  for (uint8_t i = 0; i < 32; ++i) {
    const uint8_t src_idx = (def.length > 0U) ? static_cast<uint8_t>(i % def.length) : i;
    const PresetStepDef &ps = def.steps[src_idx];
    AcidStep &s = pattern_[i];
    s.note_index = ps.note;
    s.octave_offset = ps.octave;
    s.flags = 0;
    s.setGate(ps.gate != 0U);
    s.setAccent(ps.accent != 0U);
    s.setSlide(ps.slide != 0U);

    if (ps.gate == 0U) {
      s.priority = 98; // Keep rests silent unless density is pushed to 99-100%
    } else {
      // Lower priority for downbeats/accents so turning Density down thins musically
      const uint8_t base = static_cast<uint8_t>(kBaseStepPriority[i & 0x0FU] >> 1);
      s.priority = ps.accent ? static_cast<uint8_t>(base >> 1) : base;
    }
  }
  __enable_irq();
}

void AcidEngine::toggleFreeze() {
  __disable_irq();
  config_.pattern_frozen = config_.pattern_frozen ? 0 : 1;
  __enable_irq();
}

void AcidEngine::setDropHeld(bool held) {
  __disable_irq();
  drop_held_ = held;
  if (held) {
    drop_state_ = DROP_ACTIVE;
  } else if (drop_state_ == DROP_ACTIVE) {
    if (current_step_ == 0U) {
      drop_state_ = DROP_IDLE;
    } else {
      drop_state_ = DROP_PENDING_SNAP;
    }
  }
  __enable_irq();
}

void AcidEngine::adjustMutate(int16_t delta) {
  __disable_irq();
  const int32_t v = clampInt(static_cast<int32_t>(config_.mutate_prob) + delta, 0, 100);
  config_.mutate_prob = static_cast<uint8_t>(v);
  __enable_irq();
}

void AcidEngine::adjustDensity(int16_t delta) {
  __disable_irq();
  const int32_t v = clampInt(static_cast<int32_t>(config_.density_pct) + delta, 0, 100);
  config_.density_pct = static_cast<uint8_t>(v);
  __enable_irq();
}

void AcidEngine::adjustCutoff(int16_t delta) {
  __disable_irq();
  const int32_t v = clampInt(static_cast<int32_t>(config_.synth_cutoff) + static_cast<int32_t>(delta) * 2, 10, 100);
  config_.synth_cutoff = static_cast<uint8_t>(v);
  synth_.setSynthParams(config_.synth_wave, config_.synth_cutoff, config_.synth_reso, config_.synth_drive);
  __enable_irq();
}

void AcidEngine::adjustReso(int16_t delta) {
  __disable_irq();
  const int32_t v = clampInt(static_cast<int32_t>(config_.synth_reso) + static_cast<int32_t>(delta) * 2, 10, 95);
  config_.synth_reso = static_cast<uint8_t>(v);
  synth_.setSynthParams(config_.synth_wave, config_.synth_cutoff, config_.synth_reso, config_.synth_drive);
  __enable_irq();
}

void AcidEngine::toggleKickMute() {
  __disable_irq();
  config_.kick_muted = config_.kick_muted ? 0 : 1;
  __enable_irq();
}

void AcidEngine::setConfig(const AcidConfig &cfg) {
  __disable_irq();
  config_ = cfg;
  if (config_.theme >= THEME_COUNT) config_.theme = THEME_MELTING_RAVER;
  if (config_.preset >= PRESET_COUNT) config_.preset = PRESET_RANDOM_GEN;
  if (config_.scale >= SCALE_COUNT) config_.scale = SCALE_PHRYGIAN;
  if (config_.root_note >= 12) config_.root_note = 0;
  if (config_.step_length < 1 || config_.step_length > 32) config_.step_length = 16;
  if (config_.swing_pct < 50 || config_.swing_pct > 70) config_.swing_pct = 58;
  if (config_.glide_ms < 5 || config_.glide_ms > 250) config_.glide_ms = 65;
  if (config_.internal_bpm < 60 || config_.internal_bpm > 200) config_.internal_bpm = 132;
  if (config_.mutate_prob > 100) config_.mutate_prob = 25;
  if (config_.density_pct > 100) config_.density_pct = 65;
  if (config_.sync_mode >= SYNC_COUNT) config_.sync_mode = SYNC_AUTO;
  if (config_.synth_wave > WAVE_SQUARE) config_.synth_wave = WAVE_SAW;
  if (config_.synth_cutoff < 10 || config_.synth_cutoff > 100) config_.synth_cutoff = 48;
  if (config_.synth_reso < 10 || config_.synth_reso > 95) config_.synth_reso = 76;
  if (config_.synth_drive > 100) config_.synth_drive = 35;
  if (config_.fx_delay > 100) config_.fx_delay = 28;
  if (config_.fx_delay_div >= DLY_COUNT) config_.fx_delay_div = DLY_3_16;
  if (config_.fx_reverb > 100) config_.fx_reverb = 22;
  if (config_.fx_reverb_mode >= VERB_COUNT) config_.fx_reverb_mode = VERB_WAREHSE;
  if (config_.fx_duck > 100) config_.fx_duck = 45;
  if (config_.fx_dj_filter > 100) config_.fx_dj_filter = 50;
  if (config_.fx_routing >= FX_ROUTE_COUNT) config_.fx_routing = FX_ROUTE_MASTER;
  synth_.setSynthParams(config_.synth_wave, config_.synth_cutoff, config_.synth_reso, config_.synth_drive);
  synth_.setFxParams(config_.fx_delay, config_.fx_delay_div, config_.fx_reverb,
                     config_.fx_reverb_mode, config_.fx_duck, config_.fx_dj_filter,
                     config_.fx_routing);
  synth_.setStepPeriodTicks(step_period_ticks_);
  if (config_.sync_mode == SYNC_PAUSED) {
    synth_.releaseBass();
    outputs_.resetAll();
  }
  __enable_irq();
}

AcidConfig AcidEngine::getConfig() const {
  AcidConfig copy;
  __disable_irq();
  copy = config_;
  __enable_irq();
  return copy;
}

void AcidEngine::getPattern(AcidStep out_pattern[32]) const {
  __disable_irq();
  memcpy(out_pattern, pattern_, sizeof(pattern_));
  __enable_irq();
}

void AcidEngine::setPattern(const AcidStep in_pattern[32]) {
  __disable_irq();
  memcpy(pattern_, in_pattern, sizeof(pattern_));
  __enable_irq();
}

void FASTRUN AcidEngine::readCvIsr() {
  // Temps Utile ADC::value() is centered at 0V (~0 counts), ~341 counts/V.
  // If smoothed_raw_value < 80 (first ticks before DMA fills or +/-12V rails off), treat CV as 0V.
  auto readSafeCv = [](ADC_CHANNEL ch) -> int32_t {
    if (TU::ADC::smoothed_raw_value(ch) < 80U) return 0;
    const int32_t v = TU::ADC::value(ch);
    if (v > -24 && v < 24) return 0;
    return v;
  };

  const int32_t cv1 = readSafeCv(ADC_CHANNEL_1); // Mutate
  const int32_t cv2 = readSafeCv(ADC_CHANNEL_2); // Transpose (1V/Oct)
  const int32_t cv3 = readSafeCv(ADC_CHANNEL_3); // Density
  const int32_t cv4 = readSafeCv(ADC_CHANNEL_4); // Glide

  // CV1 -> Mutate delta (~1700 counts = +100%)
  if (config_.pattern_frozen) {
    effective_mutate_ = 0;
  } else {
    const int32_t mut_delta = (cv1 * 15) >> 8;
    effective_mutate_ = static_cast<uint8_t>(
        clampInt(static_cast<int32_t>(config_.mutate_prob) + mut_delta, 0, 100));
  }

  // CV2 -> Transpose (~341 counts/V * 9 / 256 = 12 semitones/V)
  const int32_t tr = (cv2 * 9) >> 8;
  effective_transpose_ = static_cast<int8_t>(clampInt(tr, -24, 24));

  // CV3 -> Density delta
  const int32_t den_delta = (cv3 * 15) >> 8;
  effective_density_ = static_cast<uint8_t>(
      clampInt(static_cast<int32_t>(config_.density_pct) + den_delta, 0, 100));

  // CV4 -> Glide delta (ms)
  const int32_t gld_delta = (cv4 * 30) >> 8;
  effective_glide_ms_ = static_cast<uint8_t>(
      clampInt(static_cast<int32_t>(config_.glide_ms) + gld_delta, 5, 250));
}

int16_t AcidEngine::stepToSemitones(const AcidStep &step, int8_t extra_transpose) const {
  const ScaleDef &sc = kScales[config_.scale < SCALE_COUNT ? config_.scale : 0];
  const uint8_t idx = step.note_index % sc.length;
  const int16_t oct_from_idx = static_cast<int16_t>(step.note_index / sc.length) * 12;
  int16_t st = static_cast<int16_t>(config_.root_note) +
               static_cast<int16_t>(sc.notes[idx]) +
               oct_from_idx +
               static_cast<int16_t>(step.octave_offset) * 12 +
               static_cast<int16_t>(extra_transpose);
  // Base bassline register around 0V..+2V
  return st;
}

void FASTRUN AcidEngine::mutatePatternIsr() {
  if (effective_mutate_ == 0U || config_.pattern_frozen) {
    return;
  }

  bool any_mutated = false;
  const uint8_t len = (config_.step_length >= 1 && config_.step_length <= 32) ? config_.step_length : 16;

  for (uint8_t i = 0; i < len; ++i) {
    AcidStep &s = pattern_[i];
    if (s.locked()) continue;

    const uint32_t r = nextRandIsr();
    // Scale per-step chance so 100% mutates several steps per bar, 10% mutates occasionally
    const uint8_t roll = static_cast<uint8_t>((r & 0xFFU) % 100U);
    if (roll < (effective_mutate_ >> 1) + (effective_mutate_ > 0U ? 1U : 0U)) {
      any_mutated = true;
      const uint8_t what = static_cast<uint8_t>((r >> 8) & 0x03U);
      if (what == 0U) {
        s.note_index = static_cast<uint8_t>((r >> 10) % 12U);
      } else if (what == 1U) {
        const uint8_t oct_pick = static_cast<uint8_t>((r >> 12) % 6U);
        s.octave_offset = (oct_pick == 0U) ? 1 : ((oct_pick == 1U) ? -1 : 0);
      } else if (what == 2U) {
        s.setAccent(!s.accent());
      } else {
        s.setSlide(!s.slide());
      }
    }
  }

  if (any_mutated) {
    ++mutate_counter_;
  }
}

void FASTRUN AcidEngine::advanceStepIsr() {
  const uint8_t len = (config_.step_length >= 1 && config_.step_length <= 32) ? config_.step_length : 16;

  uint8_t next_step;
  if (pending_reset_) {
    next_step = 0U;
    pending_reset_ = false;
  } else {
    next_step = static_cast<uint8_t>((current_step_ + 1U) % len);
  }

  const bool wrapped_to_one = (next_step == 0U);
  if (wrapped_to_one) {
    mutatePatternIsr();
    if (drop_state_ == DROP_PENDING_SNAP) {
      drop_state_ = DROP_IDLE;
    }
  }

  current_step_ = next_step;
  ++step_counter_;
  idle_ticks_ = 0;

  // Refresh step active states for density mask
  for (uint8_t i = 0; i < 32; ++i) {
    pattern_[i].setGate(pattern_[i].priority < effective_density_);
  }

  const AcidStep &step = pattern_[current_step_];
  const bool drop_active = (drop_state_ != DROP_IDLE);
  const bool gate = step.gate();
  const bool accent = gate && (drop_active || step.accent());
  const bool slide = gate && (drop_active || step.slide());
  const bool slew_pitch = gate && (drop_active || prev_step_slid_);

  current_gate_ = gate;
  current_accent_ = accent;
  current_slide_ = slide;

  const int8_t total_transpose = static_cast<int8_t>(effective_transpose_ + (drop_active ? 12 : 0));
  if (gate) {
    const int16_t semitones = stepToSemitones(step, total_transpose);
    synth_.triggerBass(semitones, slew_pitch, accent, effective_glide_ms_);
  } else {
    synth_.releaseBass();
  }
  prev_step_slid_ = slide;

  if (accent) {
    ++accent_counter_;
  }

  const bool is_kick_step = ((current_step_ & 0x03U) == 0U); // Steps 0, 4, 8, 12 (1, 5, 9, 13)
  const bool kick = is_kick_step && !config_.kick_muted && !drop_active;
  if (kick) {
    ++kick_counter_;
    synth_.triggerKick();
  }

  // Out 5: 16th / Off-beat Hi-Hat with configurable swing (50-70%)
  const bool hat = true;
  uint32_t hat_delay = 0U;
  if ((current_step_ & 0x01U) != 0U && config_.swing_pct > 50U) {
    const uint32_t swing_delta = config_.swing_pct - 50U; // 0..20
    hat_delay = (swing_delta * 2U * step_period_ticks_) / 100U;
    if (step_period_ticks_ > 24U && hat_delay > step_period_ticks_ - 24U) {
      hat_delay = step_period_ticks_ - 24U;
    }
  }

  const bool bar_reset = wrapped_to_one;
  const uint32_t gate_ticks = (step_period_ticks_ >> 1);

  outputs_.onStep(gate, slide, accent, kick, hat, hat_delay, bar_reset, gate_ticks);
}

void FASTRUN AcidEngine::updateIsr() {
  if ((cv_scan_div_++ & 7U) == 0U) {
    readCvIsr(); // 4.16 kHz CV update rate (ADC DMA runs at 16.666 kHz)
  }

  const bool tr1_edge = (TU::DigitalInputs::clocked<TU::DIGITAL_INPUT_1>() != 0U);
  const bool tr2_reset = (TU::DigitalInputs::clocked<TU::DIGITAL_INPUT_2>() != 0U);

  if (tr2_reset) {
    pending_reset_ = true;
    if (drop_state_ == DROP_PENDING_SNAP) {
      drop_state_ = DROP_IDLE;
    }
  }

  const bool allow_ext = (config_.sync_mode == SYNC_AUTO || config_.sync_mode == SYNC_EXT);
  const bool tr1_clock = allow_ext && tr1_edge;

  if (tr1_clock) {
    if (ext_clock_active_ && ticks_since_last_ext_ >= 600U && ticks_since_last_ext_ <= 66666U) {
      // Smooth period tracking @ 33.333 kHz for 50% gate width & swing delay
      step_period_ticks_ = (step_period_ticks_ * 3U + ticks_since_last_ext_) >> 2;
    } else if (!ext_clock_active_) {
      step_period_ticks_ = computeInternalStepTicks();
    }
    ext_clock_active_ = true;
    ext_timeout_ticks_ = 0;
    ticks_since_last_ext_ = 0;
    internal_tick_accum_ = 0;
    advanceStepIsr();
  } else {
    if (ticks_since_last_ext_ < 0xFFFFFFF0UL) {
      ++ticks_since_last_ext_;
    }

    if (ext_clock_active_) {
      ++ext_timeout_ticks_;
      if (ext_timeout_ticks_ >= kExtClockTimeoutTicks || !allow_ext) {
        ext_clock_active_ = false;
        internal_tick_accum_ = 0;
      }
    }

    if (!ext_clock_active_) {
      const bool run_internal = (config_.sync_mode == SYNC_AUTO || config_.sync_mode == SYNC_INT);
      if (run_internal) {
        const uint32_t target_ticks = computeInternalStepTicks();
        step_period_ticks_ = target_ticks;
        ++internal_tick_accum_;
        if (internal_tick_accum_ >= target_ticks) {
          internal_tick_accum_ = 0;
          advanceStepIsr();
        }
      } else {
        if (idle_ticks_ < 0xFFFFFFF0UL) {
          ++idle_ticks_;
        }
      }
    }
  }

  outputs_.updateIsr();
  if (outputs_.consumeHatFired()) {
    synth_.triggerHat();
  }

  const bool gate_now = outputs_.gateActive();
  if (prev_gate_active_ && !gate_now) {
    synth_.releaseBass();
  }
  prev_gate_active_ = gate_now;

  synth_.setStepPeriodTicks(step_period_ticks_);
  TU::OUTPUTS::set<CLOCK_CHANNEL_4>(synth_.processSampleIsr(drop_state_ != DROP_IDLE));
}

void AcidEngine::getSnapshot(AcidUiSnapshot &out) const {
  __disable_irq();
  out.current_step = current_step_;
  out.step_length = config_.step_length;
  out.effective_mutate = effective_mutate_;
  out.effective_density = effective_density_;
  out.effective_glide_ms = effective_glide_ms_;
  out.effective_transpose = effective_transpose_;
  out.drop_active = (drop_state_ != DROP_IDLE) ? 1 : 0;
  out.drop_held = drop_held_ ? 1 : 0;
  out.kick_muted = config_.kick_muted;
  out.pattern_frozen = config_.pattern_frozen;
  out.ext_clock_locked = ext_clock_active_ ? 1 : 0;
  out.sync_mode = config_.sync_mode;
  out.current_slide = current_slide_ ? 1 : 0;
  out.current_accent = current_accent_ ? 1 : 0;
  out.current_gate = current_gate_ ? 1 : 0;
  out.step_period_ms = static_cast<uint16_t>((step_period_ticks_ * 1000UL) / kAudioIsrFreq);
  out.step_counter = step_counter_;
  out.kick_counter = kick_counter_;
  out.accent_counter = accent_counter_;
  out.mutate_counter = mutate_counter_;
  out.idle_clock_ms = (idle_ticks_ * 1000UL) / kAudioIsrFreq;

  uint32_t active_mask = 0;
  uint32_t slide_mask = 0;
  uint32_t accent_mask = 0;
  for (uint8_t i = 0; i < 32; ++i) {
    if (pattern_[i].gate())   active_mask |= (1UL << i);
    if (pattern_[i].slide())  slide_mask |= (1UL << i);
    if (pattern_[i].accent()) accent_mask |= (1UL << i);
    out.step_notes[i] = pattern_[i].note_index;
  }
  out.step_active_mask = active_mask;
  out.step_slide_mask = slide_mask;
  out.step_accent_mask = accent_mask;
  synth_.copyScopeAndEnvs(out.scope_samples, out.flt_env_8, out.kick_env_8,
                          out.duck_env_8, out.limiter_gr_8);
  __enable_irq();
}

} // namespace acid_loop
