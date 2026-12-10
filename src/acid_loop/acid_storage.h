#pragma once

#include <stdint.h>
#include "acid_types.h"

namespace acid_loop {

struct AcidPersistData {
  static constexpr uint32_t FOURCC = 0x41434936UL; // 'ACI6'
  AcidConfig config;
  AcidStep pattern[32];
};

class AcidStorage {
public:
  static AcidConfig defaultConfig();

  bool load(AcidConfig &cfg, AcidStep pattern[32]);
  bool saveNow(const AcidConfig &cfg, const AcidStep pattern[32]);

  void markDirty();
  bool isDirty() const { return dirty_; }
  bool isReadyToSave() const;
  void serviceSave(const AcidConfig &cfg, const AcidStep pattern[32]);

private:
  bool dirty_ = false;
  uint32_t dirty_since_ms_ = 0;
};

} // namespace acid_loop
