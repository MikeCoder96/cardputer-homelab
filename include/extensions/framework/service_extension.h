#pragma once

#include <Arduino.h>
#include <stddef.h>
#include <stdint.h>

#include "settings_extension.h"

struct ServiceExtension {
    const char* name;
    char shortcut;
    const char* (*status)();
    uint16_t (*status_color)();
    void (*draw_logo)();
    void (*initialize)();
    void (*open)();
    ExtensionSettingsProvider settings_provider;
    void (*draw)();
    void (*handle_key)(char key);
    bool owns_screen;
};
