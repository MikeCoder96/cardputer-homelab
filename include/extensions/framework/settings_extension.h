#pragma once

#include <Arduino.h>
#include <stddef.h>

struct ExtensionSettingField {
    const char* category;
    const char* label;
    bool secret;
    bool read_only;
    void (*read)(String& value);
    void (*write)(const String& value);
};

using ExtensionSettingsProvider = size_t (*) (
    ExtensionSettingField* fields,
    size_t capacity
);
