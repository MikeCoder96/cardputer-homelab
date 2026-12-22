#pragma once

#include <Arduino.h>

#if __has_include("secrets.h")
#include "secrets.h"
#endif

// Used until Wi-Fi is set up on the device (Settings > Network).
#ifndef HOMELAB_WIFI_SSID
#define HOMELAB_WIFI_SSID ""
#endif
#ifndef HOMELAB_WIFI_PASSWORD
#define HOMELAB_WIFI_PASSWORD ""
#endif

namespace app_config {

// Static values belong in include/secrets.h; extensions read their own from it (see the
// cardputer-homelab-extensions repository).
constexpr const char* wifi_ssid = HOMELAB_WIFI_SSID;
constexpr const char* wifi_password = HOMELAB_WIFI_PASSWORD;

constexpr unsigned long wifi_timeout_ms = 20000;
// Longest wait at boot and after a Wi-Fi change for background extensions that bring something
// up first, such as a VPN tunnel.
constexpr unsigned long background_timeout_ms = 20000;
constexpr unsigned int max_setup_input_length = 64;

}  // namespace app_config
