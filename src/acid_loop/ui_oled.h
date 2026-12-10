#pragma once

#include <stdint.h>
#include "acid_types.h"

namespace acid_loop {

class AcidEngine;

class UiOled {
public:
  void init(AcidEngine *engine);
  void renderBootSplash(bool capture_serial = false);

  void showToast(const char *label, int16_t val, int16_t min_val, int16_t max_val,
                 const char *value_str = nullptr);
  void showBadgeToast(const char *label, const char *status);

  // Live (visu) encoder mapping: SEQ = Mutate/Density, FLT = Cutoff/Reso
  enum LiveEditMode : uint8_t {
    LIVE_SEQ = 0,
    LIVE_FLT = 1
  };
  bool isFilterLive() const { return live_mode_ == LIVE_FLT; }
  uint8_t getLiveMode() const { return live_mode_; }
  void setLiveMode(uint8_t mode) {
    live_mode_ = (mode == LIVE_FLT) ? LIVE_FLT : LIVE_SEQ;
  }
  void toggleLiveMode() {
    live_mode_ = (live_mode_ == LIVE_FLT) ? LIVE_SEQ : LIVE_FLT;
  }

  bool isConfigOpen() const { return config_open_; }
  void setConfigOpen(bool open) {
    config_open_ = open;
    if (open) fx_rack_open_ = false;
  }
  void setConfigScrollCursor(uint8_t cursor);
  void toggleConfigOverlay();

  bool isFxRackOpen() const { return fx_rack_open_; }
  void setFxRackOpen(bool open) {
    fx_rack_open_ = open;
    if (open) config_open_ = false;
  }
  void toggleFxRack();

  // Config Overlay controls
  void onConfigScroll(int16_t delta);
  void onConfigAdjust(int16_t delta);
  void onConfigAction(); // Left encoder click inside Config Overlay

  // Master FX Rack controls
  void onFxScroll(int16_t delta); // Right turn: select pedal (DLY / VRB / DCK / DJF)
  void onFxAdjust(int16_t delta); // Left turn: adjust parameter
  void onFxAction();              // Left click: cycle division / room / kill filter

  // Call at ~60 FPS from main loop()
  void renderFrame();

  // Request next rendered OLED framebuffer (1024 SH1106 bytes) to be dumped once over USB Serial
  void requestSerialFramebufferDump() { dump_requested_ = true; }

private:
  void updatePhysics(const AcidUiSnapshot &snap, uint32_t dt_ms);

  void drawThemeMeltingRaver(const AcidUiSnapshot &snap, uint8_t *fb);
  void drawThemeCyberHighway(const AcidUiSnapshot &snap);
  void drawThemeOrbitalPulse(const AcidUiSnapshot &snap);
  void drawThemeClubStage(const AcidUiSnapshot &snap, uint8_t *fb);

  void drawStepPlayhead(const AcidUiSnapshot &snap, uint8_t *fb);
  void drawFloatingToast(uint32_t now_ms, uint8_t *fb);
  void drawConfigOverlay(const AcidUiSnapshot &snap, uint8_t *fb);
  void drawFxRack(const AcidUiSnapshot &snap, uint8_t *fb);
  void applyScanlineMelt(uint8_t *fb, int16_t amp_px, uint16_t phase);
  void emitSerialDump(const uint8_t *fb) const;

  AcidEngine *engine_ = nullptr;

  // Config & FX Rack modal states
  bool config_open_ = false;
  uint8_t config_cursor_ = 0;
  uint8_t config_scroll_ = 0;
  bool fx_rack_open_ = false;
  uint8_t fx_cursor_ = 0; // 0: DLY, 1: VRB, 2: DCK, 3: DJF
  uint8_t live_mode_ = LIVE_SEQ; // Visu encoder page: SEQ (Mut/Den) vs FLT (Cut/Res)
  bool dump_requested_ = false;

  // Toast HUD state
  bool toast_active_ = false;
  char toast_label_[12]{};
  char toast_value_str_[10]{};
  bool toast_has_bar_ = false;
  uint8_t toast_fill_px_ = 0;
  uint32_t toast_trigger_ms_ = 0;

  // Animation & beat-reactive state
  uint32_t last_frame_ms_ = 0;
  uint32_t last_kick_cnt_ = 0;
  uint32_t last_accent_cnt_ = 0;
  uint32_t last_step_cnt_ = 0;

  uint16_t kick_env_ms_ = 0;
  uint16_t accent_env_ms_ = 0;
  uint16_t melt_env_q8_ = 0;
  uint16_t speed_q8_ = 256; // slows down smoothly in 10s idle screensaver

  uint16_t phase_a_ = 0;
  uint16_t phase_b_ = 0;
  int16_t highway_curve_q8_ = 0;
  uint16_t highway_scroll_q8_ = 0;

  // Highway pillars (z depth 256..2048, 0 = inactive)
  struct Pillar {
    uint16_t z;
    int8_t side;
    uint8_t height_class;
  };
  Pillar pillars_[6]{};

  // Orbital sparks
  struct Spark {
    int16_t x_q4;
    int16_t y_q4;
    int16_t vx_q4;
    int16_t vy_q4;
    uint8_t life;
  };
  Spark sparks_[12]{};

  // Glitch rain for Melting Raver
  uint8_t rain_y_[8]{};
  uint32_t ui_rng_ = 0x9E3779B9UL;

  // Scratch framebuffer for scanline melt warp (1 KB)
  uint8_t warp_scratch_[1024]{};
};

} // namespace acid_loop
