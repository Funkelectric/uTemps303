#include <Arduino.h>
#include <EEPROM.h>
#include <string.h>

#include "TU_ADC.h"
#include "TU_config.h"
#include "TU_core.h"
#include "TU_digital_inputs.h"
#include "TU_gpio.h"
#include "TU_outputs.h"
#include "UI/ui_button.h"
#include "UI/ui_encoder.h"
#include "src/display.h"
#include "src/util_pagestorage.h"
#include "util/EEPROMStorage.h"

#include "acid_engine.h"
#include "acid_storage.h"
#include "ui_oled.h"

namespace TU {
enum EncoderConfig : uint32_t {
  ENCODER_CONFIG_NORMAL,
  ENCODER_CONFIG_R_REVERSED,
  ENCODER_CONFIG_L_REVERSED,
  ENCODER_CONFIG_LR_REVERSED,
  ENCODER_CONFIG_LAST
};

enum CalibrationFlags {
  CALIBRATION_FLAG_ENCODER_MASK = 0x3
};

struct CalibrationData {
  static constexpr uint32_t FOURCC = ::FOURCC<'C', 'A', 'L', 1>::value;

  OUTPUTS::CalibrationData dac;
  ADC::CalibrationData adc;

  uint8_t display_offset;
  uint32_t flags;
  uint32_t reserved0;
  uint32_t reserved1;

  EncoderConfig encoder_config() const {
    return static_cast<EncoderConfig>(flags & CALIBRATION_FLAG_ENCODER_MASK);
  }
};

using CalibrationStorage =
    PageStorage<EEPROMStorage, EEPROM_CALIBRATIONDATA_START, EEPROM_CALIBRATIONDATA_END, CalibrationData>;

CalibrationStorage calibration_storage;
CalibrationData calibration_data;

namespace CORE {
volatile bool app_isr_enabled = false;
volatile uint32_t ticks = 0;
} // namespace CORE
} // namespace TU

static const TU::CalibrationData kDefaultCalibration = {
  // DAC: -4V, -2V, 0V, +2V, +4V
  { { { 514, 1375, 2236, 3097, 3960 } } },
  // ADC: offset[4], pitch_cv_scale, pitch_cv_offset
  { { 2048, 2048, 2048, 2048 }, 0, 0 },
  SH1106_128x64_Driver::kDefaultOffset,
  TU_CALIBRATION_DEFAULT_FLAGS,
  0,
  0
};

static IntervalTimer core_timer;
static IntervalTimer ui_timer;

static UI::Button btn_up;
static UI::Button btn_down;
static UI::Button btn_enc_l;
static UI::Button btn_enc_r;
static UI::Encoder<encL1, encL2> enc_left;
static UI::Encoder<encR1, encR2> enc_right;

static acid_loop::AcidEngine g_engine;
static acid_loop::AcidStorage g_storage;
static acid_loop::UiOled g_ui;

// Lock-free UI input accumulators updated in 1 kHz UI timer ISR
static volatile int16_t s_enc_l_delta = 0;
static volatile int16_t s_enc_r_delta = 0;
static volatile bool s_btn_up_short = false;
static volatile bool s_btn_up_long = false;
static volatile bool s_btn_l_click = false;
static volatile bool s_btn_l_long = false;
static volatile bool s_btn_r_click = false;
static volatile bool s_btn_r_long = false;
static volatile bool s_drop_held = false;
static volatile bool s_drop_changed = false;

static uint32_t s_up_press_ms = 0;
static bool s_up_holding = false;
static bool s_up_long_fired = false;

static uint32_t s_l_press_ms = 0;
static bool s_l_holding = false;
static bool s_l_long_fired = false;

static uint32_t s_r_press_ms = 0;
static bool s_r_holding = false;
static bool s_r_long_fired = false;

static volatile uint8_t s_hal_div = 0;

static void FASTRUN core_timer_isr() {
  const uint8_t div = s_hal_div++;
  const bool hal_tick = ((div & 1U) == 0U);
  const bool oled_tick = ((div & 3U) == 0U);

  // Give 30 MHz SPI OLED DMA page transfers 120 us (8.333 kHz) so every 128-byte page finishes cleanly
  if (oled_tick) {
    display::Flush();
  }
  if (hal_tick) {
    TU::ADC::Scan_DMA();
  }

  TU::DigitalInputs::Scan();

  if (TU::CORE::app_isr_enabled) {
    g_engine.updateIsr();
  }

  TU::OUTPUTS::Update();

  if (oled_tick) {
    display::Update();
  }
  ++TU::CORE::ticks;
}

static void FASTRUN ui_timer_isr() {
  btn_up.Poll();
  btn_down.Poll();
  btn_enc_l.Poll();
  btn_enc_r.Poll();
  enc_left.Poll();
  enc_right.Poll();

  const uint32_t now = millis();

  // Top-Left (▲): Short press = Regen unlocked; Hold 1s = Lock/Freeze
  if (btn_up.just_pressed()) {
    s_up_holding = true;
    s_up_long_fired = false;
    s_up_press_ms = now;
  } else if (s_up_holding && btn_up.pressed() && !s_up_long_fired) {
    if (now - s_up_press_ms >= 1000UL) {
      s_up_long_fired = true;
      s_btn_up_long = true;
    }
  } else if (btn_up.released()) {
    if (s_up_holding && !s_up_long_fired) {
      s_btn_up_short = true;
    }
    s_up_holding = false;
  }

  // Top-Right (▼): Momentary DROP Mode
  if (btn_down.just_pressed()) {
    s_drop_held = true;
    s_drop_changed = true;
  } else if (btn_down.released()) {
    s_drop_held = false;
    s_drop_changed = true;
  }

  // Left encoder click (Hold Left 450 ms toggles Master FX Rack)
  // Right encoder click (Hold Right 450 ms toggles Filter-Live mode in visu)
  if (btn_enc_l.just_pressed()) {
    s_l_holding = true;
    s_l_long_fired = false;
    s_l_press_ms = now;
  } else if (s_l_holding && btn_enc_l.pressed() && !s_l_long_fired) {
    if (now - s_l_press_ms >= 450UL) {
      s_l_long_fired = true;
      s_btn_l_long = true;
    }
  } else if (btn_enc_l.released()) {
    if (s_l_holding && !s_l_long_fired) {
      s_btn_l_click = true;
    }
    s_l_holding = false;
  }
  if (btn_enc_r.just_pressed()) {
    s_r_holding = true;
    s_r_long_fired = false;
    s_r_press_ms = now;
  } else if (s_r_holding && btn_enc_r.pressed() && !s_r_long_fired) {
    if (now - s_r_press_ms >= 450UL) {
      s_r_long_fired = true;
      s_btn_r_long = true;
    }
  } else if (btn_enc_r.released()) {
    if (s_r_holding && !s_r_long_fired) {
      s_btn_r_click = true;
    }
    s_r_holding = false;
  }

  // Encoder turns
  const int32_t dl = enc_left.Read();
  if (dl != 0) {
    s_enc_l_delta = static_cast<int16_t>(s_enc_l_delta + dl);
  }
  const int32_t dr = enc_right.Read();
  if (dr != 0) {
    s_enc_r_delta = static_cast<int16_t>(s_enc_r_delta + dr);
  }
}

static void handle_serial_cmd() {
  while (Serial.available() > 0) {
    const int c = Serial.read();
    if (c == 'D') {
      g_ui.requestSerialFramebufferDump();
    } else if (c == 'S') {
      g_ui.renderBootSplash(true);
    } else if (c >= '0' && c <= '3') {
      acid_loop::AcidConfig cfg = g_engine.getConfig();
      cfg.theme = static_cast<uint8_t>(c - '0');
      g_engine.setConfig(cfg);
      g_ui.setConfigOpen(false);
    } else if (c == 'M') {
      g_ui.setConfigScrollCursor(3); // PRESET row highlight
      g_ui.setConfigOpen(true);
    } else if (c == 'N') {
      g_ui.setConfigOpen(false);
      g_ui.setFxRackOpen(false);
    } else if (c == 'F') {
      g_ui.setFxRackOpen(true);
    } else if (c == 'C') {
      g_ui.toggleLiveMode();
    } else if (c == 'B') {
      g_ui.showToast("MUTATE", 65, 0, 100);
    } else if (c == 'X') {
      g_engine.setDropHeld(true);
    } else if (c == 'x') {
      g_engine.setDropHeld(false);
    } else if (c == 'K') {
      g_engine.loadPreset(1); // Everybody 303
    } else if (c == 'R') {
      g_engine.loadPreset(0); // Random Gen
    }
  }
}

static void handle_inputs() {
  __disable_irq();
  const int16_t dl = s_enc_l_delta;
  const int16_t dr = s_enc_r_delta;
  const bool up_short = s_btn_up_short;
  const bool up_long = s_btn_up_long;
  const bool l_click = s_btn_l_click;
  const bool l_long = s_btn_l_long;
  const bool r_click = s_btn_r_click;
  const bool r_long = s_btn_r_long;
  const bool drop_chg = s_drop_changed;
  const bool drop_held = s_drop_held;

  s_enc_l_delta = 0;
  s_enc_r_delta = 0;
  s_btn_up_short = false;
  s_btn_up_long = false;
  s_btn_l_click = false;
  s_btn_l_long = false;
  s_btn_r_click = false;
  s_btn_r_long = false;
  s_drop_changed = false;
  __enable_irq();

  if (drop_chg) {
    g_engine.setDropHeld(drop_held);
    if (drop_held) {
      g_ui.showBadgeToast("DROP", "+12ST");
    } else {
      acid_loop::AcidUiSnapshot snap;
      g_engine.getSnapshot(snap);
      if (snap.drop_active) {
        g_ui.showBadgeToast("DROP", "SNAP->1");
      }
    }
  }

  if (up_short) {
    g_engine.regenerateUnlocked();
    g_ui.showBadgeToast("PATTERN", "REGEN");
    g_storage.markDirty();
  }

  if (up_long) {
    g_engine.toggleFreeze();
    const acid_loop::AcidConfig cfg = g_engine.getConfig();
    g_ui.showBadgeToast("PATTERN", cfg.pattern_frozen ? "LOCKED" : "LIVE");
    g_storage.markDirty();
  }

  if (l_long) {
    const bool was_fx = g_ui.isFxRackOpen();
    g_ui.toggleFxRack();
    if (was_fx) {
      g_storage.markDirty();
    }
  }

  if (r_long) {
    // Hold Right 450 ms in visu toggles SEQ (Mut/Den) <-> FLT (Cut/Res) live page.
    // Inside Config / FX Rack it is ignored so Right always stays scroll/select there.
    if (!g_ui.isConfigOpen() && !g_ui.isFxRackOpen()) {
      g_ui.toggleLiveMode();
      g_ui.showBadgeToast("LIVE", g_ui.isFilterLive() ? "FILTER" : "SEQ");
    }
  }

  if (r_click) {
    const bool was_modal = g_ui.isConfigOpen() || g_ui.isFxRackOpen();
    g_ui.toggleConfigOverlay();
    if (was_modal) {
      g_storage.markDirty();
    }
  }

  if (g_ui.isFxRackOpen()) {
    if (dr != 0) {
      g_ui.onFxScroll(dr);
    }
    if (dl != 0) {
      g_ui.onFxAdjust(dl);
      g_storage.markDirty();
    }
    if (l_click) {
      g_ui.onFxAction();
      g_storage.markDirty();
    }
  } else if (g_ui.isConfigOpen()) {
    if (dr != 0) {
      g_ui.onConfigScroll(dr);
    }
    if (dl != 0) {
      g_ui.onConfigAdjust(dl);
      g_storage.markDirty();
    }
    if (l_click) {
      g_ui.onConfigAction();
      g_storage.markDirty();
    }
  } else {
    // Visu live pages:
    //  - SEQ (default): L = Mutate, R = Density
    //  - FLT (Hold Right 450 ms, badge "FLT" top-left): L = Cutoff, R = Reso
    //  - Momentary: holding ▼ DROP always sweeps Cut/Res even in SEQ mode.
    const bool filter_live = g_ui.isFilterLive() || drop_held;
    if (filter_live) {
      if (dl != 0) {
        g_engine.adjustCutoff(dl);
        const acid_loop::AcidConfig cfg = g_engine.getConfig();
        g_ui.showToast("CUTOFF", cfg.synth_cutoff, 10, 100);
        g_storage.markDirty();
      }
      if (dr != 0) {
        g_engine.adjustReso(dr);
        const acid_loop::AcidConfig cfg = g_engine.getConfig();
        g_ui.showToast("RESO", cfg.synth_reso, 10, 95);
        g_storage.markDirty();
      }
    } else {
      if (dl != 0) {
        g_engine.adjustMutate(dl);
        const acid_loop::AcidConfig cfg = g_engine.getConfig();
        g_ui.showToast("MUTATE", cfg.mutate_prob, 0, 100);
        g_storage.markDirty();
      }
      if (dr != 0) {
        g_engine.adjustDensity(dr);
        const acid_loop::AcidConfig cfg = g_engine.getConfig();
        g_ui.showToast("DENSITY", cfg.density_pct, 0, 100);
        g_storage.markDirty();
      }
    }
    if (l_click) {
      g_engine.toggleKickMute();
      const acid_loop::AcidConfig cfg = g_engine.getConfig();
      g_ui.showBadgeToast("4/4 KICK", cfg.kick_muted ? "MUTED" : "ACTIVE");
      g_storage.markDirty();
    }
  }
}

void setup() {
  delay(50);
  NVIC_SET_PRIORITY(IRQ_PORTB, 0); // TR1 = pin 0 = PTB16
  TU::OUTPUTS::SPI_Init();

  memcpy(&TU::calibration_data, &kDefaultCalibration, sizeof(TU::calibration_data));
  TU::calibration_storage.Load(TU::calibration_data);

  TU::DigitalInputs::Init();
  TU::ADC::Init(&TU::calibration_data.adc);
  (void)ADC0_RA; // Clear calibration COCO before enabling DMA so channel order stays aligned
  TU::ADC::Init_DMA();
  ADC0_SC1A = 0x49; // Kick initial CV1 conversion at dma0 CITER=16, dma1 CITER=4
  TU::OUTPUTS::Init(&TU::calibration_data.dac);

  display::Init();
  display::AdjustOffset(TU::calibration_data.display_offset);

  TU::OUTPUTS::zero_all();
  TU::OUTPUTS::set_v_oct();

  btn_up.Init(but_top, TU_GPIO_BUTTON_PINMODE);
  btn_down.Init(but_bot, TU_GPIO_BUTTON_PINMODE);
  btn_enc_l.Init(butL, TU_GPIO_BUTTON_PINMODE);
  btn_enc_r.Init(butR, TU_GPIO_BUTTON_PINMODE);

  enc_left.Init(TU_GPIO_ENC_PINMODE);
  enc_right.Init(TU_GPIO_ENC_PINMODE);
  enc_left.reverse((TU::calibration_data.encoder_config() & TU::ENCODER_CONFIG_L_REVERSED) != 0);
  enc_right.reverse((TU::calibration_data.encoder_config() & TU::ENCODER_CONFIG_R_REVERSED) != 0);

  acid_loop::AcidConfig loaded_cfg = acid_loop::AcidStorage::defaultConfig();
  acid_loop::AcidStep loaded_pattern[32]{};
  const bool has_saved_pattern = g_storage.load(loaded_cfg, loaded_pattern);

  g_engine.init(&TU::calibration_data.dac, loaded_cfg);
  if (has_saved_pattern) {
    g_engine.setPattern(loaded_pattern);
  }

  g_ui.init(&g_engine);

  core_timer.begin(core_timer_isr, acid_loop::kAudioTimerUs); // 33.333 kHz audio / 16.666 kHz OLED
  core_timer.priority(TU_CORE_TIMER_PRIO);

  ui_timer.begin(ui_timer_isr, TU_UI_TIMER_RATE);
  ui_timer.priority(TU_UI_TIMER_PRIO);

  Serial.begin(115200);
  g_ui.renderBootSplash(false);

  TU::DigitalInputs::Clear();
  TU::CORE::app_isr_enabled = true;
}

void loop() {
  static uint32_t last_render_ms = 0;

  handle_serial_cmd();
  handle_inputs();

  const uint32_t now_ms = millis();
  if (now_ms - last_render_ms >= 16UL) { // ~60 FPS target
    last_render_ms = now_ms;
    g_ui.renderFrame();
  }

  if (g_storage.isReadyToSave()) {
    acid_loop::AcidStep pat[32];
    g_engine.getPattern(pat);
    g_storage.serviceSave(g_engine.getConfig(), pat);
  }
}
