#include <M5Cardputer.h>
#include <WiFi.h>

#include "app_config.h"
#include "extensions/assets/logo_assets.h"
#include "extensions/opnsense/opnsense_client.h"
#include "extensions/omv/omv_client.h"
#include "extensions/proxmox/proxmox_client.h"
#include "extensions/framework/extension_registry.h"
#include "extensions/framework/extension_hooks.h"
#include "settings.h"

namespace {

enum class Screen {
    Home,
    ProxmoxOverview,
    ProxmoxGuests,
    ProxmoxGuest,
    ProxmoxNode,
    OpnsenseOverview,
    OpnsenseInterfaces,
    OpnsenseGateways,
    OmvOverview,
    OmvFilesystems,
    OmvDisks,
    Settings,
    SettingsEdit,
    Extension,
    Confirm,

};

enum class PendingTarget {
    Guest,
    Node,
};

settings_store::Settings settings;
proxmox::Client proxmox_client;
opnsense::Client opnsense_client;
omv::Client omv_client;
proxmox::NodeStatus proxmox_node;
proxmox::GuestStatus proxmox_guests[32];
opnsense::SystemStatus opnsense_system;
opnsense::InterfaceStatus opnsense_interfaces[24];
opnsense::GatewayStatus opnsense_gateways[16];
opnsense::FirewallCounter opnsense_firewall_counters[16];
omv::FilesystemStatus omv_filesystems[24];
omv::ShareStatus omv_shares[48];
omv::DiskStatus omv_disks[24];
size_t proxmox_guest_count = 0;
size_t selected_guest = 0;
size_t selected_service = 0;
size_t opnsense_interface_count = 0;
size_t opnsense_gateway_count = 0;
size_t opnsense_firewall_count = 0;
size_t selected_opnsense_interface = 0;
size_t selected_opnsense_gateway = 0;
size_t omv_filesystem_count = 0;
size_t omv_share_count = 0;
size_t omv_disk_count = 0;
size_t selected_omv_filesystem = 0;
size_t selected_omv_disk = 0;
Screen screen = Screen::Home;
size_t active_extension = 0;
bool setup_mode = false;
size_t setup_field_index = 0;
String setup_input;
ExtensionSettingField settings_fields[16];
size_t settings_field_count = 0;
size_t selected_setting = 0;
String settings_edit_input;
bool settings_dirty = false;
String proxmox_error;
String opnsense_error;
String omv_error;
String action_message;
PendingTarget pending_target = PendingTarget::Guest;
proxmox::GuestAction pending_guest_action = proxmox::GuestAction::Start;
proxmox::NodeAction pending_node_action = proxmox::NodeAction::Reboot;
unsigned long last_status_refresh = 0;
bool proxmox_online = false;
bool opnsense_online = false;
bool omv_online = false;

struct SetupField {
    const char* label;
    String settings_store::Settings::*member;
    bool secret;
};

const SetupField setup_fields[] = {
    {"WiFi SSID", &settings_store::Settings::wifi_ssid, false},
    {"WiFi password", &settings_store::Settings::wifi_password, true},
    {"OMV username", &settings_store::Settings::omv_username, false},
    {"OMV password", &settings_store::Settings::omv_password, true},
};

constexpr size_t setup_field_count =
    sizeof(setup_fields) / sizeof(setup_fields[0]);
void read_wifi_ssid(String& value) {
    value = settings.wifi_ssid;
}

void write_wifi_ssid(const String& value) {
    settings.wifi_ssid = value;
}

void read_wifi_password(String& value) {
    value = settings.wifi_password;
}

void write_wifi_password(const String& value) {
    settings.wifi_password = value;
}

void read_display_brightness(String& value) {
    value = String(settings.display_brightness);
}

void write_display_brightness(const String& value) {
    settings.display_brightness =
        static_cast<uint8_t>(constrain(value.toInt(), 10, 255));
}

void read_refresh_interval(String& value) {
    value = String(settings.refresh_interval_seconds);
}

void write_refresh_interval(const String& value) {
    settings.refresh_interval_seconds =
        static_cast<uint16_t>(constrain(value.toInt(), 1, 60));
}

void write_settings_noop(const String&) {
}

void read_proxmox_host(String& value) {
    value = app_config::proxmox_host;
}

void read_proxmox_auth_source(String& value) {
    value = "include/secrets.h";
}

size_t proxmox_settings_provider(
    ExtensionSettingField* fields,
    size_t capacity
) {
    if (capacity < 2) {
        return 0;
    }
    fields[0] = {
        "PROXMOX", "Host", false, true, read_proxmox_host, write_settings_noop
    };
    fields[1] = {
        "PROXMOX", "API token", true, true,
        read_proxmox_auth_source, write_settings_noop
    };
    return 2;
}

void read_opnsense_host(String& value) {
    value = app_config::opnsense_host;
}

void read_opnsense_auth_source(String& value) {
    value = "include/secrets.h";
}

size_t opnsense_settings_provider(
    ExtensionSettingField* fields,
    size_t capacity
) {
    if (capacity < 2) {
        return 0;
    }
    fields[0] = {
        "OPNSENSE", "Host", false, true, read_opnsense_host, write_settings_noop
    };
    fields[1] = {
        "OPNSENSE", "API key", true, true,
        read_opnsense_auth_source, write_settings_noop
    };
    return 2;
}

void read_omv_host(String& value) {
    value = app_config::omv_host;
}

void read_omv_username(String& value) {
    value = settings.omv_username;
}

void write_omv_username(const String& value) {
    settings.omv_username = value;
}

void read_omv_password(String& value) {
    value = settings.omv_password;
}

void write_omv_password(const String& value) {
    settings.omv_password = value;
}

size_t omv_settings_provider(
    ExtensionSettingField* fields,
    size_t capacity
) {
    if (capacity < 3) {
        return 0;
    }
    fields[0] = {
        "OPENMEDIAVAULT", "Host", false, true, read_omv_host, write_settings_noop
    };
    fields[1] = {
        "OPENMEDIAVAULT", "Username", false, false,
        read_omv_username, write_omv_username
    };
    fields[2] = {
        "OPENMEDIAVAULT", "Password", true, false,
        read_omv_password, write_omv_password
    };
    return 3;
}

void read_orientation(String& value) {
    value = "Landscape (locked)";
}

size_t core_settings_provider(
    ExtensionSettingField* fields,
    size_t capacity
) {
    if (capacity < 5) {
        return 0;
    }
    fields[0] = {
        "WI-FI", "SSID", false, false, read_wifi_ssid, write_wifi_ssid
    };
    fields[1] = {
        "WI-FI", "Password", true, false,
        read_wifi_password, write_wifi_password
    };
    fields[2] = {
        "CARDPUTER", "Display brightness 10-255", false, false,
        read_display_brightness, write_display_brightness
    };
    fields[3] = {
        "CARDPUTER", "Refresh interval sec 1-60", false, false,
        read_refresh_interval, write_refresh_interval
    };
    fields[4] = {
        "CARDPUTER", "Orientation", false, true,
        read_orientation, write_settings_noop
    };
    return 5;
}

void open_settings();
void connect_wifi();

void initialize_services();

void set_landscape() {
    M5Cardputer.Display.setRotation(0);
    if (M5Cardputer.Display.width() < M5Cardputer.Display.height()) {
        M5Cardputer.Display.setRotation(1);
    }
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

String format_bytes(uint64_t bytes) {
    if (bytes == 0) {
        return "-";
    }
    if (bytes >= 1024ULL * 1024ULL * 1024ULL) {
        return String(static_cast<double>(bytes) / (1024.0 * 1024.0 * 1024.0), 1) + "G";
    }
    if (bytes >= 1024ULL * 1024ULL) {
        return String(static_cast<double>(bytes) / (1024.0 * 1024.0), 1) + "M";
    }
    return String(static_cast<double>(bytes) / 1024.0, 1) + "K";
}

String format_percent(float fraction) {
    return String(fraction * 100.0f, 1) + "%";
}

String format_uptime(uint64_t seconds) {
    const uint64_t hours = seconds / 3600;
    if (hours >= 24) {
        return String(hours / 24) + "d " + String(hours % 24) + "h";
    }
    return String(hours) + "h";
}

String shorten(const String& value, size_t max_length) {
    if (value.length() <= max_length) {
        return value;
    }
    return value.substring(0, max_length - 1) + "~";
}

uint16_t status_color(const String& status) {
    String normalized = status;
    normalized.toLowerCase();
    if (normalized == "online" ||
        normalized == "running" ||
        normalized == "up") {
        return TFT_GREEN;
    }
    if (normalized == "offline" ||
        normalized == "stopped" ||
        normalized == "down") {
        return TFT_RED;
    }
    return TFT_YELLOW;
}

void draw_progress_bar(
    int x,
    int y,
    int width,
    float fraction,
    uint16_t color
) {
    fraction = constrain(fraction, 0.0f, 1.0f);
    M5Cardputer.Display.drawRect(x, y, width, 6, TFT_DARKGREY);
    const int fill_width = static_cast<int>((width - 2) * fraction);
    if (fill_width > 0) {
        M5Cardputer.Display.fillRect(x + 1, y + 1, fill_width, 4, color);
    }
}

const char* service_name(size_t service_index) {
    return service_extensions[service_index].name;
}

const char* service_status(size_t service_index) {
    return service_extensions[service_index].status();
}

uint16_t service_status_color(size_t service_index) {
    return service_extensions[service_index].status_color();
}

void draw_bitmap_logo(const uint16_t* bitmap) {
    const int origin_x =
        (M5Cardputer.Display.width() - kServiceLogoSize) / 2;
    const int origin_y = 32;
    for (int y = 0; y < kServiceLogoSize; ++y) {
        for (int x = 0; x < kServiceLogoSize; ++x) {
            const uint16_t color =
                pgm_read_word(bitmap + y * kServiceLogoSize + x);
            if (color != 0) {
                M5Cardputer.Display.drawPixel(origin_x + x, origin_y + y, color);
            }
        }
    }
}

void draw_omv_logo(int center_x, int center_y) {
    for (int layer = 0; layer < 3; ++layer) {
        const int y = center_y - 32 + layer * 25;
        M5Cardputer.Display.fillRoundRect(
            center_x - 47, y, 94, 19, 5, TFT_GREEN);
        M5Cardputer.Display.fillRoundRect(
            center_x - 38, y + 5, 76, 9, 3, TFT_BLACK);
        M5Cardputer.Display.fillCircle(center_x - 29, y + 9, 3, TFT_GREEN);
        M5Cardputer.Display.fillCircle(center_x + 29, y + 9, 3, TFT_GREEN);
    }
}

void draw_settings_logo(int center_x, int center_y);

void draw_service_logo(size_t service_index) {
    service_extensions[service_index].draw_logo();
}

void draw_settings_logo(int center_x, int center_y) {
    M5Cardputer.Display.drawCircle(center_x, center_y, 27, TFT_CYAN);
    M5Cardputer.Display.drawCircle(center_x, center_y, 11, TFT_BLACK);
    for (int index = 0; index < 8; ++index) {
        const float angle = index * 0.785398f;
        const int inner_x = center_x + static_cast<int>(22.0f * cos(angle));
        const int inner_y = center_y + static_cast<int>(22.0f * sin(angle));
        const int outer_x = center_x + static_cast<int>(34.0f * cos(angle));
        const int outer_y = center_y + static_cast<int>(34.0f * sin(angle));
        M5Cardputer.Display.drawLine(inner_x, inner_y, outer_x, outer_y, TFT_CYAN);
    }
}
void draw_proxmox_service_logo() {
    draw_bitmap_logo(kProxmoxLogo);
}

void draw_opnsense_service_logo() {
    draw_bitmap_logo(kOpnsenseLogo);
}

void draw_omv_service_logo() {
    draw_omv_logo(M5Cardputer.Display.width() / 2, 64);
}

void draw_settings_service_logo() {
    draw_settings_logo(M5Cardputer.Display.width() / 2, 64);
}

const char* proxmox_service_status() {
    if (WiFi.status() != WL_CONNECTED) {
        return "OFFLINE";
    }
    return proxmox_online ? "ONLINE" : "NOT CHECKED";
}

const char* opnsense_service_status() {
    if (WiFi.status() != WL_CONNECTED) {
        return "OFFLINE";
    }
    return opnsense_online ? "ONLINE" : "NOT CHECKED";
}

const char* omv_service_status() {
    if (WiFi.status() != WL_CONNECTED) {
        return "OFFLINE";
    }
    return omv_online ? "ONLINE" : "NOT CHECKED";
}

const char* settings_service_status() {
    return "READY";
}

uint16_t proxmox_service_status_color() {
    return status_color(proxmox_service_status());
}

uint16_t opnsense_service_status_color() {
    return status_color(opnsense_service_status());
}

uint16_t omv_service_status_color() {
    return status_color(omv_service_status());
}

uint16_t settings_service_status_color() {
    return TFT_CYAN;
}


void draw_home() {
    M5Cardputer.Display.clear();
    M5Cardputer.Display.setTextColor(TFT_WHITE, TFT_BLACK);
    M5Cardputer.Display.setTextSize(1);
    M5Cardputer.Display.drawString("SERVICE", 6, 5);

    const char* status = service_status(selected_service);
    M5Cardputer.Display.fillCircle(
        169, 10, 4, service_status_color(selected_service));
    M5Cardputer.Display.drawString(status, 178, 5);
    M5Cardputer.Display.drawFastHLine(
        0, 20, M5Cardputer.Display.width(), TFT_DARKGREY);

    M5Cardputer.Display.fillTriangle(
        8, 64, 18, 56, 18, 72, TFT_LIGHTGREY);
    M5Cardputer.Display.fillTriangle(
        232, 64, 222, 56, 222, 72, TFT_LIGHTGREY);
    draw_service_logo(selected_service);

    M5Cardputer.Display.setTextSize(2);
    M5Cardputer.Display.drawString(service_name(selected_service), 6, 108);
    M5Cardputer.Display.setTextSize(1);
    M5Cardputer.Display.setTextColor(TFT_LIGHTGREY, TFT_BLACK);
    M5Cardputer.Display.drawString("LEFT/RIGHT select   ENTER open", 45, 125);
    M5Cardputer.Display.setTextColor(TFT_WHITE, TFT_BLACK);
}

void draw_setup() {
    const SetupField& field = setup_fields[setup_field_index];
    String displayed = setup_input;

    if (field.secret) {
        displayed = "";
        for (size_t i = 0; i < setup_input.length(); ++i) {
            displayed += '*';
        }
    }

    if (displayed.length() > 37) {
        displayed = displayed.substring(displayed.length() - 37);
    }

    draw_header("FIRST SETUP");
    M5Cardputer.Display.print("Field ");
    M5Cardputer.Display.print(setup_field_index + 1);
    M5Cardputer.Display.print("/");
    M5Cardputer.Display.println(setup_field_count);
    M5Cardputer.Display.println();
    M5Cardputer.Display.println(field.label);
    M5Cardputer.Display.print("> ");
    M5Cardputer.Display.println(displayed);
    M5Cardputer.Display.println();
    M5Cardputer.Display.println("Enter: next");
    M5Cardputer.Display.println("Backspace: edit");
}
void build_settings_fields() {
    settings_field_count = core_settings_provider(
        settings_fields,
        sizeof(settings_fields) / sizeof(settings_fields[0])
    );
    for (size_t index = 0; index < service_extension_count; ++index) {
        const ExtensionSettingsProvider provider =
            service_extensions[index].settings_provider;
        if (provider == nullptr || settings_field_count >=
            sizeof(settings_fields) / sizeof(settings_fields[0])) {
            continue;
        }
        settings_field_count += provider(
            settings_fields + settings_field_count,
            sizeof(settings_fields) / sizeof(settings_fields[0]) -
            settings_field_count
        );
    }
}

String setting_display_value(const ExtensionSettingField& field) {
    String value;
    field.read(value);
    if (value.isEmpty()) {
        return "(not set)";
    }
    if (field.secret) {
        String masked;
        masked.reserve(value.length());
        for (size_t index = 0; index < value.length(); ++index) {
            masked += '*';
        }
        return masked;
    }
    return shorten(value, 34);
}

void draw_settings_menu() {
    draw_header("SETTINGS");
    if (settings_field_count == 0) {
        M5Cardputer.Display.println("No settings available");
        M5Cardputer.Display.drawString("Left back", 8, 119);
        return;
    }

    const ExtensionSettingField& field = settings_fields[selected_setting];
    M5Cardputer.Display.setTextColor(TFT_CYAN, TFT_BLACK);
    M5Cardputer.Display.drawString(field.category, 6, 28);
    M5Cardputer.Display.setTextColor(TFT_WHITE, TFT_BLACK);
    M5Cardputer.Display.drawString(
        "Item " + String(selected_setting + 1) + "/" +
        String(settings_field_count), 176, 28);
    M5Cardputer.Display.setTextSize(2);
    M5Cardputer.Display.drawString(shorten(field.label, 20), 6, 45);
    M5Cardputer.Display.setTextSize(1);
    M5Cardputer.Display.setTextColor(TFT_LIGHTGREY, TFT_BLACK);
    M5Cardputer.Display.drawString(
        "Value: " + setting_display_value(field), 6, 70);
    M5Cardputer.Display.drawString(
        field.read_only ? "Defined in include/secrets.h" : "Enter edit value",
        6, 86);
    M5Cardputer.Display.drawString(
        "Up/Down next   Enter edit", 6, 105);
    M5Cardputer.Display.drawString(
        settings_dirty ? "Changes pending   Left save/back" : "Left back",
        6, 119);
    M5Cardputer.Display.setTextColor(TFT_WHITE, TFT_BLACK);
}

void draw_settings_edit() {
    const ExtensionSettingField& field = settings_fields[selected_setting];
    String displayed = settings_edit_input;
    if (field.secret) {
        displayed = "";
        for (size_t index = 0; index < settings_edit_input.length(); ++index) {
            displayed += '*';
        }
    }
    draw_header("EDIT SETTING");
    M5Cardputer.Display.setTextColor(TFT_CYAN, TFT_BLACK);
    M5Cardputer.Display.drawString(field.category, 6, 28);
    M5Cardputer.Display.setTextColor(TFT_WHITE, TFT_BLACK);
    M5Cardputer.Display.drawString(shorten(field.label, 35), 6, 43);
    M5Cardputer.Display.drawString("> " + shorten(displayed, 34), 6, 62);
    M5Cardputer.Display.setTextColor(TFT_LIGHTGREY, TFT_BLACK);
    M5Cardputer.Display.drawString("Enter save   Left cancel", 6, 105);
    M5Cardputer.Display.drawString("Backspace edit", 6, 119);
    M5Cardputer.Display.setTextColor(TFT_WHITE, TFT_BLACK);
}

void apply_device_settings() {
    M5Cardputer.Display.setBrightness(settings.display_brightness);
}

void move_settings_selection(int delta) {
    if (settings_field_count == 0) {
        return;
    }
    if (delta < 0 && selected_setting > 0) {
        --selected_setting;
    } else if (
        delta > 0 && selected_setting + 1 < settings_field_count
    ) {
        ++selected_setting;
    }
    draw_settings_menu();
}

void begin_settings_edit() {
    if (settings_field_count == 0 ||
        settings_fields[selected_setting].read_only) {
        return;
    }
    settings_fields[selected_setting].read(settings_edit_input);
    settings_edit_input.reserve(app_config::max_setup_input_length);
    screen = Screen::SettingsEdit;
    draw_settings_edit();
}

void finish_settings_edit() {
    settings_fields[selected_setting].write(settings_edit_input);
    settings_dirty = true;
    screen = Screen::Settings;
    draw_settings_menu();
}

void leave_settings() {
    if (settings_dirty) {
        settings_store::save(settings);
        apply_device_settings();
        draw_header("SAVING SETTINGS");
        M5Cardputer.Display.println("Reconnecting services...");
        connect_wifi();
        initialize_services();
        settings_dirty = false;
    }
    screen = Screen::Home;
    draw_home();
}

void open_settings() {
    build_settings_fields();
    selected_setting = 0;
    settings_dirty = false;
    screen = Screen::Settings;
    draw_settings_menu();
}


void start_setup() {
    setup_mode = true;
    setup_field_index = 0;
    setup_input = settings.*setup_fields[setup_field_index].member;
    setup_input.reserve(app_config::max_setup_input_length);
    draw_setup();
}

void connect_wifi() {
    if (settings.wifi_ssid.isEmpty()) {
        return;
    }

    WiFi.mode(WIFI_STA);
    WiFi.setAutoReconnect(true);
    WiFi.begin(settings.wifi_ssid.c_str(), settings.wifi_password.c_str());

    const unsigned long started_at = millis();
    while (WiFi.status() != WL_CONNECTED &&
           millis() - started_at < app_config::wifi_timeout_ms) {
        delay(250);
    }
}

void finish_setup_field() {
    settings.*setup_fields[setup_field_index].member = setup_input;

    if (setup_field_index + 1 < setup_field_count) {
        ++setup_field_index;
        setup_input = settings.*setup_fields[setup_field_index].member;
        setup_input.reserve(app_config::max_setup_input_length);
        draw_setup();
        return;
    }

    settings_store::save(settings);
    apply_device_settings();
    setup_mode = false;
    draw_header("HOMELAB");
    M5Cardputer.Display.println("Settings saved");
    M5Cardputer.Display.println("Connecting WiFi...");
    connect_wifi();
    initialize_services();
    draw_home();
}

void draw_proxmox_overview() {
    draw_header("PROXMOX");

    if (proxmox_error.length() > 0) {
        M5Cardputer.Display.fillCircle(12, 34, 5, TFT_RED);
        M5Cardputer.Display.drawString("Request failed", 25, 29);
        M5Cardputer.Display.setTextColor(TFT_YELLOW, TFT_BLACK);
        M5Cardputer.Display.drawString(shorten(proxmox_error, 35), 8, 48);
        M5Cardputer.Display.setTextColor(TFT_WHITE, TFT_BLACK);
        M5Cardputer.Display.drawString("R retry    Left back", 8, 119);
        return;
    }

    size_t vm_total = 0;
    size_t vm_online = 0;
    size_t container_total = 0;
    size_t container_online = 0;
    for (size_t index = 0; index < proxmox_guest_count; ++index) {
        const proxmox::GuestStatus& guest = proxmox_guests[index];
        const bool online = guest.status == "running";
        if (guest.kind == proxmox::GuestKind::Lxc) {
            ++container_total;
            if (online) {
                ++container_online;
            }
        } else {
            ++vm_total;
            if (online) {
                ++vm_online;
            }
        }
    }

    M5Cardputer.Display.drawString("NODE", 6, 24);
    M5Cardputer.Display.drawString(shorten(proxmox_node.name, 18), 39, 24);
    M5Cardputer.Display.fillCircle(
        230, 28, 4, status_color(proxmox_node.status));
    M5Cardputer.Display.drawString("CPU", 6, 37);
    draw_progress_bar(31, 37, 91, proxmox_node.cpu, TFT_CYAN);
    M5Cardputer.Display.drawString(format_percent(proxmox_node.cpu), 128, 35);
    M5Cardputer.Display.drawString("RAM", 6, 49);
    const float memory_fraction =
        proxmox_node.memory_total == 0
        ? 0.0f
        : static_cast<float>(proxmox_node.memory_used) /
          static_cast<float>(proxmox_node.memory_total);
    draw_progress_bar(31, 49, 91, memory_fraction, TFT_GREEN);
    M5Cardputer.Display.drawString(
        format_bytes(proxmox_node.memory_used) + "/" +
        format_bytes(proxmox_node.memory_total), 128, 47);

    M5Cardputer.Display.drawRect(5, 64, 111, 27, TFT_CYAN);
    M5Cardputer.Display.drawRect(124, 64, 111, 27, TFT_GREEN);
    M5Cardputer.Display.drawString(
        "VM " + String(vm_online) + "/" + String(vm_total), 14, 70);
    M5Cardputer.Display.drawString(
        "CT " + String(container_online) + "/" +
        String(container_total), 133, 70);
    M5Cardputer.Display.setTextColor(TFT_LIGHTGREY, TFT_BLACK);
    M5Cardputer.Display.drawString("online / total", 14, 80);
    M5Cardputer.Display.drawString("online / total", 133, 80);
    M5Cardputer.Display.setTextColor(TFT_WHITE, TFT_BLACK);

    M5Cardputer.Display.setTextColor(TFT_YELLOW, TFT_BLACK);
    M5Cardputer.Display.drawString("S guests    N node    R refresh", 8, 104);
    M5Cardputer.Display.setTextColor(TFT_LIGHTGREY, TFT_BLACK);
    M5Cardputer.Display.drawString("Left back", 8, 120);
    M5Cardputer.Display.setTextColor(TFT_WHITE, TFT_BLACK);
}

void draw_proxmox_list() {
    draw_header("GUESTS");

    if (proxmox_error.length() > 0) {
        M5Cardputer.Display.fillCircle(12, 34, 5, TFT_RED);
        M5Cardputer.Display.drawString("Request failed", 25, 29);
        M5Cardputer.Display.setTextColor(TFT_YELLOW, TFT_BLACK);
        M5Cardputer.Display.drawString(shorten(proxmox_error, 35), 8, 48);
        M5Cardputer.Display.setTextColor(TFT_WHITE, TFT_BLACK);
        M5Cardputer.Display.drawString("R retry    Left back", 8, 119);
        return;
    }

    M5Cardputer.Display.drawString("NODE", 6, 24);
    M5Cardputer.Display.drawString(shorten(proxmox_node.name, 18), 39, 24);
    M5Cardputer.Display.fillCircle(
        230, 28, 4, status_color(proxmox_node.status));

    M5Cardputer.Display.drawString("CPU", 6, 36);
    draw_progress_bar(31, 36, 91, proxmox_node.cpu, TFT_CYAN);
    M5Cardputer.Display.drawString(format_percent(proxmox_node.cpu), 128, 34);
    M5Cardputer.Display.drawString("RAM", 6, 47);
    const float node_memory_fraction =
        proxmox_node.memory_total == 0
        ? 0.0f
        : static_cast<float>(proxmox_node.memory_used) /
          static_cast<float>(proxmox_node.memory_total);
    draw_progress_bar(31, 47, 91, node_memory_fraction, TFT_GREEN);
    M5Cardputer.Display.drawString(
        format_bytes(proxmox_node.memory_used) + "/" +
        format_bytes(proxmox_node.memory_total), 128, 45);

    M5Cardputer.Display.setTextColor(TFT_LIGHTGREY, TFT_BLACK);
    M5Cardputer.Display.drawString(
        "GUESTS " + String(proxmox_guest_count), 178, 56);
    M5Cardputer.Display.setTextColor(TFT_WHITE, TFT_BLACK);

    const size_t visible_count = 5;
    const size_t first = selected_guest >= visible_count
        ? selected_guest - visible_count + 1
        : 0;
    const size_t last = min(proxmox_guest_count, first + visible_count);
    for (size_t index = first; index < last; ++index) {
        const proxmox::GuestStatus& guest = proxmox_guests[index];
        const int y = 63 + static_cast<int>(index - first) * 11;
        if (index == selected_guest) {
            M5Cardputer.Display.fillRect(4, y - 1, 232, 11, TFT_DARKGREY);
        }
        M5Cardputer.Display.drawString(
            guest.kind == proxmox::GuestKind::Lxc ? "CT" : "VM", 8, y);
        M5Cardputer.Display.drawString(String(guest.vmid), 30, y);
        M5Cardputer.Display.drawString(shorten(guest.name, 16), 60, y);
        M5Cardputer.Display.drawString(shorten(guest.status, 8), 170, y);
        M5Cardputer.Display.fillCircle(
            229, y + 4, 3, status_color(guest.status));
    }

    M5Cardputer.Display.setTextColor(TFT_LIGHTGREY, TFT_BLACK);
    M5Cardputer.Display.drawString(
        "Up/Down scroll   Enter select   Left back", 5, 124);
    M5Cardputer.Display.setTextColor(TFT_WHITE, TFT_BLACK);
}

void draw_guest_detail() {
    const proxmox::GuestStatus& guest = proxmox_guests[selected_guest];
    draw_header(guest.kind == proxmox::GuestKind::Lxc ? "CONTAINER" : "VM");
    M5Cardputer.Display.drawString(
        "#" + String(guest.vmid) + " " + shorten(guest.name, 20), 6, 24);
    M5Cardputer.Display.fillCircle(
        230, 28, 4, status_color(guest.status));
    M5Cardputer.Display.drawString("Status " + guest.status, 6, 36);
    M5Cardputer.Display.drawString("Node " + guest.node, 126, 36);

    M5Cardputer.Display.drawString("CPU", 6, 48);
    draw_progress_bar(31, 48, 91, guest.cpu, TFT_CYAN);
    M5Cardputer.Display.drawString(format_percent(guest.cpu), 128, 46);
    M5Cardputer.Display.drawString("RAM", 6, 59);
    const float memory_fraction =
        guest.memory_total == 0
        ? 0.0f
        : static_cast<float>(guest.memory_used) /
          static_cast<float>(guest.memory_total);
    draw_progress_bar(31, 59, 91, memory_fraction, TFT_GREEN);
    M5Cardputer.Display.drawString(
        format_bytes(guest.memory_used) + "/" +
        format_bytes(guest.memory_total), 128, 57);
    M5Cardputer.Display.drawString("DISK", 6, 70);
    const float disk_fraction =
        guest.disk_total == 0
        ? 0.0f
        : static_cast<float>(guest.disk_used) /
          static_cast<float>(guest.disk_total);
    draw_progress_bar(31, 70, 91, disk_fraction, TFT_ORANGE);
    M5Cardputer.Display.drawString(
        format_bytes(guest.disk_used) + "/" +
        format_bytes(guest.disk_total), 128, 68);

    M5Cardputer.Display.drawRect(4, 86, 55, 18, TFT_GREEN);
    M5Cardputer.Display.drawRect(62, 86, 55, 18, TFT_YELLOW);
    M5Cardputer.Display.drawRect(120, 86, 55, 18, TFT_RED);
    M5Cardputer.Display.drawRect(178, 86, 57, 18, TFT_ORANGE);
    M5Cardputer.Display.drawString("S START", 9, 92);
    M5Cardputer.Display.drawString("H SHUT", 67, 92);
    M5Cardputer.Display.drawString("X STOP", 125, 92);
    M5Cardputer.Display.drawString("R RESET", 183, 92);
    M5Cardputer.Display.setTextColor(TFT_LIGHTGREY, TFT_BLACK);
    M5Cardputer.Display.drawString("Left back", 6, 119);
    M5Cardputer.Display.setTextColor(TFT_WHITE, TFT_BLACK);
}

void draw_node_detail() {
    draw_header("PROXMOX NODE");
    M5Cardputer.Display.drawString(proxmox_node.name, 6, 24);
    M5Cardputer.Display.fillCircle(
        230, 28, 4, status_color(proxmox_node.status));
    M5Cardputer.Display.drawString(
        "Status " + proxmox_node.status, 30, 24);
    M5Cardputer.Display.drawString("CPU", 6, 39);
    draw_progress_bar(31, 39, 91, proxmox_node.cpu, TFT_CYAN);
    M5Cardputer.Display.drawString(format_percent(proxmox_node.cpu), 128, 37);
    M5Cardputer.Display.drawString("RAM", 6, 51);
    const float memory_fraction =
        proxmox_node.memory_total == 0
        ? 0.0f
        : static_cast<float>(proxmox_node.memory_used) /
          static_cast<float>(proxmox_node.memory_total);
    draw_progress_bar(31, 51, 91, memory_fraction, TFT_GREEN);
    M5Cardputer.Display.drawString(
        format_bytes(proxmox_node.memory_used) + "/" +
        format_bytes(proxmox_node.memory_total), 128, 49);
    M5Cardputer.Display.drawString(
        "Uptime " + format_uptime(proxmox_node.uptime), 6, 64);

    if (action_message.length() > 0) {
        M5Cardputer.Display.setTextColor(TFT_YELLOW, TFT_BLACK);
        M5Cardputer.Display.drawString(shorten(action_message, 35), 6, 77);
        M5Cardputer.Display.setTextColor(TFT_WHITE, TFT_BLACK);
    }

    M5Cardputer.Display.drawRect(4, 91, 110, 19, TFT_ORANGE);
    M5Cardputer.Display.drawRect(120, 91, 115, 19, TFT_RED);
    M5Cardputer.Display.drawString("R REBOOT", 28, 97);
    M5Cardputer.Display.drawString("S SHUTDOWN", 140, 97);
    M5Cardputer.Display.setTextColor(TFT_LIGHTGREY, TFT_BLACK);
    M5Cardputer.Display.drawString("Left back", 6, 121);
    M5Cardputer.Display.setTextColor(TFT_WHITE, TFT_BLACK);
}

void draw_confirmation() {
    draw_header("WARNING");
    M5Cardputer.Display.drawRect(4, 28, 232, 88, TFT_RED);
    M5Cardputer.Display.fillTriangle(
        18, 45, 28, 63, 8, 63, TFT_RED);
    M5Cardputer.Display.setTextColor(TFT_RED, TFT_BLACK);
    M5Cardputer.Display.drawString("CONFIRM", 38, 43);
    M5Cardputer.Display.setTextColor(TFT_WHITE, TFT_BLACK);

    if (pending_target == PendingTarget::Guest) {
        const proxmox::GuestStatus& guest = proxmox_guests[selected_guest];
        M5Cardputer.Display.drawString(
            (guest.kind == proxmox::GuestKind::Lxc ? "CT " : "VM ") +
            String(guest.vmid) + " " + shorten(guest.name, 20), 12, 67);
        M5Cardputer.Display.drawString("This may interrupt services.", 12, 82);
    } else {
        M5Cardputer.Display.drawString(
            "NODE " + proxmox_node.name, 12, 67);
        M5Cardputer.Display.drawString("All guests may stop.", 12, 82);
    }

    M5Cardputer.Display.setTextColor(TFT_YELLOW, TFT_BLACK);
    M5Cardputer.Display.drawString("Y confirm     N cancel", 12, 101);
    M5Cardputer.Display.setTextColor(TFT_WHITE, TFT_BLACK);
}

bool opnsense_status_online(const String& status) {
    String normalized = status;
    normalized.toLowerCase();
    return normalized == "online" || normalized == "up";
}

void draw_opnsense_overview() {
    draw_header("OPNSENSE");

    if (opnsense_error.length() > 0) {
        M5Cardputer.Display.fillCircle(12, 34, 5, TFT_RED);
        M5Cardputer.Display.drawString("Request failed", 25, 29);
        M5Cardputer.Display.setTextColor(TFT_YELLOW, TFT_BLACK);
        M5Cardputer.Display.drawString(shorten(opnsense_error, 35), 8, 48);
        M5Cardputer.Display.setTextColor(TFT_WHITE, TFT_BLACK);
        M5Cardputer.Display.drawString("R retry    Left back", 8, 119);
        return;
    }

    const float memory_fraction =
        opnsense_system.memory_total == 0
        ? 0.0f
        : static_cast<float>(opnsense_system.memory_used) /
          static_cast<float>(opnsense_system.memory_total);
    size_t interfaces_up = 0;
    for (size_t index = 0; index < opnsense_interface_count; ++index) {
        if (opnsense_status_online(opnsense_interfaces[index].status)) {
            ++interfaces_up;
        }
    }
    size_t gateways_up = 0;
    for (size_t index = 0; index < opnsense_gateway_count; ++index) {
        if (opnsense_status_online(opnsense_gateways[index].status)) {
            ++gateways_up;
        }
    }
    uint64_t firewall_total = 0;
    for (size_t index = 0; index < opnsense_firewall_count; ++index) {
        firewall_total += opnsense_firewall_counters[index].value;
    }

    M5Cardputer.Display.drawString("MEM", 6, 28);
    draw_progress_bar(34, 28, 87, memory_fraction, TFT_GREEN);
    M5Cardputer.Display.drawString(
        format_bytes(opnsense_system.memory_used) + "/" +
        format_bytes(opnsense_system.memory_total), 126, 26);
    M5Cardputer.Display.drawString("UP", 6, 40);
    M5Cardputer.Display.drawString(shorten(opnsense_system.uptime, 18), 34, 40);
    M5Cardputer.Display.drawString("LOAD", 6, 52);
    M5Cardputer.Display.drawString(
        shorten(opnsense_system.load_average, 18), 34, 52);

    M5Cardputer.Display.drawRect(4, 66, 74, 25, TFT_CYAN);
    M5Cardputer.Display.drawRect(83, 66, 74, 25, TFT_GREEN);
    M5Cardputer.Display.drawRect(162, 66, 74, 25, TFT_ORANGE);
    M5Cardputer.Display.drawString(
        "IF " + String(interfaces_up) + "/" +
        String(opnsense_interface_count), 12, 72);
    M5Cardputer.Display.drawString(
        "GW " + String(gateways_up) + "/" +
        String(opnsense_gateway_count), 91, 72);
    M5Cardputer.Display.drawString(
        "PF " + String(firewall_total), 170, 72);
    M5Cardputer.Display.setTextColor(TFT_LIGHTGREY, TFT_BLACK);
    M5Cardputer.Display.drawString("interfaces", 10, 82);
    M5Cardputer.Display.drawString("gateways", 94, 82);
    M5Cardputer.Display.drawString("counters", 177, 82);
    M5Cardputer.Display.setTextColor(TFT_YELLOW, TFT_BLACK);
    M5Cardputer.Display.drawString("I interfaces  G gateways  R refresh", 8, 104);
    M5Cardputer.Display.setTextColor(TFT_LIGHTGREY, TFT_BLACK);
    M5Cardputer.Display.drawString("Left back", 8, 120);
    M5Cardputer.Display.setTextColor(TFT_WHITE, TFT_BLACK);
}

void draw_opnsense_interfaces() {
    draw_header("INTERFACES");

    if (opnsense_error.length() > 0) {
        M5Cardputer.Display.fillCircle(12, 34, 5, TFT_RED);
        M5Cardputer.Display.drawString("Request failed", 25, 29);
        M5Cardputer.Display.setTextColor(TFT_YELLOW, TFT_BLACK);
        M5Cardputer.Display.drawString(shorten(opnsense_error, 35), 8, 48);
        M5Cardputer.Display.setTextColor(TFT_WHITE, TFT_BLACK);
        M5Cardputer.Display.drawString("R retry    Left back", 8, 119);
        return;
    }

    const size_t visible_count = 5;
    const size_t first = selected_opnsense_interface >= visible_count
        ? selected_opnsense_interface - visible_count + 1
        : 0;
    const size_t last = min(opnsense_interface_count, first + visible_count);
    for (size_t index = first; index < last; ++index) {
        const opnsense::InterfaceStatus& interface_status =
            opnsense_interfaces[index];
        const int y = 31 + static_cast<int>(index - first) * 17;
        if (index == selected_opnsense_interface) {
            M5Cardputer.Display.fillRect(4, y - 2, 232, 15, TFT_DARKGREY);
        }
        M5Cardputer.Display.drawString(
            shorten(interface_status.identifier, 7), 8, y);
        M5Cardputer.Display.drawString(
            shorten(interface_status.description, 14), 54, y);
        M5Cardputer.Display.drawString(
            shorten(interface_status.address, 15), 143, y);
        M5Cardputer.Display.fillCircle(
            229, y + 4, 3, status_color(interface_status.status));
    }

    M5Cardputer.Display.setTextColor(TFT_LIGHTGREY, TFT_BLACK);
    M5Cardputer.Display.drawString("Up/Down scroll   R refresh   Left back", 5, 124);
    M5Cardputer.Display.setTextColor(TFT_WHITE, TFT_BLACK);
}

void draw_opnsense_gateways() {
    draw_header("GATEWAYS");

    if (opnsense_error.length() > 0) {
        M5Cardputer.Display.fillCircle(12, 34, 5, TFT_RED);
        M5Cardputer.Display.drawString("Request failed", 25, 29);
        M5Cardputer.Display.setTextColor(TFT_YELLOW, TFT_BLACK);
        M5Cardputer.Display.drawString(shorten(opnsense_error, 35), 8, 48);
        M5Cardputer.Display.setTextColor(TFT_WHITE, TFT_BLACK);
        M5Cardputer.Display.drawString("R retry    Left back", 8, 119);
        return;
    }

    const size_t visible_count = 4;
    const size_t first = selected_opnsense_gateway >= visible_count
        ? selected_opnsense_gateway - visible_count + 1
        : 0;
    const size_t last = min(opnsense_gateway_count, first + visible_count);
    for (size_t index = first; index < last; ++index) {
        const opnsense::GatewayStatus& gateway = opnsense_gateways[index];
        const int y = 32 + static_cast<int>(index - first) * 21;
        if (index == selected_opnsense_gateway) {
            M5Cardputer.Display.fillRect(4, y - 2, 232, 19, TFT_DARKGREY);
        }
        M5Cardputer.Display.drawString(
            shorten(gateway.name, 15), 8, y);
        M5Cardputer.Display.drawString(
            shorten(gateway.interface_name, 7), 111, y);
        M5Cardputer.Display.drawString(
            shorten(gateway.delay, 9), 157, y);
        M5Cardputer.Display.fillCircle(
            229, y + 4, 3, status_color(gateway.status));
        M5Cardputer.Display.setTextColor(TFT_LIGHTGREY, TFT_BLACK);
        M5Cardputer.Display.drawString(
            shorten(gateway.status + " " + gateway.loss, 28), 8, y + 10);
        M5Cardputer.Display.setTextColor(TFT_WHITE, TFT_BLACK);
    }

    M5Cardputer.Display.setTextColor(TFT_LIGHTGREY, TFT_BLACK);
    M5Cardputer.Display.drawString("Up/Down scroll   R refresh   Left back", 5, 124);
    M5Cardputer.Display.setTextColor(TFT_WHITE, TFT_BLACK);
}

bool refresh_opnsense() {
    opnsense_error = "";
    const bool success = opnsense_client.refresh(
        opnsense_system,
        opnsense_interfaces,
        sizeof(opnsense_interfaces) / sizeof(opnsense_interfaces[0]),
        opnsense_interface_count,
        opnsense_gateways,
        sizeof(opnsense_gateways) / sizeof(opnsense_gateways[0]),
        opnsense_gateway_count,
        opnsense_firewall_counters,
        sizeof(opnsense_firewall_counters) /
            sizeof(opnsense_firewall_counters[0]),
        opnsense_firewall_count
    );
    opnsense_online = success;
    if (!success) {
        opnsense_error = opnsense_client.last_error();
        return false;
    }
    if (selected_opnsense_interface >= opnsense_interface_count) {
        selected_opnsense_interface =
            opnsense_interface_count == 0 ? 0 : opnsense_interface_count - 1;
    }
    if (selected_opnsense_gateway >= opnsense_gateway_count) {
        selected_opnsense_gateway =
            opnsense_gateway_count == 0 ? 0 : opnsense_gateway_count - 1;
    }
    return true;
}

void enter_opnsense() {
    draw_header("OPNSENSE");
    M5Cardputer.Display.println("Loading firewall status...");
    screen = Screen::OpnsenseOverview;
    selected_opnsense_interface = 0;
    selected_opnsense_gateway = 0;
    if (!opnsense_online) {
        refresh_opnsense();
    }
    draw_opnsense_overview();
}

String omv_filesystem_name(const omv::FilesystemStatus& filesystem) {
    if (!filesystem.label.isEmpty()) {
        return filesystem.label;
    }
    return filesystem.mountpoint;
}

void draw_omv_overview() {
    draw_header("OPENMEDIAVAULT");

    if (omv_error.length() > 0) {
        M5Cardputer.Display.fillCircle(12, 34, 5, TFT_RED);
        M5Cardputer.Display.drawString("Request failed", 25, 29);
        M5Cardputer.Display.setTextColor(TFT_YELLOW, TFT_BLACK);
        M5Cardputer.Display.drawString(shorten(omv_error, 35), 8, 48);
        M5Cardputer.Display.setTextColor(TFT_WHITE, TFT_BLACK);
        M5Cardputer.Display.drawString("R retry    Left back", 8, 119);
        return;
    }

    uint64_t total_size = 0;
    uint64_t total_available = 0;
    for (size_t index = 0; index < omv_filesystem_count; ++index) {
        total_size += omv_filesystems[index].size;
        total_available += omv_filesystems[index].available;
    }
    const float used_fraction =
        total_size == 0
        ? 0.0f
        : static_cast<float>(total_size - min(total_size, total_available)) /
          static_cast<float>(total_size);

    M5Cardputer.Display.drawString("STORAGE", 6, 28);
    draw_progress_bar(54, 28, 100, used_fraction, TFT_GREEN);
    M5Cardputer.Display.drawString(
        format_bytes(total_size - min(total_size, total_available)) + "/" +
        format_bytes(total_size), 158, 26);
    M5Cardputer.Display.drawString(
        "Free " + format_bytes(total_available), 6, 40);

    M5Cardputer.Display.drawRect(4, 57, 112, 29, TFT_CYAN);
    M5Cardputer.Display.drawRect(120, 57, 115, 29, TFT_GREEN);
    M5Cardputer.Display.drawString(
        "FS " + String(omv_filesystem_count), 14, 64);
    M5Cardputer.Display.drawString(
        "DISKS " + String(omv_disk_count), 130, 64);
    M5Cardputer.Display.setTextColor(TFT_LIGHTGREY, TFT_BLACK);
    M5Cardputer.Display.drawString("mounted filesystems", 14, 75);
    M5Cardputer.Display.drawString("physical devices", 130, 75);
    M5Cardputer.Display.setTextColor(TFT_YELLOW, TFT_BLACK);
    M5Cardputer.Display.drawString("F filesystems  D disks  R refresh", 8, 101);
    M5Cardputer.Display.setTextColor(TFT_LIGHTGREY, TFT_BLACK);
    M5Cardputer.Display.drawString("Left back", 8, 119);
    M5Cardputer.Display.setTextColor(TFT_WHITE, TFT_BLACK);
}

String omv_filesystem_shares(const omv::FilesystemStatus& filesystem) {
    String names;
    size_t match_count = 0;
    for (size_t index = 0; index < omv_share_count; ++index) {
        const omv::ShareStatus& share = omv_shares[index];
        const bool same_device =
            !share.device.isEmpty() && share.device == filesystem.device;
        const bool inside_mount =
            !share.absolute_path.isEmpty() &&
            share.absolute_path.startsWith(filesystem.mountpoint);
        if (!same_device && !inside_mount) {
            continue;
        }
        if (match_count > 0) {
            names += ", ";
        }
        names += share.name;
        ++match_count;
    }
    return match_count == 0 ? "-" : shorten(names, 31);
}

void draw_omv_filesystems() {
    draw_header("FILESYSTEMS");

    if (omv_error.length() > 0) {
        M5Cardputer.Display.fillCircle(12, 34, 5, TFT_RED);
        M5Cardputer.Display.drawString("Request failed", 25, 29);
        M5Cardputer.Display.setTextColor(TFT_YELLOW, TFT_BLACK);
        M5Cardputer.Display.drawString(shorten(omv_error, 35), 8, 48);
        M5Cardputer.Display.setTextColor(TFT_WHITE, TFT_BLACK);
        M5Cardputer.Display.drawString("R retry    Left back", 8, 119);
        return;
    }
    if (omv_filesystem_count == 0) {
        M5Cardputer.Display.drawString("No mounted filesystems", 8, 40);
        M5Cardputer.Display.drawString("R retry    Left back", 8, 119);
        return;
    }

    const omv::FilesystemStatus& filesystem =
        omv_filesystems[selected_omv_filesystem];
    int percentage = filesystem.percentage;
    if (percentage < 0 && filesystem.size > 0) {
        percentage = static_cast<int>(
            ((filesystem.size - min(filesystem.size, filesystem.available)) *
             100ULL) / filesystem.size);
    }
    percentage = constrain(percentage, 0, 100);
    const uint16_t gauge_color =
        percentage >= 90
        ? TFT_RED
        : percentage >= 75 ? TFT_YELLOW : TFT_GREEN;

    M5Cardputer.Display.drawString(
        "FS " + String(selected_omv_filesystem + 1) + "/" +
        String(omv_filesystem_count),
        6, 27);
    M5Cardputer.Display.drawString(
        shorten(omv_filesystem_name(filesystem), 29), 6, 38);
    M5Cardputer.Display.setTextColor(TFT_LIGHTGREY, TFT_BLACK);
    M5Cardputer.Display.drawString(
        shorten(filesystem.mountpoint, 35), 6, 49);
    M5Cardputer.Display.setTextColor(TFT_WHITE, TFT_BLACK);
    draw_progress_bar(
        6, 61, 224, static_cast<float>(percentage) / 100.0f, gauge_color);
    M5Cardputer.Display.drawString(
        "Used " +
        format_bytes(filesystem.size -
                     min(filesystem.size, filesystem.available)),
        6, 72);
    M5Cardputer.Display.drawString(
        "Free " + format_bytes(filesystem.available), 124, 72);
    M5Cardputer.Display.drawString(
        "Total " + format_bytes(filesystem.size), 6, 84);
    M5Cardputer.Display.setTextColor(TFT_CYAN, TFT_BLACK);
    M5Cardputer.Display.drawString("Shares:", 6, 98);
    M5Cardputer.Display.setTextColor(TFT_WHITE, TFT_BLACK);
    M5Cardputer.Display.drawString(
        omv_filesystem_shares(filesystem), 52, 98);
    M5Cardputer.Display.setTextColor(TFT_LIGHTGREY, TFT_BLACK);
    M5Cardputer.Display.drawString(
        "Up/Down next   R refresh   Left back", 5, 119);
    M5Cardputer.Display.setTextColor(TFT_WHITE, TFT_BLACK);
}

void draw_omv_disks() {
    draw_header("DISKS");

    if (omv_error.length() > 0) {
        M5Cardputer.Display.fillCircle(12, 34, 5, TFT_RED);
        M5Cardputer.Display.drawString("Request failed", 25, 29);
        M5Cardputer.Display.setTextColor(TFT_YELLOW, TFT_BLACK);
        M5Cardputer.Display.drawString(shorten(omv_error, 35), 8, 48);
        M5Cardputer.Display.setTextColor(TFT_WHITE, TFT_BLACK);
        M5Cardputer.Display.drawString("R retry    Left back", 8, 119);
        return;
    }
    if (omv_disk_count == 0) {
        M5Cardputer.Display.drawString("No disks found", 8, 40);
        M5Cardputer.Display.drawString("R retry    Left back", 8, 119);
        return;
    }

    const omv::DiskStatus& disk = omv_disks[selected_omv_disk];
    const bool has_temperature =
        !disk.temperature.isEmpty() && disk.temperature != "-";
    const float temperature = has_temperature ? disk.temperature.toFloat() : 0;
    const uint16_t temperature_color =
        !has_temperature
        ? TFT_YELLOW
        : temperature >= 55.0f
            ? TFT_RED
            : temperature >= 45.0f ? TFT_YELLOW : TFT_GREEN;

    M5Cardputer.Display.drawString(
        "DISK " + String(selected_omv_disk + 1) + "/" +
        String(omv_disk_count),
        6, 27);
    M5Cardputer.Display.drawString(shorten(disk.model, 34), 6, 40);
    M5Cardputer.Display.setTextColor(TFT_LIGHTGREY, TFT_BLACK);
    M5Cardputer.Display.drawString(shorten(disk.device, 35), 6, 52);
    M5Cardputer.Display.setTextColor(TFT_WHITE, TFT_BLACK);
    M5Cardputer.Display.drawString("TEMPERATURE", 6, 66);
    draw_progress_bar(
        6, 78, 224, constrain(temperature / 70.0f, 0.0f, 1.0f),
        temperature_color);
    M5Cardputer.Display.setTextSize(3);
    M5Cardputer.Display.drawString(
        has_temperature ? disk.temperature + " C" : "N/A", 78, 88);
    M5Cardputer.Display.setTextSize(1);
    M5Cardputer.Display.setTextColor(TFT_LIGHTGREY, TFT_BLACK);
    M5Cardputer.Display.drawString(
        "Up/Down next   R refresh   Left back", 5, 119);
    M5Cardputer.Display.setTextColor(TFT_WHITE, TFT_BLACK);
}

bool refresh_omv() {
    omv_error = "";
    const bool success = omv_client.refresh(
        settings.omv_username,
        settings.omv_password,
        omv_filesystems,
        sizeof(omv_filesystems) / sizeof(omv_filesystems[0]),
        omv_filesystem_count,
        omv_shares,
        sizeof(omv_shares) / sizeof(omv_shares[0]),
        omv_share_count,
        omv_disks,
        sizeof(omv_disks) / sizeof(omv_disks[0]),
        omv_disk_count
    );
    omv_online = success;
    if (!success) {
        omv_error = omv_client.last_error();
        return false;
    }
    if (selected_omv_filesystem >= omv_filesystem_count) {
        selected_omv_filesystem =
            omv_filesystem_count == 0 ? 0 : omv_filesystem_count - 1;
    }
    if (selected_omv_disk >= omv_disk_count) {
        selected_omv_disk = omv_disk_count == 0 ? 0 : omv_disk_count - 1;
    }
    return true;
}

void enter_omv() {
    draw_header("OPENMEDIAVAULT");
    M5Cardputer.Display.println("Loading storage status...");
    screen = Screen::OmvOverview;
    selected_omv_filesystem = 0;
    selected_omv_disk = 0;
    if (!omv_online) {
        refresh_omv();
    }
    draw_omv_overview();
}

bool refresh_proxmox() {
    proxmox_error = "";
    const bool success = proxmox_client.refresh(
        proxmox_node,
        proxmox_guests,
        sizeof(proxmox_guests) / sizeof(proxmox_guests[0]),
        proxmox_guest_count
    );
    proxmox_online = success;
    if (!success) {
        proxmox_error = proxmox_client.last_error();
        return false;
    }
    if (selected_guest >= proxmox_guest_count) {
        selected_guest = proxmox_guest_count == 0 ? 0 : proxmox_guest_count - 1;
    }
    return true;
}

void enter_proxmox() {
    draw_header("PROXMOX");
    M5Cardputer.Display.println("Loading nodes and guests...");
    screen = Screen::ProxmoxOverview;
    selected_guest = 0;
    if (!proxmox_online) {
        refresh_proxmox();
    }
    draw_proxmox_overview();
}


void initialize_services() {
    if (WiFi.status() != WL_CONNECTED) {
        proxmox_online = false;
        opnsense_online = false;
        omv_online = false;
        return;
    }

    for (size_t index = 0; index < service_extension_count; ++index) {
        if (service_extensions[index].initialize == nullptr) {
            continue;
        }
        draw_header("INITIALIZING");
        M5Cardputer.Display.println(
            "Checking " + String(service_extensions[index].name) + "...");
        service_extensions[index].initialize();
    }
    last_status_refresh = millis();
}


void request_guest_action(proxmox::GuestAction action) {
    pending_target = PendingTarget::Guest;
    pending_guest_action = action;
    screen = Screen::Confirm;
    draw_confirmation();
}

void request_node_action(proxmox::NodeAction action) {
    pending_target = PendingTarget::Node;
    pending_node_action = action;
    screen = Screen::Confirm;
    draw_confirmation();
}

void execute_pending_action() {
    draw_header("ACTION");
    M5Cardputer.Display.println("Sending request...");

    bool success = false;
    if (pending_target == PendingTarget::Guest) {
        success = proxmox_client.perform_guest_action(
            proxmox_guests[selected_guest],
            pending_guest_action
        );
    } else {
        success = proxmox_client.perform_node_action(
            proxmox_node,
            pending_node_action
        );
    }

    if (!success) {
        action_message = proxmox_client.last_error();
        M5Cardputer.Display.println("Failed:");
        M5Cardputer.Display.println(shorten(action_message, 38));
    } else {
        action_message = "Request accepted";
        M5Cardputer.Display.println(action_message);
    }
    delay(900);

    if (pending_target == PendingTarget::Guest) {
        screen = Screen::ProxmoxGuests;
        refresh_proxmox();
        draw_proxmox_list();
    } else {
        screen = Screen::ProxmoxNode;
        draw_node_detail();
    }
}

char lowercase(char character) {
    if (character >= 'A' && character <= 'Z') {
        return static_cast<char>(character - 'A' + 'a');
    }
    return character;
}

void handle_setup_input() {
    if (!M5Cardputer.Keyboard.isChange() ||
        !M5Cardputer.Keyboard.isPressed()) {
        return;
    }

    Keyboard_Class::KeysState key_state =
        M5Cardputer.Keyboard.keysState();
    for (const char character : key_state.word) {
        if (setup_input.length() < app_config::max_setup_input_length) {
            setup_input += character;
        }
    }
    if (key_state.del && setup_input.length() > 0) {
        setup_input.remove(setup_input.length() - 1);
    }
    if (key_state.enter) {
        finish_setup_field();
    } else {
        draw_setup();
    }
}
void handle_settings_edit_input() {
    if (!M5Cardputer.Keyboard.isChange() ||
        !M5Cardputer.Keyboard.isPressed()) {
        return;
    }

    Keyboard_Class::KeysState key_state =
        M5Cardputer.Keyboard.keysState();
    if (key_state.left) {
        screen = Screen::Settings;
        draw_settings_menu();
        return;
    }
    for (const char character : key_state.word) {
        if (settings_edit_input.length() < app_config::max_setup_input_length) {
            settings_edit_input += character;
        }
    }
    if (key_state.del && settings_edit_input.length() > 0) {
        settings_edit_input.remove(settings_edit_input.length() - 1);
    }
    if (key_state.enter) {
        finish_settings_edit();
    } else {
        draw_settings_edit();
    }
}


void move_guest_selection(int delta) {
    if (proxmox_guest_count == 0) {
        return;
    }
    if (delta < 0 && selected_guest > 0) {
        --selected_guest;
    } else if (delta > 0 && selected_guest + 1 < proxmox_guest_count) {
        ++selected_guest;
    }
    draw_proxmox_list();
}

void move_opnsense_interface_selection(int delta) {
    if (opnsense_interface_count == 0) {
        return;
    }
    if (delta < 0 && selected_opnsense_interface > 0) {
        --selected_opnsense_interface;
    } else if (
        delta > 0 &&
        selected_opnsense_interface + 1 < opnsense_interface_count
    ) {
        ++selected_opnsense_interface;
    }
    draw_opnsense_interfaces();
}

void move_opnsense_gateway_selection(int delta) {
    if (opnsense_gateway_count == 0) {
        return;
    }
    if (delta < 0 && selected_opnsense_gateway > 0) {
        --selected_opnsense_gateway;
    } else if (
        delta > 0 &&
        selected_opnsense_gateway + 1 < opnsense_gateway_count
    ) {
        ++selected_opnsense_gateway;
    }
    draw_opnsense_gateways();
}

void move_omv_filesystem_selection(int delta) {
    if (omv_filesystem_count == 0) {
        return;
    }
    if (delta < 0 && selected_omv_filesystem > 0) {
        --selected_omv_filesystem;
    } else if (
        delta > 0 &&
        selected_omv_filesystem + 1 < omv_filesystem_count
    ) {
        ++selected_omv_filesystem;
    }
    draw_omv_filesystems();
}

void move_omv_disk_selection(int delta) {
    if (omv_disk_count == 0) {
        return;
    }
    if (delta < 0 && selected_omv_disk > 0) {
        --selected_omv_disk;
    } else if (delta > 0 && selected_omv_disk + 1 < omv_disk_count) {
        ++selected_omv_disk;
    }
    draw_omv_disks();
}

void open_selected_guest() {
    if (proxmox_guest_count == 0) {
        return;
    }
    screen = Screen::ProxmoxGuest;
    draw_guest_detail();
}

void select_service(int delta) {
    int next_service = static_cast<int>(selected_service) + delta;
    if (next_service < 0) {
        next_service = service_extension_count - 1;
    } else if (next_service >= service_extension_count) {
        next_service = 0;
    }
    selected_service = static_cast<size_t>(next_service);
    draw_home();
}

void open_selected_service() {
    const ServiceExtension& extension = service_extensions[selected_service];
    active_extension = selected_service;
    if (extension.owns_screen) {
        screen = Screen::Extension;
        extension.open();
        if (extension.draw != nullptr) {
            extension.draw();
        }
        return;
    }
    extension.open();
}

void go_home() {
    screen = Screen::Home;
    draw_home();
}

void handle_runtime_arrows(const Keyboard_Class::KeysState& key_state) {
    switch (screen) {
        case Screen::ProxmoxOverview:
            if (key_state.left) {
                go_home();
            }
            break;
        case Screen::ProxmoxGuests:
            if (key_state.up) {
                move_guest_selection(-1);
            } else if (key_state.down) {
                move_guest_selection(1);
            } else if (key_state.right || key_state.enter) {
                open_selected_guest();
            } else if (key_state.left) {
                screen = Screen::ProxmoxOverview;
                draw_proxmox_overview();
            }
            break;
        case Screen::ProxmoxGuest:
            if (key_state.left) {
                screen = Screen::ProxmoxGuests;
                draw_proxmox_list();
            }
            break;
        case Screen::ProxmoxNode:
            if (key_state.left) {
                screen = Screen::ProxmoxOverview;
                draw_proxmox_overview();
            }
            break;
        case Screen::OpnsenseOverview:
            if (key_state.left) {
                go_home();
            }
            break;
        case Screen::OpnsenseInterfaces:
            if (key_state.up) {
                move_opnsense_interface_selection(-1);
            } else if (key_state.down) {
                move_opnsense_interface_selection(1);
            } else if (key_state.left) {
                screen = Screen::OpnsenseOverview;
                draw_opnsense_overview();
            }
            break;
        case Screen::OpnsenseGateways:
            if (key_state.up) {
                move_opnsense_gateway_selection(-1);
            } else if (key_state.down) {
                move_opnsense_gateway_selection(1);
            } else if (key_state.left) {
                screen = Screen::OpnsenseOverview;
                draw_opnsense_overview();
            }
            break;
        case Screen::OmvOverview:
            if (key_state.left) {
                go_home();
            }
            break;
        case Screen::OmvFilesystems:
            if (key_state.up) {
                move_omv_filesystem_selection(-1);
            } else if (key_state.down) {
                move_omv_filesystem_selection(1);
            } else if (key_state.left) {
                screen = Screen::OmvOverview;
                draw_omv_overview();
            }
            break;
        case Screen::OmvDisks:
            if (key_state.up) {
                move_omv_disk_selection(-1);
            } else if (key_state.down) {
                move_omv_disk_selection(1);
            } else if (key_state.left) {
                screen = Screen::OmvOverview;
                draw_omv_overview();
            }
            break;
        case Screen::Settings:
            if (key_state.up) {
                move_settings_selection(-1);
            } else if (key_state.down) {
                move_settings_selection(1);
            } else if (key_state.right || key_state.enter) {
                begin_settings_edit();
            } else if (key_state.left) {
                leave_settings();
            }
            break;
        case Screen::SettingsEdit:
            if (key_state.left) {
                screen = Screen::Settings;
                draw_settings_menu();
            } else if (key_state.enter) {
                finish_settings_edit();
            }
            break;

        case Screen::Extension:
            if (key_state.left) {
                go_home();
            } else if (service_extensions[active_extension].handle_key != nullptr) {
                if (key_state.up) {
                    service_extensions[active_extension].handle_key('^');
                } else if (key_state.down) {
                    service_extensions[active_extension].handle_key('v');
                } else if (key_state.right) {
                    service_extensions[active_extension].handle_key('>');
                } else if (key_state.enter) {
                    service_extensions[active_extension].handle_key('\n');
                }
            }
            break;

        case Screen::Confirm:
            if (key_state.left) {
                screen = pending_target == PendingTarget::Guest
                    ? Screen::ProxmoxGuest
                    : Screen::ProxmoxNode;
                if (screen == Screen::ProxmoxGuest) {
                    draw_guest_detail();
                } else {
                    draw_node_detail();
                }
            }
            break;
        case Screen::Home:
            if (key_state.left) {
                select_service(-1);
            } else if (key_state.right) {
                select_service(1);
            } else if (key_state.enter) {
                open_selected_service();
            }
            break;
    }
}

bool handle_unmodified_navigation(char character) {
    Keyboard_Class::KeysState virtual_arrows;
    if (character == ',' || character == '<') {
        virtual_arrows.left = true;
    } else if (character == '.') {
        virtual_arrows.down = true;
    } else if (character == '/' || character == '?') {
        virtual_arrows.right = true;
    } else if (character == ';' || character == ':') {
        virtual_arrows.up = true;
    } else {
        return false;
    }
    handle_runtime_arrows(virtual_arrows);
    return true;
}

void handle_runtime_key(char character) {
    if (handle_unmodified_navigation(character)) {
        return;
    }
    const char key = lowercase(character);
    switch (screen) {
        case Screen::Home:
            for (size_t index = 0; index < service_extension_count; ++index) {
                if (service_extensions[index].shortcut == key) {
                    selected_service = index;
                    open_selected_service();
                    break;
                }
            }
            break;
        case Screen::ProxmoxOverview:
            if (key == 's') {
                screen = Screen::ProxmoxGuests;
                draw_proxmox_list();
            } else if (key == 'n') {
                action_message = "";
                screen = Screen::ProxmoxNode;
                draw_node_detail();
            } else if (key == 'r') {
                refresh_proxmox();
                draw_proxmox_overview();
            } else if (key == 'b') {
                go_home();
            }
            break;
        case Screen::ProxmoxGuests:
            if (key == 'n') {
                action_message = "";
                screen = Screen::ProxmoxNode;
                draw_node_detail();
            } else if (key == 'r') {
                refresh_proxmox();
                draw_proxmox_list();
            } else if (key == 'b') {
                screen = Screen::ProxmoxOverview;
                draw_proxmox_overview();
            }
            break;
        case Screen::ProxmoxGuest:
            if (key == 's') {
                request_guest_action(proxmox::GuestAction::Start);
            } else if (key == 'h') {
                request_guest_action(proxmox::GuestAction::Shutdown);
            } else if (key == 'x') {
                request_guest_action(proxmox::GuestAction::Stop);
            } else if (key == 'r') {
                request_guest_action(proxmox::GuestAction::Reset);
            } else if (key == 'b') {
                screen = Screen::ProxmoxGuests;
                draw_proxmox_list();
            }
            break;
        case Screen::ProxmoxNode:
            if (key == 'r') {
                request_node_action(proxmox::NodeAction::Reboot);
            } else if (key == 's') {
                request_node_action(proxmox::NodeAction::Shutdown);
            } else if (key == 'b') {
                screen = Screen::ProxmoxOverview;
                draw_proxmox_overview();
            }
            break;
        case Screen::OpnsenseOverview:
            if (key == 'i') {
                screen = Screen::OpnsenseInterfaces;
                draw_opnsense_interfaces();
            } else if (key == 'g') {
                screen = Screen::OpnsenseGateways;
                draw_opnsense_gateways();
            } else if (key == 'r') {
                refresh_opnsense();
                draw_opnsense_overview();
            } else if (key == 'b') {
                go_home();
            }
            break;
        case Screen::OpnsenseInterfaces:
            if (key == 'r') {
                refresh_opnsense();
                draw_opnsense_interfaces();
            } else if (key == 'b') {
                screen = Screen::OpnsenseOverview;
                draw_opnsense_overview();
            }
            break;
        case Screen::OpnsenseGateways:
            if (key == 'r') {
                refresh_opnsense();
                draw_opnsense_gateways();
            } else if (key == 'b') {
                screen = Screen::OpnsenseOverview;
                draw_opnsense_overview();
            }
            break;
        case Screen::OmvOverview:
            if (key == 'f') {
                screen = Screen::OmvFilesystems;
                draw_omv_filesystems();
            } else if (key == 'd') {
                screen = Screen::OmvDisks;
                draw_omv_disks();
            } else if (key == 'r') {
                refresh_omv();
                draw_omv_overview();
            } else if (key == 'b') {
                go_home();
            }
            break;
        case Screen::OmvFilesystems:
            if (key == 'r') {
                refresh_omv();
                draw_omv_filesystems();
            } else if (key == 'b') {
                screen = Screen::OmvOverview;
                draw_omv_overview();
            }
            break;
        case Screen::OmvDisks:
            if (key == 'r') {
                refresh_omv();
                draw_omv_disks();
            } else if (key == 'b') {
                screen = Screen::OmvOverview;
                draw_omv_overview();
            }
            break;
        case Screen::Settings:
            if (key == 'b') {
                leave_settings();
            } else if (key == 'e') {
                begin_settings_edit();
            }
            break;
        case Screen::SettingsEdit:
            if (key == 'b') {
                screen = Screen::Settings;
                draw_settings_menu();
            }
            break;

        case Screen::Extension:
            if (key == 'b') {
                go_home();
            } else if (service_extensions[active_extension].handle_key != nullptr) {
                service_extensions[active_extension].handle_key(key);
            }
            break;

        case Screen::Confirm:
            if (key == 'y') {
                execute_pending_action();
            } else if (key == 'n' || key == 'b') {
                screen = pending_target == PendingTarget::Guest
                    ? Screen::ProxmoxGuest
                    : Screen::ProxmoxNode;
                if (screen == Screen::ProxmoxGuest) {
                    draw_guest_detail();
                } else {
                    draw_node_detail();
                }
            }
            break;
    }
}

void handle_runtime_input() {
    if (!M5Cardputer.Keyboard.isChange() ||
        !M5Cardputer.Keyboard.isPressed()) {
        return;
    }

    Keyboard_Class::KeysState key_state =
        M5Cardputer.Keyboard.keysState();
    if (screen == Screen::SettingsEdit) {
        handle_settings_edit_input();
        return;
    }
    handle_runtime_arrows(key_state);
    for (const char character : key_state.word) {
        handle_runtime_key(character);
    }
}

}  // namespace
namespace extension_hooks {

const char* proxmox_status() {
    return proxmox_service_status();
}

uint16_t proxmox_status_color() {
    return proxmox_service_status_color();
}

void proxmox_logo() {
    draw_proxmox_service_logo();
}

void proxmox_initialize() {
    refresh_proxmox();
}

void proxmox_open() {
    enter_proxmox();
}

size_t proxmox_settings(ExtensionSettingField* fields, size_t capacity) {
    return proxmox_settings_provider(fields, capacity);
}

const char* opnsense_status() {
    return opnsense_service_status();
}

uint16_t opnsense_status_color() {
    return opnsense_service_status_color();
}

void opnsense_logo() {
    draw_opnsense_service_logo();
}

void opnsense_initialize() {
    refresh_opnsense();
}

void opnsense_open() {
    enter_opnsense();
}

size_t opnsense_settings(ExtensionSettingField* fields, size_t capacity) {
    return opnsense_settings_provider(fields, capacity);
}

const char* omv_status() {
    return omv_service_status();
}

uint16_t omv_status_color() {
    return omv_service_status_color();
}

void omv_logo() {
    draw_omv_service_logo();
}

void omv_initialize() {
    refresh_omv();
}

void omv_open() {
    enter_omv();
}

size_t omv_settings(ExtensionSettingField* fields, size_t capacity) {
    return omv_settings_provider(fields, capacity);
}

const char* settings_status() {
    return settings_service_status();
}

uint16_t settings_status_color() {
    return settings_service_status_color();
}

void settings_logo() {
    draw_settings_service_logo();
}

void settings_open() {
    open_settings();
}

}  // namespace extension_hooks


void setup() {
    auto config = M5.config();
    M5Cardputer.begin(config, true);
    set_landscape();
    M5Cardputer.update();

    const bool has_saved_settings = settings_store::load(settings);
    if (!has_saved_settings && app_config::wifi_ssid[0] != '\0') {
        settings.wifi_ssid = app_config::wifi_ssid;
        settings.wifi_password = app_config::wifi_password;
    }
    apply_device_settings();

    if (!has_saved_settings) {
        start_setup();
        return;
    }

    if (M5Cardputer.BtnA.isPressed()) {
        open_settings();
        return;
    }

    draw_header("HOMELAB");
    M5Cardputer.Display.println("Connecting WiFi...");
    connect_wifi();
    initialize_services();
    draw_home();
}

void loop() {
    M5Cardputer.update();

    if (setup_mode) {
        handle_setup_input();
        delay(20);
        return;
    }

    if (M5Cardputer.BtnA.wasHold()) {
        open_settings();
        return;
    }

    handle_runtime_input();

    if (screen == Screen::Home) {
        const unsigned long now = millis();
        const unsigned long refresh_ms =
            settings.refresh_interval_seconds == 0
            ? 1000UL
            : static_cast<unsigned long>(settings.refresh_interval_seconds) *
              1000UL;
        if (now - last_status_refresh >= refresh_ms) {
            last_status_refresh = now;
            draw_home();
        }
    }

    delay(20);
}
