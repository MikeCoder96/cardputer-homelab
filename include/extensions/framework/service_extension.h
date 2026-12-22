#pragma once

#include <Arduino.h>
#include <M5GFX.h>
#include <stddef.h>
#include <stdint.h>

#include "settings_extension.h"

// Version of the contract in this header and in the extension registry. Extension code (the
// cardputer-homelab-extensions library) checks it at compile time, so a firmware and an extension
// set that no longer match fail to build instead of misbehaving on the device.
#define HOMELAB_EXTENSION_API 1

// Normalized key codes delivered to ServiceExtension::handle_key. Printable
// characters arrive lowercased; navigation keys use these control codes.
namespace ext_key {
constexpr char kUp = 0x11;
constexpr char kDown = 0x12;
constexpr char kLeft = 0x13;
constexpr char kRight = 0x14;
constexpr char kEnter = '\n';
constexpr char kBackspace = '\b';
// Esc: returns to the home carousel unless the extension handles it itself (Settings, which
// cancels an edit first). kLeft only steps back inside an extension; it never leaves it.
constexpr char kEscape = 0x1b;
}  // namespace ext_key

enum class ServiceStatus : uint8_t {
    NotChecked,
    Online,
    Error,
    Offline,
    Ready,
};

struct ServiceExtension {
    const char* name;
    char shortcut;
    uint16_t accent;
    ServiceStatus (*status)();
    // Draws the carousel logo inside the 64x64 box whose top-left is (x, y).
    void (*draw_logo)(lgfx::LovyanGFX& gfx, int32_t x, int32_t y);
    // Optional: refreshes cached data once after Wi-Fi connects.
    void (*initialize)();
    // Prepares state when the user opens the service; the host then calls draw().
    void (*open)();
    // Renders the current service screen into ui::gfx() and calls ui::present().
    void (*draw)();
    // Returns true when the key was consumed; the host then redraws. Unconsumed
    // ext_key::kLeft returns to the home carousel.
    bool (*handle_key)(char key);
    // Optional: contributes fields to the integrated Settings screen.
    ExtensionSettingsProvider settings_provider;
    // Optional: called every Home-refresh interval while the extension's screen
    // is open, for live data. Return true to redraw. Keep it quick (short timeouts).
    bool (*tick)();
    // Optional: returns how often (milliseconds) tick() should run right now, or 0 for the
    // Home-refresh interval. Lets a screen animate a running operation.
    uint32_t (*tick_interval_ms)();
    // Optional, background extensions only: draws a small indicator in the Home header, to the
    // right of the title. The shell passes the left edge `x` and the text baseline `y`; draw
    // inside a 16 px wide, 16 px tall box that ends at the baseline, and return the width used
    // (0 to draw nothing). Several extensions are laid out from left to right.
    int32_t (*draw_header_badge)(lgfx::LovyanGFX& gfx, int32_t x, int32_t baseline);
    // Optional, background extensions only: return a short "Connecting ..." text while the
    // extension is still bringing up something services depend on (a VPN tunnel), or nullptr. The
    // shell waits for it, bounded by a timeout, before the first service checks; any key skips.
    const char* (*boot_wait)();
};

const char* service_status_label(ServiceStatus status);
uint16_t service_status_color(ServiceStatus status);

// Status for network services: OFFLINE without Wi-Fi, otherwise the result of
// the last refresh, or NOT CHECKED before the first one.
ServiceStatus network_service_status(bool checked, bool online);
