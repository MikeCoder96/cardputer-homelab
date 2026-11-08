#include <M5Cardputer.h>
#include <Preferences.h>
#include <WiFi.h>

#include "extensions/nut/nut_extension.h"

namespace nut_extension {
namespace {

constexpr unsigned long kNutTimeoutMs = 5000;

String nut_host;
uint16_t nut_port = 3493;
String nut_name;
String nut_status_value;
String nut_battery_charge;
String nut_load;
String nut_runtime;
String nut_input_voltage;
String nut_error;
bool nut_online = false;

String shorten(const String& value, size_t max_length) {
    if (value.length() <= max_length) {
        return value;
    }
    return value.substring(0, max_length - 1) + "~";
}

void load_configuration() {
    Preferences preferences;
    if (!preferences.begin("nut", true)) {
        return;
    }
    nut_host = preferences.getString("host", "");
    nut_port = preferences.getUShort("port", 3493);
    nut_name = preferences.getString("name", "");
    preferences.end();
}

void write_string(const char* key, const String& value) {
    Preferences preferences;
    if (!preferences.begin("nut", false)) {
        return;
    }
    preferences.putString(key, value);
    preferences.end();
}

void read_host(String& value) {
    load_configuration();
    value = nut_host;
}

void write_host(const String& value) {
    nut_host = value;
    write_string("host", value);
}

void read_port(String& value) {
    load_configuration();
    value = String(nut_port);
}

void write_port(const String& value) {
    const int parsed = constrain(value.toInt(), 1, 65535);
    nut_port = static_cast<uint16_t>(parsed);
    Preferences preferences;
    if (preferences.begin("nut", false)) {
        preferences.putUShort("port", nut_port);
        preferences.end();
    }
}

void read_ups_name(String& value) {
    load_configuration();
    value = nut_name;
}

void write_ups_name(const String& value) {
    nut_name = value;
    write_string("name", value);
}

size_t settings_provider(ExtensionSettingField* fields, size_t capacity) {
    if (capacity < 3) {
        return 0;
    }
    fields[0] = {
        "NUT UPS", "Host", false, false, read_host, write_host
    };
    fields[1] = {
        "NUT UPS", "Port", false, false, read_port, write_port
    };
    fields[2] = {
        "NUT UPS", "UPS name", false, false, read_ups_name, write_ups_name
    };
    return 3;
}

bool read_line(WiFiClient& client, String& line) {
    const unsigned long deadline = millis() + kNutTimeoutMs;
    while (millis() < deadline) {
        if (client.available()) {
            line = client.readStringUntil('\n');
            line.trim();
            return true;
        }
        delay(10);
    }
    return false;
}

bool query(const String& command, String* variable_lines, size_t capacity, size_t& count) {
    count = 0;
    WiFiClient client;
    if (!client.connect(nut_host.c_str(), nut_port)) {
        nut_error = "NUT connection failed";
        return false;
    }
    client.print(command);
    client.print('\n');

    String line;
    bool completed = false;
    while (read_line(client, line)) {
        if (line.startsWith("END ")) {
            completed = true;
            break;
        }
        if (count < capacity) {
            variable_lines[count++] = line;
        }
    }
    client.stop();
    if (!completed) {
        nut_error = "NUT response timeout";
        return false;
    }
    if (count > 0 && variable_lines[0].startsWith("ERR ")) {
        nut_error = shorten(variable_lines[0], 32);
        return false;
    }
    return true;
}

bool discover_ups_name() {
    String lines[8];
    size_t count = 0;
    if (!query("LIST UPS", lines, 8, count)) {
        return false;
    }
    for (size_t index = 0; index < count; ++index) {
        if (!lines[index].startsWith("UPS ")) {
            continue;
        }
        const int start = 4;
        const int end = lines[index].indexOf(' ', start);
        if (end > start) {
            nut_name = lines[index].substring(start, end);
            return true;
        }
    }
    nut_error = "No UPS found";
    return false;
}

void parse_variable(const String& line) {
    if (!line.startsWith("VAR ")) {
        return;
    }
    const int key_start = line.indexOf(' ', 4) + 1;
    const int key_end = line.indexOf(' ', key_start);
    const int value_start = line.indexOf('"', key_end) + 1;
    const int value_end = line.lastIndexOf('"');
    if (key_start <= 0 || key_end <= key_start || value_start <= 0 ||
        value_end < value_start) {
        return;
    }
    const String key = line.substring(key_start, key_end);
    const String value = line.substring(value_start, value_end);
    if (key == "ups.status") {
        nut_status_value = value;
    } else if (key == "battery.charge") {
        nut_battery_charge = value;
    } else if (key == "ups.load") {
        nut_load = value;
    } else if (key == "battery.runtime") {
        nut_runtime = value;
    } else if (key == "input.voltage") {
        nut_input_voltage = value;
    }
}

bool refresh() {
    load_configuration();
    nut_online = false;
    nut_error = "";
    nut_status_value = "-";
    nut_battery_charge = "-";
    nut_load = "-";
    nut_runtime = "-";
    nut_input_voltage = "-";
    if (WiFi.status() != WL_CONNECTED) {
        nut_error = "WiFi disconnected";
        return false;
    }
    if (nut_host.isEmpty()) {
        nut_error = "NUT host not configured";
        return false;
    }
    if (nut_name.isEmpty() && !discover_ups_name()) {
        return false;
    }

    String lines[32];
    size_t count = 0;
    if (!query("LIST VAR " + nut_name, lines, 32, count)) {
        return false;
    }
    for (size_t index = 0; index < count; ++index) {
        parse_variable(lines[index]);
    }
    nut_online = true;
    return true;
}

void draw_header(const char* title) {
    M5Cardputer.Display.clear();
    M5Cardputer.Display.setCursor(0, 0);
    M5Cardputer.Display.setTextSize(2);
    M5Cardputer.Display.setTextColor(TFT_WHITE, TFT_BLACK);
    M5Cardputer.Display.println(title);
    M5Cardputer.Display.drawFastHLine(
        0, 20, M5Cardputer.Display.width(), TFT_DARKGREY);
    M5Cardputer.Display.setCursor(0, 24);
    M5Cardputer.Display.setTextSize(1);
}

void draw_progress_bar(int x, int y, int width, float fraction, uint16_t color) {
    fraction = constrain(fraction, 0.0f, 1.0f);
    M5Cardputer.Display.drawRect(x, y, width, 6, TFT_DARKGREY);
    const int fill_width = static_cast<int>((width - 2) * fraction);
    if (fill_width > 0) {
        M5Cardputer.Display.fillRect(x + 1, y + 1, fill_width, 4, color);
    }
}

int percentage(const String& value) {
    const int result = value.toInt();
    return constrain(result, 0, 100);
}

void draw() {
    draw_header("NUT UPS");
    if (!nut_error.isEmpty()) {
        M5Cardputer.Display.fillCircle(12, 35, 5, TFT_RED);
        M5Cardputer.Display.drawString("Request failed", 25, 30);
        M5Cardputer.Display.setTextColor(TFT_YELLOW, TFT_BLACK);
        M5Cardputer.Display.drawString(shorten(nut_error, 35), 8, 49);
        M5Cardputer.Display.setTextColor(TFT_WHITE, TFT_BLACK);
        M5Cardputer.Display.drawString("R retry    Left back", 8, 119);
        return;
    }

    M5Cardputer.Display.drawString("UPS " + shorten(nut_name, 27), 6, 28);
    M5Cardputer.Display.fillCircle(
        229, 32, 4, nut_status_value == "OL" ? TFT_GREEN : TFT_YELLOW);
    M5Cardputer.Display.drawString(nut_status_value, 188, 28);

    const int battery = percentage(nut_battery_charge);
    const int load = percentage(nut_load);
    M5Cardputer.Display.drawString("BATTERY", 6, 45);
    draw_progress_bar(55, 45, 125, battery / 100.0f, TFT_GREEN);
    M5Cardputer.Display.drawString(String(battery) + "%", 187, 43);
    M5Cardputer.Display.drawString("LOAD", 6, 59);
    draw_progress_bar(
        55, 59, 125, load / 100.0f,
        load >= 90 ? TFT_RED : load >= 75 ? TFT_YELLOW : TFT_CYAN);
    M5Cardputer.Display.drawString(String(load) + "%", 187, 57);
    M5Cardputer.Display.drawString("Runtime " + shorten(nut_runtime, 16), 6, 76);
    M5Cardputer.Display.drawString("Input " + shorten(nut_input_voltage, 16) + " V", 125, 76);
    M5Cardputer.Display.setTextColor(TFT_LIGHTGREY, TFT_BLACK);
    M5Cardputer.Display.drawString("R refresh   Left back", 8, 119);
    M5Cardputer.Display.setTextColor(TFT_WHITE, TFT_BLACK);
}

const char* status() {
    if (WiFi.status() != WL_CONNECTED) {
        return "OFFLINE";
    }
    return nut_online ? "ONLINE" : "NOT CHECKED";
}

uint16_t status_color() {
    return nut_online ? TFT_GREEN : TFT_YELLOW;
}

void logo() {
    const int center_x = M5Cardputer.Display.width() / 2;
    M5Cardputer.Display.drawRoundRect(center_x - 42, 40, 84, 48, 6, TFT_CYAN);
    M5Cardputer.Display.drawRect(center_x - 25, 50, 50, 27, TFT_CYAN);
    M5Cardputer.Display.fillRect(center_x - 17, 57, 34, 12, TFT_CYAN);
    M5Cardputer.Display.drawLine(center_x - 16, 88, center_x - 16, 98, TFT_CYAN);
    M5Cardputer.Display.drawLine(center_x + 16, 88, center_x + 16, 98, TFT_CYAN);
}

void initialize() {
    refresh();
}

void open() {
    refresh();
    draw();
}

void handle_key(char key) {
    if (key == 'r') {
        refresh();
        draw();
    }
}

}  // namespace

const ServiceExtension extension = {
    "NUT UPS",
    'n',
    status,
    status_color,
    logo,
    initialize,
    open,
    settings_provider,
    draw,
    handle_key,
    true,
};

}  // namespace nut_extension
