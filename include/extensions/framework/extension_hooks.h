#pragma once

#include <stdint.h>

#include "settings_extension.h"

namespace extension_hooks {

const char* proxmox_status();
uint16_t proxmox_status_color();
void proxmox_logo();
void proxmox_initialize();
void proxmox_open();
size_t proxmox_settings(ExtensionSettingField*, size_t);

const char* opnsense_status();
uint16_t opnsense_status_color();
void opnsense_logo();
void opnsense_initialize();
void opnsense_open();
size_t opnsense_settings(ExtensionSettingField*, size_t);

const char* omv_status();
uint16_t omv_status_color();
void omv_logo();
void omv_initialize();
void omv_open();
size_t omv_settings(ExtensionSettingField*, size_t);

const char* settings_status();
uint16_t settings_status_color();
void settings_logo();
void settings_open();

}  // namespace extension_hooks
