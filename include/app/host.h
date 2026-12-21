#pragma once

#include <Arduino.h>

#include "extensions/framework/service_extension.h"
#include "settings.h"

// Services provided by the firmware shell to extensions.
namespace host {

struct ConfirmRequest {
    const char* title;
    String subject;
    String detail;
    const char* action_label;
    // Runs after the user presses Y; the host redraws the extension afterwards.
    void (*on_confirm)();
};

settings_store::Settings& settings();

// Shows the shared confirmation dialog. N or Left returns to the extension.
void confirm(const ConfirmRequest& request);

// When enabled, the active extension receives raw typed characters instead of
// navigation shortcuts (, ; . / b). Arrow keys and Enter still arrive as ext_key codes.
void set_text_input(bool enabled);

void go_home();

// Reconnects Wi-Fi and re-initializes every extension.
void reconnect();

// The integrated Settings screen, registered like any other extension.
extern const ServiceExtension settings_extension;

}  // namespace host
