#include <Arduino.h>
#include <string.h>
#include "ui_oled.h"
#include "acid_engine.h"
#include "acid_presets.h"
#include "sarmiento_logo.h"
#include "src/display.h"

namespace acid_loop {

namespace {

constexpr uint8_t kConfigItemCount = 15;
constexpr uint8_t kFxSlotCount = 4;
constexpr uint32_t kToastDurationMs = 1500UL;
constexpr uint32_t kIdleScreensaverMs = 10000UL;

// Curated signal-chain card orders matching MasterFx::processIsr()
constexpr uint8_t kFxChainOrder[FX_ROUTE_COUNT][kFxSlotCount] = {
  { FX_BLK_DLY, FX_BLK_VRB, FX_BLK_DCK, FX_BLK_DJF }, // FX_ROUTE_MASTER
  { FX_BLK_DJF, FX_BLK_DLY, FX_BLK_VRB, FX_BLK_DCK }, // FX_ROUTE_PRE_DJF
  { FX_BLK_VRB, FX_BLK_DLY, FX_BLK_DCK, FX_BLK_DJF }, // FX_ROUTE_VRB_DLY
  { FX_BLK_DCK, FX_BLK_DLY, FX_BLK_VRB, FX_BLK_DJF }  // FX_ROUTE_DRY_PUMP
};

const char *const kFxRouteLabels[FX_ROUTE_COUNT] = {
  "MASTER", "PRE-FLT", "VRB>DLY", "PUMP>FX"
};

const char *const kFxRouteHeaders[FX_ROUTE_COUNT] = {
  "MASTER FX", "FX:PREFLT", "FX:VRB>DL", "FX:PUMP>F"
};

// 256-entry fixed-point sine LUT scaled to [-256, +256]
const int16_t kSin256[256] = {
     0,    6,   13,   19,   25,   31,   38,   44,   50,   56,   62,   68,   74,   80,   86,   92,
    98,  104,  109,  115,  121,  126,  132,  137,  142,  147,  152,  157,  162,  167,  172,  177,
   181,  185,  190,  194,  198,  202,  206,  209,  213,  216,  220,  223,  226,  229,  231,  234,
   237,  239,  241,  243,  245,  247,  248,  250,  251,  252,  253,  254,  255,  255,  256,  256,
   256,  256,  256,  255,  255,  254,  253,  252,  251,  250,  248,  247,  245,  243,  241,  239,
   237,  234,  231,  229,  226,  223,  220,  216,  213,  209,  206,  202,  198,  194,  190,  185,
   181,  177,  172,  167,  162,  157,  152,  147,  142,  137,  132,  126,  121,  115,  109,  104,
    98,   92,   86,   80,   74,   68,   62,   56,   50,   44,   38,   31,   25,   19,   13,    6,
     0,   -6,  -13,  -19,  -25,  -31,  -38,  -44,  -50,  -56,  -62,  -68,  -74,  -80,  -86,  -92,
   -98, -104, -109, -115, -121, -126, -132, -137, -142, -147, -152, -157, -162, -167, -172, -177,
  -181, -185, -190, -194, -198, -202, -206, -209, -213, -216, -220, -223, -226, -229, -231, -234,
  -237, -239, -241, -243, -245, -247, -248, -250, -251, -252, -253, -254, -255, -255, -256, -256,
  -256, -256, -256, -255, -255, -254, -253, -252, -251, -250, -248, -247, -245, -243, -241, -239,
  -237, -234, -231, -229, -226, -223, -220, -216, -213, -209, -206, -202, -198, -194, -190, -185,
  -181, -177, -172, -167, -162, -157, -152, -147, -142, -137, -132, -126, -121, -115, -109, -104,
   -98,  -92,  -86,  -80,  -74,  -68,  -62,  -56,  -50,  -44,  -38,  -31,  -25,  -19,  -13,   -6
};

inline int16_t sinLut(uint8_t angle) {
  return kSin256[angle];
}

inline int16_t cosLut(uint8_t angle) {
  return kSin256[static_cast<uint8_t>(angle + 64U)];
}

// 16-node orbital coordinates around (64, 30) with rx=52, ry=22
const int8_t kOrbitalX[16] = {
  116, 112, 101, 84, 64, 44, 27, 16,
   12,  16,  27, 44, 64, 84, 101, 112
};
const int8_t kOrbitalY[16] = {
  30, 38, 46, 50, 52, 50, 46, 38,
  30, 22, 14, 10,  8, 10, 14, 22
};

inline void putPixelClipped(uint8_t *fb, int16_t x, int16_t y) {
  if (static_cast<uint16_t>(x) < 128U && static_cast<uint16_t>(y) < 64U) {
    fb[((y >> 3) << 7) + x] |= static_cast<uint8_t>(1U << (y & 7));
  }
}

inline void clearPixelClipped(uint8_t *fb, int16_t x, int16_t y) {
  if (static_cast<uint16_t>(x) < 128U && static_cast<uint16_t>(y) < 64U) {
    fb[((y >> 3) << 7) + x] &= static_cast<uint8_t>(~(1U << (y & 7)));
  }
}

void drawLineClipped(uint8_t *fb, int16_t x0, int16_t y0, int16_t x1, int16_t y1) {
  int16_t dx = (x1 > x0) ? (x1 - x0) : (x0 - x1);
  int16_t sx = (x0 < x1) ? 1 : -1;
  int16_t dy = (y1 > y0) ? (y0 - y1) : (y1 - y0);
  int16_t sy = (y0 < y1) ? 1 : -1;
  int16_t err = dx + dy;

  for (;;) {
    putPixelClipped(fb, x0, y0);
    if (x0 == x1 && y0 == y1) break;
    const int16_t e2 = 2 * err;
    if (e2 >= dy) {
      err += dy;
      x0 += sx;
    }
    if (e2 <= dx) {
      err += dx;
      y0 += sy;
    }
  }
}

void drawCircleClipped(uint8_t *fb, int16_t cx, int16_t cy, int16_t r) {
  int16_t x = r;
  int16_t y = 0;
  int16_t err = 1 - x;
  while (x >= y) {
    putPixelClipped(fb, cx + x, cy + y);
    putPixelClipped(fb, cx + y, cy + x);
    putPixelClipped(fb, cx - y, cy + x);
    putPixelClipped(fb, cx - x, cy + y);
    putPixelClipped(fb, cx - x, cy - y);
    putPixelClipped(fb, cx - y, cy - x);
    putPixelClipped(fb, cx + y, cy - x);
    putPixelClipped(fb, cx + x, cy - y);
    ++y;
    if (err < 0) {
      err += 2 * y + 1;
    } else {
      --x;
      err += 2 * (y - x) + 1;
    }
  }
}

void fillCircleClipped(uint8_t *fb, int16_t cx, int16_t cy, int16_t r) {
  for (int16_t dy = -r; dy <= r; ++dy) {
    for (int16_t dx = -r; dx <= r; ++dx) {
      if (dx * dx + dy * dy <= r * r) {
        putPixelClipped(fb, cx + dx, cy + dy);
      }
    }
  }
}

void drawEllipseClipped(uint8_t *fb, int16_t cx, int16_t cy, int16_t rx, int16_t ry) {
  for (uint16_t a = 0; a < 256U; a += 4U) {
    const int16_t x0 = cx + ((cosLut(static_cast<uint8_t>(a)) * rx) >> 8);
    const int16_t y0 = cy + ((sinLut(static_cast<uint8_t>(a)) * ry) >> 8);
    const int16_t x1 = cx + ((cosLut(static_cast<uint8_t>(a + 4U)) * rx) >> 8);
    const int16_t y1 = cy + ((sinLut(static_cast<uint8_t>(a + 4U)) * ry) >> 8);
    drawLineClipped(fb, x0, y0, x1, y1);
  }
}

void drawStarburst(uint8_t *fb, int16_t cx, int16_t cy, int16_t r) {
  drawLineClipped(fb, cx - r, cy, cx + r, cy);
  drawLineClipped(fb, cx, cy - r, cx, cy + r);
  const int16_t d = (r * 3) / 4;
  drawLineClipped(fb, cx - d, cy - d, cx + d, cy + d);
  drawLineClipped(fb, cx - d, cy + d, cx + d, cy - d);
}

void formatUIntSuffix(char *out, size_t cap, uint32_t v, const char *suffix) {
  char tmp[12];
  size_t n = 0;
  do {
    tmp[n++] = static_cast<char>('0' + (v % 10UL));
    v /= 10UL;
  } while (v > 0UL && n < sizeof(tmp));

  size_t pos = 0;
  while (n > 0U && pos + 1U < cap) {
    out[pos++] = tmp[--n];
  }
  if (suffix) {
    while (*suffix && pos + 1U < cap) {
      out[pos++] = *suffix++;
    }
  }
  out[pos] = '\0';
}

void drawRoundedBox(uint8_t *fb, int16_t x, int16_t y, int16_t w, int16_t h, bool fill_black) {
  if (fill_black) {
    graphics.clearRect(x + 1, y + 1, w - 2, h - 2);
  }
  graphics.drawHLine(x + 2, y, w - 4);
  graphics.drawHLine(x + 2, y + h - 1, w - 4);
  graphics.drawVLine(x, y + 2, h - 4);
  graphics.drawVLine(x + w - 1, y + 2, h - 4);
  putPixelClipped(fb, x + 1, y + 1);
  putPixelClipped(fb, x + w - 2, y + 1);
  putPixelClipped(fb, x + 1, y + h - 2);
  putPixelClipped(fb, x + w - 2, y + h - 2);
}

void drawAudioScopeRibbon(uint8_t *fb, const int8_t samples[32], int16_t center_y, int16_t amp_scale) {
  int16_t prev_x = 0;
  int16_t prev_y = center_y + ((static_cast<int16_t>(samples[0]) * amp_scale) >> 6);
  for (uint8_t i = 1; i < 32U; ++i) {
    const int16_t x = static_cast<int16_t>(i) * 4 + 2;
    int16_t y = center_y + ((static_cast<int16_t>(samples[i]) * amp_scale) >> 6);
    if (y < 4) y = 4;
    if (y > 59) y = 59;
    drawLineClipped(fb, prev_x, prev_y, x, y);
    prev_x = x;
    prev_y = y;
  }
}

} // namespace

void UiOled::init(AcidEngine *engine) {
  engine_ = engine;
  last_frame_ms_ = millis();
  config_open_ = false;
  fx_rack_open_ = false;
  config_cursor_ = 0;
  config_scroll_ = 0;
  fx_cursor_ = 0;
  live_mode_ = LIVE_SEQ;
  toast_active_ = false;
  dump_requested_ = false;
  speed_q8_ = 256;

  for (uint8_t i = 0; i < 8; ++i) {
    rain_y_[i] = static_cast<uint8_t>((i * 7U) & 63U);
  }
  memset(pillars_, 0, sizeof(pillars_));
  memset(sparks_, 0, sizeof(sparks_));
}

void UiOled::emitSerialDump(const uint8_t *fb) const {
  static const char kHex[] = "0123456789ABCDEF";
  Serial.print("ACIDFB:");
  for (uint16_t i = 0; i < 1024U; ++i) {
    const uint8_t b = fb[i];
    Serial.write(kHex[b >> 4]);
    Serial.write(kHex[b & 0x0FU]);
  }
  Serial.println();
}

void UiOled::renderBootSplash(bool capture_serial) {
  const uint32_t start_ms = millis();
  const uint32_t kSplashDurationMs = capture_serial ? 50UL : 1400UL;
  constexpr uint32_t kRevealMs = 320UL;
  bool dumped = false;

  while (millis() - start_ms <= kSplashDurationMs) {
    const uint32_t elapsed = capture_serial ? kRevealMs : (millis() - start_ms);

    if (display::frame_buffer.writeable()) {
      uint8_t *fb = display::frame_buffer.writeable_frame();
      graphics.Begin(fb, true);

      // 1. Top M3 pill (y = 2..12): inverted white capsule with black "ACID-LOOP" text
      const char *pill_txt = "ACID-LOOP";
      const int16_t pw = 9 * 6 + 8; // 62 px
      const int16_t px = (128 - pw) >> 1;
      graphics.drawStr(px + 4, 4, pill_txt);
      graphics.invertRect(px + 1, 2, pw - 2, 11);
      graphics.drawVLine(px, 3, 9);
      graphics.drawVLine(px + pw - 1, 3, 9);
      clearPixelClipped(fb, px + 1, 2);
      clearPixelClipped(fb, px + pw - 2, 2);
      clearPixelClipped(fb, px + 1, 12);
      clearPixelClipped(fb, px + pw - 2, 12);

      for (int16_t dx = 12; dx < px - 3; dx += 4) {
        graphics.drawHLine(dx, 7, 2);
      }
      for (int16_t dx = px + pw + 3; dx < 116; dx += 4) {
        graphics.drawHLine(dx, 7, 2);
      }

      // 2. Sarmiento 96x21 wordmark (y = 16..36)
      const uint8_t logo_x = (128 - SARMIENTO_LOGO_W) >> 1;
      const uint8_t logo_y = 16;
      const uint8_t bpr = SARMIENTO_LOGO_W >> 3;
      const uint8_t reveal_w = (elapsed >= kRevealMs)
                                   ? SARMIENTO_LOGO_W
                                   : static_cast<uint8_t>((elapsed * SARMIENTO_LOGO_W) / kRevealMs);
      for (uint8_t row = 0; row < SARMIENTO_LOGO_H; ++row) {
        for (uint8_t bx = 0; bx < bpr; ++bx) {
          const uint8_t byte_val = kSarmientoLogoBitmap[static_cast<uint16_t>(row) * bpr + bx];
          if (byte_val == 0U) continue;
          for (uint8_t bit = 0; bit < 8; ++bit) {
            const uint8_t lx = static_cast<uint8_t>((bx << 3) + bit);
            if (lx < reveal_w && (byte_val & (1U << (7U - bit)))) {
              putPixelClipped(fb, logo_x + lx, logo_y + row);
            }
          }
        }
      }

      // 3. Mid zone (y = 40..47): "AUDIO BAZAR" with flanking rules
      const char *sub_txt = "AUDIO BAZAR";
      const int16_t sw = 11 * 6;
      const int16_t sx = (128 - sw) >> 1;
      graphics.drawStr(sx, 40, sub_txt);
      graphics.drawHLine(12, 43, sx - 16);
      graphics.drawHLine(sx + sw + 4, 43, 116 - (sx + sw + 4));

      // 4. Dotted divider + version · target (y = 50..60)
      for (int16_t dx = 12; dx <= 116; dx += 3) {
        putPixelClipped(fb, dx, 50);
      }
      const char *ver_txt = "v2.3.0";
      const char *hw_txt = "uTEMPS 303";
      const int16_t vw = 6 * 6;
      const int16_t hw = 10 * 6;
      const int16_t total_w = vw + 10 + hw;
      const int16_t vx = (128 - total_w) >> 1;
      graphics.drawStr(vx, 54, ver_txt);
      graphics.drawRect(vx + vw + 4, 57, 2, 2);
      graphics.drawStr(vx + vw + 10, 54, hw_txt);

      if (capture_serial && !dumped) {
        emitSerialDump(fb);
        dumped = true;
      }

      graphics.End();
      display::frame_buffer.written();
      if (capture_serial && dumped) break;
    }
    delay(16);
  }
}

void UiOled::showToast(const char *label, int16_t val, int16_t min_val, int16_t max_val,
                       const char *value_str) {
  strncpy(toast_label_, label, sizeof(toast_label_) - 1);
  toast_label_[sizeof(toast_label_) - 1] = '\0';

  if (value_str) {
    strncpy(toast_value_str_, value_str, sizeof(toast_value_str_) - 1);
    toast_value_str_[sizeof(toast_value_str_) - 1] = '\0';
  } else {
    const int16_t clamped_v = (val < 0) ? 0 : val;
    formatUIntSuffix(toast_value_str_, sizeof(toast_value_str_), static_cast<uint32_t>(clamped_v), "%");
  }

  int32_t span = static_cast<int32_t>(max_val) - static_cast<int32_t>(min_val);
  if (span <= 0) span = 1;
  int32_t norm = ((static_cast<int32_t>(val) - static_cast<int32_t>(min_val)) * 32) / span;
  if (norm < 0) norm = 0;
  if (norm > 32) norm = 32;
  toast_fill_px_ = static_cast<uint8_t>(norm);
  toast_has_bar_ = true;
  toast_active_ = true;
  toast_trigger_ms_ = millis();
}

void UiOled::showBadgeToast(const char *label, const char *status) {
  strncpy(toast_label_, label, sizeof(toast_label_) - 1);
  toast_label_[sizeof(toast_label_) - 1] = '\0';
  strncpy(toast_value_str_, status, sizeof(toast_value_str_) - 1);
  toast_value_str_[sizeof(toast_value_str_) - 1] = '\0';
  toast_has_bar_ = false;
  toast_active_ = true;
  toast_trigger_ms_ = millis();
}

void UiOled::setConfigScrollCursor(uint8_t cursor) {
  if (cursor >= kConfigItemCount) cursor = kConfigItemCount - 1U;
  config_cursor_ = cursor;
  if (config_cursor_ < config_scroll_) {
    config_scroll_ = config_cursor_;
  } else if (config_cursor_ >= config_scroll_ + 4U) {
    config_scroll_ = config_cursor_ - 3U;
  }
}

void UiOled::toggleConfigOverlay() {
  if (fx_rack_open_) {
    fx_rack_open_ = false;
    config_open_ = false;
    return;
  }
  config_open_ = !config_open_;
}

void UiOled::toggleFxRack() {
  fx_rack_open_ = !fx_rack_open_;
  if (fx_rack_open_) {
    config_open_ = false;
  }
}

void UiOled::onFxScroll(int16_t delta) {
  if (!fx_rack_open_ || delta == 0) return;
  int16_t next = static_cast<int16_t>(fx_cursor_) + (delta > 0 ? 1 : -1);
  if (next < 0) next = 0;
  if (next >= kFxSlotCount) next = kFxSlotCount - 1;
  fx_cursor_ = static_cast<uint8_t>(next);
}

void UiOled::onFxAdjust(int16_t delta) {
  if (!fx_rack_open_ || !engine_ || delta == 0) return;
  AcidConfig cfg = engine_->getConfig();
  const uint8_t route = (cfg.fx_routing < FX_ROUTE_COUNT) ? cfg.fx_routing : FX_ROUTE_MASTER;
  const uint8_t blk = kFxChainOrder[route][fx_cursor_ < kFxSlotCount ? fx_cursor_ : 0U];
  const int16_t step = delta * 4;
  switch (blk) {
    case FX_BLK_DLY: { // Tape Delay wet/fb
      int16_t v = static_cast<int16_t>(cfg.fx_delay) + step;
      if (v < 0) v = 0;
      if (v > 100) v = 100;
      cfg.fx_delay = static_cast<uint8_t>(v);
      break;
    }
    case FX_BLK_VRB: { // Mutable Reverb wet
      int16_t v = static_cast<int16_t>(cfg.fx_reverb) + step;
      if (v < 0) v = 0;
      if (v > 100) v = 100;
      cfg.fx_reverb = static_cast<uint8_t>(v);
      break;
    }
    case FX_BLK_DCK: { // Kick Sidechain Pump
      int16_t v = static_cast<int16_t>(cfg.fx_duck) + step;
      if (v < 0) v = 0;
      if (v > 100) v = 100;
      cfg.fx_duck = static_cast<uint8_t>(v);
      break;
    }
    case FX_BLK_DJF: { // DJ Wash Filter (0..100, 50 = FLAT)
      int16_t v = static_cast<int16_t>(cfg.fx_dj_filter) + delta * 3;
      if (v < 0) v = 0;
      if (v > 100) v = 100;
      cfg.fx_dj_filter = static_cast<uint8_t>(v);
      break;
    }
    default:
      break;
  }
  engine_->setConfig(cfg);
}

void UiOled::onFxAction() {
  if (!fx_rack_open_ || !engine_) return;
  AcidConfig cfg = engine_->getConfig();
  const uint8_t route = (cfg.fx_routing < FX_ROUTE_COUNT) ? cfg.fx_routing : FX_ROUTE_MASTER;
  const uint8_t blk = kFxChainOrder[route][fx_cursor_ < kFxSlotCount ? fx_cursor_ : 0U];
  switch (blk) {
    case FX_BLK_DLY: // Cycle delay sync division
      cfg.fx_delay_div = static_cast<uint8_t>((cfg.fx_delay_div + 1U) % DLY_COUNT);
      break;
    case FX_BLK_VRB: // Toggle Chamber / Warehouse space
      cfg.fx_reverb_mode = (cfg.fx_reverb_mode == VERB_WAREHSE) ? VERB_CHAMBER : VERB_WAREHSE;
      break;
    case FX_BLK_DCK: // Cycle pump presets (0 -> 45 -> 85)
      cfg.fx_duck = (cfg.fx_duck < 20U) ? 45U : ((cfg.fx_duck < 70U) ? 85U : 0U);
      break;
    case FX_BLK_DJF: // Quick Filter Kill -> FLAT 50!
      cfg.fx_dj_filter = 50U;
      break;
    default:
      break;
  }
  engine_->setConfig(cfg);
}

void UiOled::onConfigScroll(int16_t delta) {
  if (!config_open_ || delta == 0) return;

  int16_t next = static_cast<int16_t>(config_cursor_) + (delta > 0 ? 1 : -1);
  if (next < 0) next = 0;
  if (next >= kConfigItemCount) next = kConfigItemCount - 1;
  setConfigScrollCursor(static_cast<uint8_t>(next));
}

void UiOled::onConfigAdjust(int16_t delta) {
  if (!config_open_ || !engine_ || delta == 0) return;

  AcidConfig cfg = engine_->getConfig();
  const int16_t step = (delta > 0) ? 1 : -1;

  switch (config_cursor_) {
    case 0: // Open Master FX Rack
      setFxRackOpen(true);
      return;
    case 1: // Curated FX Chain Routing
      cfg.fx_routing = static_cast<uint8_t>((cfg.fx_routing + FX_ROUTE_COUNT + step) % FX_ROUTE_COUNT);
      engine_->setConfig(cfg);
      break;
    case 2: // Theme
      cfg.theme = static_cast<uint8_t>((cfg.theme + THEME_COUNT + step) % THEME_COUNT);
      engine_->setConfig(cfg);
      break;
    case 3: { // Preset (0 = Random Gen, 1..7 = ML-303 Charts)
      const uint8_t next_preset = static_cast<uint8_t>((cfg.preset + PRESET_COUNT + step) % PRESET_COUNT);
      engine_->loadPreset(next_preset);
      break;
    }
    case 4: // Scale
      cfg.scale = static_cast<uint8_t>((cfg.scale + SCALE_COUNT + step) % SCALE_COUNT);
      engine_->setConfig(cfg);
      break;
    case 5: // Root
      cfg.root_note = static_cast<uint8_t>((cfg.root_note + 12 + step) % 12);
      engine_->setConfig(cfg);
      break;
    case 6: { // Step Length (1..32)
      int16_t v = static_cast<int16_t>(cfg.step_length) + step;
      if (v < 1) v = 1;
      if (v > 32) v = 32;
      cfg.step_length = static_cast<uint8_t>(v);
      engine_->setConfig(cfg);
      break;
    }
    case 7: { // Swing
      int16_t v = static_cast<int16_t>(cfg.swing_pct) + delta;
      if (v < 50) v = 50;
      if (v > 70) v = 70;
      cfg.swing_pct = static_cast<uint8_t>(v);
      engine_->setConfig(cfg);
      break;
    }
    case 8: { // Glide ms
      int16_t v = static_cast<int16_t>(cfg.glide_ms) + delta * 5;
      if (v < 5) v = 5;
      if (v > 250) v = 250;
      cfg.glide_ms = static_cast<uint8_t>(v);
      engine_->setConfig(cfg);
      break;
    }
    case 9: { // Internal BPM
      int16_t v = static_cast<int16_t>(cfg.internal_bpm) + delta;
      if (v < 60) v = 60;
      if (v > 200) v = 200;
      cfg.internal_bpm = static_cast<uint8_t>(v);
      engine_->setConfig(cfg);
      break;
    }
    case 10: // Sync Mode (AUTO / EXT TR1 / INTERNAL / PAUSED)
      cfg.sync_mode = static_cast<uint8_t>((cfg.sync_mode + SYNC_COUNT + step) % SYNC_COUNT);
      engine_->setConfig(cfg);
      break;
    case 11: // Synth Waveform (SAW / SQUARE)
      cfg.synth_wave = (cfg.synth_wave == WAVE_SAW) ? WAVE_SQUARE : WAVE_SAW;
      engine_->setConfig(cfg);
      break;
    case 12: { // Synth Filter Cutoff
      int16_t v = static_cast<int16_t>(cfg.synth_cutoff) + delta * 2;
      if (v < 10) v = 10;
      if (v > 100) v = 100;
      cfg.synth_cutoff = static_cast<uint8_t>(v);
      engine_->setConfig(cfg);
      break;
    }
    case 13: { // Synth Filter Resonance
      int16_t v = static_cast<int16_t>(cfg.synth_reso) + delta * 2;
      if (v < 10) v = 10;
      if (v > 95) v = 95;
      cfg.synth_reso = static_cast<uint8_t>(v);
      engine_->setConfig(cfg);
      break;
    }
    case 14: { // Synth Overdrive + Sub Weight
      int16_t v = static_cast<int16_t>(cfg.synth_drive) + delta * 5;
      if (v < 0) v = 0;
      if (v > 100) v = 100;
      cfg.synth_drive = static_cast<uint8_t>(v);
      engine_->setConfig(cfg);
      break;
    }
    default:
      break;
  }
}

void UiOled::onConfigAction() {
  if (!config_open_ || !engine_) return;

  if (config_cursor_ == 0U) {
    setFxRackOpen(true);
    return;
  }

  if (config_cursor_ == 3U) {
    const AcidConfig cfg = engine_->getConfig();
    engine_->loadPreset(cfg.preset);
    return;
  }

  if (config_cursor_ == 1U || config_cursor_ == 10U || config_cursor_ == 11U) {
    onConfigAdjust(1);
  }
}

void UiOled::updatePhysics(const AcidUiSnapshot &snap, uint32_t dt_ms) {
  // Smoothly transition into ambient idle screensaver after 10s with no clock
  const bool idle = (snap.idle_clock_ms >= kIdleScreensaverMs);
  const uint16_t target_speed = idle ? 36U : 256U;
  if (speed_q8_ < target_speed) {
    uint16_t next = speed_q8_ + static_cast<uint16_t>(dt_ms >> 1) + 1U;
    speed_q8_ = (next > target_speed) ? target_speed : next;
  } else if (speed_q8_ > target_speed) {
    uint16_t step_down = static_cast<uint16_t>(dt_ms >> 3) + 1U;
    speed_q8_ = (speed_q8_ > target_speed + step_down) ? (speed_q8_ - step_down) : target_speed;
  }

  const uint16_t scaled_dt = static_cast<uint16_t>((dt_ms * speed_q8_) >> 8);
  phase_a_ += static_cast<uint16_t>(scaled_dt * (2U + (snap.effective_mutate >> 4)));
  phase_b_ += static_cast<uint16_t>(scaled_dt * 3U);

  // Kick envelope (120 ms decay)
  if (snap.kick_counter != last_kick_cnt_) {
    last_kick_cnt_ = snap.kick_counter;
    kick_env_ms_ = 120U;
  } else if (kick_env_ms_ > dt_ms) {
    kick_env_ms_ -= static_cast<uint16_t>(dt_ms);
  } else {
    kick_env_ms_ = 0U;
  }

  // Accent envelope (160 ms decay) + orbital sparks
  if (snap.accent_counter != last_accent_cnt_) {
    last_accent_cnt_ = snap.accent_counter;
    accent_env_ms_ = 160U;

    for (uint8_t i = 0; i < 10; ++i) {
      ui_rng_ ^= ui_rng_ << 13;
      ui_rng_ ^= ui_rng_ >> 17;
      ui_rng_ ^= ui_rng_ << 5;
      const uint8_t ang = static_cast<uint8_t>((i * 25U) + (ui_rng_ & 0x0FU));
      const int16_t spd = static_cast<int16_t>(10 + ((ui_rng_ >> 8) & 0x0FU));
      sparks_[i].x_q4 = 64 << 4;
      sparks_[i].y_q4 = 30 << 4;
      sparks_[i].vx_q4 = static_cast<int16_t>((cosLut(ang) * spd) >> 8);
      sparks_[i].vy_q4 = static_cast<int16_t>((sinLut(ang) * spd) >> 8);
      sparks_[i].life = 28U;
    }
  } else if (accent_env_ms_ > dt_ms) {
    accent_env_ms_ -= static_cast<uint16_t>(dt_ms);
  } else {
    accent_env_ms_ = 0U;
  }

  // Slide melt envelope
  const uint16_t target_melt = snap.current_slide ? 256U : 0U;
  if (melt_env_q8_ < target_melt) {
    melt_env_q8_ = static_cast<uint16_t>(melt_env_q8_ + 64U);
    if (melt_env_q8_ > 256U) melt_env_q8_ = 256U;
  } else if (melt_env_q8_ > target_melt) {
    melt_env_q8_ = (melt_env_q8_ > 28U) ? static_cast<uint16_t>(melt_env_q8_ - 28U) : 0U;
  }

  // Highway curve + scroll synced to BPM/step period
  const uint16_t period = (snap.step_period_ms < 40U) ? 120U : snap.step_period_ms;
  highway_scroll_q8_ += static_cast<uint16_t>((scaled_dt * 128U) / period);

  const int16_t target_curve = snap.current_slide
                                   ? (((snap.current_step & 0x02U) ? 1 : -1) * 24)
                                   : 0;
  highway_curve_q8_ += static_cast<int16_t>((target_curve * 16 - highway_curve_q8_) >> 3);

  // Spawn highway pillars on active notes
  if (snap.step_counter != last_step_cnt_) {
    last_step_cnt_ = snap.step_counter;
    if (snap.current_gate) {
      for (uint8_t i = 0; i < 6; ++i) {
        if (pillars_[i].z == 0U) {
          pillars_[i].z = 256U;
          pillars_[i].side = (snap.current_step & 0x01U) ? 1 : -1;
          pillars_[i].height_class = static_cast<uint8_t>(1 + (snap.step_notes[snap.current_step] % 3U));
          break;
        }
      }
    }
    for (uint8_t i = 0; i < 8; ++i) {
      rain_y_[i] = static_cast<uint8_t>((rain_y_[i] + 5U + (i & 3U)) & 63U);
    }
  }

  const uint16_t z_step = static_cast<uint16_t>((scaled_dt * 14U) + 1U);
  for (uint8_t i = 0; i < 6; ++i) {
    if (pillars_[i].z > 0U) {
      pillars_[i].z += z_step;
      if (pillars_[i].z > 2200U) {
        pillars_[i].z = 0U;
      }
    }
  }

  for (uint8_t i = 0; i < 12; ++i) {
    if (sparks_[i].life > 0U) {
      sparks_[i].x_q4 += sparks_[i].vx_q4;
      sparks_[i].y_q4 += sparks_[i].vy_q4;
      sparks_[i].vy_q4 += 1;
      --sparks_[i].life;
    }
  }
}

void UiOled::applyScanlineMelt(uint8_t *fb, int16_t amp_px, uint16_t phase) {
  if (amp_px <= 0) return;
  memcpy(warp_scratch_, fb, 1024U);
  memset(fb, 0, 1024U);

  for (uint8_t y = 0; y < 61U; ++y) {
    const uint8_t lut_idx = static_cast<uint8_t>((y * 10U + (phase >> 2)) & 0xFFU);
    const int16_t dx = (sinLut(lut_idx) * amp_px) >> 8;
    const uint8_t page = y >> 3;
    const uint8_t bit = static_cast<uint8_t>(1U << (y & 7U));
    const uint16_t row_base = static_cast<uint16_t>(page) << 7;

    for (int16_t x = 0; x < 128; ++x) {
      const int16_t sx = x - dx;
      if (static_cast<uint16_t>(sx) < 128U) {
        if (warp_scratch_[row_base + sx] & bit) {
          fb[row_base + x] |= bit;
        }
      }
    }
  }
}

void UiOled::drawThemeMeltingRaver(const AcidUiSnapshot &snap, uint8_t *fb) {
  // Squash-and-stretch vertical bounce on kick (±4 px driven by kick envelope)
  const int16_t kick_px = static_cast<int16_t>((kick_env_ms_ * 3U) / 120U) +
                          static_cast<int16_t>(snap.kick_env_8 >> 7);
  const int16_t rx = 25 + (kick_px >> 1);
  const int16_t ry = 23 - (kick_px > 4 ? 4 : kick_px);
  const int16_t cx = 64;
  const int16_t cy = 30 + (kick_px > 4 ? 4 : kick_px);

  int16_t jx = 0;
  int16_t jy = 0;
  if (snap.effective_mutate > 60U) {
    jx = ((phase_a_ & 0x08U) ? 1 : -1);
    jy = ((phase_b_ & 0x10U) ? 1 : 0);
  }

  // Side miniature audio scope wings reflecting audio intensity on Out 4
  const int16_t wing_h = 4 + (snap.flt_env_8 >> 4);
  for (uint8_t i = 0; i < 6; ++i) {
    const int16_t sL = abs(static_cast<int16_t>(snap.scope_samples[i])) >> 2;
    const int16_t sR = abs(static_cast<int16_t>(snap.scope_samples[26 + i])) >> 2;
    const int16_t barL = (sL > wing_h) ? wing_h : sL;
    const int16_t barR = (sR > wing_h) ? wing_h : sR;
    graphics.drawVLine(4 + i * 3, 30 - barL, (barL * 2) + 1);
    graphics.drawVLine(108 + i * 3, 30 - barR, (barR * 2) + 1);
  }

  // Acid face outline (double-thickness retro 1-bit look)
  drawEllipseClipped(fb, cx, cy, rx, ry);
  drawEllipseClipped(fb, cx, cy, rx - 1, ry - 1);

  // Rave wrap-around sunglasses (fly upward in Drop Mode!)
  const int16_t glass_y = cy - 6 + jy - (snap.drop_active ? 8 : 0);
  const int16_t gx_l = cx - 19 + jx;
  const int16_t gx_r = cx + 3 + jx;
  graphics.drawRect(gx_l, glass_y, 16, 9);
  graphics.drawRect(gx_r, glass_y, 16, 9);
  graphics.drawHLine(cx - 3 + jx, glass_y + 2, 6);
  graphics.drawHLine(cx - 3 + jx, glass_y + 3, 6);
  drawLineClipped(fb, gx_l - 4, glass_y + 2, gx_l, glass_y + 3);
  drawLineClipped(fb, gx_r + 16, glass_y + 3, gx_r + 20, glass_y + 2);
  clearPixelClipped(fb, gx_l + 3, glass_y + 2);
  clearPixelClipped(fb, gx_l + 4, glass_y + 3);
  clearPixelClipped(fb, gx_l + 5, glass_y + 4);
  clearPixelClipped(fb, gx_r + 3, glass_y + 2);
  clearPixelClipped(fb, gx_r + 4, glass_y + 3);
  clearPixelClipped(fb, gx_r + 5, glass_y + 4);

  if (accent_env_ms_ > 40U) {
    drawStarburst(fb, gx_l - 3, glass_y - 2, 5);
    drawStarburst(fb, gx_r + 19, glass_y - 2, 5);
  }

  // Mouth: wide shocked O in Drop Mode, grinning acid smile with subtle filter-open vibrato
  const int16_t mouth_y = cy + 9;
  if (snap.drop_active) {
    drawEllipseClipped(fb, cx, mouth_y, 7, 7);
    drawEllipseClipped(fb, cx, mouth_y, 6, 6);
  } else {
    const int16_t smile_boost = snap.flt_env_8 >> 5;
    for (int16_t dx = -11; dx <= 11; ++dx) {
      const int16_t curve = ((121 - dx * dx) * (16 + smile_boost)) / 384;
      putPixelClipped(fb, cx + dx, mouth_y + curve);
      putPixelClipped(fb, cx + dx, mouth_y + curve + 1);
    }
    drawLineClipped(fb, cx - 13, mouth_y - 2, cx - 10, mouth_y + 2);
    drawLineClipped(fb, cx + 13, mouth_y - 2, cx + 10, mouth_y + 2);
  }

  // >60% mutate: falling 1-bit pixel glitch rain
  if (snap.effective_mutate > 60U) {
    const uint8_t cols[8] = { 10, 22, 34, 46, 82, 94, 106, 118 };
    for (uint8_t i = 0; i < 8; ++i) {
      const uint8_t ry_pos = static_cast<uint8_t>((rain_y_[i] + (phase_a_ >> 4)) % 58U);
      graphics.drawVLine(cols[i], ry_pos, 3);
    }
  }

  // Real-time scanline sine-wave melt during 303 slides!
  const int16_t melt_px = static_cast<int16_t>((melt_env_q8_ * 7U) >> 8);
  if (melt_px > 0) {
    applyScanlineMelt(fb, melt_px, phase_b_);
  }
}

void UiOled::drawThemeCyberHighway(const AcidUiSnapshot &snap) {
  uint8_t *fb = display::frame_buffer.writeable_frame();
  const int16_t shake_y = (kick_env_ms_ > 40U) ? ((phase_b_ & 0x08U) ? 2 : -2) : 0;
  const int16_t horizon_y = 24 + shake_y;
  const int16_t vp_x = 64 + (highway_curve_q8_ >> 4);

  // Horizon wireframe mountains modulated gently by filter envelope
  for (int16_t x = 0; x < 120; x += 8) {
    const int16_t s0 = abs(static_cast<int16_t>(snap.scope_samples[(x >> 2) & 31U])) >> 3;
    const int16_t s1 = abs(static_cast<int16_t>(snap.scope_samples[((x + 8) >> 2) & 31U])) >> 3;
    drawLineClipped(fb, x, horizon_y - s0, x + 8, horizon_y - s1);
  }

  // Horizon line
  graphics.drawHLine(0, horizon_y, 128);

  // Segmented retro sun centered above horizon
  const int16_t sun_y = horizon_y - 4;
  for (int16_t dy = -12; dy <= 3; ++dy) {
    const int16_t py = sun_y + dy;
    if (py >= horizon_y || py < 0) continue;
    if (dy > -5 && (dy & 1)) continue;
    for (int16_t dx = -12; dx <= 12; ++dx) {
      if (dx * dx + dy * dy <= 144) {
        putPixelClipped(fb, vp_x + dx, py);
      }
    }
  }

  // Perspective highway lanes & road edges
  drawLineClipped(fb, vp_x, horizon_y, 6, 61);
  drawLineClipped(fb, vp_x, horizon_y, 121, 61);
  drawLineClipped(fb, vp_x, horizon_y, 44, 61);
  drawLineClipped(fb, vp_x, horizon_y, 83, 61);

  for (uint8_t i = 0; i < 6; ++i) {
    const uint16_t p = (static_cast<uint16_t>(i) * 42U + (highway_scroll_q8_ >> 3)) & 0xFFU;
    const int16_t dy = static_cast<int16_t>((static_cast<uint32_t>(p) * p * 37UL) >> 16);
    const int16_t y = horizon_y + 1 + dy;
    if (y >= 61) continue;
    const int16_t spread = 4 + (dy * 56) / 37;
    graphics.drawHLine(0, y, (vp_x > spread) ? (vp_x - spread) : 0);
    const int16_t rx = vp_x + spread;
    if (rx < 128) {
      graphics.drawHLine(rx, y, 128 - rx);
    }
    if (y + 2 < 61) {
      drawLineClipped(fb, vp_x, y, vp_x, y + 2);
    }
  }

  for (uint8_t i = 0; i < 6; ++i) {
    if (pillars_[i].z == 0U) continue;
    const int32_t t = ((static_cast<int32_t>(pillars_[i].z) - 256) * 256) / 1944;
    const int32_t t2 = (t * t) >> 8;
    const int16_t py_base = horizon_y + static_cast<int16_t>((t2 * 38) >> 8);
    const int16_t h = 4 + static_cast<int16_t>((t2 * (10 + pillars_[i].height_class * 5)) >> 8);
    const int16_t spread = 4 + static_cast<int16_t>((t2 * 56) >> 8);
    const int16_t px = vp_x + pillars_[i].side * spread;
    const int16_t w = 2 + static_cast<int16_t>((t2 * 5) >> 8);

    if (py_base < 62 && px >= 0 && px < 128) {
      const int16_t top_y = (py_base - h < 0) ? 0 : (py_base - h);
      graphics.drawFrame(px - (w >> 1), top_y, w, py_base - top_y + 1);
    }
  }

  if (accent_env_ms_ > 70U) {
    const int16_t lx = (snap.current_step & 0x01U) ? 24 : 98;
    drawLineClipped(fb, lx, 1, lx - 5, 9);
    drawLineClipped(fb, lx - 5, 9, lx + 2, 10);
    drawLineClipped(fb, lx + 2, 10, lx - 4, horizon_y - 1);
  }
  if (accent_env_ms_ > 142U && !snap.drop_active) {
    for (size_t i = 0; i < 1024U; ++i) {
      fb[i] ^= 0xFFU;
    }
  }
}

void UiOled::drawThemeOrbitalPulse(const AcidUiSnapshot &snap) {
  uint8_t *fb = display::frame_buffer.writeable_frame();
  const uint8_t total_len = (snap.step_length >= 1 && snap.step_length <= 32) ? snap.step_length : 16;
  const uint8_t bank = (snap.current_step >= 16U) ? 16U : 0U;
  const uint8_t rem = (total_len > bank) ? (total_len - bank) : 0U;
  const uint8_t page_len = (rem > 16U) ? 16U : rem;

  for (uint8_t i = 0; i < page_len; ++i) {
    const uint8_t step_idx = bank + i;
    const int16_t nx = kOrbitalX[i];
    const int16_t ny = kOrbitalY[i];
    const bool active = (snap.step_active_mask & (1UL << step_idx)) != 0UL;
    const bool slid = (snap.step_slide_mask & (1UL << step_idx)) != 0UL;

    if (slid && active && page_len > 0U) {
      const uint8_t nxt = static_cast<uint8_t>((i + 1U) % page_len);
      drawLineClipped(fb, nx, ny, kOrbitalX[nxt], kOrbitalY[nxt]);
    }

    if (step_idx == snap.current_step) {
      drawCircleClipped(fb, nx, ny, 4);
      fillCircleClipped(fb, nx, ny, active ? 2 : 1);
    } else if (active) {
      fillCircleClipped(fb, nx, ny, 2);
    } else {
      putPixelClipped(fb, nx, ny);
    }
  }

  static const int8_t kOctVerts[6][3] = {
    { 1, 0, 0 }, { -1, 0, 0 }, { 0, 1, 0 }, { 0, -1, 0 }, { 0, 0, 1 }, { 0, 0, -1 }
  };
  static const uint8_t kOctEdges[12][2] = {
    {0,2}, {0,3}, {0,4}, {0,5},
    {1,2}, {1,3}, {1,4}, {1,5},
    {2,4}, {2,5}, {3,4}, {3,5}
  };

  const uint8_t ay = static_cast<uint8_t>(phase_a_ >> 3);
  const uint8_t ax = static_cast<uint8_t>(phase_b_ >> 4);
  const int16_t sy = sinLut(ay);
  const int16_t cy_rot = cosLut(ay);
  const int16_t sx = sinLut(ax);
  const int16_t cx_rot = cosLut(ax);

  const int16_t base_r = 14 + static_cast<int16_t>((accent_env_ms_ * 5U) / 160U) +
                         static_cast<int16_t>(snap.kick_env_8 >> 6);

  int16_t px[6];
  int16_t py[6];
  for (uint8_t v = 0; v < 6; ++v) {
    const int16_t audio_mod = abs(static_cast<int16_t>(snap.scope_samples[v * 5U])) >> 4;
    const int32_t radius = base_r + audio_mod;
    const int32_t vx = kOctVerts[v][0] * radius;
    const int32_t vy = kOctVerts[v][1] * radius;
    const int32_t vz = kOctVerts[v][2] * radius;

    const int32_t rx1 = (vx * cy_rot + vz * sy) >> 8;
    const int32_t rz1 = (-vx * sy + vz * cy_rot) >> 8;
    const int32_t ry2 = (vy * cx_rot - rz1 * sx) >> 8;
    const int32_t rz2 = (vy * sx + rz1 * cx_rot) >> 8;

    const int32_t z_proj = rz2 + 96;
    const int32_t jitter = (snap.effective_mutate > 50U && (v & 1U)) ? ((phase_a_ & 0x04U) ? 1 : -1) : 0;
    px[v] = 64 + static_cast<int16_t>((rx1 * 96) / z_proj) + static_cast<int16_t>(jitter);
    py[v] = 30 + static_cast<int16_t>((ry2 * 96) / z_proj);
  }

  for (uint8_t e = 0; e < 12; ++e) {
    drawLineClipped(fb, px[kOctEdges[e][0]], py[kOctEdges[e][0]],
                    px[kOctEdges[e][1]], py[kOctEdges[e][1]]);
  }

  for (uint8_t i = 0; i < 12; ++i) {
    if (sparks_[i].life > 0U) {
      putPixelClipped(fb, sparks_[i].x_q4 >> 4, sparks_[i].y_q4 >> 4);
    }
  }
}

void UiOled::drawThemeClubStage(const AcidUiSnapshot &snap, uint8_t *fb) {
  // Berlin industrial club rig: dual laser emitters + volumetric crossing beams + audio wave + crowd silhouettes
  const int16_t lx_src = 20;
  const int16_t rx_src = 107;
  const int16_t truss_y = (kick_env_ms_ > 50U) ? 3 : 2;

  // Overhead truss bar + strobing fixtures on kick/accent
  graphics.drawHLine(8, truss_y, 112);
  graphics.drawRect(lx_src - 3, truss_y - 1, 7, 4);
  graphics.drawRect(rx_src - 3, truss_y - 1, 7, 4);
  if (accent_env_ms_ > 90U || snap.drop_active) {
    fillCircleClipped(fb, 64, truss_y + 1, 3);
    drawStarburst(fb, 64, truss_y + 2, 7);
  } else {
    drawCircleClipped(fb, 64, truss_y + 1, 2);
  }

  // Sweeping crossing volumetric laser beams driven by filter env & slide
  const uint8_t sweep_ang = static_cast<uint8_t>((phase_a_ >> 2) + (snap.current_step * 17U));
  const int16_t fan = 22 + static_cast<int16_t>(snap.flt_env_8 >> 3) + (snap.current_slide ? 18 : 0);
  const int16_t offset = (sinLut(sweep_ang) * fan) >> 8;

  for (int8_t beam = -1; beam <= 1; ++beam) {
    const int16_t target_x1 = 64 + offset + beam * 36;
    const int16_t target_x2 = 64 - offset - beam * 36;
    drawLineClipped(fb, lx_src, truss_y + 2, target_x1, 49);
    drawLineClipped(fb, rx_src, truss_y + 2, target_x2, 49);
  }

  // Live audio-scope fog ribbon shimmering through the laser haze (y = 26)
  drawAudioScopeRibbon(fb, snap.scope_samples, 26, 18 + (snap.flt_env_8 >> 4));

  // Bouncing techno crowd silhouettes along floor (y = 44..60)
  for (uint8_t i = 0; i < 11U; ++i) {
    const int16_t cx = 9 + static_cast<int16_t>(i) * 11;
    const uint8_t p = static_cast<uint8_t>((phase_b_ >> 2) + i * 37U);
    const int16_t bounce = ((sinLut(p) + 256) * (2 + (snap.kick_env_8 >> 6))) >> 9;
    const int16_t hy = 51 - bounce - ((kick_env_ms_ > 35U && (i & 1U)) ? 2 : 0);

    // Silhouette head + shoulders
    fillCircleClipped(fb, cx, hy, 2);
    graphics.drawRect(cx - 3, hy + 3, 7, 60 - (hy + 3));

    // Raised club hands on accents, high mutate, or drop mode!
    const bool hands_up = snap.drop_active || accent_env_ms_ > 60U ||
                          (((snap.current_step + i) & 0x03U) == 0U && snap.current_gate);
    if (hands_up) {
      drawLineClipped(fb, cx - 3, hy + 4, cx - 5, hy - 3);
      drawLineClipped(fb, cx + 3, hy + 4, cx + 5, hy - 3);
    }
  }

  // Brief Club Strobe invert flash on sharp accents when strobe peak hits
  if (accent_env_ms_ > 146U && !snap.drop_active) {
    for (size_t i = 0; i < 1024U; ++i) {
      fb[i] ^= 0xFFU;
    }
  }
}

void UiOled::drawStepPlayhead(const AcidUiSnapshot &snap, uint8_t *fb) {
  const uint8_t total_len = (snap.step_length >= 1 && snap.step_length <= 32) ? snap.step_length : 16;
  const uint8_t bank = (snap.current_step >= 16U) ? 16U : 0U;
  const uint8_t rem = (total_len > bank) ? (total_len - bank) : 0U;
  const uint8_t page_len = (rem > 16U) ? 16U : rem;

  for (uint8_t i = 0; i < page_len; ++i) {
    const uint8_t step_idx = bank + i;
    const int16_t x = static_cast<int16_t>(i) * 8;
    const bool active = (snap.step_active_mask & (1UL << step_idx)) != 0UL;
    const bool accent = (snap.step_accent_mask & (1UL << step_idx)) != 0UL;

    if (step_idx == snap.current_step) {
      graphics.drawRect(x, 62, 7, 2);
    } else if (active) {
      if (accent) {
        graphics.drawRect(x + 1, 62, 5, 2);
      } else {
        graphics.drawHLine(x + 1, 63, 5);
      }
    } else {
      putPixelClipped(fb, x + 3, 63);
    }
  }
}

void UiOled::drawFloatingToast(uint32_t now_ms, uint8_t *fb) {
  if (!toast_active_) return;
  const uint32_t age = now_ms - toast_trigger_ms_;
  if (age >= kToastDurationMs + 160UL) {
    toast_active_ = false;
    return;
  }

  int16_t y = 47;
  if (age < 100UL) {
    y = 63 - static_cast<int16_t>((age * 16UL) / 100UL);
  } else if (age > kToastDurationMs) {
    const uint32_t out_t = age - kToastDurationMs;
    y = 47 + static_cast<int16_t>((out_t * 17UL) / 160UL);
  }
  if (y >= 62) return;

  graphics.clearRect(3, y - 1, 122, 15);
  drawRoundedBox(fb, 4, y, 120, 13, true);
  if (y > 53) return;

  graphics.drawStr(9, y + 3, toast_label_);

  if (toast_has_bar_) {
    const int16_t bx = 56;
    graphics.drawFrame(bx, y + 3, 34, 7);
    if (toast_fill_px_ > 0U) {
      graphics.drawRect(bx + 1, y + 4, toast_fill_px_, 5);
    }
  }
  graphics.setPrintPos(120, y + 3);
  graphics.print_right(toast_value_str_);
}

void UiOled::drawConfigOverlay(const AcidUiSnapshot &snap, uint8_t *fb) {
  if (!config_open_ || !engine_) return;

  // M3 Dark Surface concentric dialog shell with 1px black elevation scrim
  graphics.clearRect(3, 1, 122, 60);
  drawRoundedBox(fb, 4, 2, 120, 58, true);

  // Tonal M3 Header Capsule ("CONFIG" + clock lock/sync status badge)
  graphics.drawStr(10, 5, "CONFIG");
  graphics.setPrintPos(118, 5);
  if (snap.ext_clock_locked) {
    graphics.print_right("EXT*LOCK");
  } else {
    graphics.print_right(AcidEngine::syncModeName(snap.sync_mode));
  }
  graphics.invertRect(6, 4, 116, 10);

  const AcidConfig cfg = engine_->getConfig();
  static const char *const kItemLabels[kConfigItemCount] = {
    "FX RACK", "FX CHAIN", "THEME", "PRESET", "SCALE", "ROOT", "STEPS", "SWING",
    "GLIDE", "BPM", "SYNC", "WAVE", "CUTOFF", "RESO", "DRIVE"
  };

  for (uint8_t row = 0; row < 4U; ++row) {
    const uint8_t idx = config_scroll_ + row;
    if (idx >= kConfigItemCount) break;
    const int16_t ry = 16 + static_cast<int16_t>(row) * 9;
    const bool sel = (idx == config_cursor_);

    char val_buf[16];
    switch (idx) {
      case 0:
        strcpy(val_buf, "[OPEN]");
        break;
      case 1:
        strcpy(val_buf, kFxRouteLabels[cfg.fx_routing < FX_ROUTE_COUNT ? cfg.fx_routing : 0U]);
        break;
      case 2:
        if (cfg.theme == THEME_MELTING_RAVER) strcpy(val_buf, "RAVER");
        else if (cfg.theme == THEME_CYBER_HIGHWAY) strcpy(val_buf, "HIGHWAY");
        else if (cfg.theme == THEME_ORBITAL_PULSE) strcpy(val_buf, "ORBITAL");
        else strcpy(val_buf, "CLUB");
        break;
      case 3:
        strncpy(val_buf, AcidEngine::presetName(cfg.preset), sizeof(val_buf) - 1);
        val_buf[sizeof(val_buf) - 1] = '\0';
        break;
      case 4:
        strncpy(val_buf, AcidEngine::scaleName(cfg.scale), sizeof(val_buf) - 1);
        val_buf[sizeof(val_buf) - 1] = '\0';
        break;
      case 5:
        strncpy(val_buf, AcidEngine::rootName(cfg.root_note), sizeof(val_buf) - 1);
        val_buf[sizeof(val_buf) - 1] = '\0';
        break;
      case 6:
        formatUIntSuffix(val_buf, sizeof(val_buf), cfg.step_length, nullptr);
        break;
      case 7:
        formatUIntSuffix(val_buf, sizeof(val_buf), cfg.swing_pct, "%");
        break;
      case 8:
        formatUIntSuffix(val_buf, sizeof(val_buf), cfg.glide_ms, "ms");
        break;
      case 9:
        formatUIntSuffix(val_buf, sizeof(val_buf), cfg.internal_bpm, nullptr);
        break;
      case 10:
        strncpy(val_buf, AcidEngine::syncModeName(cfg.sync_mode), sizeof(val_buf) - 1);
        val_buf[sizeof(val_buf) - 1] = '\0';
        break;
      case 11:
        strcpy(val_buf, (cfg.synth_wave == WAVE_SQUARE) ? "SQUARE" : "SAW");
        break;
      case 12:
        formatUIntSuffix(val_buf, sizeof(val_buf), cfg.synth_cutoff, "%");
        break;
      case 13:
        formatUIntSuffix(val_buf, sizeof(val_buf), cfg.synth_reso, "%");
        break;
      case 14:
        formatUIntSuffix(val_buf, sizeof(val_buf), cfg.synth_drive, "%");
        break;
      default:
        val_buf[0] = '\0';
        break;
    }

    graphics.drawStr(10, ry + 1, kItemLabels[idx]);
    graphics.setPrintPos(116, ry + 1);
    graphics.print_right(val_buf);
    if (sel) {
      graphics.invertRect(8, ry, 110, 9);
    }
  }

  // Right-edge vertical scroll thumb track (x=120, y=16..51)
  graphics.drawVLine(120, 16, 35);
  const int16_t thumb_y = 16 + static_cast<int16_t>((config_cursor_ * 26U) / (kConfigItemCount - 1U));
  graphics.drawRect(119, thumb_y, 3, 7);

  graphics.drawStr(10, 52, "R:SEL L:VAL [R]:OK");
}

void UiOled::drawFxRack(const AcidUiSnapshot &snap, uint8_t *fb) {
  if (!fx_rack_open_ || !engine_) return;
  const AcidConfig cfg = engine_->getConfig();

  // Full studio dark rack background
  graphics.Begin(fb, true);

  const uint8_t route = (cfg.fx_routing < FX_ROUTE_COUNT) ? cfg.fx_routing : FX_ROUTE_MASTER;
  const uint8_t sel_blk = kFxChainOrder[route][fx_cursor_ < kFxSlotCount ? fx_cursor_ : 0U];

  // Top M3 Studio Header Capsule (y = 1..10)
  graphics.drawStr(5, 2, kFxRouteHeaders[route]);
  static const char *const kDlyDivStr[DLY_COUNT] = { "3/16", "1/8", "1/4" };
  const char *right_tag = "L:MOD";
  if (snap.limiter_gr_8 > 30U) {
    right_tag = "LIMIT!";
  } else if (sel_blk == FX_BLK_DLY) {
    right_tag = kDlyDivStr[cfg.fx_delay_div < DLY_COUNT ? cfg.fx_delay_div : 0U];
  } else if (sel_blk == FX_BLK_VRB) {
    right_tag = (cfg.fx_reverb_mode == VERB_WAREHSE) ? "WRHSE" : "CHMBR";
  } else if (sel_blk == FX_BLK_DCK) {
    right_tag = "PUMP";
  } else {
    right_tag = (cfg.fx_dj_filter < 48U) ? "LPF" : ((cfg.fx_dj_filter > 52U) ? "HPF" : "FLAT");
  }
  graphics.setPrintPos(123, 2);
  graphics.print_right(right_tag);
  graphics.invertRect(2, 1, 124, 10);

  // 4 Side-by-Side Animated Graphical FX Pedals ordered by active chain (27px wide each)
  static const char *const kTags[kFxSlotCount] = { "DLY", "VRB", "DCK", "DJF" };
  for (uint8_t i = 0; i < kFxSlotCount; ++i) {
    const uint8_t blk = kFxChainOrder[route][i];
    const int16_t cx_box = 2 + static_cast<int16_t>(i) * 28;
    const int16_t mid_x = cx_box + 13;
    const bool sel = (i == fx_cursor_);

    drawRoundedBox(fb, cx_box, 13, 27, 46, true);
    if (sel) {
      // Double concentric frame + inverted top pedal pill for instant M3 clarity
      graphics.drawStr(cx_box + 5, 15, kTags[blk]);
      graphics.invertRect(cx_box + 2, 14, 23, 9);
    } else {
      graphics.drawStr(cx_box + 5, 15, kTags[blk]);
      graphics.drawHLine(cx_box + 2, 23, 23);
    }

    char val_str[6];
    if (blk == FX_BLK_DLY) {
      // Animated Twin Tape Reel (rotates when delay > 0%)
      const int16_t r_y = 33;
      drawCircleClipped(fb, mid_x - 5, r_y, 4);
      drawCircleClipped(fb, mid_x + 5, r_y, 4);
      if (cfg.fx_delay > 0U) {
        const uint8_t rot = static_cast<uint8_t>((phase_a_ >> 2) + (cfg.fx_delay >> 2));
        const int16_t dx1 = (cosLut(rot) * 3) >> 8;
        const int16_t dy1 = (sinLut(rot) * 3) >> 8;
        drawLineClipped(fb, mid_x - 5, r_y, mid_x - 5 + dx1, r_y + dy1);
        drawLineClipped(fb, mid_x + 5, r_y, mid_x + 5 - dx1, r_y - dy1);
      } else {
        putPixelClipped(fb, mid_x - 5, r_y);
        putPixelClipped(fb, mid_x + 5, r_y);
      }
      graphics.drawHLine(mid_x - 5, r_y + 4, 11); // tape ribbon
      formatUIntSuffix(val_str, sizeof(val_str), cfg.fx_delay, "%");
    } else if (blk == FX_BLK_VRB) {
      // Mutable Expanding Acoustic Rings / Room Tank
      const int16_t r_y = 33;
      const int16_t pulse = static_cast<int16_t>(snap.flt_env_8 >> 6);
      const int16_t r_max = 2 + ((static_cast<int16_t>(cfg.fx_reverb) * 6) / 100);
      fillCircleClipped(fb, mid_x, r_y, 1);
      if (cfg.fx_reverb > 0U) {
        drawCircleClipped(fb, mid_x, r_y, 3 + (pulse >> 1));
        if (cfg.fx_reverb_mode == VERB_WAREHSE && r_max >= 5) {
          drawCircleClipped(fb, mid_x, r_y, r_max + pulse);
        }
      }
      formatUIntSuffix(val_str, sizeof(val_str), cfg.fx_reverb, "%");
    } else if (blk == FX_BLK_DCK) {
      // Sidechain Ducking Pump Curve (squishes live on Kick!)
      const int16_t duck_drop = (static_cast<int16_t>(snap.duck_env_8) * 7) >> 8;
      const int16_t top_y = 28 + duck_drop;
      graphics.drawHLine(cx_box + 4, 40, 19);
      graphics.drawRect(cx_box + 5, top_y, 17, 40 - top_y);
      if (cfg.fx_duck > 0U && duck_drop > 0) {
        drawLineClipped(fb, cx_box + 5, 28, cx_box + 10, top_y);
      }
      formatUIntSuffix(val_str, sizeof(val_str), cfg.fx_duck, "%");
    } else {
      // DJ Bipolar Wash Knob (LPF <- 50 FLAT -> HPF)
      const int16_t k_y = 33;
      drawCircleClipped(fb, mid_x, k_y, 7);
      const uint8_t ang = static_cast<uint8_t>(144 + ((static_cast<uint16_t>(cfg.fx_dj_filter) * 96U) / 100U));
      const int16_t nx = mid_x + ((cosLut(ang) * 6) >> 8);
      const int16_t ny = k_y + ((sinLut(ang) * 6) >> 8);
      drawLineClipped(fb, mid_x, k_y, nx, ny);
      if (cfg.fx_dj_filter < 48U) {
        val_str[0] = 'L';
        formatUIntSuffix(val_str + 1, sizeof(val_str) - 1, 48U - cfg.fx_dj_filter, nullptr);
      } else if (cfg.fx_dj_filter > 52U) {
        val_str[0] = 'H';
        formatUIntSuffix(val_str + 1, sizeof(val_str) - 1, cfg.fx_dj_filter - 52U, nullptr);
      } else {
        strcpy(val_str, "FLT");
      }
    }

    // Centered numeric readout inside card bottom
    const int16_t tw = static_cast<int16_t>(strlen(val_str)) * 6;
    graphics.drawStr(mid_x - (tw >> 1), 49, val_str);
  }

  // Far-Right Master Output & Limiter GR Strip Meter (x = 116..125, y = 13..58)
  drawRoundedBox(fb, 115, 13, 11, 46, true);
  int16_t peak_s = 0;
  for (uint8_t i = 0; i < 32U; ++i) {
    const int16_t a = abs(static_cast<int16_t>(snap.scope_samples[i]));
    if (a > peak_s) peak_s = a;
  }
  const int16_t bar_h = (peak_s * 40) >> 6; // 0..40 px
  if (bar_h > 0) {
    graphics.drawRect(118, 56 - (bar_h > 40 ? 40 : bar_h), 5, (bar_h > 40 ? 40 : bar_h));
  }
  // Top-down Gain Reduction tick when Bogaudio Limiter catches peaks
  const int16_t gr_h = (static_cast<int16_t>(snap.limiter_gr_8) * 18) >> 8;
  if (gr_h > 0) {
    graphics.invertRect(118, 16, 5, gr_h);
  }

  drawStepPlayhead(snap, fb);
}

void UiOled::renderFrame() {
  if (!engine_ || !display::frame_buffer.writeable()) {
    return;
  }

  const uint32_t now_ms = millis();
  uint32_t dt_ms = now_ms - last_frame_ms_;
  if (dt_ms > 100UL) dt_ms = 100UL;
  last_frame_ms_ = now_ms;

  AcidUiSnapshot snap;
  engine_->getSnapshot(snap);
  updatePhysics(snap, dt_ms);

  const AcidConfig cfg = engine_->getConfig();
  uint8_t *fb = display::frame_buffer.writeable_frame();
  graphics.Begin(fb, true);

  if (fx_rack_open_) {
    drawFxRack(snap, fb);
  } else if (config_open_) {
    drawConfigOverlay(snap, fb);
  } else {
    switch (cfg.theme) {
      case THEME_CYBER_HIGHWAY:
        drawThemeCyberHighway(snap);
        break;
      case THEME_ORBITAL_PULSE:
        drawThemeOrbitalPulse(snap);
        break;
      case THEME_CLUB_STAGE:
        drawThemeClubStage(snap, fb);
        break;
      case THEME_MELTING_RAVER:
      default:
        drawThemeMeltingRaver(snap, fb);
        break;
    }

    drawStepPlayhead(snap, fb);
    drawFloatingToast(now_ms, fb);
    if (live_mode_ == LIVE_FLT) {
      // Persistent Filter-Live badge (top-left) so SEQ vs CUT/RES page is always visible
      graphics.clearRect(0, 0, 24, 10);
      graphics.drawStr(2, 1, "FLT");
      graphics.invertRect(0, 0, 22, 10);
    }
  }

  if (snap.drop_active) {
    for (size_t i = 0; i < 1024U; ++i) {
      fb[i] ^= 0xFFU;
    }
    if ((now_ms / 45UL) & 1UL) {
      graphics.drawFrame(0, 0, 128, 64);
    }
  }

  if (dump_requested_) {
    dump_requested_ = false;
    emitSerialDump(fb);
  }

  graphics.End();
  display::frame_buffer.written();
}

} // namespace acid_loop
