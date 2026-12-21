#pragma once

#include <Arduino.h>

// Wi-Fi setup flow shared by the first-boot wizard and Settings.
//
// Guided: scan, pick a network from the list, type the password.
// Manual: type the network name and the password.
// Either way the board test-connects before the credentials are accepted, and says why a
// connection failed. A failed test can still be saved (hidden or out-of-range networks).
//
// The flow draws full screens and consumes the same normalized keys as an extension
// (ext_key codes; raw typed characters while a text field is open, which the flow asks the
// shell for through host::set_text_input).
namespace wifi_setup {

enum class Outcome : uint8_t {
    Active,     // still running
    Saved,      // the user accepted: read ssid() and password()
    Cancelled,  // the user backed out of the first screen
};

// back_label names what Esc does on the first screen ("Cancel", "Skip").
void start(const String& current_ssid, const String& current_password, const char* back_label);
bool active();
// Abandons a running flow without an outcome (Settings was reopened).
void stop();

Outcome handle_key(char key);
// Draws and presents the current screen.
void draw();

const String& ssid();
const String& password();

}  // namespace wifi_setup
