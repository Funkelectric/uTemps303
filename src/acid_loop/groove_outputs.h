#pragma once

#include <stdint.h>
#include "acid_types.h"

namespace acid_loop {

class GrooveOutputs {
public:
  // 10 ms trigger pulse at 33.333 kHz audio ISR rate (~333 ticks)
  static constexpr uint32_t kTriggerPulseTicks = (kAudioIsrFreq / 100U);

  void init();
  void resetAll();

  void onStep(bool gate,
              bool tie_across_step,
              bool accent,
              bool kick,
              bool hat,
              uint32_t hat_swing_delay_ticks,
              bool bar_reset,
              uint32_t gate_ticks);

  void updateIsr();

  bool gateActive() const { return gate_active_out_; }
  bool consumeHatFired() {
    const bool f = hat_fired_this_tick_;
    hat_fired_this_tick_ = false;
    return f;
  }

private:
  uint32_t gate_ticks_ = 0;
  bool     gate_tied_ = false;
  bool     gate_active_out_ = false;
  uint32_t accent_ticks_ = 0;
  uint32_t kick_ticks_ = 0;
  uint32_t hat_ticks_ = 0;
  uint32_t hat_delay_ticks_ = 0;
  bool     hat_pending_ = false;
  bool     hat_fired_this_tick_ = false;
  uint32_t reset_ticks_ = 0;
};

} // namespace acid_loop
