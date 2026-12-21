#include <M5Cardputer.h>

#include "app/host.h"
#include "app/wifi_setup.h"
#include "app_config.h"
#include "extensions/framework/extension_registry.h"
#include "ui/ui.h"

namespace host {
namespace {

using ui::color::kMuted;
using ui::color::kText;

constexpr uint16_t kAccent = ui::rgb(160, 140, 255);
constexpr size_t kVisibleRows = 4;
constexpr int kRowHeight = 22;
constexpr size_t kFieldCapacity = 48;

ExtensionSettingField fields[kFieldCapacity];
size_t field_count = 0;
size_t selected = 0;
bool editing = false;
bool dirty = false;
// Text fields hold credentials and hosts; slider fields only tune the device.
bool reconnect_needed = false;
String input;
int slider_value = 0;
String slider_original;
int choice_index = 0;

void read_ssid(String& value) {
    value = settings().wifi_ssid;
}

void write_ssid(const String& value) {
    settings().wifi_ssid = value;
}

void read_password(String& value) {
    value = settings().wifi_password;
}

void write_password(const String& value) {
    settings().wifi_password = value;
}

// Brightness is edited as a percentage; the panel takes 0-255.
void read_brightness(String& value) {
    value = String((settings().display_brightness * 100 + 127) / 255);
}

void write_brightness(const String& value) {
    const long percent = constrain(value.toInt(), 5, 100);
    settings().display_brightness = static_cast<uint8_t>((percent * 255 + 50) / 100);
    M5Cardputer.Display.setBrightness(settings().display_brightness);
}

void read_refresh(String& value) {
    value = String(settings().refresh_interval_seconds);
}

void write_refresh(const String& value) {
    settings().refresh_interval_seconds =
        static_cast<uint16_t>(constrain(value.toInt(), 1, 60));
}

void collect_fields() {
    fields[0] = {"WI-FI", "Network", false, false, read_ssid, write_ssid};
    fields[1] = {"WI-FI", "Password", true, false, read_password, write_password};
    fields[2] = {"DEVICE", "Brightness", false, false, read_brightness, write_brightness,
                 5, 100, 5, "%"};
    fields[3] = {"DEVICE", "Home refresh", false, false, read_refresh, write_refresh,
                 1, 60, 1, " s"};
    field_count = 4;
    for (size_t index = 0; index < extension_registry::count(); ++index) {
        const ExtensionSettingsProvider provider =
            extension_registry::at(index).settings_provider;
        if (provider != nullptr && field_count < kFieldCapacity) {
            field_count += provider(fields + field_count, kFieldCapacity - field_count);
        }
    }
    for (size_t index = 0; index < extension_registry::background_count(); ++index) {
        const ExtensionSettingsProvider provider =
            extension_registry::background_at(index).settings_provider;
        if (provider != nullptr && field_count < kFieldCapacity) {
            field_count += provider(fields + field_count, kFieldCapacity - field_count);
        }
    }
}

bool is_slider(const ExtensionSettingField& field) {
    return field.max > field.min;
}

bool is_choice(const ExtensionSettingField& field) {
    return field.choice_count > 0 && field.choices != nullptr;
}

float slider_fraction(const ExtensionSettingField& field, int value) {
    return static_cast<float>(value - field.min) / static_cast<float>(field.max - field.min);
}

String with_unit(const ExtensionSettingField& field, int value) {
    return String(value) + (field.unit == nullptr ? "" : field.unit);
}

String display_value(const ExtensionSettingField& field) {
    String value;
    field.read(value);
    if (value.isEmpty()) {
        return "not set";
    }
    if (field.secret) {
        return "********";
    }
    if (is_slider(field)) {
        return with_unit(field, value.toInt());
    }
    if (is_choice(field)) {
        const int index = constrain(static_cast<int>(value.toInt()), 0, field.choice_count - 1);
        return field.choices[index];
    }
    return value;
}

void draw_lock(int x, int cy, uint16_t color) {
    lgfx::LovyanGFX& gfx = ui::gfx();
    gfx.drawRoundRect(x + 1, cy - 5, 5, 6, 2, color);
    gfx.fillRect(x, cy - 2, 7, 5, color);
}

void draw_list() {
    ui::header("SETTINGS", kAccent);
    if (dirty) {
        ui::header_pill("UNSAVED", ui::color::kWarn);
    } else {
        ui::header_counter(selected, field_count);
    }

    const size_t first = ui::window_start(selected, kVisibleRows, field_count);
    const size_t last = min(field_count, first + kVisibleRows);
    for (size_t index = first; index < last; ++index) {
        const ExtensionSettingField& field = fields[index];
        const int y = ui::kContentTop + static_cast<int>(index - first) * kRowHeight;
        const bool active = index == selected;
        if (active) {
            ui::row_highlight(y, kRowHeight, kAccent);
        }
        ui::text(field.category, 14, y + 5, ui::font_small(),
                 active ? kAccent : ui::mix(kAccent, ui::color::kBackground, 150));
        ui::text(ui::fit(field.label, 96, ui::font_body()), 14, y + 15, ui::font_body(),
                 active ? kText : ui::color::kMuted);
        int value_right = 226;
        if (field.read_only) {
            draw_lock(220, y + 15, ui::color::kDim);
            value_right = 214;
        }
        const String value = display_value(field);
        const int value_width = ui::text(
            ui::fit(value, value_right - 114, ui::font_small()), value_right, y + 15,
            ui::font_small(), field.read_only ? ui::color::kDim : kText,
            ui::Datum::middle_right);
        if (is_slider(field)) {
            String raw;
            field.read(raw);
            ui::bar(value_right - value_width - 52, y + 13, 44, 4,
                    slider_fraction(field, raw.toInt()), active ? kAccent : ui::color::kDim);
        }
    }
    ui::scrollbar(ui::kContentTop, kRowHeight * kVisibleRows, first, kVisibleRows,
                  field_count);

    static const ui::Hint save_hints[] = {
        {ui::kKeyUpDown, "Move"}, {ui::kKeyEnter, "Edit"}, {"ESC", "Save & exit"}};
    static const ui::Hint hints[] = {
        {ui::kKeyUpDown, "Move"}, {ui::kKeyEnter, "Edit"}, {"ESC", "Home"}};
    if (dirty) {
        ui::footer(save_hints);
    } else {
        ui::footer(hints);
    }
}

void draw_slider_editor(const ExtensionSettingField& field) {
    ui::text(with_unit(field, slider_value), ui::kWidth - ui::kMargin, 40,
             ui::font_title(), kAccent, ui::Datum::middle_right);
    ui::card(ui::kMargin, 56, ui::kWidth - ui::kMargin * 2, 50);
    ui::slider(26, 74, 188, slider_fraction(field, slider_value), kAccent);
    ui::text(with_unit(field, field.min), 26, 97, ui::font_small(), kMuted,
             ui::Datum::middle_center);
    ui::text(with_unit(field, field.max), 214, 97, ui::font_small(), kMuted,
             ui::Datum::middle_center);
    static const ui::Hint hints[] = {
        {ui::kKeyLeftRight, "Adjust"}, {ui::kKeyUpDown, "x5"},
        {ui::kKeyEnter, "Save"}, {"DEL", "Cancel"}};
    ui::footer(hints);
}

void draw_choice_editor(const ExtensionSettingField& field) {
    constexpr int kGap = 6;
    const int count = field.choice_count;
    const int width = (ui::kWidth - ui::kMargin * 2 - (count - 1) * kGap) / count;
    for (int index = 0; index < count; ++index) {
        const int x = ui::kMargin + index * (width + kGap);
        const bool on = index == choice_index;
        ui::gfx().fillRoundRect(x, 58, width, 32, 6, on ? kAccent : ui::color::kSurfaceHigh);
        ui::text(field.choices[index], x + width / 2, 74, ui::font_body(),
                 on ? ui::color::kBackground : kMuted, ui::Datum::middle_center);
    }
    static const ui::Hint hints[] = {
        {ui::kKeyLeftRight, "Choose"}, {ui::kKeyEnter, "Save"}, {"DEL", "Cancel"}};
    ui::footer(hints);
}

void draw_editor() {
    const ExtensionSettingField& field = fields[selected];
    ui::header("EDIT", kAccent);
    ui::text(field.category, ui::kWidth - ui::kMargin, ui::kHeaderHeight / 2,
             ui::font_small(), kAccent, ui::Datum::middle_right);
    ui::text(field.label, ui::kMargin, 40, ui::font_body(), kText);
    if (is_slider(field)) {
        draw_slider_editor(field);
        return;
    }
    if (is_choice(field)) {
        draw_choice_editor(field);
        return;
    }
    ui::input_box(54, input, field.secret && !field.reveal_when_editing, kAccent);
    ui::text(String(input.length()) + " / " + String(app_config::max_setup_input_length),
             ui::kWidth - ui::kMargin, 92, ui::font_small(), kMuted, ui::Datum::middle_right);
    static const ui::Hint hints[] = {
        {ui::kKeyEnter, "Save"}, {"DEL", "Erase"}, {"ESC", "Cancel"}};
    ui::footer(hints);
}

void begin_edit() {
    const ExtensionSettingField& field = fields[selected];
    if (field.read_only) {
        return;
    }
    if (field.write == write_ssid) {
        // The network row opens the Wi-Fi setup (guided or manual) instead of a bare text box.
        wifi_setup::start(settings().wifi_ssid, settings().wifi_password, "Cancel");
        return;
    }
    field.read(input);
    if (is_slider(field)) {
        slider_original = input;
        slider_value = constrain(static_cast<int>(input.toInt()), field.min, field.max);
    } else if (is_choice(field)) {
        choice_index = constrain(static_cast<int>(input.toInt()), 0, field.choice_count - 1);
    } else {
        input.reserve(app_config::max_setup_input_length);
    }
    editing = true;
    // Raw input keeps , / ; . and B distinct from Backspace while editing.
    set_text_input(true);
}

void end_edit() {
    editing = false;
    set_text_input(false);
}

bool handle_slider_key(char key) {
    const ExtensionSettingField& field = fields[selected];
    int delta = 0;
    switch (key) {
        case ext_key::kLeft:
        case ',':
            delta = -field.step;
            break;
        case ext_key::kRight:
        case '/':
            delta = field.step;
            break;
        case ext_key::kDown:
        case '.':
            delta = -field.step * 5;
            break;
        case ext_key::kUp:
        case ';':
            delta = field.step * 5;
            break;
        case ext_key::kEnter:
            dirty = dirty || slider_original.toInt() != slider_value;
            end_edit();
            return true;
        case ext_key::kEscape:
        case ext_key::kBackspace:
        case 'b':
        case 'B':
            field.write(slider_original);
            end_edit();
            return true;
        default:
            return true;
    }
    slider_value = constrain(slider_value + delta, static_cast<int>(field.min),
                             static_cast<int>(field.max));
    field.write(String(slider_value));
    return true;
}

bool handle_choice_key(char key) {
    const ExtensionSettingField& field = fields[selected];
    switch (key) {
        case ext_key::kLeft:
        case ext_key::kUp:
        case ',':
        case ';':
            choice_index = (choice_index + field.choice_count - 1) % field.choice_count;
            return true;
        case ext_key::kRight:
        case ext_key::kDown:
        case '/':
        case '.':
        case ' ':
            choice_index = (choice_index + 1) % field.choice_count;
            return true;
        case ext_key::kEnter: {
            String current;
            field.read(current);
            if (current.toInt() != choice_index) {
                field.write(String(choice_index));
                dirty = true;
            }
            end_edit();
            return true;
        }
        case ext_key::kEscape:
        case ext_key::kBackspace:
        case 'b':
        case 'B':
            end_edit();
            return true;
    }
    return true;
}

bool handle_editor_key(char key) {
    if (is_slider(fields[selected])) {
        return handle_slider_key(key);
    }
    if (is_choice(fields[selected])) {
        return handle_choice_key(key);
    }
    switch (key) {
        case ext_key::kEnter:
            fields[selected].write(input);
            dirty = true;
            reconnect_needed = true;
            end_edit();
            return true;
        case ext_key::kEscape:
        case ext_key::kLeft:
            end_edit();
            return true;
        case ext_key::kBackspace:
            if (input.length() > 0) {
                input.remove(input.length() - 1);
            }
            return true;
    }
    if (key >= 0x20 && input.length() < app_config::max_setup_input_length) {
        input += key;
    }
    return true;
}

void apply_wifi(wifi_setup::Outcome outcome) {
    if (outcome == wifi_setup::Outcome::Saved) {
        settings().wifi_ssid = wifi_setup::ssid();
        settings().wifi_password = wifi_setup::password();
        dirty = true;
        reconnect_needed = true;
    }
}

void leave() {
    if (dirty) {
        settings_store::save(settings());
        dirty = false;
    }
    if (reconnect_needed) {
        reconnect_needed = false;
        reconnect();
    }
    go_home();
}

ServiceStatus status() {
    return ServiceStatus::Ready;
}

void draw_logo(lgfx::LovyanGFX& gfx, int32_t x, int32_t y) {
    const int cx = x + 32;
    const int cy = y + 32;
    for (int tooth = 0; tooth < 8; ++tooth) {
        const float angle = tooth * static_cast<float>(M_PI) / 4.0f;
        gfx.drawWideLine(cx + static_cast<int>(18 * cosf(angle)),
                         cy + static_cast<int>(18 * sinf(angle)),
                         cx + static_cast<int>(28 * cosf(angle)),
                         cy + static_cast<int>(28 * sinf(angle)), 5.0f, kAccent);
    }
    gfx.fillCircle(cx, cy, 21, kAccent);
    gfx.fillCircle(cx, cy, 9, ui::color::kSurface);
}

void open() {
    wifi_setup::stop();
    collect_fields();
    selected = 0;
    dirty = false;
    reconnect_needed = false;
    end_edit();
}

void draw() {
    if (wifi_setup::active()) {
        wifi_setup::draw();
        return;
    }
    ui::clear();
    if (editing) {
        draw_editor();
    } else {
        draw_list();
    }
    ui::present();
}

bool handle_key(char key) {
    if (wifi_setup::active()) {
        apply_wifi(wifi_setup::handle_key(key));
        return true;
    }
    if (editing) {
        return handle_editor_key(key);
    }
    switch (key) {
        case ext_key::kUp:
            selected = selected > 0 ? selected - 1 : selected;
            return true;
        case ext_key::kDown:
            selected = selected + 1 < field_count ? selected + 1 : selected;
            return true;
        case ext_key::kEnter:
        case ext_key::kRight:
        case 'e':
            begin_edit();
            return true;
        case ext_key::kEscape:  // saves, then returns to the menu
            leave();
            return true;
    }
    return false;
}

}  // namespace

const ServiceExtension settings_extension = {
    "SETTINGS",
    's',
    kAccent,
    status,
    draw_logo,
    nullptr,
    open,
    draw,
    handle_key,
    nullptr,
};

// Settings is always the last carousel entry.
HOMELAB_REGISTER_EXTENSION(settings_extension, 1000)

}  // namespace host
