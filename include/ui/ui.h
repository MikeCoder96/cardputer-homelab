#pragma once

#include <Arduino.h>
#include <M5GFX.h>
#include <stddef.h>
#include <stdint.h>

// Shared rendering toolkit. Every screen draws into one off-screen canvas
// and calls present(), so frames never flicker and all screens share one
// layout grid, palette, and widget set.
namespace ui {

using Datum = lgfx::textdatum_t;
using Font = lgfx::IFont;

constexpr uint16_t rgb(uint8_t r, uint8_t g, uint8_t b) {
    return static_cast<uint16_t>(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
}

namespace color {
constexpr uint16_t kBackground = rgb(8, 11, 18);
constexpr uint16_t kSurface = rgb(22, 27, 38);
constexpr uint16_t kSurfaceHigh = rgb(38, 46, 62);
constexpr uint16_t kBorder = rgb(56, 66, 86);
constexpr uint16_t kText = rgb(234, 238, 246);
constexpr uint16_t kMuted = rgb(134, 146, 166);
constexpr uint16_t kDim = rgb(84, 94, 114);
constexpr uint16_t kGood = rgb(52, 199, 89);
constexpr uint16_t kWarn = rgb(255, 184, 0);
constexpr uint16_t kBad = rgb(255, 69, 58);
constexpr uint16_t kInfo = rgb(64, 156, 255);
}  // namespace color

// Screen grid (landscape 240x135).
constexpr int kWidth = 240;
constexpr int kHeight = 135;
constexpr int kMargin = 8;
constexpr int kHeaderHeight = 22;
constexpr int kContentTop = 27;
constexpr int kFooterTop = 122;
constexpr int kContentBottom = kFooterTop - 4;

const Font* font_small();
const Font* font_body();
const Font* font_title();

// Icon tokens accepted wherever a key label is drawn.
constexpr const char* kKeyUpDown = "\x01";
constexpr const char* kKeyLeftRight = "\x02";
constexpr const char* kKeyBack = "\x03";
constexpr const char* kKeyEnter = "\x04";

struct Hint {
    const char* key;
    const char* label;
};

void begin();
lgfx::LovyanGFX& gfx();
void clear();
void present();

uint16_t mix(uint16_t foreground, uint16_t background, uint8_t alpha);
uint16_t level_color(float fraction);
uint16_t temperature_color(float celsius, float warn, float critical);
uint16_t state_color(const String& state);

String fit(const String& value, int max_width, const Font* font);
String bytes(uint64_t value);
String percent(float fraction);
String duration(uint64_t seconds);
float ratio(uint64_t part, uint64_t total);
String count(uint64_t value);

// Text helpers use the vertical part of the datum as given; return width.
int text(
    const String& value,
    int x,
    int y,
    const Font* font,
    uint16_t color,
    Datum datum = Datum::middle_left
);
// Draws "<value>°C" vertically centred on y; returns the drawn width.
int temperature(
    const String& value,
    int x,
    int y,
    const Font* font,
    uint16_t color,
    Datum datum = Datum::middle_left
);

// Returns the drawn title width.
int header(const char* title, uint16_t accent);
void header_pill(const char* label, uint16_t color);
void header_counter(size_t index, size_t count);
void footer(const Hint* hints, size_t count);
template <size_t N>
void footer(const Hint (&hints)[N]) {
    footer(hints, N);
}

void card(int x, int y, int w, int h, uint16_t fill = color::kSurface);
void pill(int x, int y, const char* label, uint16_t color, Datum datum);
// Horizontal slider with a knob, vertically centred on y.
void slider(int x, int y, int w, float fraction, uint16_t accent);
void bar(int x, int y, int w, int h, float fraction, uint16_t color);
void ring(int cx, int cy, int radius, int thickness, float fraction, uint16_t color);
void metric(int y, const char* label, float fraction, const String& value, uint16_t color);
void tile(int x, int y, int w, int h, const char* label, const String& value, uint16_t accent);
void button(int x, int y, int w, int h, const char* key, const char* label, uint16_t color);
void row_highlight(int y, int h, uint16_t accent);
void scrollbar(int y, int h, size_t first, size_t visible, size_t total);
size_t window_start(size_t selected, size_t visible, size_t total);
void banner(int y, const String& message, uint16_t color);

// Draws an RGB565 bitmap; pixels equal to 0x0000 are transparent.
void bitmap(lgfx::LovyanGFX& gfx, int x, int y, int w, int h, const uint16_t* pixels);

// Text entry box; secret values are masked. Shows the tail when too long.
void input_box(int y, const String& value, bool secret, uint16_t accent);

// Splits value into two small-font lines that each fit max_width.
void wrap(const String& value, int max_width, String& first, String& second);

// Content-area panel for errors and empty states.
void message(const char* title, const String& detail, uint16_t color);

// Draws and presents a complete "working" frame before a blocking call.
void loading(const char* title, uint16_t accent, const String& detail);

}  // namespace ui
