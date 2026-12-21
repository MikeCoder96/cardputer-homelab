#include "ui/ui.h"

#include <M5Cardputer.h>
#include <math.h>

namespace ui {
namespace {

// No parent here: M5Cardputer is constructed by its own library, and a project global runs before it
// under ESP-IDF 5 (static initializers run in link order), so `&M5Cardputer.Display` would be null.
// present() names the display at run time instead.
M5Canvas canvas;

constexpr int kChipHeight = 11;
constexpr int kIconChipWidth = 13;
constexpr int kFooterCenterY = kFooterTop + 6;

bool is_icon(const char* key) {
    return key != nullptr && key[0] >= 0x01 && key[0] <= 0x04 && key[1] == '\0';
}

int horizontal_offset(Datum datum, int width) {
    switch (static_cast<int>(datum) & 3) {
        case 1:
            return -width / 2;
        case 2:
            return -width;
        default:
            return 0;
    }
}

Datum left_aligned(Datum datum) {
    return static_cast<Datum>(static_cast<int>(datum) & ~3);
}

void draw_icon(const char* key, int cx, int cy, uint16_t color) {
    switch (key[0]) {
        case 0x01:
            canvas.fillTriangle(cx - 3, cy - 1, cx + 3, cy - 1, cx, cy - 4, color);
            canvas.fillTriangle(cx - 3, cy + 1, cx + 3, cy + 1, cx, cy + 4, color);
            break;
        case 0x02:
            canvas.fillTriangle(cx - 1, cy - 3, cx - 1, cy + 3, cx - 4, cy, color);
            canvas.fillTriangle(cx + 1, cy - 3, cx + 1, cy + 3, cx + 4, cy, color);
            break;
        case 0x03:
            canvas.fillTriangle(cx + 2, cy - 3, cx + 2, cy + 3, cx - 2, cy, color);
            break;
        case 0x04:
            canvas.drawFastVLine(cx + 3, cy - 3, 4, color);
            canvas.drawFastHLine(cx - 1, cy + 1, 4, color);
            canvas.fillTriangle(cx - 4, cy + 1, cx - 1, cy - 2, cx - 1, cy + 4, color);
            break;
    }
}

int key_width(const char* key) {
    if (is_icon(key)) {
        return kIconChipWidth;
    }
    return canvas.textWidth(key, font_small()) + 6;
}

// Draws a key chip whose left edge is x and vertical centre is cy.
int key_chip(const char* key, int x, int cy, uint16_t fill, uint16_t ink) {
    const int width = key_width(key);
    canvas.fillRoundRect(x, cy - kChipHeight / 2, width, kChipHeight, 3, fill);
    if (is_icon(key)) {
        draw_icon(key, x + width / 2, cy, ink);
    } else {
        text(key, x + width / 2, cy, font_small(), ink, Datum::middle_center);
    }
    return width;
}

void arc(int cx, int cy, int r0, int r1, float from, float to, uint16_t color) {
    if (to <= from) {
        return;
    }
    if (to > 360.0f) {
        canvas.fillArc(cx, cy, r0, r1, from, 360.0f, color);
        canvas.fillArc(cx, cy, r0, r1, 0.0f, to - 360.0f, color);
        return;
    }
    canvas.fillArc(cx, cy, r0, r1, from, to, color);
}

}  // namespace

// Splits value into two lines that each fit max_width.
void wrap(const String& value, int max_width, String& first, String& second) {
    first = value;
    second = "";
    if (canvas.textWidth(value, font_small()) <= max_width) {
        return;
    }
    int split = -1;
    for (int index = 0; index < static_cast<int>(value.length()); ++index) {
        if (value[index] != ' ') {
            continue;
        }
        if (canvas.textWidth(value.substring(0, index), font_small()) > max_width) {
            break;
        }
        split = index;
    }
    if (split < 0) {
        first = fit(value, max_width, font_small());
        return;
    }
    first = value.substring(0, split);
    second = fit(value.substring(split + 1), max_width, font_small());
}

const Font* font_small() {
    return &lgfx::fonts::Font0;
}

const Font* font_body() {
    return &lgfx::fonts::Font2;
}

const Font* font_title() {
    return &lgfx::fonts::FreeSansBold9pt7b;
}

void begin() {
    canvas.setPsram(true);  // what M5Canvas(parent) did; the Cardputer has none, so this falls back to RAM
    canvas.setColorDepth(16);
    if (canvas.createSprite(kWidth, kHeight) == nullptr) {
        canvas.setColorDepth(8);
        canvas.createSprite(kWidth, kHeight);
    }
    canvas.setTextWrap(false);
}

lgfx::LovyanGFX& gfx() {
    return canvas;
}

void clear() {
    canvas.fillScreen(color::kBackground);
}

void present() {
    canvas.pushSprite(&M5Cardputer.Display, 0, 0);
}

uint16_t mix(uint16_t foreground, uint16_t background, uint8_t alpha) {
    const uint32_t inverse = 255 - alpha;
    const uint32_t r = (((foreground >> 11) & 0x1F) * alpha +
                        ((background >> 11) & 0x1F) * inverse) / 255;
    const uint32_t g = (((foreground >> 5) & 0x3F) * alpha +
                        ((background >> 5) & 0x3F) * inverse) / 255;
    const uint32_t b = ((foreground & 0x1F) * alpha +
                        (background & 0x1F) * inverse) / 255;
    return static_cast<uint16_t>((r << 11) | (g << 5) | b);
}

uint16_t level_color(float fraction) {
    if (fraction >= 0.9f) {
        return color::kBad;
    }
    return fraction >= 0.75f ? color::kWarn : color::kGood;
}

uint16_t temperature_color(float celsius, float warn, float critical) {
    if (celsius >= critical) {
        return color::kBad;
    }
    return celsius >= warn ? color::kWarn : color::kGood;
}

uint16_t state_color(const String& state) {
    String normalized = state;
    normalized.toLowerCase();
    if (normalized == "online" || normalized == "running" ||
        normalized == "up" || normalized == "ready") {
        return color::kGood;
    }
    if (normalized == "stopped") {
        return color::kMuted;
    }
    if (normalized == "offline" || normalized == "down" ||
        normalized == "error" || normalized == "failed") {
        return color::kBad;
    }
    return color::kWarn;
}

String fit(const String& value, int max_width, const Font* font) {
    if (canvas.textWidth(value, font) <= max_width) {
        return value;
    }
    String result = value;
    while (result.length() > 0 &&
           canvas.textWidth(result + "..", font) > max_width) {
        result.remove(result.length() - 1);
    }
    result.trim();
    return result + "..";
}

String bytes(uint64_t value) {
    static const char units[] = {'B', 'K', 'M', 'G', 'T', 'P'};
    double scaled = static_cast<double>(value);
    size_t unit = 0;
    while (scaled >= 1024.0 && unit + 1 < sizeof(units)) {
        scaled /= 1024.0;
        ++unit;
    }
    const unsigned int decimals = unit == 0 || scaled >= 100.0 ? 0 : 1;
    return String(scaled, decimals) + units[unit];
}

String percent(float fraction) {
    const float value = constrain(fraction, 0.0f, 1.0f) * 100.0f;
    return String(value, value < 10.0f ? 1 : 0) + "%";
}

String count(uint64_t value) {
    if (value >= 1000000ULL) {
        return String(static_cast<double>(value) / 1000000.0, 1) + "M";
    }
    if (value >= 10000ULL) {
        return String(static_cast<double>(value) / 1000.0, 1) + "K";
    }
    return String(static_cast<uint32_t>(value));
}

String duration(uint64_t seconds) {
    const uint64_t minutes = seconds / 60;
    const uint64_t hours = minutes / 60;
    const uint64_t days = hours / 24;
    if (days > 0) {
        return String(static_cast<uint32_t>(days)) + "d " +
               String(static_cast<uint32_t>(hours % 24)) + "h";
    }
    if (hours > 0) {
        return String(static_cast<uint32_t>(hours)) + "h " +
               String(static_cast<uint32_t>(minutes % 60)) + "m";
    }
    return String(static_cast<uint32_t>(minutes)) + "m";
}

float ratio(uint64_t part, uint64_t total) {
    if (total == 0) {
        return 0.0f;
    }
    return constrain(
        static_cast<float>(static_cast<double>(part) / static_cast<double>(total)),
        0.0f, 1.0f);
}

int text(
    const String& value,
    int x,
    int y,
    const Font* font,
    uint16_t color,
    Datum datum
) {
    canvas.setFont(font);
    canvas.setTextSize(1);
    canvas.setTextColor(color);
    canvas.setTextDatum(datum);
    canvas.drawString(value, x, y);
    return canvas.textWidth(value);
}

int temperature(
    const String& value,
    int x,
    int y,
    const Font* font,
    uint16_t color,
    Datum datum
) {
    const bool small = font == font_small();
    const int radius = small ? 1 : 2;
    const int value_width = canvas.textWidth(value, font);
    const int unit_width = canvas.textWidth("C", font);
    const int width = value_width + 2 + radius * 2 + 2 + unit_width;
    const int left = x + horizontal_offset(datum, width);
    const Datum base = left_aligned(datum);
    text(value, left, y, font, color, base);
    const int top = y - canvas.fontHeight(font) / 2;
    canvas.drawCircle(
        left + value_width + 2 + radius, top + radius + 1, radius, color);
    text("C", left + value_width + 2 + radius * 2 + 2, y, font, color, base);
    return width;
}

int header(const char* title, uint16_t accent) {
    canvas.fillRect(0, 0, kWidth, kHeaderHeight, color::kSurface);
    canvas.drawFastHLine(0, kHeaderHeight - 1, kWidth, color::kBorder);
    canvas.fillRect(0, 0, 4, kHeaderHeight - 1, accent);
    return text(title, 12, kHeaderHeight / 2, font_title(), color::kText);
}

void header_pill(const char* label, uint16_t color) {
    pill(kWidth - kMargin, kHeaderHeight / 2, label, color, Datum::middle_right);
}

void header_counter(size_t index, size_t count) {
    if (count == 0) {
        return;
    }
    text(
        String(index + 1) + " / " + String(count),
        kWidth - kMargin, kHeaderHeight / 2, font_small(), color::kMuted,
        Datum::middle_right);
}

void footer(const Hint* hints, size_t count) {
    int widths[8] = {};
    int total = 0;
    count = min(count, sizeof(widths) / sizeof(widths[0]));
    for (size_t index = 0; index < count; ++index) {
        widths[index] = key_width(hints[index].key) + 3 +
                        canvas.textWidth(hints[index].label, font_small());
        total += widths[index];
    }
    const int available = kWidth - kMargin * 2;
    const int gap = count > 1
        ? constrain((available - total) / static_cast<int>(count - 1), 4, 10)
        : 0;
    canvas.drawFastHLine(0, kFooterTop - 2, kWidth, color::kSurface);
    int x = kMargin;
    for (size_t index = 0; index < count; ++index) {
        const int chip = key_chip(
            hints[index].key, x, kFooterCenterY, color::kSurfaceHigh, color::kText);
        text(hints[index].label, x + chip + 3, kFooterCenterY,
             font_small(), color::kMuted);
        x += widths[index] + gap;
    }
}

void card(int x, int y, int w, int h, uint16_t fill) {
    canvas.fillRoundRect(x, y, w, h, 5, fill);
}

void pill(int x, int y, const char* label, uint16_t color, Datum datum) {
    const int width = canvas.textWidth(label, font_small()) + 17;
    const int left = x + horizontal_offset(datum, width);
    canvas.fillRoundRect(left, y - 6, width, 13, 6, mix(color, color::kSurface, 56));
    canvas.fillCircle(left + 7, y, 2, color);
    text(label, left + 12, y, font_small(), color);
}

void bar(int x, int y, int w, int h, float fraction, uint16_t color) {
    const int radius = h / 2;
    canvas.fillRoundRect(x, y, w, h, radius, color::kSurfaceHigh);
    fraction = constrain(fraction, 0.0f, 1.0f);
    if (fraction <= 0.0f) {
        return;
    }
    const int filled = max(h, static_cast<int>(lroundf(w * fraction)));
    canvas.fillRoundRect(x, y, filled, h, radius, color);
}

void slider(int x, int y, int w, float fraction, uint16_t accent) {
    fraction = constrain(fraction, 0.0f, 1.0f);
    for (int tick = 0; tick <= 10; ++tick) {
        const int tick_x = x + (w * tick) / 10;
        canvas.drawFastVLine(tick_x, y + 9, tick % 5 == 0 ? 4 : 2, color::kDim);
    }
    bar(x, y - 3, w, 6, fraction, accent);
    const int knob_x = x + static_cast<int>(lroundf(w * fraction));
    canvas.fillCircle(knob_x, y, 8, mix(accent, color::kBackground, 90));
    canvas.fillCircle(knob_x, y, 6, color::kText);
    canvas.fillCircle(knob_x, y, 3, accent);
}

void ring(int cx, int cy, int radius, int thickness, float fraction, uint16_t color) {
    const int inner = radius - thickness + 1;
    canvas.fillArc(cx, cy, radius, inner, 0.0f, 360.0f, color::kSurfaceHigh);
    fraction = constrain(fraction, 0.0f, 1.0f);
    if (fraction <= 0.0f) {
        return;
    }
    const float start = 270.0f;
    const float end = start + 360.0f * fraction;
    arc(cx, cy, radius, inner, start, end, color);
    const float cap_radius = (thickness - 1) / 2.0f;
    const float middle = radius - cap_radius;
    const float end_radians = end * static_cast<float>(M_PI) / 180.0f;
    canvas.fillCircle(cx, cy - static_cast<int>(lroundf(middle)),
                      static_cast<int>(cap_radius), color);
    canvas.fillCircle(
        cx + static_cast<int>(lroundf(middle * cosf(end_radians))),
        cy + static_cast<int>(lroundf(middle * sinf(end_radians))),
        static_cast<int>(cap_radius), color);
}

void metric(int y, const char* label, float fraction, const String& value, uint16_t color) {
    text(label, kMargin, y, font_small(), color::kMuted);
    bar(40, y - 3, 108, 6, fraction, color);
    text(value, kWidth - kMargin, y, font_small(), color::kText, Datum::middle_right);
}

void tile(int x, int y, int w, int h, const char* label, const String& value, uint16_t accent) {
    card(x, y, w, h);
    canvas.fillRoundRect(x + 4, y + 6, 3, h - 12, 1, accent);
    text(fit(value, w - 18, font_body()), x + 12, y + h / 2 - 5,
         font_body(), color::kText);
    text(label, x + 12, y + h - 9, font_small(), color::kMuted);
}

void button(int x, int y, int w, int h, const char* key, const char* label, uint16_t color) {
    canvas.fillRoundRect(x, y, w, h, 5, mix(color, color::kBackground, 48));
    canvas.drawRoundRect(x, y, w, h, 5, color);
    const int content = key_width(key) + 4 + canvas.textWidth(label, font_small());
    const int left = x + (w - content) / 2;
    const int cy = y + h / 2;
    const int chip = key_chip(key, left, cy, color, color::kBackground);
    text(label, left + chip + 4, cy, font_small(), color::kText);
}

void row_highlight(int y, int h, uint16_t accent) {
    canvas.fillRoundRect(4, y, kWidth - 12, h, 4, color::kSurfaceHigh);
    canvas.fillRoundRect(4, y + 3, 3, h - 6, 1, accent);
}

void scrollbar(int y, int h, size_t first, size_t visible, size_t total) {
    if (total <= visible) {
        return;
    }
    const int x = kWidth - 4;
    canvas.fillRoundRect(x, y, 2, h, 1, color::kSurface);
    const int thumb = max(8, static_cast<int>(h * visible / total));
    const int offset =
        static_cast<int>((h - thumb) * first / (total - visible));
    canvas.fillRoundRect(x, y + offset, 2, thumb, 1, color::kMuted);
}

size_t window_start(size_t selected, size_t visible, size_t total) {
    if (total <= visible) {
        return 0;
    }
    const size_t half = visible / 2;
    const size_t start = selected > half ? selected - half : 0;
    return min(start, total - visible);
}

void banner(int y, const String& message, uint16_t color) {
    canvas.fillRoundRect(kMargin, y, kWidth - kMargin * 2, 14, 4,
                         mix(color, color::kBackground, 48));
    canvas.fillCircle(kMargin + 8, y + 7, 2, color);
    text(fit(message, kWidth - kMargin * 2 - 22, font_small()),
         kMargin + 15, y + 7, font_small(), color::kText);
}

void message(const char* title, const String& detail, uint16_t color) {
    card(kMargin, 34, kWidth - kMargin * 2, 76);
    canvas.fillCircle(34, 72, 14, mix(color, color::kSurface, 64));
    canvas.drawCircle(34, 72, 14, color);
    text("!", 34, 72, font_body(), color, Datum::middle_center);
    text(title, 58, 58, font_body(), color::kText);
    String first;
    String second;
    wrap(detail, kWidth - kMargin * 2 - 58, first, second);
    text(first, 58, 78, font_small(), color::kMuted);
    text(second, 58, 90, font_small(), color::kMuted);
}

void bitmap(lgfx::LovyanGFX& gfx, int x, int y, int w, int h, const uint16_t* pixels) {
    for (int row = 0; row < h; ++row) {
        for (int column = 0; column < w; ++column) {
            const uint16_t pixel = pgm_read_word(pixels + row * w + column);
            if (pixel != 0) {
                gfx.drawPixel(x + column, y + row, pixel);
            }
        }
    }
}

void input_box(int y, const String& value, bool secret, uint16_t accent) {
    constexpr int kInnerWidth = kWidth - kMargin * 2 - 20;
    card(kMargin, y, kWidth - kMargin * 2, 24);
    canvas.drawRoundRect(kMargin, y, kWidth - kMargin * 2, 24, 5, accent);
    String shown;
    if (secret) {
        shown.reserve(value.length());
        for (size_t index = 0; index < value.length(); ++index) {
            shown += '*';
        }
    } else {
        shown = value;
    }
    while (shown.length() > 0 && canvas.textWidth(shown, font_body()) > kInnerWidth) {
        shown.remove(0, 1);
    }
    const int width = text(shown, kMargin + 8, y + 12, font_body(), color::kText);
    canvas.fillRect(kMargin + 9 + width, y + 5, 2, 14, accent);
}

void loading(const char* title, uint16_t accent, const String& detail) {
    clear();
    header(title, accent);
    const int cy = 64;
    for (int index = 0; index < 3; ++index) {
        canvas.fillCircle(108 + index * 12, cy, 4,
                          mix(accent, color::kBackground, 255 - index * 70));
    }
    text(fit(detail, kWidth - kMargin * 2, font_small()), kWidth / 2, 88,
         font_small(), color::kMuted, Datum::middle_center);
    present();
}

}  // namespace ui
