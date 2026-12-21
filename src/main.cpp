#include <M5Cardputer.h>
#include <WiFi.h>

#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include "app/host.h"
#include "app/wifi_setup.h"
#include "app_config.h"
#include "extensions/file_apps/file_apps.h"
#include "extensions/framework/extension_registry.h"
#include "extensions/wireguard/wireguard_extension.h"
#include "settings.h"
#include "ui/ui.h"

namespace {

using ui::color::kMuted;
using ui::color::kText;

constexpr uint16_t kShellAccent = ui::color::kInfo;

enum class Screen : uint8_t {
    Setup,
    Home,
    Extension,
    Confirm,
};

struct SetupField {
    const char* label;
    const char* hint;
    String settings_store::Settings::*member;
    bool secret;
};

// Wi-Fi comes first, through the guided/manual flow in app/wifi_setup.cpp.
const SetupField setup_fields[] = {
    {"OMV username", "OpenMediaVault web interface user",
     &settings_store::Settings::omv_username, false},
    {"OMV password", "Stored on this device only",
     &settings_store::Settings::omv_password, true},
};
constexpr size_t kSetupFieldCount = sizeof(setup_fields) / sizeof(setup_fields[0]);

settings_store::Settings app_settings;
Screen screen = Screen::Home;
size_t selected_service = 0;
size_t active_service = 0;
bool text_input = false;
host::ConfirmRequest pending_confirm;
size_t setup_index = 0;
bool setup_wifi = false;  // the Wi-Fi flow runs before the text fields
String setup_input;
unsigned long last_home_draw = 0;
unsigned long last_tick = 0;

size_t service_count() {
    return extension_registry::count();
}

const ServiceExtension& service(size_t index) {
    return extension_registry::at(index);
}

void set_landscape() {
    M5Cardputer.Display.setRotation(0);
    if (M5Cardputer.Display.width() < M5Cardputer.Display.height()) {
        M5Cardputer.Display.setRotation(1);
    }
}

// Starts connecting in the background; WiFi.begin() returns immediately.
void start_wifi() {
    if (app_settings.wifi_ssid.isEmpty()) {
        return;
    }
    WiFi.mode(WIFI_STA);
    WiFi.setAutoReconnect(true);
    WiFi.begin(app_settings.wifi_ssid.c_str(), app_settings.wifi_password.c_str());
}

// Set when the Settings button ended a boot wait: the user wants Settings, not Home.
bool settings_requested = false;

// Any key, or the Settings button, ends a wait for Wi-Fi or the VPN. Otherwise a network that is
// out of range (a new place) would hold the screen for the whole timeout before Settings is
// reachable to pick another one.
bool wait_skipped() {
    M5Cardputer.update();
    if (M5Cardputer.BtnA.isPressed()) {
        settings_requested = true;
        return true;
    }
    return M5Cardputer.Keyboard.isChange() && M5Cardputer.Keyboard.isPressed();
}

void wait_for_wifi() {
    if (app_settings.wifi_ssid.isEmpty() || WiFi.status() == WL_CONNECTED) {
        return;
    }
    ui::loading("HOMELAB", kShellAccent,
                "Any key skips. Connecting to " + app_settings.wifi_ssid + "...");
    const unsigned long started = millis();
    while (WiFi.status() != WL_CONNECTED &&
           millis() - started < app_config::wifi_timeout_ms) {
        if (wait_skipped()) {
            return;
        }
        delay(50);
    }
}

// With the VPN on, services are only reached through the tunnel, so the first checks wait for it
// (or for it to fail). The tunnel task brings it up as soon as Wi-Fi is connected.
void wait_for_vpn() {
    if (WiFi.status() != WL_CONNECTED || !wireguard_extension::coming_up()) {
        return;
    }
    ui::loading("HOMELAB", kShellAccent, "Any key skips. Connecting the VPN...");
    const unsigned long started = millis();
    while (wireguard_extension::coming_up() &&
           millis() - started < app_config::vpn_timeout_ms) {
        if (wait_skipped()) {
            return;
        }
        delay(100);
    }
}

void connect_wifi() {
    start_wifi();
    wait_for_wifi();
    wait_for_vpn();
}

// ---------------------------------------------------------------- first checks
//
// Each service is checked once after Wi-Fi connects, on a background task, so
// Home stays responsive. The shell never calls into the extension being checked
// except status(): opening it waits for its check. Settings can edit any
// extension's fields, so checks pause while Settings is open.

static_assert(extension_registry::kCapacity <= 32, "pending_checks holds one bit per service");

constexpr uint32_t kCheckTaskStackBytes = 16 * 1024;

portMUX_TYPE check_lock = portMUX_INITIALIZER_UNLOCKED;
uint32_t pending_checks = 0;  // one bit per registry index
int running_check = -1;       // registry index being checked, -1 when idle
bool checks_paused = false;
volatile size_t preferred_check = 0;    // the service on Home is checked first
volatile bool check_finished = false;   // Home redraws when set
TaskHandle_t check_task = nullptr;

// Claims the next pending service for the task; -1 when none is left or paused.
int take_next_check() {
    portENTER_CRITICAL(&check_lock);
    int index = -1;
    if (!checks_paused && pending_checks != 0) {
        const size_t preferred = preferred_check;
        index = (pending_checks & (1u << preferred)) != 0 ? static_cast<int>(preferred)
                                                          : __builtin_ctz(pending_checks);
        pending_checks &= ~(1u << index);
    }
    running_check = index;
    portEXIT_CRITICAL(&check_lock);
    return index;
}

void run_checks(void*) {
    for (;;) {
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        for (int index = take_next_check(); index >= 0; index = take_next_check()) {
            service(static_cast<size_t>(index)).initialize();
            check_finished = true;
        }
    }
}

void wake_checks() {
    if (check_task == nullptr) {
        xTaskCreatePinnedToCore(run_checks, "service-checks", kCheckTaskStackBytes, nullptr, 1,
                                &check_task, 0);
    }
    xTaskNotifyGive(check_task);
}

void initialize_services() {
    uint32_t pending = 0;
    if (WiFi.status() == WL_CONNECTED) {
        for (size_t index = 0; index < service_count(); ++index) {
            if (service(index).initialize != nullptr) {
                pending |= 1u << index;
            }
        }
    }
    portENTER_CRITICAL(&check_lock);
    pending_checks = pending;
    portEXIT_CRITICAL(&check_lock);
    if (pending != 0) {
        wake_checks();
    }
}

bool check_waiting(size_t index) {
    portENTER_CRITICAL(&check_lock);
    const bool waiting =
        (pending_checks & (1u << index)) != 0 || running_check == static_cast<int>(index);
    portEXIT_CRITICAL(&check_lock);
    return waiting;
}

bool check_running(int index) {
    portENTER_CRITICAL(&check_lock);
    const bool running = index < 0 ? running_check >= 0 : running_check == index;
    portEXIT_CRITICAL(&check_lock);
    return running;
}

void set_checks_paused(bool paused) {
    portENTER_CRITICAL(&check_lock);
    const bool resumed = checks_paused && !paused;
    checks_paused = paused;
    const bool pending = pending_checks != 0;
    portEXIT_CRITICAL(&check_lock);
    if (resumed && pending) {
        wake_checks();
    }
}

// Takes service index off the queue before it opens, since open() checks it
// itself. With wait_for_all (Settings), every running check has to finish.
void claim_check(size_t index, bool wait_for_all) {
    portENTER_CRITICAL(&check_lock);
    pending_checks &= ~(1u << index);
    portEXIT_CRITICAL(&check_lock);
    const int running = wait_for_all ? -1 : static_cast<int>(index);
    if (!check_running(running)) {
        return;
    }
    const ServiceExtension& extension = service(index);
    ui::loading(extension.name, extension.accent, "Finishing a service check...");
    while (check_running(running)) {
        delay(20);
    }
}

// A shield next to the title while the VPN is switched on: green once the tunnel is up, amber
// while it is coming up or waiting for Wi-Fi, red when it cannot start. Nothing when it is off.
void draw_vpn_icon(int x, int baseline) {
    if (!wireguard_extension::enabled()) {
        return;
    }
    uint16_t color = ui::color::kBad;
    switch (wireguard_extension::state()) {
        case wireguard_extension::State::Up:
            color = ui::color::kGood;
            break;
        case wireguard_extension::State::Connecting:
        case wireguard_extension::State::WaitingForWifi:
            color = ui::color::kWarn;
            break;
        default:
            break;
    }
    lgfx::LovyanGFX& gfx = ui::gfx();
    const int top = baseline - 11;
    gfx.fillRoundRect(x, top, 12, 8, 2, color);
    gfx.fillTriangle(x, top + 6, x + 11, top + 6, x + 5, top + 14, color);
    gfx.drawLine(x + 3, top + 5, x + 5, top + 8, ui::color::kBackground);  // a check mark
    gfx.drawLine(x + 5, top + 8, x + 9, top + 3, ui::color::kBackground);
}

void draw_home() {
    const ServiceExtension& extension = service(selected_service);
    const ServiceStatus status = extension.status();
    lgfx::LovyanGFX& gfx = ui::gfx();

    ui::clear();
    const int title_width = ui::header("HOMELAB", extension.accent);
    draw_vpn_icon(12 + title_width + 8, 15);
    preferred_check = selected_service;
    if (status == ServiceStatus::NotChecked && check_waiting(selected_service)) {
        ui::header_pill("CHECKING", ui::color::kInfo);
    } else {
        ui::header_pill(service_status_label(status), service_status_color(status));
    }

    ui::card(36, 27, 168, 85);
    gfx.drawRoundRect(36, 27, 168, 85, 5, ui::mix(extension.accent, ui::color::kSurface, 110));
    extension.draw_logo(gfx, ui::kWidth / 2 - 32, 30);
    const lgfx::IFont* name_font =
        gfx.textWidth(extension.name, ui::font_title()) <= 156 ? ui::font_title()
                                                               : ui::font_body();
    ui::text(ui::fit(extension.name, 156, name_font), ui::kWidth / 2, 102, name_font, kText,
             ui::Datum::middle_center);

    gfx.fillTriangle(24, 61, 24, 79, 15, 70, kMuted);
    gfx.fillTriangle(216, 61, 216, 79, 225, 70, kMuted);

    constexpr int kDot = 4;
    constexpr int kActiveDot = 12;
    constexpr int kDotGap = 6;
    const int dots_width = kActiveDot + static_cast<int>(service_count() - 1) *
                                            (kDot + kDotGap);
    int x = (ui::kWidth - dots_width) / 2;
    for (size_t index = 0; index < service_count(); ++index) {
        const bool active = index == selected_service;
        const int width = active ? kActiveDot : kDot;
        gfx.fillRoundRect(x, 115, width, kDot, 2,
                          active ? extension.accent : ui::color::kDim);
        x += width + kDotGap;
    }

    static char shortcut[2] = {};
    shortcut[0] = static_cast<char>(toupper(extension.shortcut));
    const ui::Hint hints[] = {
        {ui::kKeyLeftRight, "Select"}, {ui::kKeyEnter, "Open"}, {shortcut, "Shortcut"}};
    ui::footer(hints, extension.shortcut == 0 ? 2 : 3);
    ui::present();
    last_home_draw = millis();
}

void draw_confirm() {
    const host::ConfirmRequest& request = pending_confirm;
    lgfx::LovyanGFX& gfx = ui::gfx();
    ui::clear();
    ui::header("CONFIRM", ui::color::kBad);
    ui::card(ui::kMargin, 29, ui::kWidth - ui::kMargin * 2, 64);
    gfx.fillTriangle(30, 42, 46, 70, 14, 70, ui::color::kBad);
    ui::text("!", 30, 61, ui::font_body(), ui::color::kSurface, ui::Datum::middle_center);
    ui::text(String(request.title) + "?", 56, 41, ui::font_body(), kText);
    ui::text(ui::fit(request.subject, 168, ui::font_small()), 56, 57, ui::font_small(), kText);
    String first;
    String second;
    ui::wrap(request.detail, 168, first, second);
    ui::text(first, 56, 71, ui::font_small(), kMuted);
    ui::text(second, 56, 82, ui::font_small(), kMuted);
    ui::button(ui::kMargin, 98, 108, 20, "Y", request.action_label, ui::color::kBad);
    ui::button(124, 98, 108, 20, "N", "Cancel", kMuted);
    static const ui::Hint hints[] = {{"Y", "Confirm"}, {"N", "Cancel"}};
    ui::footer(hints);
    ui::present();
}

void draw_setup() {
    if (setup_wifi) {
        wifi_setup::draw();
        return;
    }
    const SetupField& field = setup_fields[setup_index];
    lgfx::LovyanGFX& gfx = ui::gfx();
    ui::clear();
    ui::header("WELCOME", kShellAccent);
    ui::header_counter(setup_index, kSetupFieldCount);
    ui::text(field.label, ui::kMargin, 39, ui::font_body(), kText);
    ui::text(field.hint, ui::kMargin, 54, ui::font_small(), kMuted);
    ui::input_box(64, setup_input, field.secret, kShellAccent);
    for (size_t index = 0; index < kSetupFieldCount; ++index) {
        gfx.fillRoundRect(ui::kMargin + static_cast<int>(index) * 58, 100, 50, 4, 2,
                          index <= setup_index ? kShellAccent : ui::color::kSurfaceHigh);
    }
    static const ui::Hint hints[] = {{ui::kKeyEnter, "Next"}, {"DEL", "Erase"}};
    ui::footer(hints);
    ui::present();
}

void redraw() {
    switch (screen) {
        case Screen::Setup:
            draw_setup();
            break;
        case Screen::Home:
            draw_home();
            break;
        case Screen::Extension:
            service(active_service).draw();
            break;
        case Screen::Confirm:
            draw_confirm();
            break;
    }
}

void open_service(size_t index) {
    selected_service = index;
    active_service = index;
    text_input = false;
    screen = Screen::Extension;
    const bool settings = &service(index) == &host::settings_extension;
    if (settings) {
        set_checks_paused(true);
    }
    claim_check(index, settings);
    last_tick = millis();
    service(index).open();
    redraw();
}

void select_service(int delta) {
    const int count = static_cast<int>(service_count());
    selected_service = static_cast<size_t>(
        (static_cast<int>(selected_service) + delta + count) % count);
}

void start_setup() {
    screen = Screen::Setup;
    setup_index = 0;
    setup_wifi = true;
    wifi_setup::start(app_settings.wifi_ssid, app_settings.wifi_password, "Skip");
}

void begin_setup_fields() {
    setup_wifi = false;
    text_input = true;
    setup_index = 0;
    setup_input = app_settings.*setup_fields[0].member;
}

void finish_setup() {
    settings_store::save(app_settings);
    text_input = false;
    host::reconnect();
    host::go_home();
}

void handle_setup_key(char key) {
    if (setup_wifi) {
        const wifi_setup::Outcome outcome = wifi_setup::handle_key(key);
        if (outcome == wifi_setup::Outcome::Saved) {
            app_settings.wifi_ssid = wifi_setup::ssid();
            app_settings.wifi_password = wifi_setup::password();
        }
        if (outcome != wifi_setup::Outcome::Active) {
            begin_setup_fields();
        }
        return;
    }
    if (key == ext_key::kEnter) {
        app_settings.*setup_fields[setup_index].member = setup_input;
        if (++setup_index >= kSetupFieldCount) {
            finish_setup();
            return;
        }
        setup_input = app_settings.*setup_fields[setup_index].member;
    } else if (key == ext_key::kBackspace) {
        if (setup_input.length() > 0) {
            setup_input.remove(setup_input.length() - 1);
        }
    } else if (key >= 0x20 && setup_input.length() < app_config::max_setup_input_length) {
        setup_input += key;
    }
}

void handle_home_key(char key) {
    switch (key) {
        case ext_key::kLeft:
            select_service(-1);
            return;
        case ext_key::kRight:
            select_service(1);
            return;
        case ext_key::kEnter:
            open_service(selected_service);
            return;
    }
    for (size_t index = 0; index < service_count(); ++index) {
        if (service(index).shortcut == key) {
            open_service(index);
            return;
        }
    }
}

void handle_confirm_key(char key) {
    if (key == 'y') {
        screen = Screen::Extension;
        pending_confirm.on_confirm();
    } else if (key == 'n' || key == ext_key::kLeft) {
        screen = Screen::Extension;
    }
}

void dispatch(char key) {
    if (key == ext_key::kEscape && screen != Screen::Extension) {
        if (screen == Screen::Home) {
            return;  // already at the menu
        }
        key = ext_key::kLeft;  // the setup wizard and the confirm dialog treat Esc as back
    }
    switch (screen) {
        case Screen::Setup:
            handle_setup_key(key);
            break;
        case Screen::Home:
            handle_home_key(key);
            if (screen != Screen::Home) {
                return;
            }
            break;
        case Screen::Extension: {
            const ServiceExtension& extension = service(active_service);
            if (!extension.handle_key(key)) {
                if (key != ext_key::kEscape) {
                    return;
                }
                host::go_home();
            }
            break;
        }
        case Screen::Confirm:
            handle_confirm_key(key);
            break;
    }
    redraw();
}

char translate(char character) {
    if (text_input) {
        return character;
    }
    switch (character) {
        case ',':
        case '<':
        case 'b':
        case 'B':
            return ext_key::kLeft;
        case '.':
        case '>':
            return ext_key::kDown;
        case '/':
        case '?':
            return ext_key::kRight;
        case ';':
        case ':':
            return ext_key::kUp;
        case '`':  // the top-left key: the driver reports Esc only with Fn held
        case '~':
            return ext_key::kEscape;
    }
    return static_cast<char>(tolower(character));
}

void handle_keyboard() {
    if (!M5Cardputer.Keyboard.isChange() || !M5Cardputer.Keyboard.isPressed()) {
        return;
    }
    const Keyboard_Class::KeysState& keys = M5Cardputer.Keyboard.keysState();
    if (keys.up) {
        dispatch(ext_key::kUp);
    } else if (keys.down) {
        dispatch(ext_key::kDown);
    } else if (keys.esc) {
        dispatch(ext_key::kEscape);
    } else if (keys.left) {
        dispatch(ext_key::kLeft);
    } else if (keys.right) {
        dispatch(ext_key::kRight);
    } else if (keys.enter) {
        dispatch(ext_key::kEnter);
    } else if (keys.del) {
        dispatch(text_input ? ext_key::kBackspace : ext_key::kLeft);
    }
    for (const char character : keys.word) {
        dispatch(translate(character));
    }
}

size_t settings_index() {
    for (size_t index = 0; index < service_count(); ++index) {
        if (&service(index) == &host::settings_extension) {
            return index;
        }
    }
    return 0;
}

}  // namespace

namespace host {

settings_store::Settings& settings() {
    return app_settings;
}

void confirm(const ConfirmRequest& request) {
    pending_confirm = request;
    screen = Screen::Confirm;
}

void set_text_input(bool enabled) {
    text_input = enabled;
}

void go_home() {
    text_input = false;
    screen = Screen::Home;
}

void reconnect() {
    M5Cardputer.Display.setBrightness(app_settings.display_brightness);
    WiFi.disconnect();
    connect_wifi();
    initialize_services();
}

}  // namespace host

void setup() {
    auto config = M5.config();
    M5Cardputer.begin(config, true);
    set_landscape();
    ui::begin();
    M5Cardputer.update();
    const bool open_settings_at_boot = M5Cardputer.BtnA.isPressed();

    const bool has_saved_settings = settings_store::load(app_settings);
    if (!has_saved_settings && app_config::wifi_ssid[0] != '\0') {
        app_settings.wifi_ssid = app_config::wifi_ssid;
        app_settings.wifi_password = app_config::wifi_password;
    }
    M5Cardputer.Display.setBrightness(app_settings.display_brightness);
    if (has_saved_settings) {
        // Wi-Fi connects while the apps load; probing an empty SD slot alone takes ~1.7 s.
        start_wifi();
    }

    ui::loading("HOMELAB", kShellAccent, "Loading apps...");
    file_apps::load();
    extension_registry::finalize();
    extension_registry::start_background();

    if (!has_saved_settings) {
        start_setup();
        redraw();
        return;
    }

    wait_for_wifi();
    wait_for_vpn();
    initialize_services();
    if (open_settings_at_boot || settings_requested) {
        open_service(settings_index());
        return;
    }
    host::go_home();
    redraw();
}

void loop() {
    M5Cardputer.update();
    if (screen != Screen::Setup && M5Cardputer.BtnA.wasHold()) {
        open_service(settings_index());
    }
    handle_keyboard();

    const unsigned long interval =
        static_cast<unsigned long>(max<uint16_t>(app_settings.refresh_interval_seconds, 1)) *
        1000UL;
    set_checks_paused(screen != Screen::Home &&
                      &service(active_service) == &host::settings_extension);
    if (screen == Screen::Home &&
        (check_finished || millis() - last_home_draw >= interval)) {
        check_finished = false;
        draw_home();
    } else if (screen == Screen::Extension) {
        const ServiceExtension& extension = service(active_service);
        const uint32_t fast =
            extension.tick_interval_ms != nullptr ? extension.tick_interval_ms() : 0;
        if (millis() - last_tick >= (fast != 0 ? fast : interval)) {
            last_tick = millis();
            if (extension.tick != nullptr && extension.tick()) {
                redraw();
            }
        }
    }
    delay(15);
}
