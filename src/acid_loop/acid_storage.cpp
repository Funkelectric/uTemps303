#include <Arduino.h>
#include <stddef.h>
#include "acid_storage.h"
#include "TU_config.h"
#include "TU_core.h"
#include "src/util_pagestorage.h"
#include "util/EEPROMStorage.h"

namespace acid_loop {

namespace {
using AppPageStorage =
    PageStorage<EEPROMStorage, EEPROM_APPDATA_START, EEPROM_APPDATA_END, AcidPersistData>;

AppPageStorage s_page_storage;
constexpr uint32_t kSaveDebounceMs = 2500UL;
} // namespace

AcidConfig AcidStorage::defaultConfig() {
  AcidConfig cfg{};
  cfg.theme = THEME_MELTING_RAVER;
  cfg.preset = 0; // Random Gen
  cfg.scale = SCALE_PHRYGIAN;
  cfg.root_note = 0; // C
  cfg.step_length = 16;
  cfg.swing_pct = 58;
  cfg.glide_ms = 65;
  cfg.internal_bpm = 132;
  cfg.mutate_prob = 25;
  cfg.density_pct = 65;
  cfg.kick_muted = 0;
  cfg.pattern_frozen = 0;
  cfg.sync_mode = SYNC_AUTO;
  cfg.synth_wave = WAVE_SAW;
  cfg.synth_cutoff = 48;
  cfg.synth_reso = 76;
  cfg.synth_drive = 35;
  cfg.fx_delay = 28;
  cfg.fx_delay_div = DLY_3_16;
  cfg.fx_reverb = 22;
  cfg.fx_reverb_mode = VERB_WAREHSE;
  cfg.fx_duck = 45;
  cfg.fx_dj_filter = 50;
  cfg.fx_routing = FX_ROUTE_MASTER;
  return cfg;
}

bool AcidStorage::load(AcidConfig &cfg, AcidStep pattern[32]) {
  AcidPersistData data{};
  if (!s_page_storage.Load(data)) {
    cfg = defaultConfig();
    return false;
  }
  cfg = data.config;
  for (uint8_t i = 0; i < 32; ++i) {
    pattern[i] = data.pattern[i];
  }
  return true;
}

bool AcidStorage::saveNow(const AcidConfig &cfg, const AcidStep pattern[32]) {
  AcidPersistData data{};
  data.config = cfg;
  for (uint8_t i = 0; i < 32; ++i) {
    data.pattern[i] = pattern[i];
  }
  dirty_ = false;
  TU::CORE::ISRGuard guard;
  return s_page_storage.Save(data);
}

void AcidStorage::markDirty() {
  dirty_ = true;
  dirty_since_ms_ = millis();
}

bool AcidStorage::isReadyToSave() const {
  return dirty_ && (millis() - dirty_since_ms_ >= kSaveDebounceMs);
}

void AcidStorage::serviceSave(const AcidConfig &cfg, const AcidStep pattern[32]) {
  if (!isReadyToSave()) return;
  saveNow(cfg, pattern);
}

} // namespace acid_loop
