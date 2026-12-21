#pragma once

#include <stddef.h>

// File-based apps: declarative JSON dashboards loaded at boot from /apps on
// the SD card and on the internal LittleFS partition. See apps/README.md.
namespace file_apps {

constexpr size_t kMaxApps = 8;

// Mounts storage, parses every /apps/*.json file, and registers each app with
// the extension registry. Call before extension_registry::finalize().
void load();

}  // namespace file_apps
