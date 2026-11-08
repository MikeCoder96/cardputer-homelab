#pragma once

#include <Arduino.h>

namespace settings_store {

struct Settings {
    String wifi_ssid;
    String wifi_password;

    String omv_username;
    String omv_password;

    uint8_t display_brightness = 180;
    uint16_t refresh_interval_seconds = 5;
};

bool load(Settings& settings);
void save(const Settings& settings);

}  // namespace settings_store
