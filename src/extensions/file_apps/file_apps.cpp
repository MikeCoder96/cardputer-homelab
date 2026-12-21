#include <FS.h>
#include <HTTPClient.h>
#include <LittleFS.h>
#include <Preferences.h>
#include <SD.h>
#include <SPI.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <ArduinoJson.h>
#include <math.h>
#include <stdlib.h>

#include "extensions/file_apps/file_apps.h"
#include "extensions/framework/extension_registry.h"
#include "ui/ui.h"

namespace file_apps {
namespace {

using ui::color::kBad;
using ui::color::kMuted;
using ui::color::kText;

constexpr size_t kMaxRequests = 4;
constexpr size_t kMaxHeaders = 4;
constexpr size_t kMaxSettings = 4;
constexpr size_t kMaxFields = 16;
constexpr size_t kMaxRows = 8;
constexpr size_t kMaxTiles = 3;
constexpr size_t kMaxListItems = 16;
constexpr size_t kMaxOnlineValues = 4;
constexpr size_t kMaxAppFileBytes = 8 * 1024;
constexpr size_t kMaxLogoBytes = 12 * 1024;
constexpr uint16_t kHttpTimeoutMs = 6000;
constexpr size_t kVisibleListRows = 5;
constexpr int kListRowHeight = 18;
constexpr int kGaugeX = 50;
constexpr int kGaugeY = 71;
constexpr int kColumnX = 100;

constexpr int kSdSckPin = 40;
constexpr int kSdMisoPin = 39;
constexpr int kSdMosiPin = 14;
constexpr int kSdCsPin = 12;

enum class Format : uint8_t {
    Text,
    Number,
    Count,
    Bytes,
    Percent,
    Duration,
    Temperature,
};

enum class RowType : uint8_t {
    Pair,
    Metric,
    Tiles,
    Text,
};

enum class View : uint8_t {
    Overview,
    List,
};

struct Field {
    String label;
    uint8_t request = 0;
    String path;
    Format format = Format::Text;
    String unit;
    bool present = false;
    String raw;
    double number = NAN;
};

struct Row {
    RowType type = RowType::Pair;
    uint8_t first = 0;
    uint8_t count = 0;
    int8_t max_field = -1;
    double max_value = 100.0;
    uint16_t color = 0;
};

struct Request {
    String name;
    String path;
};

struct Header {
    String name;
    String value;
};

struct Setting {
    String key;
    String label;
    bool secret = false;
    String value;
};

struct ListItem {
    String name;
    String detail;
    String state;
};

struct App {
    String id;
    String source;
    String name;
    char shortcut = 0;
    int order = extension_registry::kDefaultOrder;
    uint16_t accent = ui::color::kInfo;
    String icon;
    uint8_t* logo = nullptr;
    size_t logo_size = 0;

    String base_url;
    Header headers[kMaxHeaders];
    uint8_t header_count = 0;
    String basic_username;
    String basic_password;
    bool basic_auth = false;
    Request requests[kMaxRequests];
    uint8_t request_count = 0;
    Setting settings[kMaxSettings];
    uint8_t setting_count = 0;

    Field fields[kMaxFields];
    uint8_t field_count = 0;
    Row rows[kMaxRows];
    uint8_t row_count = 0;
    bool has_gauge = false;
    Row gauge;

    bool has_status = false;
    uint8_t status_request = 0;
    String status_path;
    String online_values[kMaxOnlineValues];
    uint8_t online_value_count = 0;

    bool has_list = false;
    String list_title;
    uint8_t list_request = 0;
    String list_items_path;
    String list_name_path;
    String list_detail_path;
    String list_state_path;
    ListItem items[kMaxListItems];
    uint8_t item_count = 0;
    size_t selected_item = 0;

    String invalid;
    bool checked = false;
    bool online = false;
    bool any_present = false;
    String error;
    View view = View::Overview;
    ServiceExtension descriptor{};
};

App* apps[kMaxApps];
size_t app_count = 0;

// ---------------------------------------------------------------- helpers

bool is_index(const String& segment) {
    if (segment.isEmpty()) {
        return false;
    }
    for (size_t index = 0; index < segment.length(); ++index) {
        if (!isdigit(static_cast<unsigned char>(segment[index]))) {
            return false;
        }
    }
    return true;
}

String next_segment(const String& path, int& start) {
    const int dot = path.indexOf('.', start);
    const String segment = dot < 0 ? path.substring(start) : path.substring(start, dot);
    start = dot < 0 ? -1 : dot + 1;
    return segment;
}

// Adds one dotted path ("data.0.name") to an ArduinoJson filter document.
// Numeric segments select every array element.
void add_filter_path(JsonVariant node, const String& path) {
    if (path.isEmpty()) {
        node.set(true);
        return;
    }
    int start = 0;
    while (start >= 0) {
        if (node.is<bool>()) {
            return;
        }
        const String segment = next_segment(path, start);
        JsonVariant child;
        if (is_index(segment)) {
            JsonArray array = node.is<JsonArray>() ? node.as<JsonArray>() : node.to<JsonArray>();
            if (array.size() == 0) {
                array.add(nullptr);
            }
            child = array[0];
        } else {
            JsonObject object = node.is<JsonObject>() ? node.as<JsonObject>() : node.to<JsonObject>();
            if (!object[segment].is<JsonVariantConst>()) {
                object[segment] = nullptr;
            }
            child = object[segment];
        }
        if (start < 0) {
            child.set(true);
            return;
        }
        node = child;
    }
}

JsonVariantConst resolve(JsonVariantConst node, const String& path) {
    if (path.isEmpty()) {
        return node;
    }
    int start = 0;
    while (start >= 0 && !node.isNull()) {
        const String segment = next_segment(path, start);
        node = is_index(segment) ? node[static_cast<size_t>(segment.toInt())]
                                 : node[segment];
    }
    return node;
}

String scalar_text(JsonVariantConst value) {
    if (value.isNull()) {
        return "";
    }
    if (value.is<bool>()) {
        return value.as<bool>() ? "true" : "false";
    }
    if (value.is<JsonArrayConst>() || value.is<JsonObjectConst>()) {
        return String(value.size());
    }
    return value.as<String>();
}

void extract(Field& field, JsonVariantConst value) {
    field.present = !value.isNull();
    field.raw = scalar_text(value);
    field.number = NAN;
    if (!field.present) {
        return;
    }
    if (value.is<bool>()) {
        field.number = value.as<bool>() ? 1.0 : 0.0;
    } else if (value.is<double>()) {
        field.number = value.as<double>();
    } else if (value.is<JsonArrayConst>() || value.is<JsonObjectConst>()) {
        field.number = static_cast<double>(value.size());
    } else {
        char* end = nullptr;
        const double parsed = strtod(field.raw.c_str(), &end);
        if (end != field.raw.c_str()) {
            field.number = parsed;
        }
    }
}

String format_number(double value) {
    if (fabs(value - round(value)) < 0.05) {
        return String(static_cast<long>(lround(value)));
    }
    return String(value, fabs(value) < 10.0 ? 2 : 1);
}

String format_value(const Field& field) {
    if (!field.present) {
        return "-";
    }
    const bool numeric = !isnan(field.number);
    switch (field.format) {
        case Format::Text:
            return field.raw + field.unit;
        case Format::Number:
            return (numeric ? format_number(field.number) : field.raw) + field.unit;
        case Format::Count:
            return numeric ? ui::count(static_cast<uint64_t>(max(0.0, field.number))) : field.raw;
        case Format::Bytes:
            return numeric ? ui::bytes(static_cast<uint64_t>(max(0.0, field.number))) : field.raw;
        case Format::Percent:
            return numeric ? String(field.number, field.number < 10.0 ? 1 : 0) + "%" : field.raw;
        case Format::Duration:
            return numeric ? ui::duration(static_cast<uint64_t>(max(0.0, field.number))) : field.raw;
        case Format::Temperature:
            return numeric ? String(field.number, 1) : field.raw;
    }
    return field.raw;
}

bool parse_format(const char* text, Format& format) {
    static const struct {
        const char* name;
        Format format;
    } formats[] = {
        {"text", Format::Text},         {"number", Format::Number},
        {"count", Format::Count},       {"bytes", Format::Bytes},
        {"percent", Format::Percent},   {"duration", Format::Duration},
        {"temperature", Format::Temperature},
    };
    if (text == nullptr) {
        format = Format::Text;
        return true;
    }
    for (const auto& entry : formats) {
        if (strcmp(entry.name, text) == 0) {
            format = entry.format;
            return true;
        }
    }
    return false;
}

bool parse_color(const char* text, uint16_t& color) {
    if (text == nullptr || text[0] != '#' || strlen(text) != 7) {
        return false;
    }
    char* end = nullptr;
    const long value = strtol(text + 1, &end, 16);
    if (*end != '\0') {
        return false;
    }
    color = ui::rgb((value >> 16) & 0xFF, (value >> 8) & 0xFF, value & 0xFF);
    return true;
}

String substitute(const App& app, const String& text) {
    String result = text;
    for (uint8_t index = 0; index < app.setting_count; ++index) {
        result.replace("{" + app.settings[index].key + "}", app.settings[index].value);
    }
    return result;
}

String preferences_namespace(const App& app) {
    return "fa_" + app.id.substring(0, 12);
}

// ---------------------------------------------------------------- parsing

bool find_request(const App& app, const char* name, uint8_t& index) {
    if (name == nullptr) {
        if (app.request_count == 1) {
            index = 0;
            return true;
        }
        return false;
    }
    for (uint8_t candidate = 0; candidate < app.request_count; ++candidate) {
        if (app.requests[candidate].name == name) {
            index = candidate;
            return true;
        }
    }
    return false;
}

bool parse_field(App& app, JsonObjectConst spec, uint8_t& field_index, String& error) {
    if (app.field_count >= kMaxFields) {
        error = "Too many values (max 16)";
        return false;
    }
    Field& field = app.fields[app.field_count];
    field.label = spec["label"] | "";
    field.path = spec["value"] | "";
    field.unit = spec["unit"] | "";
    if (!find_request(app, spec["request"], field.request)) {
        error = "Unknown request for '" + field.label + "'";
        return false;
    }
    if (!parse_format(spec["format"], field.format)) {
        error = "Unknown format for '" + field.label + "'";
        return false;
    }
    field_index = app.field_count++;
    return true;
}

// Parses "max": a number or a path string evaluated against the same request.
bool parse_max(App& app, JsonObjectConst spec, Row& row, String& error) {
    row.max_value = 100.0;
    row.max_field = -1;
    JsonVariantConst max_spec = spec["max"];
    if (max_spec.is<double>()) {
        row.max_value = max_spec.as<double>();
        return true;
    }
    if (!max_spec.is<const char*>()) {
        return true;
    }
    if (app.field_count >= kMaxFields) {
        error = "Too many values (max 16)";
        return false;
    }
    Field& field = app.fields[app.field_count];
    field.path = max_spec.as<const char*>();
    field.request = app.fields[row.first].request;
    field.format = app.fields[row.first].format;
    row.max_field = static_cast<int8_t>(app.field_count++);
    return true;
}

bool parse_row(App& app, JsonObjectConst spec, Row& row, String& error) {
    const String type = spec["type"] | "pair";
    uint16_t color = 0;
    if (spec["color"].is<const char*>() && parse_color(spec["color"], color)) {
        row.color = color;
    }
    if (type == "tiles") {
        JsonArrayConst items = spec["items"];
        if (items.isNull() || items.size() == 0 || items.size() > kMaxTiles) {
            error = "Tiles need 1-3 items";
            return false;
        }
        row.type = RowType::Tiles;
        row.count = 0;
        for (JsonObjectConst item : items) {
            uint8_t index = 0;
            if (!parse_field(app, item, index, error)) {
                return false;
            }
            if (row.count++ == 0) {
                row.first = index;
            }
        }
        return true;
    }
    if (type == "pair") {
        row.type = RowType::Pair;
    } else if (type == "metric") {
        row.type = RowType::Metric;
    } else if (type == "text") {
        row.type = RowType::Text;
    } else {
        error = "Unknown widget type '" + type + "'";
        return false;
    }
    row.count = 1;
    if (!parse_field(app, spec, row.first, error)) {
        return false;
    }
    return row.type != RowType::Metric || parse_max(app, spec, row, error);
}

void load_settings(App& app) {
    Preferences preferences;
    const bool opened = preferences.begin(preferences_namespace(app).c_str(), true);
    for (uint8_t index = 0; index < app.setting_count; ++index) {
        Setting& setting = app.settings[index];
        if (opened && preferences.isKey(setting.key.c_str())) {
            setting.value = preferences.getString(setting.key.c_str(), setting.value);
        }
    }
    if (opened) {
        preferences.end();
    }
}

bool parse_app(App& app, JsonObjectConst root, String& error) {
    app.name = root["name"] | "";
    app.base_url = root["base_url"] | "";
    if (app.name.isEmpty() || app.base_url.isEmpty()) {
        error = "'name' and 'base_url' are required";
        return false;
    }
    while (app.base_url.endsWith("/")) {
        app.base_url.remove(app.base_url.length() - 1);
    }
    const String shortcut = root["shortcut"] | "";
    app.shortcut = shortcut.isEmpty() ? 0 : static_cast<char>(tolower(shortcut[0]));
    app.order = root["order"] | extension_registry::kDefaultOrder;
    if (root["color"].is<const char*>() && !parse_color(root["color"], app.accent)) {
        error = "'color' must look like #RRGGBB";
        return false;
    }
    app.icon = root["icon"] | "";

    for (JsonPairConst header : root["headers"].as<JsonObjectConst>()) {
        if (app.header_count >= kMaxHeaders) {
            error = "Too many headers (max 4)";
            return false;
        }
        app.headers[app.header_count++] = {header.key().c_str(), header.value().as<String>()};
    }
    JsonObjectConst basic = root["basic_auth"];
    if (!basic.isNull()) {
        app.basic_auth = true;
        app.basic_username = basic["username"] | "";
        app.basic_password = basic["password"] | "";
    }

    for (JsonObjectConst spec : root["settings"].as<JsonArrayConst>()) {
        if (app.setting_count >= kMaxSettings) {
            error = "Too many settings (max 4)";
            return false;
        }
        Setting& setting = app.settings[app.setting_count++];
        setting.key = spec["key"] | "";
        setting.label = spec["label"] | setting.key.c_str();
        setting.secret = spec["secret"] | false;
        setting.value = spec["default"] | "";
        if (setting.key.isEmpty() || setting.key.length() > 15) {
            error = "Setting keys must be 1-15 characters";
            return false;
        }
    }
    load_settings(app);

    for (JsonPairConst request : root["requests"].as<JsonObjectConst>()) {
        if (app.request_count >= kMaxRequests) {
            error = "Too many requests (max 4)";
            return false;
        }
        app.requests[app.request_count++] = {request.key().c_str(), request.value().as<String>()};
    }
    if (app.request_count == 0) {
        error = "'requests' needs at least one entry";
        return false;
    }

    JsonObjectConst status = root["status"];
    if (!status.isNull()) {
        app.has_status = true;
        app.status_path = status["value"] | "";
        if (!find_request(app, status["request"], app.status_request)) {
            error = "Unknown request in 'status'";
            return false;
        }
        for (JsonVariantConst value : status["online"].as<JsonArrayConst>()) {
            if (app.online_value_count < kMaxOnlineValues) {
                String text = scalar_text(value);
                text.toLowerCase();
                app.online_values[app.online_value_count++] = text;
            }
        }
    }

    JsonObjectConst gauge = root["gauge"];
    if (!gauge.isNull()) {
        app.has_gauge = true;
        app.gauge.type = RowType::Metric;
        app.gauge.count = 1;
        uint16_t color = 0;
        if (gauge["color"].is<const char*>() && parse_color(gauge["color"], color)) {
            app.gauge.color = color;
        }
        if (!parse_field(app, gauge, app.gauge.first, error) ||
            !parse_max(app, gauge, app.gauge, error)) {
            return false;
        }
    }

    for (JsonObjectConst spec : root["widgets"].as<JsonArrayConst>()) {
        if (app.row_count >= kMaxRows) {
            error = "Too many widgets (max 8)";
            return false;
        }
        if (!parse_row(app, spec, app.rows[app.row_count], error)) {
            return false;
        }
        ++app.row_count;
    }

    JsonObjectConst list = root["list"];
    if (!list.isNull()) {
        app.has_list = true;
        app.list_title = list["title"] | app.name.c_str();
        app.list_items_path = list["items"] | "";
        app.list_name_path = list["name"] | "";
        app.list_detail_path = list["detail"] | "";
        app.list_state_path = list["state"] | "";
        if (!find_request(app, list["request"], app.list_request)) {
            error = "Unknown request in 'list'";
            return false;
        }
    }
    return true;
}

// ---------------------------------------------------------------- requests

bool is_parent_path(const String& parent, const String& child) {
    return parent.isEmpty() ? !child.isEmpty() : child.startsWith(parent + ".");
}

// Selects only the response members the app reads. A path that contains
// another selected path (for example "" or "data" next to "data.0.name") is
// kept narrow, so counting a large array does not retain every element field.
void build_filter(const App& app, uint8_t request, JsonDocument& filter) {
    constexpr size_t kMaxPaths = kMaxFields + 4;
    String paths[kMaxPaths];
    size_t path_count = 0;
    auto collect = [&paths, &path_count](const String& path) {
        if (path_count < kMaxPaths) {
            paths[path_count++] = path;
        }
    };
    for (uint8_t index = 0; index < app.field_count; ++index) {
        if (app.fields[index].request == request) {
            collect(app.fields[index].path);
        }
    }
    if (app.has_status && app.status_request == request) {
        collect(app.status_path);
    }
    if (app.has_list && app.list_request == request) {
        // Each list element is selected with the "0" wildcard segment.
        const String element =
            app.list_items_path.isEmpty() ? String("0") : app.list_items_path + ".0";
        if (app.list_name_path.isEmpty() || app.list_detail_path.isEmpty()) {
            collect(app.list_items_path);
        } else {
            collect(element + "." + app.list_name_path);
            collect(element + "." + app.list_detail_path);
            if (!app.list_state_path.isEmpty()) {
                collect(element + "." + app.list_state_path);
            }
        }
    }

    JsonVariant root = filter.to<JsonVariant>();
    for (size_t index = 0; index < path_count; ++index) {
        bool narrowed = false;
        for (size_t other = 0; other < path_count && !narrowed; ++other) {
            narrowed = is_parent_path(paths[index], paths[other]);
        }
        if (!narrowed) {
            add_filter_path(root, paths[index]);
        }
    }
}

bool fetch(const App& app, uint8_t request, JsonDocument& document, String& error) {
    const String url = substitute(app, app.base_url + app.requests[request].path);
    const bool secure = url.startsWith("https://");
    WiFiClient plain_client;
    WiFiClientSecure tls_client;
    if (secure) {
        // Local services commonly use self-signed certificates.
        tls_client.setInsecure();
    }
    HTTPClient http;
    http.setTimeout(kHttpTimeoutMs);
    http.setConnectTimeout(kHttpTimeoutMs);
    http.useHTTP10(true);
    WiFiClient& client = secure ? static_cast<WiFiClient&>(tls_client) : plain_client;
    if (!http.begin(client, url)) {
        error = "Invalid URL";
        return false;
    }
    for (uint8_t index = 0; index < app.header_count; ++index) {
        http.addHeader(app.headers[index].name, substitute(app, app.headers[index].value));
    }
    if (app.basic_auth) {
        const String username = substitute(app, app.basic_username);
        const String password = substitute(app, app.basic_password);
        http.setAuthorization(username.c_str(), password.c_str());
    }
    const int code = http.GET();
    if (code < 200 || code >= 300) {
        error = code < 0 ? HTTPClient::errorToString(code) : "HTTP " + String(code);
        http.end();
        return false;
    }
    JsonDocument filter;
    build_filter(app, request, filter);
    const DeserializationError parse_error = deserializeJson(
        document, http.getStream(), DeserializationOption::Filter(filter));
    http.end();
    if (parse_error) {
        error = String("Invalid JSON: ") + parse_error.c_str();
        return false;
    }
    return true;
}

void extract_list(App& app, JsonVariantConst root) {
    app.item_count = 0;
    JsonVariantConst items = resolve(root, app.list_items_path);
    auto add_item = [&app](const String& key, JsonVariantConst element) {
        if (app.item_count >= kMaxListItems) {
            return;
        }
        ListItem& item = app.items[app.item_count++];
        item.name = app.list_name_path.isEmpty() ? key
                                                 : scalar_text(resolve(element, app.list_name_path));
        item.detail = app.list_detail_path.isEmpty()
            ? (element.is<JsonObjectConst>() ? String() : scalar_text(element))
            : scalar_text(resolve(element, app.list_detail_path));
        item.state = app.list_state_path.isEmpty()
            ? String()
            : scalar_text(resolve(element, app.list_state_path));
    };
    if (items.is<JsonArrayConst>()) {
        size_t position = 0;
        for (JsonVariantConst element : items.as<JsonArrayConst>()) {
            add_item(String(++position), element);
        }
    } else if (items.is<JsonObjectConst>()) {
        for (JsonPairConst pair : items.as<JsonObjectConst>()) {
            add_item(pair.key().c_str(), pair.value());
        }
    }
}

void refresh_data(App& app) {
    app.checked = true;
    app.error = "";
    app.any_present = false;
    bool status_online = !app.has_status;
    bool all_ok = true;
    if (WiFi.status() != WL_CONNECTED) {
        app.online = false;
        app.error = "Wi-Fi disconnected";
        return;
    }
    for (uint8_t request = 0; request < app.request_count; ++request) {
        JsonDocument document;
        String error;
        const bool ok = fetch(app, request, document, error);
        if (!ok) {
            all_ok = false;
            if (app.error.isEmpty()) {
                app.error = app.requests[request].name + ": " + error;
            }
        }
        JsonVariantConst root = document.as<JsonVariantConst>();
        for (uint8_t index = 0; index < app.field_count; ++index) {
            Field& field = app.fields[index];
            if (field.request == request) {
                extract(field, ok ? resolve(root, field.path) : JsonVariantConst());
                app.any_present = app.any_present || field.present;
            }
        }
        if (app.has_status && app.status_request == request && ok) {
            String value = scalar_text(resolve(root, app.status_path));
            value.toLowerCase();
            for (uint8_t index = 0; index < app.online_value_count; ++index) {
                status_online = status_online || value == app.online_values[index];
            }
        }
        if (app.has_list && app.list_request == request) {
            if (ok) {
                extract_list(app, root);
            } else {
                app.item_count = 0;
            }
            app.any_present = app.any_present || app.item_count > 0;
        }
    }
    app.online = all_ok && status_online;
    if (all_ok && !status_online) {
        app.error = "Status check reported offline";
    }
    if (app.selected_item >= app.item_count) {
        app.selected_item = app.item_count == 0 ? 0 : app.item_count - 1;
    }
}

void reload(App& app) {
    ui::loading(app.name.c_str(), app.accent, "Loading " + app.name + "...");
    refresh_data(app);
}

// ---------------------------------------------------------------- drawing

double row_fraction(const App& app, const Row& row) {
    const Field& value = app.fields[row.first];
    const double maximum = row.max_field >= 0 ? app.fields[row.max_field].number : row.max_value;
    if (isnan(value.number) || isnan(maximum) || maximum <= 0.0) {
        return 0.0;
    }
    return constrain(value.number / maximum, 0.0, 1.0);
}

uint16_t row_color(const App& app, const Row& row) {
    return row.color != 0 ? row.color : ui::level_color(static_cast<float>(row_fraction(app, row)));
}

void draw_value(const Field& field, int x, int y, const ui::Font* font, uint16_t color) {
    const String text = format_value(field);
    if (field.format == Format::Temperature && field.present && !isnan(field.number)) {
        ui::temperature(text, x, y, font, color, ui::Datum::middle_right);
    } else {
        ui::text(text, x, y, font, color, ui::Datum::middle_right);
    }
}

int row_height(RowType type) {
    switch (type) {
        case RowType::Pair:
            return 17;
        case RowType::Metric:
            return 14;
        case RowType::Tiles:
            return 41;
        case RowType::Text:
            return 13;
    }
    return 15;
}

void draw_row(const App& app, const Row& row, int x, int right, int y) {
    const Field& field = app.fields[row.first];
    const int cy = y + 7;
    switch (row.type) {
        case RowType::Pair:
            ui::text(ui::fit(field.label, (right - x) / 2, ui::font_small()), x, cy,
                     ui::font_small(), kMuted);
            draw_value(field, right, cy, ui::font_body(), kText);
            break;
        case RowType::Metric: {
            String value = format_value(field);
            if (row.max_field >= 0) {
                value += " / " + format_value(app.fields[row.max_field]);
            }
            const int value_width = ui::gfx().textWidth(value, ui::font_small());
            const int bar_x = x + 34;
            const int bar_width = max(24, right - value_width - 8 - bar_x);
            ui::text(ui::fit(field.label, 30, ui::font_small()), x, cy, ui::font_small(), kMuted);
            ui::bar(bar_x, cy - 3, bar_width, 6, static_cast<float>(row_fraction(app, row)),
                    row_color(app, row));
            ui::text(value, right, cy, ui::font_small(), kText, ui::Datum::middle_right);
            break;
        }
        case RowType::Tiles: {
            const int gap = 4;
            const int width = (right - x - gap * (row.count - 1)) / row.count;
            for (uint8_t index = 0; index < row.count; ++index) {
                const Field& tile = app.fields[row.first + index];
                String value = format_value(tile);
                if (tile.format == Format::Temperature && tile.present) {
                    value += "C";
                }
                ui::tile(x + index * (width + gap), y, width, 37, tile.label.c_str(), value,
                         row.color != 0 ? row.color : app.accent);
            }
            break;
        }
        case RowType::Text: {
            const String text = field.label.isEmpty() ? format_value(field)
                                                      : field.label + "  " + format_value(field);
            ui::text(ui::fit(text, right - x, ui::font_small()), x, cy, ui::font_small(), kMuted);
            break;
        }
    }
}

void draw_gauge(const App& app) {
    const Row& row = app.gauge;
    const Field& field = app.fields[row.first];
    const float fraction = static_cast<float>(row_fraction(app, row));
    ui::ring(kGaugeX, kGaugeY, 34, 8, fraction, row_color(app, row));
    if (field.format == Format::Temperature && field.present) {
        ui::temperature(format_value(field), kGaugeX, kGaugeY - 4, ui::font_body(), kText,
                        ui::Datum::middle_center);
    } else {
        const String center = field.format == Format::Percent || row.max_field >= 0 ||
                                      row.max_value != 100.0
            ? ui::percent(fraction)
            : format_value(field);
        ui::text(center, kGaugeX, kGaugeY - 4, ui::font_body(), kText, ui::Datum::middle_center);
    }
    ui::text(ui::fit(field.label, 60, ui::font_small()), kGaugeX, kGaugeY + 10,
             ui::font_small(), kMuted, ui::Datum::middle_center);
}

void draw_status_pill(const App& app) {
    if (!app.checked) {
        ui::header_pill("NOT CHECKED", ui::color::kWarn);
    } else if (app.online) {
        ui::header_pill("ONLINE", ui::color::kGood);
    } else {
        ui::header_pill("ERROR", kBad);
    }
}

void draw_overview(const App& app) {
    ui::header(ui::fit(app.name, 150, ui::font_title()).c_str(), app.accent);
    draw_status_pill(app);
    if (!app.any_present && !app.error.isEmpty()) {
        ui::message("Request failed", app.error, kBad);
        static const ui::Hint hints[] = {{"R", "Retry"}, {"ESC", "Home"}};
        ui::footer(hints);
        return;
    }
    int x = ui::kMargin;
    int y = ui::kContentTop + 2;
    if (app.has_gauge) {
        draw_gauge(app);
        x = kColumnX;
    }
    const int right = ui::kWidth - ui::kMargin;
    for (uint8_t index = 0; index < app.row_count; ++index) {
        const Row& row = app.rows[index];
        const int height = row_height(row.type);
        if (y + height > ui::kContentBottom + 2) {
            break;
        }
        draw_row(app, row, x, right, y);
        y += height;
    }
    if (app.has_list) {
        static const ui::Hint hints[] = {
            {ui::kKeyEnter, "List"}, {"R", "Refresh"}, {"ESC", "Home"}};
        ui::footer(hints);
    } else {
        static const ui::Hint hints[] = {{"R", "Refresh"}, {"ESC", "Home"}};
        ui::footer(hints);
    }
}

void draw_list(const App& app) {
    ui::header(ui::fit(app.list_title, 150, ui::font_title()).c_str(), app.accent);
    if (app.item_count == 0) {
        ui::message("No items", app.error.isEmpty() ? String("The list is empty.") : app.error,
                    app.error.isEmpty() ? ui::color::kWarn : kBad);
    } else {
        ui::header_counter(app.selected_item, app.item_count);
        const size_t first = ui::window_start(app.selected_item, kVisibleListRows, app.item_count);
        const size_t last = min(static_cast<size_t>(app.item_count), first + kVisibleListRows);
        for (size_t index = first; index < last; ++index) {
            const ListItem& item = app.items[index];
            const int y = ui::kContentTop + static_cast<int>(index - first) * kListRowHeight;
            const int cy = y + kListRowHeight / 2;
            if (index == app.selected_item) {
                ui::row_highlight(y, kListRowHeight, app.accent);
            }
            ui::gfx().fillCircle(15, cy, 3,
                                 item.state.isEmpty() ? app.accent : ui::state_color(item.state));
            ui::text(ui::fit(item.name, 120, ui::font_body()), 24, cy, ui::font_body(), kText);
            ui::text(ui::fit(item.detail, 84, ui::font_small()), 228, cy, ui::font_small(),
                     kMuted, ui::Datum::middle_right);
        }
        ui::scrollbar(ui::kContentTop, kListRowHeight * kVisibleListRows, first,
                      kVisibleListRows, app.item_count);
    }
    static const ui::Hint hints[] = {
        {ui::kKeyUpDown, "Scroll"}, {"R", "Refresh"}, {ui::kKeyBack, "Back"}};
    ui::footer(hints);
}

void draw_invalid(const App& app) {
    ui::header(ui::fit(app.name, 150, ui::font_title()).c_str(), app.accent);
    ui::header_pill("INVALID", kBad);
    ui::message("Invalid app file", app.invalid, kBad);
    ui::text(ui::fit(app.source, ui::kWidth - ui::kMargin * 2, ui::font_small()),
             ui::kMargin, 116, ui::font_small(), ui::color::kDim);
    static const ui::Hint hints[] = {{"ESC", "Home"}};
    ui::footer(hints);
}

void draw_icon(lgfx::LovyanGFX& gfx, int32_t x, int32_t y, const App& app) {
    const uint16_t accent = app.accent;
    const uint16_t ink = ui::color::kSurface;
    const String& icon = app.icon;
    if (icon == "server") {
        for (int unit = 0; unit < 3; ++unit) {
            const int top = y + 5 + unit * 19;
            gfx.fillRoundRect(x + 4, top, 56, 16, 4, accent);
            gfx.fillRect(x + 12, top + 6, 24, 4, ink);
            gfx.fillCircle(x + 46, top + 8, 2, ink);
            gfx.fillCircle(x + 53, top + 8, 2, ink);
        }
    } else if (icon == "shield") {
        gfx.fillRoundRect(x + 10, y + 4, 44, 32, 8, accent);
        gfx.fillTriangle(x + 10, y + 28, x + 54, y + 28, x + 32, y + 62, accent);
        gfx.drawWideLine(x + 22, y + 32, x + 30, y + 40, 3.0f, ink);
        gfx.drawWideLine(x + 30, y + 40, x + 44, y + 22, 3.0f, ink);
    } else if (icon == "media") {
        gfx.fillRoundRect(x + 4, y + 10, 56, 44, 10, accent);
        gfx.fillTriangle(x + 26, y + 20, x + 26, y + 44, x + 46, y + 32, ink);
    } else if (icon == "home") {
        gfx.fillTriangle(x + 32, y + 4, x + 2, y + 32, x + 62, y + 32, accent);
        gfx.fillRect(x + 12, y + 30, 40, 30, accent);
        gfx.fillRect(x + 27, y + 42, 10, 18, ink);
    } else if (icon == "database") {
        gfx.fillRect(x + 10, y + 12, 44, 40, accent);
        gfx.fillEllipse(x + 32, y + 52, 22, 8, accent);
        gfx.fillEllipse(x + 32, y + 12, 22, 8, ui::mix(accent, ui::color::kText, 170));
        gfx.drawFastHLine(x + 10, y + 26, 44, ink);
        gfx.drawFastHLine(x + 10, y + 39, 44, ink);
    } else if (icon == "chart") {
        gfx.fillRoundRect(x + 6, y + 36, 14, 24, 3, accent);
        gfx.fillRoundRect(x + 25, y + 20, 14, 40, 3, accent);
        gfx.fillRoundRect(x + 44, y + 4, 14, 56, 3, accent);
    } else if (icon == "globe") {
        gfx.fillCircle(x + 32, y + 32, 28, accent);
        gfx.drawEllipse(x + 32, y + 32, 12, 28, ink);
        gfx.drawFastHLine(x + 4, y + 32, 56, ink);
        gfx.drawFastHLine(x + 9, y + 18, 46, ink);
        gfx.drawFastHLine(x + 9, y + 46, 46, ink);
    } else {
        gfx.fillRoundRect(x + 4, y + 4, 56, 56, 12, accent);
        gfx.setFont(&lgfx::fonts::FreeSansBold24pt7b);
        gfx.setTextColor(ink);
        gfx.setTextDatum(lgfx::textdatum_t::middle_center);
        gfx.drawString(String(app.name[0]), x + 32, y + 33);
    }
}

// ---------------------------------------------------------------- callbacks

ServiceStatus app_status(const App& app) {
    if (!app.invalid.isEmpty()) {
        return ServiceStatus::Error;
    }
    return network_service_status(app.checked, app.online);
}

void app_logo(App& app, lgfx::LovyanGFX& gfx, int32_t x, int32_t y) {
    if (app.logo != nullptr && gfx.drawPng(app.logo, app.logo_size, x, y, 64, 64)) {
        return;
    }
    draw_icon(gfx, x, y, app);
}

void app_initialize(App& app) {
    if (app.invalid.isEmpty()) {
        refresh_data(app);
    }
}

void app_open(App& app) {
    app.view = View::Overview;
    app.selected_item = 0;
    if (app.invalid.isEmpty() && !app.online) {
        reload(app);
    }
}

void app_draw(const App& app) {
    ui::clear();
    if (!app.invalid.isEmpty()) {
        draw_invalid(app);
    } else if (app.view == View::List) {
        draw_list(app);
    } else {
        draw_overview(app);
    }
    ui::present();
}

bool app_key(App& app, char key) {
    if (!app.invalid.isEmpty()) {
        return false;
    }
    if (key == 'r') {
        reload(app);
        return true;
    }
    if (app.view == View::Overview) {
        if (app.has_list && (key == ext_key::kEnter || key == ext_key::kRight)) {
            app.view = View::List;
            return true;
        }
        return false;
    }
    switch (key) {
        case ext_key::kUp:
            app.selected_item = app.selected_item > 0 ? app.selected_item - 1 : 0;
            return true;
        case ext_key::kDown:
            if (app.selected_item + 1 < app.item_count) {
                ++app.selected_item;
            }
            return true;
        case ext_key::kLeft:
            app.view = View::Overview;
            return true;
    }
    return false;
}

void write_setting(App& app, size_t index, const String& value) {
    Setting& setting = app.settings[index];
    setting.value = value;
    Preferences preferences;
    if (preferences.begin(preferences_namespace(app).c_str(), false)) {
        preferences.putString(setting.key.c_str(), value);
        preferences.end();
    }
}

using SettingReader = void (*)(String&);
using SettingWriter = void (*)(const String&);

size_t provide_settings(
    const App& app,
    ExtensionSettingField* fields,
    size_t capacity,
    const SettingReader* readers,
    const SettingWriter* writers
) {
    if (capacity < app.setting_count) {
        return 0;
    }
    for (uint8_t index = 0; index < app.setting_count; ++index) {
        fields[index] = {
            app.name.c_str(), app.settings[index].label.c_str(), app.settings[index].secret,
            false, readers[index], writers[index]};
    }
    return app.setting_count;
}

// Extension callbacks are plain function pointers, so each slot gets its own
// instantiation that forwards to the App stored at that slot.
template <size_t Slot>
ServiceStatus slot_status() {
    return app_status(*apps[Slot]);
}

template <size_t Slot>
void slot_logo(lgfx::LovyanGFX& gfx, int32_t x, int32_t y) {
    app_logo(*apps[Slot], gfx, x, y);
}

template <size_t Slot>
void slot_initialize() {
    app_initialize(*apps[Slot]);
}

template <size_t Slot>
void slot_open() {
    app_open(*apps[Slot]);
}

template <size_t Slot>
void slot_draw() {
    app_draw(*apps[Slot]);
}

template <size_t Slot>
bool slot_key(char key) {
    return app_key(*apps[Slot], key);
}

template <size_t Slot, size_t Index>
void slot_read_setting(String& value) {
    value = apps[Slot]->settings[Index].value;
}

template <size_t Slot, size_t Index>
void slot_write_setting(const String& value) {
    write_setting(*apps[Slot], Index, value);
}

template <size_t Slot>
size_t slot_settings(ExtensionSettingField* fields, size_t capacity) {
    static const SettingReader readers[kMaxSettings] = {
        slot_read_setting<Slot, 0>, slot_read_setting<Slot, 1>,
        slot_read_setting<Slot, 2>, slot_read_setting<Slot, 3>};
    static const SettingWriter writers[kMaxSettings] = {
        slot_write_setting<Slot, 0>, slot_write_setting<Slot, 1>,
        slot_write_setting<Slot, 2>, slot_write_setting<Slot, 3>};
    return provide_settings(*apps[Slot], fields, capacity, readers, writers);
}

template <size_t Slot>
void bind(App& app) {
    app.descriptor = {
        app.name.c_str(),
        app.shortcut,
        app.accent,
        slot_status<Slot>,
        slot_logo<Slot>,
        slot_initialize<Slot>,
        slot_open<Slot>,
        slot_draw<Slot>,
        slot_key<Slot>,
        app.setting_count > 0 ? slot_settings<Slot> : nullptr,
    };
}

using Binder = void (*)(App&);
const Binder binders[kMaxApps] = {
    bind<0>, bind<1>, bind<2>, bind<3>, bind<4>, bind<5>, bind<6>, bind<7>,
};

// ---------------------------------------------------------------- loading

bool has_app(const String& id) {
    for (size_t index = 0; index < app_count; ++index) {
        if (apps[index]->id == id) {
            return true;
        }
    }
    return false;
}

void load_logo(App& app, fs::FS& fs, const String& path) {
    File file = fs.open(path, "r");
    if (!file || file.isDirectory() || file.size() == 0 || file.size() > kMaxLogoBytes) {
        return;
    }
    const size_t size = file.size();
    uint8_t* buffer = static_cast<uint8_t*>(malloc(size));
    if (buffer != nullptr && file.read(buffer, size) == size) {
        app.logo = buffer;
        app.logo_size = size;
    } else {
        free(buffer);
    }
    file.close();
}

void load_app(fs::FS& fs, const char* source, const String& path, const String& id) {
    App* app = new App();
    app->id = id;
    app->source = String(source) + ":" + path;

    String error;
    File file = fs.open(path, "r");
    if (!file || file.size() > kMaxAppFileBytes) {
        error = "File missing or larger than 8 KB";
    } else {
        JsonDocument document;
        const DeserializationError parse_error = deserializeJson(document, file);
        if (parse_error) {
            error = String("JSON syntax: ") + parse_error.c_str();
        } else if (!parse_app(*app, document.as<JsonObjectConst>(), error)) {
            // error already set
        } else if (document["logo"].is<const char*>()) {
            load_logo(*app, fs, "/apps/" + document["logo"].as<String>());
        }
    }
    if (file) {
        file.close();
    }
    if (!error.isEmpty()) {
        app->invalid = error;
        app->name = id;
        app->name.toUpperCase();
        app->accent = kBad;
        app->shortcut = 0;
    }

    const size_t slot = app_count++;
    apps[slot] = app;
    binders[slot](*app);
    extension_registry::add(app->descriptor, app->order);
}

void scan(fs::FS& fs, const char* source) {
    File directory = fs.open("/apps");
    if (!directory || !directory.isDirectory()) {
        return;
    }
    for (File entry = directory.openNextFile(); entry; entry = directory.openNextFile()) {
        if (app_count >= kMaxApps) {
            break;
        }
        String name = entry.name();
        const String path = entry.path();
        const bool is_app = !entry.isDirectory() && name.endsWith(".json");
        entry.close();
        if (!is_app) {
            continue;
        }
        String id = name.substring(0, name.length() - 5);
        id.toLowerCase();
        if (!has_app(id)) {
            load_app(fs, source, path, id);
        }
    }
    directory.close();
}

}  // namespace

void load() {
    // The SD card is optional; apps on it take precedence over internal ones.
    SPI.begin(kSdSckPin, kSdMisoPin, kSdMosiPin, kSdCsPin);
    if (SD.begin(kSdCsPin, SPI, 25000000)) {
        scan(SD, "sd");
    }
    if (LittleFS.begin(false)) {
        scan(LittleFS, "flash");
    }
}

}  // namespace file_apps
