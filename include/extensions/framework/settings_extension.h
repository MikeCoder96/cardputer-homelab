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
    // Optional numeric slider: when max > min the Settings screen edits the
    // field with Left/Right instead of a text box. Values are written live.
    int16_t min;
    int16_t max;
    int16_t step;
    const char* unit;
    // Optional, for secret text fields: show the text while it is being edited so it can be
    // checked as it is typed. The Settings list still masks it. Omit (false) for Wi-Fi style
    // passwords that should stay hidden.
    bool reveal_when_editing;
    // Optional fixed choices (for example {"Off", "On"}): when choice_count > 0 the field is edited
    // with Left/Right and Enter, shows the choice's label, and read/write carry the choice index
    // as text ("0", "1", ...). Written once, on Enter.
    const char* const* choices;
    uint8_t choice_count;
};

using ExtensionSettingsProvider = size_t (*) (
    ExtensionSettingField* fields,
    size_t capacity
);
