#pragma once

#include <stdint.h>
#include "acid_synth.h"
#include "acid_types.h"
#include "groove_outputs.h"
#include "TU_outputs.h"

namespace acid_loop {

class AcidEngine {
public:
  static constexpr uint32_t kExtClockTimeoutTicks = (kAudioIsrFreq * 3U) / 2U; // 1.5s

  void init(const TU::OUTPUTS::CalibrationData *cal, const AcidConfig &initial_cfg);
  void updateIsr();

  // Control actions (called from main loop)
  void regenerateUnlocked();
  void loadPreset(uint8_t preset_id);
  void toggleFreeze();
  void setDropHeld(bool held);
  void adjustMutate(int16_t delta);
  void adjustDensity(int16_t delta);
  void adjustCutoff(int16_t delta);
  void adjustReso(int16_t delta);
  void toggleKickMute();

  void setConfig(const AcidConfig &cfg);
  AcidConfig getConfig() const;

  void getPattern(AcidStep out_pattern[32]) const;
  void setPattern(const AcidStep in_pattern[32]);

  void getSnapshot(AcidUiSnapshot &out) const;

  // Names for UI
  static const char *scaleName(uint8_t scale);
  static const char *rootName(uint8_t root);
  static const char *themeName(uint8_t theme);
  static const char *presetName(uint8_t preset_id);
  static const char *syncModeName(uint8_t sync_mode);

private:
  void advanceStepIsr();
  void mutatePatternIsr();
  void readCvIsr();
  int16_t stepToSemitones(const AcidStep &step, int8_t extra_transpose) const;
  uint32_t nextRandIsr();
  uint32_t computeInternalStepTicks() const;

  AcidConfig config_{};
  AcidStep pattern_[32]{};

  AcidSynth synth_;
  GrooveOutputs outputs_;
  bool prev_gate_active_ = false;
  uint8_t cv_scan_div_ = 0;

  // Sequencer timing state (ISR-owned @ 33.333 kHz)
  uint8_t current_step_ = 0;
  bool    pending_reset_ = false;
  bool    ext_clock_active_ = false;
  uint32_t ext_timeout_ticks_ = 0;
  uint32_t ticks_since_last_ext_ = 0;
  uint32_t step_period_ticks_ = 3787; // ~132 BPM default @ 33.333 kHz
  uint32_t internal_tick_accum_ = 0;
  uint32_t idle_ticks_ = 0;

  // Drop state machine
  volatile DropState drop_state_ = DROP_IDLE;
  volatile bool drop_held_ = false;

  // Effective CV-modulated values (ISR-owned)
  uint8_t effective_mutate_ = 0;
  uint8_t effective_density_ = 65;
  uint8_t effective_glide_ms_ = 65;
  int8_t  effective_transpose_ = 0;
  bool    current_slide_ = false;
  bool    current_accent_ = false;
  bool    current_gate_ = false;
  bool    prev_step_slid_ = false;

  // Telemetry counters for 60 FPS UI
  uint32_t step_counter_ = 0;
  uint32_t kick_counter_ = 0;
  uint32_t accent_counter_ = 0;
  uint32_t mutate_counter_ = 0;

  uint32_t rng_state_ = 0xA3C1D303UL;
};

} // namespace acid_loop
