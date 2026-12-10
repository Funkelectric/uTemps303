#pragma once

#include <stdint.h>
#include "acid_types.h"

namespace acid_loop {

// Dedicated Master FX section running inside the 33.333 kHz audio ISR:
// - 16.666 kHz (odd ticks) Mutable Rings/Dattorro diffusion reverb + Tempo-Synced Dub Tape Delay
// - 33.333 kHz (every tick) Kick Sidechain Ducker + DJ Wash LPF/HPF + Bogaudio-inspired Soft Limiter
class MasterFx {
public:
  static constexpr uint32_t kDelayLen = 8192U;  // 16 KB RAM (~491 ms @ 16.666 kHz)
  static constexpr uint32_t kVerbLen  = 5120U;  // 10 KB RAM (Griesinger/Dattorro tank)

  void init();

  void setParams(uint8_t delay_pct,
                 uint8_t delay_div,
                 uint8_t reverb_pct,
                 uint8_t reverb_mode,
                 uint8_t duck_pct,
                 uint8_t dj_filter,
                 uint8_t fx_routing = FX_ROUTE_MASTER);

  void onKickTrigger();
  void setStepPeriodTicks(uint32_t step_ticks_33k);

  // Processes Acid Bass + Drums (Kick+Hat) cleanly into Master Bus Q15 [-32767..+32767]
  // Note: runs heavy delay+verb tank strictly on odd ticks (16.666 kHz) to balance even-tick OLED DMA.
  int32_t processIsr(int32_t bass_in, int32_t drums_in, bool drop_active);

  uint8_t duckEnv8() const { return duck_env_8_; }
  uint8_t limiterGr8() const { return limiter_gr_8_; }

private:
  int32_t stepTapeDelay16k(int32_t in_q15);
  int32_t stepReverb16k(int32_t in_q15);
  int32_t applyDjFilter33k(int32_t mix, bool drop_active);

  // Params (0..100)
  uint8_t delay_pct_ = 28;
  uint8_t delay_div_ = DLY_3_16;
  uint8_t reverb_pct_ = 22;
  uint8_t reverb_mode_ = VERB_WAREHSE;
  uint8_t duck_pct_ = 45;
  uint8_t dj_filter_ = 50;
  uint8_t fx_routing_ = FX_ROUTE_MASTER;

  // Tick interleaving for 16.666 kHz FX tank on odd 30us ticks
  uint8_t odd_toggle_ = 0;
  int32_t prev_fx_wet_ = 0;
  int32_t cur_fx_wet_ = 0;

  // Tempo-synced Tape Delay state (16 KB)
  int16_t delay_buf_[kDelayLen]{};
  uint32_t delay_wr_ = 0;
  uint32_t target_delay_q8_ = (4096UL << 8);
  uint32_t cur_delay_q8_ = (4096UL << 8);
  int32_t delay_lp_ = 0;

  // Mutable Rings/Dattorro Reverb tank (10 KB)
  int16_t verb_buf_[kVerbLen]{};
  uint32_t verb_wr_ = 0;
  int32_t verb_lp1_ = 0;
  int32_t verb_lp2_ = 0;
  uint16_t verb_lfo_ = 0;

  // Kick Sidechain Ducker state
  int32_t duck_env_ = 0;
  bool duck_attack_ = false;
  volatile uint8_t duck_env_8_ = 0;

  // Master DJ Wash 2-pole SVF + Soft Drop HPF sweep
  int32_t dj_lp_ = 0;
  int32_t dj_bp_ = 0;
  uint16_t drop_hpf_env_ = 0;

  // Bogaudio-inspired peak-following Limiter + Tape Glue
  int32_t lim_env_ = 0;
  volatile uint8_t limiter_gr_8_ = 0;
};

} // namespace acid_loop
