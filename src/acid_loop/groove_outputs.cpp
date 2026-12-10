#include <Arduino.h>
#include "groove_outputs.h"
#include "TU_outputs.h"

namespace acid_loop {

void GrooveOutputs::init() {
  resetAll();
}

void GrooveOutputs::resetAll() {
  gate_ticks_ = 0;
  gate_tied_ = false;
  gate_active_out_ = false;
  accent_ticks_ = 0;
  kick_ticks_ = 0;
  hat_ticks_ = 0;
  hat_delay_ticks_ = 0;
  hat_pending_ = false;
  hat_fired_this_tick_ = false;
  reset_ticks_ = 0;

  TU::OUTPUTS::set<CLOCK_CHANNEL_1>(0);
  TU::OUTPUTS::set<CLOCK_CHANNEL_2>(0);
  TU::OUTPUTS::set<CLOCK_CHANNEL_3>(0);
  TU::OUTPUTS::set<CLOCK_CHANNEL_5>(0);
  TU::OUTPUTS::set<CLOCK_CHANNEL_6>(0);
}

void GrooveOutputs::onStep(bool gate,
                           bool tie_across_step,
                           bool accent,
                           bool kick,
                           bool hat,
                           uint32_t hat_swing_delay_ticks,
                           bool bar_reset,
                           uint32_t gate_ticks) {
  if (gate) {
    gate_tied_ = tie_across_step;
    gate_ticks_ = tie_across_step ? 1U : (gate_ticks > 0U ? gate_ticks : 1U);
  } else {
    gate_tied_ = false;
    gate_ticks_ = 0;
  }

  if (gate && accent) {
    accent_ticks_ = kTriggerPulseTicks;
  }

  if (kick) {
    kick_ticks_ = kTriggerPulseTicks;
  }

  if (hat) {
    if (hat_swing_delay_ticks == 0U) {
      hat_pending_ = false;
      hat_delay_ticks_ = 0U;
      hat_ticks_ = kTriggerPulseTicks;
      hat_fired_this_tick_ = true;
    } else {
      hat_pending_ = true;
      hat_delay_ticks_ = hat_swing_delay_ticks;
    }
  }

  if (bar_reset) {
    reset_ticks_ = kTriggerPulseTicks;
  }
}

void FASTRUN GrooveOutputs::updateIsr() {
  // Out 1: Acid Gate (held high across tied/slid steps)
  uint8_t out1 = 0;
  if (gate_tied_) {
    out1 = 1;
  } else if (gate_ticks_ > 0U) {
    out1 = 1;
    --gate_ticks_;
  }
  gate_active_out_ = (out1 != 0U);
  TU::OUTPUTS::set<CLOCK_CHANNEL_1>(out1);

  // Out 2: Accent Trigger (10 ms)
  uint8_t out2 = 0;
  if (accent_ticks_ > 0U) {
    out2 = 1;
    --accent_ticks_;
  }
  TU::OUTPUTS::set<CLOCK_CHANNEL_2>(out2);

  // Out 3: 4/4 Kick Trigger (10 ms)
  uint8_t out3 = 0;
  if (kick_ticks_ > 0U) {
    out3 = 1;
    --kick_ticks_;
  }
  TU::OUTPUTS::set<CLOCK_CHANNEL_3>(out3);

  // Out 5: Swung 16th Hi-Hat Trigger (10 ms)
  if (hat_pending_) {
    if (hat_delay_ticks_ > 0U) {
      --hat_delay_ticks_;
    } else {
      hat_pending_ = false;
      hat_ticks_ = kTriggerPulseTicks;
      hat_fired_this_tick_ = true;
    }
  }
  uint8_t out5 = 0;
  if (hat_ticks_ > 0U) {
    out5 = 1;
    --hat_ticks_;
  }
  TU::OUTPUTS::set<CLOCK_CHANNEL_5>(out5);

  // Out 6: End-of-Bar Reset Trigger (10 ms on Step 1)
  uint8_t out6 = 0;
  if (reset_ticks_ > 0U) {
    out6 = 1;
    --reset_ticks_;
  }
  TU::OUTPUTS::set<CLOCK_CHANNEL_6>(out6);
  // Consume hat_fired_this_tick_ in caller after updateIsr() or reset on next onStep
}

} // namespace acid_loop
