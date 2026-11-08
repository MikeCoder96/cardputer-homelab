#include <Preferences.h>

#include "settings.h"

namespace settings_store {
namespace {

Preferences preferences;

void read_string(const char* key, String& target) {
    target = preferences.getString(key, "");
}

}  // namespace

bool load(Settings& settings) {
    if (!preferences.begin("homelab", true)) {
        return false;
    }

    const bool configured = preferences.getBool("configured", false);
    if (configured) {
        read_string("wifi_ssid", settings.wifi_ssid);
        read_string("wifi_pass", settings.wifi_password);
        read_string("omv_user", settings.omv_username);
        read_string("omv_pass", settings.omv_password);
        settings.display_brightness =
            preferences.getUChar("disp_bright", settings.display_brightness);
        settings.refresh_interval_seconds =
            preferences.getUShort("refresh_sec", settings.refresh_interval_seconds);
    }

    preferences.end();
    return configured;
}

void save(const Settings& settings) {
    if (!preferences.begin("homelab", false)) {
        return;
    }

    preferences.putString("wifi_ssid", settings.wifi_ssid);
    preferences.putString("wifi_pass", settings.wifi_password);
    preferences.putString("omv_user", settings.omv_username);
    preferences.putString("omv_pass", settings.omv_password);
    preferences.putUChar("disp_bright", settings.display_brightness);
    preferences.putUShort("refresh_sec", settings.refresh_interval_seconds);

    // Remove host and service credentials from previous setup designs.
    preferences.remove("pve_host");
    preferences.remove("pve_user");
    preferences.remove("pve_pass");
    preferences.remove("opn_host");
    preferences.remove("opn_user");
    preferences.remove("opn_pass");
    preferences.remove("omv_host");
    preferences.putBool("configured", true);

    preferences.end();
}

}  // namespace settings_store
