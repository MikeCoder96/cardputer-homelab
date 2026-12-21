#include "app/wifi_setup.h"

#include <M5Cardputer.h>
#include <WiFi.h>

#include <algorithm>

#include "app/host.h"
#include "app_config.h"
#include "extensions/framework/service_extension.h"
#include "ui/ui.h"

namespace wifi_setup {
namespace {

using ui::color::kMuted;
using ui::color::kText;

constexpr uint16_t kAccent = ui::color::kInfo;
constexpr size_t kMaxSsid = 32;       // IEEE 802.11
constexpr size_t kMaxPassword = 63;   // WPA2 passphrase
constexpr size_t kMaxNetworks = 24;
constexpr size_t kVisibleRows = 4;
constexpr int kRowHeight = 22;

enum class Step : uint8_t { Mode, Networks, Name, Password, Result };

struct Network {
    String ssid;
    int32_t rssi = -100;
    bool secured = true;
};

bool running = false;
Step step = Step::Mode;
const char* back_label = "Cancel";

String initial_ssid;
String initial_password;

bool guided = false;          // chose Guided (the "Other network" row leads to Name, still guided)
size_t mode_selected = 0;
Network networks[kMaxNetworks];
size_t network_count = 0;
size_t network_selected = 0;
String scan_notice;

String input;
String notice;
bool require_password = false;  // a secured network picked from the scan needs one
bool from_list = false;         // the name was picked from the scan, not typed

String chosen_ssid;
String chosen_password;

// Set once the flow has interrupted the board's own connection attempts (a scan or a test), so
// that leaving without saving puts the saved network back.
bool touched_wifi = false;

bool connected = false;
String failure;
String ip_text;
int32_t signal_dbm = 0;

void text_entry(bool enabled) {
    host::set_text_input(enabled);
}

// ------------------------------------------------------------------ scanning

void scan() {
    ui::loading("WI-FI", kAccent, "Scanning for networks...");
    WiFi.mode(WIFI_STA);
    if (WiFi.status() != WL_CONNECTED) {
        // The radio refuses to scan while it is still retrying a network, which is the usual case
        // when the saved one is out of range. Stop the retries for the scan.
        WiFi.setAutoReconnect(false);
        WiFi.disconnect();
        delay(200);
        touched_wifi = true;
    }
    const int found = WiFi.scanNetworks();  // blocks a few seconds; hidden networks are skipped
    network_count = 0;
    scan_notice = "";
    if (found < 0) {
        scan_notice = "Scan failed";
    }
    for (int index = 0; index < found; ++index) {
        const String name = WiFi.SSID(index);
        if (name.isEmpty()) {
            continue;
        }
        const int32_t rssi = WiFi.RSSI(index);
        // Repeaters and mesh nodes share a name: keep the strongest entry.
        bool duplicate = false;
        for (size_t known = 0; known < network_count; ++known) {
            if (networks[known].ssid == name) {
                duplicate = true;
                if (rssi > networks[known].rssi) {
                    networks[known].rssi = rssi;
                    networks[known].secured = WiFi.encryptionType(index) != WIFI_AUTH_OPEN;
                }
                break;
            }
        }
        if (!duplicate && network_count < kMaxNetworks) {
            networks[network_count].ssid = name;
            networks[network_count].rssi = rssi;
            networks[network_count].secured = WiFi.encryptionType(index) != WIFI_AUTH_OPEN;
            ++network_count;
        }
    }
    WiFi.scanDelete();
    std::sort(networks, networks + network_count,
              [](const Network& a, const Network& b) { return a.rssi > b.rssi; });
    network_selected = 0;
    for (size_t index = 0; index < network_count; ++index) {
        if (networks[index].ssid == initial_ssid) {
            network_selected = index;  // the saved network, if it is in range
            break;
        }
    }
    if (network_count == 0 && scan_notice.isEmpty()) {
        scan_notice = "No networks found";
    }
}

// ------------------------------------------------------------------- testing

void test_connection() {
    ui::loading("WI-FI", kAccent, "Connecting to " + chosen_ssid + "...");
    touched_wifi = true;
    WiFi.mode(WIFI_STA);
    WiFi.setAutoReconnect(false);  // the status must settle on a final answer
    WiFi.disconnect();
    WiFi.begin(chosen_ssid.c_str(), chosen_password.c_str());
    const unsigned long started = millis();
    wl_status_t status = WL_DISCONNECTED;
    while (millis() - started < app_config::wifi_timeout_ms) {
        status = WiFi.status();
        if (status == WL_CONNECTED || status == WL_NO_SSID_AVAIL || status == WL_CONNECT_FAILED) {
            break;
        }
        delay(100);
    }
    WiFi.setAutoReconnect(true);
    connected = status == WL_CONNECTED;
    if (connected) {
        ip_text = WiFi.localIP().toString();
        signal_dbm = WiFi.RSSI();
        failure = "";
    } else {
        WiFi.disconnect();
        if (status == WL_NO_SSID_AVAIL) {
            failure = "Network not found. Check the name; the Cardputer only sees 2.4 GHz.";
        } else if (status == WL_CONNECT_FAILED) {
            failure = "Wrong password, or the network refused the connection.";
        } else {
            failure = "No answer after " + String(app_config::wifi_timeout_ms / 1000) + " s.";
        }
    }
    step = Step::Result;
    text_entry(false);
}

// -------------------------------------------------------------------- drawing

void draw_signal(int x, int baseline, int32_t rssi, bool active) {
    const int level = rssi > -55 ? 4 : rssi > -65 ? 3 : rssi > -75 ? 2 : 1;
    for (int bar = 0; bar < 4; ++bar) {
        const int height = 3 + bar * 2;
        ui::gfx().fillRect(x + bar * 4, baseline - height, 3, height,
                           bar < level ? (active ? kText : kMuted) : ui::color::kDim);
    }
}

void draw_lock(int x, int cy, uint16_t color) {
    lgfx::LovyanGFX& gfx = ui::gfx();
    gfx.drawRoundRect(x + 1, cy - 5, 5, 6, 2, color);
    gfx.fillRect(x, cy - 2, 7, 5, color);
}

void pill_for_mode() {
    ui::header_pill(guided ? "GUIDED" : "MANUAL", kAccent);
}

void draw_mode() {
    ui::header("WI-FI SETUP", kAccent);
    struct Row {
        const char* title;
        const char* detail;
    };
    static const Row rows[] = {
        {"Guided", "Scan and pick a network"},
        {"Manual", "Type the name and password"},
    };
    constexpr int kModeRow = 34;
    for (size_t index = 0; index < 2; ++index) {
        const int y = 30 + static_cast<int>(index) * (kModeRow + 4);
        const bool active = index == mode_selected;
        if (active) {
            ui::row_highlight(y, kModeRow, kAccent);
        }
        ui::text(rows[index].title, 14, y + 11, ui::font_body(), active ? kText : kMuted);
        ui::text(rows[index].detail, 14, y + 25, ui::font_small(), active ? kMuted : ui::color::kDim);
    }
    const String current = initial_ssid.isEmpty() ? String("not set") : initial_ssid;
    ui::text(ui::fit("Now: " + current, 224, ui::font_small()), 8, 112, ui::font_small(), kMuted);
    const ui::Hint hints[] = {{ui::kKeyUpDown, "Move"}, {ui::kKeyEnter, "Select"}, {"ESC", back_label}};
    ui::footer(hints);
}

void draw_networks() {
    ui::header("WI-FI", kAccent);
    pill_for_mode();
    const size_t rows = network_count + 1;  // the last row is "Other network..."
    const size_t first = ui::window_start(network_selected, kVisibleRows, rows);
    const size_t last = std::min(rows, first + kVisibleRows);
    for (size_t index = first; index < last; ++index) {
        const int y = ui::kContentTop + static_cast<int>(index - first) * kRowHeight;
        const bool active = index == network_selected;
        if (active) {
            ui::row_highlight(y, kRowHeight, kAccent);
        }
        if (index == network_count) {
            ui::text("Other network...", 14, y + 11, ui::font_body(), active ? kText : kMuted);
            continue;
        }
        const Network& network = networks[index];
        ui::text(ui::fit(network.ssid, 150, ui::font_body()), 14, y + 11, ui::font_body(),
                 active ? kText : kMuted);
        draw_signal(210, y + 16, network.rssi, active);
        if (network.secured) {
            draw_lock(196, y + 11, active ? kText : ui::color::kDim);
        }
    }
    ui::scrollbar(ui::kContentTop, kRowHeight * kVisibleRows, first, kVisibleRows, rows);
    if (!scan_notice.isEmpty()) {
        ui::banner(ui::kContentTop + kRowHeight * 2, scan_notice, ui::color::kWarn);
    }
    static const ui::Hint hints[] = {
        {ui::kKeyUpDown, "Move"}, {ui::kKeyEnter, "Select"}, {"R", "Rescan"}};
    ui::footer(hints);
}

void draw_text_step(const char* label, const char* hint, size_t limit) {
    ui::header("WI-FI", kAccent);
    pill_for_mode();
    ui::text(label, ui::kMargin, 39, ui::font_body(), kText);
    ui::text(ui::fit(hint, 224, ui::font_small()), ui::kMargin, 54, ui::font_small(), kMuted);
    ui::input_box(64, input, false, kAccent);  // shown while typing, so it can be checked
    ui::text(String(input.length()) + " / " + String(limit), ui::kWidth - ui::kMargin, 98,
             ui::font_small(), kMuted, ui::Datum::middle_right);
    if (!notice.isEmpty()) {
        ui::text(notice, ui::kMargin, 98, ui::font_small(), ui::color::kWarn);
    }
    static const ui::Hint hints[] = {{ui::kKeyEnter, "Next"}, {"DEL", "Erase"}, {"ESC", "Back"}};
    ui::footer(hints);
}

void draw_result() {
    ui::header("WI-FI", kAccent);
    ui::header_pill(connected ? "CONNECTED" : "FAILED",
                    connected ? ui::color::kGood : ui::color::kBad);
    ui::card(ui::kMargin, 30, ui::kWidth - ui::kMargin * 2, 84);
    const uint16_t color = connected ? ui::color::kGood : ui::color::kBad;
    ui::gfx().fillCircle(34, 72, 14, ui::mix(color, ui::color::kSurface, 64));
    ui::gfx().drawCircle(34, 72, 14, color);
    ui::text(connected ? "OK" : "!", 34, 72, ui::font_body(), color, ui::Datum::middle_center);
    ui::text(connected ? "Connected" : "Not connected", 58, 46, ui::font_body(), color);
    ui::text(ui::fit(chosen_ssid, 168, ui::font_small()), 58, 62, ui::font_small(), kText);
    if (connected) {
        ui::text("IP " + ip_text, 58, 77, ui::font_small(), kMuted);
        ui::text("Signal " + String(signal_dbm) + " dBm", 58, 90, ui::font_small(), kMuted);
        static const ui::Hint hints[] = {{ui::kKeyEnter, "Save"}, {"ESC", "Back"}};
        ui::footer(hints);
        return;
    }
    String first;
    String second;
    ui::wrap(failure, 168, first, second);
    ui::text(first, 58, 77, ui::font_small(), kMuted);
    ui::text(second, 58, 90, ui::font_small(), kMuted);
    static const ui::Hint hints[] = {{ui::kKeyEnter, "Retry"}, {"P", "Password"}, {"S", "Save anyway"}};
    ui::footer(hints);
}

// ------------------------------------------------------------------ key handling

// Back to the saved network after a scan or test that was not kept. A saved flow leaves this to
// the caller, which reconnects with the new credentials.
void restore_saved_wifi() {
    if (!touched_wifi) {
        return;
    }
    touched_wifi = false;
    WiFi.setAutoReconnect(true);
    WiFi.disconnect();
    if (!initial_ssid.isEmpty()) {
        WiFi.begin(initial_ssid.c_str(), initial_password.c_str());
    }
}

Outcome finish(Outcome outcome) {
    running = false;
    text_entry(false);
    if (outcome == Outcome::Cancelled) {
        restore_saved_wifi();
    } else {
        touched_wifi = false;
    }
    return outcome;
}

void go_mode() {
    step = Step::Mode;
    text_entry(false);
}

void begin_name() {
    step = Step::Name;
    notice = "";
    input = guided ? String() : initial_ssid;
    text_entry(true);
}

void begin_password() {
    step = Step::Password;
    notice = "";
    input = chosen_ssid == initial_ssid ? initial_password : String();
    text_entry(true);
}

void edit_text(char key) {
    if (key == ext_key::kBackspace) {
        if (input.length() > 0) {
            input.remove(input.length() - 1);
        }
    } else if (key >= 0x20) {
        const size_t limit = step == Step::Name ? kMaxSsid : kMaxPassword;
        if (input.length() < limit) {
            input += key;
        }
    }
    notice = "";
}

bool is_back(char key) {
    return key == ext_key::kEscape || key == ext_key::kLeft;
}

Outcome handle_mode(char key) {
    switch (key) {
        case ext_key::kUp:
        case ext_key::kDown:
            mode_selected = 1 - mode_selected;
            return Outcome::Active;
        case 'g':
            mode_selected = 0;
            break;
        case 'm':
            mode_selected = 1;
            break;
        case ext_key::kEnter:
            break;
        default:
            return is_back(key) ? finish(Outcome::Cancelled) : Outcome::Active;
    }
    guided = mode_selected == 0;
    if (guided) {
        scan();
        step = Step::Networks;
    } else {
        begin_name();
    }
    return Outcome::Active;
}

Outcome handle_networks(char key) {
    const size_t rows = network_count + 1;
    switch (key) {
        case ext_key::kUp:
            network_selected = network_selected > 0 ? network_selected - 1 : 0;
            break;
        case ext_key::kDown:
            network_selected = std::min(network_selected + 1, rows - 1);
            break;
        case 'r':
            scan();
            break;
        case ext_key::kEnter:
            if (network_selected == network_count) {
                begin_name();  // a hidden network or one out of range
                break;
            }
            chosen_ssid = networks[network_selected].ssid;
            require_password = networks[network_selected].secured;
            from_list = true;
            if (require_password) {
                begin_password();
            } else {
                chosen_password = "";
                test_connection();
            }
            break;
        default:
            if (is_back(key)) {
                go_mode();
            }
    }
    return Outcome::Active;
}

Outcome handle_name(char key) {
    if (is_back(key)) {
        if (guided) {
            step = Step::Networks;
            text_entry(false);
        } else {
            go_mode();
        }
        return Outcome::Active;
    }
    if (key == ext_key::kEnter) {
        String name = input;
        name.trim();
        if (name.isEmpty()) {
            notice = "Enter the network name";
            return Outcome::Active;
        }
        chosen_ssid = name;
        require_password = false;  // typed by hand: an empty password means an open network
        from_list = false;
        begin_password();
        return Outcome::Active;
    }
    if (key == ext_key::kUp || key == ext_key::kDown || key == ext_key::kRight) {
        return Outcome::Active;
    }
    edit_text(key);
    return Outcome::Active;
}

Outcome handle_password(char key) {
    if (is_back(key)) {
        if (from_list) {
            step = Step::Networks;
            text_entry(false);
            return Outcome::Active;
        }
        step = Step::Name;
        notice = "";
        input = chosen_ssid;
        return Outcome::Active;
    }
    if (key == ext_key::kEnter) {
        if (require_password && input.isEmpty()) {
            notice = "This network needs a password";
            return Outcome::Active;
        }
        chosen_password = input;
        test_connection();
        return Outcome::Active;
    }
    if (key == ext_key::kUp || key == ext_key::kDown || key == ext_key::kRight) {
        return Outcome::Active;
    }
    edit_text(key);
    return Outcome::Active;
}

Outcome handle_result(char key) {
    if (is_back(key)) {
        go_mode();
        return Outcome::Active;
    }
    if (connected) {
        return key == ext_key::kEnter ? finish(Outcome::Saved) : Outcome::Active;
    }
    switch (key) {
        case ext_key::kEnter:
        case 'r':
            test_connection();
            break;
        case 'p':
            input = chosen_password;
            step = Step::Password;
            notice = "";
            text_entry(true);
            break;
        case 's':
            return finish(Outcome::Saved);
    }
    return Outcome::Active;
}

}  // namespace

void start(const String& current_ssid, const String& current_password, const char* label) {
    running = true;
    back_label = label;
    initial_ssid = current_ssid;
    initial_password = current_password;
    chosen_ssid = current_ssid;
    chosen_password = current_password;
    guided = false;
    mode_selected = 0;
    network_count = 0;
    network_selected = 0;
    scan_notice = "";
    notice = "";
    input = "";
    connected = false;
    from_list = false;
    touched_wifi = false;
    go_mode();
}

bool active() {
    return running;
}

void stop() {
    if (running) {
        running = false;
        text_entry(false);
        restore_saved_wifi();
    }
}

Outcome handle_key(char key) {
    if (!running) {
        return Outcome::Cancelled;
    }
    switch (step) {
        case Step::Mode:
            return handle_mode(key);
        case Step::Networks:
            return handle_networks(key);
        case Step::Name:
            return handle_name(key);
        case Step::Password:
            return handle_password(key);
        case Step::Result:
            return handle_result(key);
    }
    return Outcome::Active;
}

void draw() {
    ui::clear();
    switch (step) {
        case Step::Mode:
            draw_mode();
            break;
        case Step::Networks:
            draw_networks();
            break;
        case Step::Name:
            draw_text_step("Network name", "Exactly as it appears; case matters", kMaxSsid);
            break;
        case Step::Password:
            draw_text_step("Password", require_password ? "Shown while you type" : "Empty for an open network",
                           kMaxPassword);
            break;
        case Step::Result:
            draw_result();
            break;
    }
    ui::present();
}

const String& ssid() {
    return chosen_ssid;
}

const String& password() {
    return chosen_password;
}

}  // namespace wifi_setup
