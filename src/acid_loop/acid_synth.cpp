#include <Arduino.h>
#include "acid_synth.h"

namespace acid_loop {

namespace {

// Precomputed 2*sin(pi*f/33333)*32768 SVF cutoff table (MIDI note index 0..127)
const uint16_t kLutSvfCutoff[128] = {
     50,    54,    57,    60,    64,    67,    71,    76,
     80,    85,    90,    95,   101,   107,   113,   120,
    127,   135,   143,   151,   160,   170,   180,   191,
    202,   214,   227,   240,   255,   270,   286,   303,
    321,   340,   360,   381,   404,   428,   453,   480,
    509,   539,   571,   605,   641,   679,   720,   763,
    808,   856,   907,   961,  1018,  1078,  1143,  1211,
   1283,  1359,  1440,  1525,  1616,  1712,  1814,  1921,
   2036,  2157,  2285,  2421,  2565,  2717,  2878,  3049,
   3231,  3423,  3626,  3841,  4069,  4311,  4567,  4838,
   5125,  5429,  5751,  6092,  6453,  6836,  7241,  7669,
   8123,  8603,  9112,  9650, 10219, 10821, 11458, 12132,
  12844, 13597, 14393, 15233, 16121, 17058, 18046, 19089,
  20188, 21345, 22563, 23844, 25078, 25078, 25078, 25078,
  25078, 25078, 25078, 25078, 25078, 25078, 25078, 25078,
  25078, 25078, 25078, 25078, 25078, 25078, 25078, 25078
};

// Mutable Peaks SVF damping LUT (subsampled at even indices 0,2,...,256 from peaks/resources.cc)
const uint16_t kLutSvfDamp[129] = {
  65534, 46069, 42386, 39917, 38007, 36427, 35070, 33873,
  32798, 31820, 30920, 30086, 29306, 28574, 27883, 27228,
  26605, 26010, 25441, 24896, 24371, 23866, 23379, 22908,
  22452, 22010, 21581, 21164, 20759, 20365, 19980, 19605,
  19239, 18882, 18532, 18190, 17856, 17528, 17207, 16892,
  16583, 16280, 15982, 15690, 15403, 15120, 14843, 14569,
  14300, 14036, 13775, 13518, 13265, 13015, 12769, 12527,
  12287, 12051, 11818, 11588, 11361, 11137, 10915, 10696,
  10480, 10266, 10055,  9846,  9639,  9435,  9233,  9033,
   8835,  8639,  8445,  8253,  8063,  7875,  7689,  7504,
   7321,  7140,  6961,  6783,  6607,  6432,  6259,  6088,
   5918,  5749,  5582,  5416,  5251,  5088,  4926,  4766,
   4607,  4449,  4292,  4136,  3982,  3828,  3676,  3525,
   3375,  3226,  3078,  2932,  2786,  2641,  2497,  2355,
   2213,  2072,  1932,  1793,  1655,  1518,  1381,  1246,
   1111,   977,   844,   712,   581,   450,   321,   192,
     63
};

// One octave of 32-bit phase increments at Fs = 33333 Hz for MIDI 60..71 (C4..B4)
const uint32_t kMidiOct4Inc33k[12] = {
  33710535UL, // C4  (261.63 Hz)
  35715067UL, // C#4
  37838796UL, // D4
  40088807UL, // D#4
  42472612UL, // E4
  44998165UL, // F4
  47673895UL, // F#4
  50508732UL, // G4
  53512138UL, // G#4
  56694135UL, // A4  (440.00 Hz)
  60065344UL, // A#4
  63637015UL  // B4
};

inline uint32_t semitonesToPhaseInc(int16_t semitones) {
  int32_t midi = 36 + static_cast<int32_t>(semitones); // 0 st = C2 (65.41 Hz)
  if (midi < 12) midi = 12;
  if (midi > 84) midi = 84;
  const int32_t oct_from_4 = (midi / 12) - 5;
  const int32_t note = midi % 12;
  uint32_t inc = kMidiOct4Inc33k[note];
  if (oct_from_4 < 0) {
    inc >>= static_cast<uint32_t>(-oct_from_4);
  } else if (oct_from_4 > 0) {
    inc <<= static_cast<uint32_t>(oct_from_4);
  }
  return inc;
}

inline int32_t clipQ15(int32_t x) {
  if (x > 32767) return 32767;
  if (x < -32767) return -32767;
  return x;
}

// Smooth cubic-knee saturator for 303 resonance feedback and mix bus
inline int32_t softLimitQ15(int32_t x) {
  if (x > 49150) return 32767;
  if (x < -49150) return -32767;
  if (x > 24576) return 24576 + ((x - 24576) / 3);
  if (x < -24576) return -24576 + ((x + 24576) / 3);
  return x;
}

// Asymmetric diode clipping curve for 303 overdrive
inline int32_t diodeDriveQ15(int32_t x, int32_t drive_q8) {
  if (drive_q8 <= 0) return x;
  int32_t driven = x + ((x * drive_q8) >> 7);
  if (driven > 20000) {
    driven = 20000 + ((driven - 20000) >> 2);
  } else if (driven < -26000) {
    driven = -26000 + ((driven + 26000) >> 2);
  }
  return clipQ15(driven);
}

// Interpolate 128-entry Q15 SVF cutoff LUT (x_q7 in [0..16383])
inline int32_t lookupCutoff(int16_t freq_q7) {
  if (freq_q7 <= 0) return kLutSvfCutoff[0];
  uint32_t idx = static_cast<uint32_t>(freq_q7) >> 7;
  if (idx >= 127U) return kLutSvfCutoff[127];
  uint32_t frac = static_cast<uint32_t>(freq_q7) & 0x7FU;
  int32_t a = kLutSvfCutoff[idx];
  int32_t b = kLutSvfCutoff[idx + 1U];
  return a + (((b - a) * static_cast<int32_t>(frac)) >> 7);
}

// Interpolate 129-entry Q15 SVF damping LUT (reso in [0..32767])
inline int32_t lookupDamp(int16_t reso_q15) {
  if (reso_q15 <= 0) return kLutSvfDamp[0];
  if (reso_q15 >= 32767) return kLutSvfDamp[128];
  uint32_t idx = static_cast<uint32_t>(reso_q15) >> 8;
  uint32_t frac = static_cast<uint32_t>(reso_q15) & 0xFFU;
  int32_t a = kLutSvfDamp[idx];
  int32_t b = kLutSvfDamp[idx + 1U];
  return a + (((b - a) * static_cast<int32_t>(frac)) >> 8);
}

// Mutable Braids polynomial BLEP sample helpers (analog_oscillator.h)
inline int32_t thisBlepSample(uint32_t t) {
  if (t > 65535U) t = 65535U;
  return static_cast<int32_t>(t * t) >> 18; // [0..16383]
}

inline int32_t nextBlepSample(uint32_t t) {
  if (t > 65535U) t = 65535U;
  const uint32_t u = 65535U - t;
  return -static_cast<int32_t>((u * u) >> 18); // [-16383..0]
}

} // namespace

// --- Mutable Peaks DrumExcitation ---
int32_t FASTRUN DrumExcitation::process() {
  state_ = (state_ * static_cast<int32_t>(decay_)) >> 12;
  if (counter_ > 0) {
    --counter_;
    if (counter_ == 0) {
      state_ += (level_ < 0) ? -level_ : level_;
    }
  }
  return (level_ < 0) ? -state_ : state_;
}

// --- Mutable Peaks Svf ---
void PeaksSvf::init() {
  lp_ = 0;
  bp_ = 0;
  frequency_ = 33 << 7;
  resonance_ = 16384;
  dirty_ = true;
  punch_ = 0;
  updateCoeffs();
}

void PeaksSvf::setFrequency(int16_t freq) {
  if (frequency_ != freq) {
    frequency_ = freq;
    dirty_ = true;
  }
}

void PeaksSvf::setResonance(int16_t reso) {
  if (resonance_ != reso) {
    resonance_ = reso;
    dirty_ = true;
  }
}

void PeaksSvf::setPunch(uint16_t punch) {
  punch_ = (static_cast<uint32_t>(punch) * punch) >> 24;
}

void FASTRUN PeaksSvf::updateCoeffs() {
  f_ = lookupCutoff(frequency_);
  damp_ = lookupDamp(resonance_);
  dirty_ = false;
}

int32_t FASTRUN PeaksSvf::processBp(int32_t in) {
  if (dirty_) updateCoeffs();
  int32_t f = f_;
  int32_t damp = damp_;
  if (punch_) {
    const int32_t punch_signal = (lp_ > 4096) ? lp_ : 2048;
    f += ((punch_signal >> 4) * punch_) >> 9;
    damp += (punch_signal - 2048) >> 3;
    if (damp < 0) damp = 0;
  }
  const int32_t notch = in - ((bp_ * damp) >> 15);
  lp_ = clipQ15(lp_ + ((f * bp_) >> 15));
  const int32_t hp = notch - lp_;
  bp_ = clipQ15(bp_ + ((f * hp) >> 15));
  return bp_;
}

int32_t FASTRUN PeaksSvf::processHp(int32_t in) {
  if (dirty_) updateCoeffs();
  const int32_t notch = in - ((bp_ * damp_) >> 15);
  lp_ = clipQ15(lp_ + ((f_ * bp_) >> 15));
  const int32_t hp = notch - lp_;
  bp_ = clipQ15(bp_ + ((f_ * hp) >> 15));
  return hp;
}

// --- AcidSynth ---
void AcidSynth::init(const TU::OUTPUTS::CalibrationData *cal) {
  cal_ = cal;
  dac_zero_ = cal_ ? cal_->calibration_points[0][TU::OUTPUTS::kOctaveZero] : 2061U;

  bass_phase_ = 0;
  sub_phase_ = 0;
  bass_inc_q16_ = semitonesToPhaseInc(0) >> 8;
  bass_target_inc_q16_ = bass_inc_q16_;
  bass_glide_alpha_q16_ = 65536;
  bass_sliding_ = false;
  bass_gate_ = false;

  amp_env_ = 0;
  flt_env_ = 0;
  accent_amt_ = 0;
  lp1_ = lp2_ = lp3_ = lp4_ = fb_dc_ = 0;

  // Peaks 808 BassDrum @ 33.333 kHz
  bd_pulse_up_.init();
  bd_pulse_down_.init();
  bd_attack_fm_.init();
  bd_resonator_.init();
  bd_pulse_up_.setDelay(0);
  bd_pulse_up_.setDecay(3052);
  bd_pulse_down_.setDelay(33);    // 1.0 ms
  bd_pulse_down_.setDecay(2709);
  bd_attack_fm_.setDelay(133);    // 4.0 ms
  bd_attack_fm_.setDecay(4091);
  bd_freq_ = (31 << 7);           // ~49 Hz fundamental
  bd_resonator_.setFrequency(static_cast<int16_t>(bd_freq_));
  bd_resonator_.setResonance(32768 - 128 - 420); // Tight club 808 decay
  bd_resonator_.setPunch(65535);
  bd_lp_coeff_ = 2800;
  bd_lp_state_ = 0;
  bd_env_peak_ = 0;

  // Peaks 808 HighHat @ 33.333 kHz
  for (int i = 0; i < 6; ++i) hh_phase_[i] = 0;
  hh_bp_.init();
  hh_bp_.setFrequency(104 << 7); // ~7.6 kHz bandpass center
  hh_bp_.setResonance(24000);
  hh_hp_.init();
  hh_hp_.setFrequency(108 << 7); // bright crispy HP coloration
  hh_hp_.setResonance(0);
  hh_vca_env_.init();
  hh_vca_env_.setDelay(0);
  hh_vca_env_.setDecay(4088); // snappy closed 808 hat

  waveform_ = WAVE_SAW;
  cutoff_pct_ = 48;
  reso_pct_ = 74;
  drive_pct_ = 35;
  master_fx_.init();

  scope_wr_ = 0;
  scope_decim_ = 0;
  for (int i = 0; i < 32; ++i) scope_ring_[i] = 0;
}

void AcidSynth::setSynthParams(uint8_t wave, uint8_t cutoff_pct, uint8_t reso_pct, uint8_t drive_pct) {
  waveform_ = wave;
  cutoff_pct_ = cutoff_pct;
  reso_pct_ = reso_pct;
  drive_pct_ = drive_pct;
}

void AcidSynth::setFxParams(uint8_t delay_pct,
                            uint8_t delay_div,
                            uint8_t reverb_pct,
                            uint8_t reverb_mode,
                            uint8_t duck_pct,
                            uint8_t dj_filter,
                            uint8_t fx_routing) {
  master_fx_.setParams(delay_pct, delay_div, reverb_pct, reverb_mode, duck_pct, dj_filter, fx_routing);
}

void AcidSynth::setStepPeriodTicks(uint32_t step_ticks_33k) {
  master_fx_.setStepPeriodTicks(step_ticks_33k);
}

void AcidSynth::triggerBass(int16_t semitones, bool slide, bool accent, uint16_t glide_ms) {
  const uint32_t target_inc = semitonesToPhaseInc(semitones) >> 8;
  bass_target_inc_q16_ = target_inc;

  if (!slide || glide_ms < 2U) {
    bass_inc_q16_ = target_inc;
    bass_sliding_ = false;
  } else {
    // At 33.333 kHz: tau_ticks ~= glide_ms * 15 (roughly 0.45 * glide_ms ms time constant)
    uint32_t tau_ticks = static_cast<uint32_t>(glide_ms) * 15U;
    if (tau_ticks < 2U) tau_ticks = 2U;
    uint32_t alpha = 65536U / tau_ticks;
    if (alpha < 6U) alpha = 6U;
    if (alpha > 32768U) alpha = 32768U;
    bass_glide_alpha_q16_ = alpha;
    bass_sliding_ = true;
  }

  if (!bass_gate_ || !slide) {
    flt_env_ = 32767;
    accent_amt_ = accent ? 32767 : 0;
    amp_env_ = accent ? 32767 : 25500;
  } else if (accent) {
    flt_env_ = 32767;
    accent_amt_ = 32767;
    amp_env_ = 32767;
  }
  bass_gate_ = true;
}

void AcidSynth::releaseBass() {
  bass_gate_ = false;
}

void AcidSynth::triggerKick() {
  bd_pulse_up_.trigger(static_cast<int32_t>(12 * 32768 * 0.72f));
  bd_pulse_down_.trigger(static_cast<int32_t>(-19662 * 0.72f));
  bd_attack_fm_.trigger(19000);
  bd_env_peak_ = 255;
  master_fx_.onKickTrigger();
}

void AcidSynth::triggerHat() {
  hh_vca_env_.trigger(32768 * 15);
}

void AcidSynth::copyScopeAndEnvs(int8_t out_scope[32],
                                 uint8_t &out_flt_env,
                                 uint8_t &out_kick_env,
                                 uint8_t &out_duck_env,
                                 uint8_t &out_limiter_gr) const {
  const uint8_t wr = scope_wr_;
  for (uint8_t i = 0; i < 32; ++i) {
    out_scope[i] = scope_ring_[(wr + i) & 31U];
  }
  int32_t fe = flt_env_ >> 7;
  if (fe < 0) fe = 0;
  if (fe > 255) fe = 255;
  out_flt_env = static_cast<uint8_t>(fe);
  out_kick_env = static_cast<uint8_t>(bd_env_peak_);
  out_duck_env = master_fx_.duckEnv8();
  out_limiter_gr = master_fx_.limiterGr8();
}

uint16_t FASTRUN AcidSynth::processSampleIsr(bool drop_active) {
  // 1. Pitch portamento for bass & sub oscillators
  if (bass_sliding_) {
    const int32_t diff = static_cast<int32_t>(bass_target_inc_q16_) - static_cast<int32_t>(bass_inc_q16_);
    bass_inc_q16_ = static_cast<uint32_t>(
        static_cast<int32_t>(bass_inc_q16_) +
        static_cast<int32_t>((static_cast<int64_t>(diff) * bass_glide_alpha_q16_) >> 16));
    if (diff > -16 && diff < 16) {
      bass_inc_q16_ = bass_target_inc_q16_;
      bass_sliding_ = false;
    }
  }

  const uint32_t inc = bass_inc_q16_ << 8;
  const uint32_t inc_shift16 = (inc >> 16) ? (inc >> 16) : 1U;
  const uint32_t old_phase = bass_phase_;
  bass_phase_ += inc;
  sub_phase_ += (inc >> 1);

  // 2. Mutable Braids-style PolyBLEP Saw / Square + Sub-Bass
  int32_t osc = 0;
  if (waveform_ == WAVE_SQUARE) {
    // 50% PolyBLEP square wave (exact Braids Discontinuity technique: [-24576..+24576])
    osc = (bass_phase_ < 0x80000000UL) ? 24576 : -24576;
    if (bass_phase_ < old_phase) {
      // Just passed rising edge at 0
      const uint32_t t = bass_phase_ / inc_shift16;
      osc += (nextBlepSample(t) * 3) >> 1;
    } else if (bass_phase_ >= (0xFFFFFFFFUL - inc)) {
      // Approaching rising edge at 0
      const uint32_t t = (0xFFFFFFFFUL - bass_phase_) / inc_shift16;
      osc += (thisBlepSample(t) * 3) >> 1;
    }
    if (old_phase < 0x80000000UL && bass_phase_ >= 0x80000000UL) {
      // Just passed falling edge at half-period
      const uint32_t t = (bass_phase_ - 0x80000000UL) / inc_shift16;
      osc -= (nextBlepSample(t) * 3) >> 1;
    } else if (bass_phase_ < 0x80000000UL && bass_phase_ >= (0x80000000UL - inc)) {
      // Approaching falling edge at half-period
      const uint32_t t = (0x80000000UL - bass_phase_) / inc_shift16;
      osc -= (thisBlepSample(t) * 3) >> 1;
    }
  } else {
    // PolyBLEP Sawtooth [-26000..+26000]
    int32_t saw = static_cast<int32_t>(bass_phase_ >> 16) - 32768;
    saw = (saw * 6) >> 3;
    if (bass_phase_ < old_phase) {
      const uint32_t t = bass_phase_ / inc_shift16;
      saw -= (nextBlepSample(t) * 3) >> 1;
    }
    if (bass_phase_ >= (0xFFFFFFFFUL - inc)) {
      const uint32_t dist = 0xFFFFFFFFUL - bass_phase_;
      const uint32_t t = dist / inc_shift16;
      saw -= (thisBlepSample(t) * 3) >> 1;
    }
    osc = saw;
  }

  // Subtle -1 octave square sub-oscillator for Acid House low-end weight
  const int32_t sub = (sub_phase_ < 0x80000000UL) ? 5200 : -5200;
  const int32_t drive_q8 = (static_cast<int32_t>(drive_pct_) * 256) / 100;
  osc = diodeDriveQ15(osc + ((sub * (128 + (drive_q8 >> 1))) >> 8), drive_q8);

  // 3. Bass envelopes (at 33.333 kHz -> shifts +1 compared to 16.666 kHz)
  if (bass_gate_) {
    const int32_t target_amp = (accent_amt_ > 1000) ? 31500 : 23500;
    amp_env_ += (target_amp - amp_env_) >> 7;
  } else {
    amp_env_ -= (amp_env_ >> 10) + (amp_env_ > 0 ? 1 : 0);
  }

  // Authentic 303 fast accent snap
  const int32_t flt_decay_shift = (accent_amt_ > 1000) ? 11 : 12;
  flt_env_ -= (flt_env_ >> flt_decay_shift);
  if (flt_env_ < 0) flt_env_ = 0;
  accent_amt_ -= (accent_amt_ >> 12);

  // 4. Nonlinear 4-stage Diode Ladder Filter (18/24 dB liquid squelch + HP feedback retains bass!)
  int32_t cutoff_q15 = static_cast<int32_t>(cutoff_pct_) * 165 +
                       ((flt_env_ * (14500 + (accent_amt_ >> 1))) >> 15);
  if (cutoff_q15 < 700) cutoff_q15 = 700;
  if (cutoff_q15 > 27000) cutoff_q15 = 27000;

  const int32_t reso_k = (static_cast<int32_t>(reso_pct_) * 1020) / 100 +
                         ((accent_amt_ * 180) >> 15); // Q8

  const int32_t fb_sat = softLimitQ15(lp4_);
  const int32_t fb_hp = fb_sat - fb_dc_;
  fb_dc_ += fb_hp >> 5; // prevents resonance from sucking out sub frequencies
  const int32_t inp = softLimitQ15(osc - ((fb_hp * reso_k) >> 8));

  lp1_ += ((inp - lp1_) * cutoff_q15) >> 15;
  lp2_ += ((lp1_ - lp2_) * cutoff_q15) >> 15;
  lp3_ += ((lp2_ - lp3_) * cutoff_q15) >> 15;
  lp4_ += ((lp3_ - lp4_) * cutoff_q15) >> 15;

  int32_t bass_out = ((lp3_ + lp4_) * amp_env_) >> 16; // 18-24dB blend!
  bass_out = diodeDriveQ15(bass_out, drive_q8 >> 1);

  // 5. Mutable Peaks 808 BassDrum
  int32_t excitation = 0;
  excitation += bd_pulse_up_.process();
  excitation += !bd_pulse_down_.done() ? 16384 : 0;
  excitation += bd_pulse_down_.process();
  bd_attack_fm_.process();
  bd_resonator_.setFrequency(static_cast<int16_t>(bd_freq_ + (bd_attack_fm_.done() ? 0 : (17 << 7))));
  const int32_t resonator_out = (excitation >> 4) + bd_resonator_.processBp(excitation);
  bd_lp_state_ += ((resonator_out - bd_lp_state_) * bd_lp_coeff_) >> 15;
  const int32_t kick_out = clipQ15(bd_lp_state_);
  if (bd_env_peak_ > 0) {
    // decay UI kick pulse slowly (~85ms)
    static uint8_t kick_ui_div = 0;
    if ((++kick_ui_div & 7U) == 0U && bd_env_peak_ > 0) {
      bd_env_peak_ = (bd_env_peak_ > 2) ? static_cast<uint16_t>(bd_env_peak_ - 2U) : 0U;
    }
  }

  // 6. Mutable Peaks 808 6-Oscillator Metallic HighHat @ 33.333 kHz
  hh_phase_[0] += 69579166UL;
  hh_phase_[1] += 103080245UL;
  hh_phase_[2] += 53344026UL;
  hh_phase_[3] += 78212136UL;
  hh_phase_[4] += 95349227UL;
  hh_phase_[5] += 135292822UL;

  int32_t hh_out = 0;
  const int32_t hh_env = hh_vca_env_.process() >> 4;
  if (hh_env > 4) {
    int32_t metal = 0;
    metal += static_cast<int32_t>(hh_phase_[0] >> 31);
    metal += static_cast<int32_t>(hh_phase_[1] >> 31);
    metal += static_cast<int32_t>(hh_phase_[2] >> 31);
    metal += static_cast<int32_t>(hh_phase_[3] >> 31);
    metal += static_cast<int32_t>(hh_phase_[4] >> 31);
    metal += static_cast<int32_t>(hh_phase_[5] >> 31);
    metal <<= 12;

    int32_t filtered_noise = hh_bp_.processBp(metal) + hh_bp_.processBp(metal);
    if (filtered_noise < 0) filtered_noise = 0;
    else if (filtered_noise > 32767) filtered_noise = 32767;

    const int32_t vca_noise = clipQ15((hh_env * filtered_noise) >> 14);
    hh_out = (hh_hp_.processHp(vca_noise) + hh_hp_.processHp(vca_noise)) << 1;
    hh_out = clipQ15(hh_out) >> 2; // crisp balanced mix level
  }

  // 7. Master FX Bus (Mutable Reverb + Synced Tape Delay + Kick Sidechain + DJ Filter + Limiter)
  const int32_t bass_bus = (bass_out * 3) >> 2;
  const int32_t drum_bus = ((kick_out * 3) >> 2) + hh_out;
  int32_t mix = master_fx_.processIsr(bass_bus, drum_bus, drop_active);

  if (++scope_decim_ >= 24U) {
    scope_decim_ = 0;
    int32_t s = mix >> 9; // [-64..+63]
    if (s > 63) s = 63;
    if (s < -64) s = -64;
    const uint8_t idx = scope_wr_;
    scope_ring_[idx] = static_cast<int8_t>(s);
    scope_wr_ = static_cast<uint8_t>((idx + 1U) & 31U);
  }

  // Map [-32767..+32767] -> ±1680 DAC counts centered on dac_zero_ (0.0V)
  int32_t dac = static_cast<int32_t>(dac_zero_) + ((mix * 1680) >> 15);
  if (dac < 0) dac = 0;
  if (dac > 4095) dac = 4095;
  return static_cast<uint16_t>(dac);
}

} // namespace acid_loop
