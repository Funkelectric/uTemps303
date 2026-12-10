#pragma once

#include <stdint.h>
#include "TU_outputs.h"
#include "acid_types.h"
#include "master_fx.h"

namespace acid_loop {

// Minimal Mutable Instruments Peaks-inspired excitation & SVF primitives (Q15 @ 33.333 kHz)
struct DrumExcitation {
  void init() {
    delay_ = 0;
    decay_ = 4092;
    counter_ = 0;
    state_ = 0;
    level_ = 0;
  }
  void setDelay(uint16_t delay) { delay_ = delay; }
  void setDecay(uint16_t decay) { decay_ = decay; }
  void trigger(int32_t level) {
    level_ = level;
    counter_ = static_cast<int32_t>(delay_) + 1;
  }
  bool done() const { return counter_ == 0; }
  int32_t process();

  uint32_t delay_ = 0;
  uint32_t decay_ = 4092;
  int32_t  counter_ = 0;
  int32_t  state_ = 0;
  int32_t  level_ = 0;
};

struct PeaksSvf {
  void init();
  void setFrequency(int16_t freq);
  void setResonance(int16_t reso);
  void setPunch(uint16_t punch);

  int32_t processBp(int32_t in);
  int32_t processHp(int32_t in);

  void updateCoeffs();

  bool     dirty_ = true;
  int16_t  frequency_ = 33 << 7;
  int16_t  resonance_ = 16384;
  int32_t  punch_ = 0;
  int32_t  f_ = 0;
  int32_t  damp_ = 0;
  int32_t  lp_ = 0;
  int32_t  bp_ = 0;
};

class AcidSynth {
public:
  void init(const TU::OUTPUTS::CalibrationData *cal);

  void triggerBass(int16_t semitones, bool slide, bool accent, uint16_t glide_ms);
  void releaseBass();
  void triggerKick();
  void triggerHat();
  void setSynthParams(uint8_t wave, uint8_t cutoff_pct, uint8_t reso_pct, uint8_t drive_pct);
  void setFxParams(uint8_t delay_pct,
                   uint8_t delay_div,
                   uint8_t reverb_pct,
                   uint8_t reverb_mode,
                   uint8_t duck_pct,
                   uint8_t dj_filter,
                   uint8_t fx_routing = FX_ROUTE_MASTER);
  void setStepPeriodTicks(uint32_t step_ticks_33k);

  // Generates one 12-bit DAC sample at kAudioIsrFreq (33.333 kHz)
  uint16_t processSampleIsr(bool drop_active = false);

  // Telemetry snapshot for 60 FPS OLED visualizers (safe atomic copy from ISR context)
  void copyScopeAndEnvs(int8_t out_scope[32],
                        uint8_t &out_flt_env,
                        uint8_t &out_kick_env,
                        uint8_t &out_duck_env,
                        uint8_t &out_limiter_gr) const;

private:
  const TU::OUTPUTS::CalibrationData *cal_ = nullptr;
  uint16_t dac_zero_ = 2061;

  // Bass PolyBLEP oscillator + sub-oscillator (32-bit phase @ 33.333 kHz)
  uint32_t bass_phase_ = 0;
  uint32_t sub_phase_ = 0;
  uint32_t bass_inc_q16_ = 0;
  uint32_t bass_target_inc_q16_ = 0;
  uint32_t bass_glide_alpha_q16_ = 65536;
  bool     bass_sliding_ = false;
  bool     bass_gate_ = false;

  // Bass envelopes (Q15: 0..32767)
  int32_t  amp_env_ = 0;
  int32_t  flt_env_ = 0;
  int32_t  accent_amt_ = 0;

  // Nonlinear 303 Diode-Ladder Filter + feedback HPF
  int32_t  lp1_ = 0;
  int32_t  lp2_ = 0;
  int32_t  lp3_ = 0;
  int32_t  lp4_ = 0;
  int32_t  fb_dc_ = 0;

  // Mutable Peaks 808 BassDrum voice
  DrumExcitation bd_pulse_up_;
  DrumExcitation bd_pulse_down_;
  DrumExcitation bd_attack_fm_;
  PeaksSvf       bd_resonator_;
  int32_t        bd_freq_ = (31 << 7);
  int32_t        bd_lp_coeff_ = 2400;
  int32_t        bd_lp_state_ = 0;
  uint16_t       bd_env_peak_ = 0;

  // Mutable Peaks 808 6-oscillator metallic HighHat voice
  uint32_t       hh_phase_[6]{};
  PeaksSvf       hh_bp_;
  PeaksSvf       hh_hp_;
  DrumExcitation hh_vca_env_;

  // Synth timbre params
  uint8_t  waveform_ = WAVE_SAW;
  uint8_t  cutoff_pct_ = 48;
  uint8_t  reso_pct_ = 74;
  uint8_t  drive_pct_ = 35;

  MasterFx master_fx_;

  // Scope ring buffer (updated every 24 samples -> ~23 ms window @ 33.333 kHz)
  volatile uint8_t scope_wr_ = 0;
  uint8_t  scope_decim_ = 0;
  int8_t   scope_ring_[32]{};
};

} // namespace acid_loop
