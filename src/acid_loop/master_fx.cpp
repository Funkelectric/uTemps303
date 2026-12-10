#include <Arduino.h>
#include <string.h>
#include "master_fx.h"

namespace acid_loop {

namespace {

// Mutable Rings/Dattorro Griesinger topology primes scaled cleanly for 16.666 kHz
static constexpr uint16_t kAp1Len = 47U;
static constexpr uint16_t kAp2Len = 67U;
static constexpr uint16_t kAp3Len = 101U;
static constexpr uint16_t kAp4Len = 163U;
static constexpr uint16_t kDap1aLen = 541U;
static constexpr uint16_t kDap1bLen = 683U;
static constexpr uint16_t kDel1Len  = 1031U;
static constexpr uint16_t kDap2aLen = 599U;
static constexpr uint16_t kDap2bLen = 641U;
static constexpr uint16_t kDel2Len  = 1103U;

static constexpr uint32_t kAp1Base   = 0U;
static constexpr uint32_t kAp2Base   = kAp1Base + kAp1Len + 1U;
static constexpr uint32_t kAp3Base   = kAp2Base + kAp2Len + 1U;
static constexpr uint32_t kAp4Base   = kAp3Base + kAp3Len + 1U;
static constexpr uint32_t kDap1aBase = kAp4Base + kAp4Len + 1U;
static constexpr uint32_t kDap1bBase = kDap1aBase + kDap1aLen + 1U;
static constexpr uint32_t kDel1Base  = kDap1bBase + kDap1bLen + 1U;
static constexpr uint32_t kDap2aBase = kDel1Base + kDel1Len + 1U;
static constexpr uint32_t kDap2bBase = kDap2aBase + kDap2aLen + 1U;
static constexpr uint32_t kDel2Base  = kDap2bBase + kDap2bLen + 1U;
// Total used = 4986 < kVerbLen (5120)

inline int32_t clipQ15(int32_t x) {
  if (x > 32767) return 32767;
  if (x < -32767) return -32767;
  return x;
}

inline int32_t softSaturateQ15(int32_t x) {
  // Bogaudio / Zavalishin-inspired smooth asymptotic knee within [-32767, +32767]
  if (x > 49150) return 32767;
  if (x < -49150) return -32767;
  if (x > 24576) return 24576 + ((x - 24576) / 3);
  if (x < -24576) return -24576 + ((x + 24576) / 3);
  return x;
}

inline int32_t readModTap(const int16_t *buf, uint32_t base, uint32_t len, uint32_t wr, uint32_t delay_q8) {
  const uint32_t d_int = delay_q8 >> 8;
  const uint32_t frac = delay_q8 & 0xFFU;
  uint32_t p0 = wr + len - (d_int % len);
  if (p0 >= len) p0 -= len;
  uint32_t p1 = (p0 > 0U) ? (p0 - 1U) : (len - 1U);
  const int32_t s0 = buf[base + p0];
  const int32_t s1 = buf[base + p1];
  return s0 + (((s1 - s0) * static_cast<int32_t>(frac)) >> 8);
}

inline int32_t runAllpass(int16_t *buf, uint32_t base, uint32_t len, uint32_t wr, int32_t acc, int32_t k_q8) {
  const uint32_t idx = wr % len;
  const int32_t tail = buf[base + idx];
  const int32_t fb_val = clipQ15(acc + ((tail * k_q8) >> 8));
  buf[base + idx] = static_cast<int16_t>(fb_val);
  return clipQ15(tail - ((fb_val * k_q8) >> 8));
}

} // namespace

void MasterFx::init() {
  memset(delay_buf_, 0, sizeof(delay_buf_));
  memset(verb_buf_, 0, sizeof(verb_buf_));
  delay_wr_ = 0;
  verb_wr_ = 0;
  target_delay_q8_ = 5681UL << 8; // ~340ms default (3/16 @ 132 BPM)
  cur_delay_q8_ = target_delay_q8_;
  delay_lp_ = 0;
  verb_lp1_ = verb_lp2_ = 0;
  verb_lfo_ = 0;
  duck_env_ = 0;
  duck_attack_ = false;
  duck_env_8_ = 0;
  dj_lp_ = dj_bp_ = 0;
  drop_hpf_env_ = 0;
  lim_env_ = 0;
  limiter_gr_8_ = 0;
  odd_toggle_ = 0;
  prev_fx_wet_ = 0;
  cur_fx_wet_ = 0;

  delay_pct_ = 28;
  delay_div_ = DLY_3_16;
  reverb_pct_ = 22;
  reverb_mode_ = VERB_WAREHSE;
  duck_pct_ = 45;
  dj_filter_ = 50;
  fx_routing_ = FX_ROUTE_MASTER;
}

void MasterFx::setParams(uint8_t delay_pct,
                         uint8_t delay_div,
                         uint8_t reverb_pct,
                         uint8_t reverb_mode,
                         uint8_t duck_pct,
                         uint8_t dj_filter,
                         uint8_t fx_routing) {
  delay_pct_ = (delay_pct > 100U) ? 100U : delay_pct;
  delay_div_ = (delay_div >= DLY_COUNT) ? DLY_3_16 : delay_div;
  reverb_pct_ = (reverb_pct > 100U) ? 100U : reverb_pct;
  reverb_mode_ = (reverb_mode >= VERB_COUNT) ? VERB_WAREHSE : reverb_mode;
  duck_pct_ = (duck_pct > 100U) ? 100U : duck_pct;
  dj_filter_ = (dj_filter > 100U) ? 100U : dj_filter;
  fx_routing_ = (fx_routing >= FX_ROUTE_COUNT) ? FX_ROUTE_MASTER : fx_routing;
}

void MasterFx::onKickTrigger() {
  if (duck_pct_ > 0U) {
    duck_attack_ = true;
  }
}

void MasterFx::setStepPeriodTicks(uint32_t step_ticks_33k) {
  // Delay buffer runs at half-rate (16.666 kHz -> step_samples = step_ticks_33k >> 1)
  uint32_t base_step = step_ticks_33k >> 1;
  if (base_step < 400U) base_step = 400U;

  uint32_t target = base_step * 3U; // 3/16 dotted 8th default (3 steps)
  if (delay_div_ == DLY_1_8) {
    target = base_step * 2U;        // 1/8 note (2 steps)
  } else if (delay_div_ == DLY_1_4) {
    target = base_step * 4U;        // 1/4 note (4 steps)
  }

  if (target < 256U) target = 256U;
  if (target > kDelayLen - 4U) target = kDelayLen - 4U;
  target_delay_q8_ = target << 8;
}

int32_t FASTRUN MasterFx::stepTapeDelay16k(int32_t in_q15) {
  if (delay_pct_ == 0U) {
    delay_buf_[delay_wr_] = 0;
    delay_wr_ = (delay_wr_ + 1U) & (kDelayLen - 1U);
    return 0;
  }

  // Smooth analog tape slew toward synced delay length
  if (cur_delay_q8_ != target_delay_q8_) {
    const int32_t diff = static_cast<int32_t>(target_delay_q8_) - static_cast<int32_t>(cur_delay_q8_);
    const int32_t step = diff >> 9;
    if (step == 0) {
      cur_delay_q8_ += (diff > 0) ? 16 : -16;
      if (abs(diff) <= 16) cur_delay_q8_ = target_delay_q8_;
    } else {
      cur_delay_q8_ = static_cast<uint32_t>(static_cast<int32_t>(cur_delay_q8_) + step);
    }
  }

  // Read interpolated tap from kDelayLen ring
  const uint32_t d_int = cur_delay_q8_ >> 8;
  const uint32_t frac = cur_delay_q8_ & 0xFFU;
  const uint32_t idx0 = (delay_wr_ + kDelayLen - (d_int & (kDelayLen - 1U))) & (kDelayLen - 1U);
  const uint32_t idx1 = (idx0 + kDelayLen - 1U) & (kDelayLen - 1U);
  const int32_t s0 = delay_buf_[idx0];
  const int32_t s1 = delay_buf_[idx1];
  const int32_t tap = s0 + (((s1 - s0) * static_cast<int32_t>(frac)) >> 8);

  // Dark BBD/Tape high-cut filter + soft clip in feedback
  delay_lp_ += (tap - delay_lp_) >> 1;
  const int32_t fb_q8 = 90 + ((static_cast<int32_t>(delay_pct_) * 72) / 100); // ~35%..63%
  const int32_t write_val = softSaturateQ15(in_q15 + ((delay_lp_ * fb_q8) >> 8));
  delay_buf_[delay_wr_] = static_cast<int16_t>(write_val);
  delay_wr_ = (delay_wr_ + 1U) & (kDelayLen - 1U);

  return (tap * static_cast<int32_t>(delay_pct_)) / 135; // Musical wet send
}

int32_t FASTRUN MasterFx::stepReverb16k(int32_t in_q15) {
  if (reverb_pct_ == 0U) {
    return 0;
  }

  // Mutable Rings/Dattorro Griesinger topology @ 16.666 kHz
  const uint32_t w = verb_wr_++;
  constexpr int32_t kap = 160; // 0.625 diffusion in Q8
  const int32_t krt = (reverb_mode_ == VERB_WAREHSE)
                          ? (165 + ((static_cast<int32_t>(reverb_pct_) * 45) / 100)) // Long warehouse
                          : (120 + ((static_cast<int32_t>(reverb_pct_) * 45) / 100)); // Tight chamber
  const int32_t klp = (reverb_mode_ == VERB_WAREHSE) ? 148 : 184; // Q8 high-freq damping

  // Input diffusion chain (4 cascaded allpasses)
  int32_t ap = in_q15 >> 1;
  ap = runAllpass(verb_buf_, kAp1Base, kAp1Len, w, ap, kap);
  ap = runAllpass(verb_buf_, kAp2Base, kAp2Len, w, ap, kap);
  ap = runAllpass(verb_buf_, kAp3Base, kAp3Len, w, ap, kap);
  ap = runAllpass(verb_buf_, kAp4Base, kAp4Len, w, ap, kap);

  // Slow chorus LFO modulation (triangle wave [-5..+5] samples in Q8)
  verb_lfo_ += 3;
  const int32_t tri = static_cast<int32_t>((verb_lfo_ & 0x8000U) ? (0xFFFFU - verb_lfo_) : verb_lfo_) >> 4;
  const int32_t mod_offset = tri - 1024; // ~[-1024..+1024] Q8 = +-4 samples

  // Loop A (del2 -> lp1 -> dap1a -> dap1b -> del1)
  const uint32_t r2_q8 = ((kDel2Len - 14U) << 8) + mod_offset;
  int32_t t2 = readModTap(verb_buf_, kDel2Base, kDel2Len, w % kDel2Len, r2_q8);
  int32_t a = clipQ15(ap + ((t2 * krt) >> 8));
  verb_lp1_ += ((a - verb_lp1_) * klp) >> 8;
  a = runAllpass(verb_buf_, kDap1aBase, kDap1aLen, w, verb_lp1_, -kap);
  a = runAllpass(verb_buf_, kDap1bBase, kDap1bLen, w, a, kap);
  verb_buf_[kDel1Base + (w % kDel1Len)] = static_cast<int16_t>(softSaturateQ15(a));

  // Loop B (del1 -> lp2 -> dap2a -> dap2b -> del2)
  const uint32_t r1_q8 = ((kDel1Len - 14U) << 8) - mod_offset;
  int32_t t1 = readModTap(verb_buf_, kDel1Base, kDel1Len, w % kDel1Len, r1_q8);
  int32_t b = clipQ15(ap + ((t1 * krt) >> 8));
  verb_lp2_ += ((b - verb_lp2_) * klp) >> 8;
  b = runAllpass(verb_buf_, kDap2aBase, kDap2aLen, w, verb_lp2_, kap);
  b = runAllpass(verb_buf_, kDap2bBase, kDap2bLen, w, b, -kap);
  verb_buf_[kDel2Base + (w % kDel2Len)] = static_cast<int16_t>(softSaturateQ15(b));

  const int32_t wet = (a + b) >> 1;
  return (wet * static_cast<int32_t>(reverb_pct_)) / 115;
}

int32_t FASTRUN MasterFx::applyDjFilter33k(int32_t mix, bool drop_active) {
  // Master DJ Wash Filter (LPF < 48, FLAT 48..52, HPF > 52) + Drop Mode Riser Sweep
  if (drop_active) {
    if (drop_hpf_env_ < 420U) drop_hpf_env_ += 2U;
  } else if (drop_hpf_env_ > 0U) {
    drop_hpf_env_ = (drop_hpf_env_ > 16U) ? (drop_hpf_env_ - 16U) : 0U;
  }

  int32_t effective_dj = static_cast<int32_t>(dj_filter_);
  if (drop_hpf_env_ > 0U) {
    const int32_t drop_push = 52 + static_cast<int32_t>(drop_hpf_env_ >> 4);
    if (drop_push > effective_dj) effective_dj = drop_push;
  }

  if (effective_dj < 48 || effective_dj > 52) {
    int32_t f_q15;
    const bool is_hpf = (effective_dj > 52);
    if (is_hpf) {
      const int32_t norm = effective_dj - 52;
      f_q15 = 160 + ((norm * norm * 6) >> 1);
    } else {
      const int32_t norm = effective_dj;
      f_q15 = 950 + (norm * norm * 10);
    }
    if (f_q15 > 24000) f_q15 = 24000;

    constexpr int32_t kDampQ15 = 24576;
    const int32_t notch = mix - ((dj_bp_ * kDampQ15) >> 15);
    dj_lp_ = clipQ15(dj_lp_ + ((f_q15 * dj_bp_) >> 15));
    const int32_t hp = notch - dj_lp_;
    dj_bp_ = clipQ15(dj_bp_ + ((f_q15 * hp) >> 15));
    return is_hpf ? clipQ15(hp) : dj_lp_;
  }

  dj_lp_ = mix;
  dj_bp_ = 0;
  return mix;
}

int32_t FASTRUN MasterFx::processIsr(int32_t bass_in, int32_t drums_in, bool drop_active) {
  // 1. Kick Sidechain Pump Envelope @ 33.333 kHz
  if (duck_attack_) {
    duck_env_ += (32767 - duck_env_) >> 5; // ~1.5 ms fast transient duck
    if (duck_env_ > 31800) {
      duck_attack_ = false;
    }
  } else {
    duck_env_ -= (duck_env_ >> 12) + (duck_env_ > 0 ? 1 : 0); // ~123 ms pumping release
    if (duck_env_ < 0) duck_env_ = 0;
  }

  const int32_t duck_depth_q8 = (static_cast<int32_t>(duck_pct_) * 215) / 100; // up to ~84% duck
  const int32_t sidechain_atten_q15 = (duck_env_ * duck_depth_q8) >> 8;
  duck_env_8_ = static_cast<uint8_t>(sidechain_atten_q15 >> 7);
  const int32_t pump_gain_q15 = 32767 - sidechain_atten_q15;

  // 2. Curated FX Chain Routing (16.666 kHz Delay/Verb tank interleaved on odd ticks)
  const bool run_fx_tank = ((odd_toggle_++ & 1U) != 0U);
  const uint8_t route = fx_routing_;

  int32_t bass_stage = bass_in;
  if (route == FX_ROUTE_PRE_DJF) {
    // Filter sweeps the 303 dry voice before feeding Delay -> Reverb -> Pump
    bass_stage = applyDjFilter33k(bass_in, drop_active);
  } else if (route == FX_ROUTE_DRY_PUMP) {
    // Sidechain ducks dry bass before Delay -> Reverb so FX tails stay smooth
    bass_stage = (bass_in * pump_gain_q15) >> 15;
  }

  if (run_fx_tank) {
    prev_fx_wet_ = cur_fx_wet_;
    if (route == FX_ROUTE_VRB_DLY) {
      // Reverb cloud feeds into Tempo-Synced Dub Tape Delay
      const int32_t vrb_in = clipQ15(bass_stage + (drums_in >> 3));
      const int32_t vrb_wet = stepReverb16k(vrb_in);
      const int32_t dly_in = clipQ15(bass_stage + (vrb_wet >> 1) + (drums_in >> 2));
      const int32_t dly_wet = stepTapeDelay16k(dly_in);
      cur_fx_wet_ = clipQ15(vrb_wet + dly_wet);
    } else {
      // Dub Tape Delay feeds into Mutable Diffusion Reverb
      const int32_t send = clipQ15(bass_stage + (drums_in >> 2));
      const int32_t dly_wet = stepTapeDelay16k(send);
      const int32_t vrb_in = clipQ15(bass_stage + (dly_wet >> 1) + (drums_in >> 3));
      const int32_t vrb_wet = stepReverb16k(vrb_in);
      cur_fx_wet_ = clipQ15(dly_wet + vrb_wet);
    }
  }
  const int32_t fx_wet = run_fx_tank ? cur_fx_wet_ : ((prev_fx_wet_ + cur_fx_wet_) >> 1);

  int32_t mix;
  if (route == FX_ROUTE_PRE_DJF) {
    const int32_t ducked_bus = (clipQ15(bass_stage + fx_wet) * pump_gain_q15) >> 15;
    mix = clipQ15(ducked_bus + drums_in);
  } else if (route == FX_ROUTE_DRY_PUMP) {
    mix = applyDjFilter33k(clipQ15(bass_stage + fx_wet + drums_in), drop_active);
  } else {
    const int32_t ducked_bus = (clipQ15(bass_stage + fx_wet) * pump_gain_q15) >> 15;
    mix = applyDjFilter33k(clipQ15(ducked_bus + drums_in), drop_active);
  }

  // 4. Bogaudio Lmtr/Saturator-inspired Peak Limiter & Tape Bus Glue
  const int32_t abs_m = (mix < 0) ? -mix : mix;
  if (abs_m > lim_env_) {
    lim_env_ += (abs_m - lim_env_) >> 3;  // fast ~0.25 ms attack
  } else {
    lim_env_ -= (lim_env_ - abs_m) >> 11; // smooth ~60 ms release
  }

  constexpr int32_t kThreshold = 23500;
  int32_t gr_vis = 0;
  if (lim_env_ > kThreshold) {
    // Soft-knee gain compression keeps mix loud & punchy without square clipping
    const int32_t over = lim_env_ - kThreshold;
    const int32_t target_peak = kThreshold + (over >> 2);
    mix = (mix * target_peak) / lim_env_;
    gr_vis = (over * 255) / 9267;
    if (gr_vis > 255) gr_vis = 255;
  }
  limiter_gr_8_ = static_cast<uint8_t>(gr_vis);

  return softSaturateQ15(mix);
}

} // namespace acid_loop
