#include "extensions/framework/extension_hooks.h"
#include "extensions/framework/extension_registry.h"
#include "extensions/nut/nut_extension.h"

extern const ServiceExtension service_extensions[] = {
    {
        "PROXMOX",
        'p',
        extension_hooks::proxmox_status,
        extension_hooks::proxmox_status_color,
        extension_hooks::proxmox_logo,
        extension_hooks::proxmox_initialize,
        extension_hooks::proxmox_open,
        extension_hooks::proxmox_settings,
        nullptr,
        nullptr,
        false,
    },
    {
        "OPNSENSE",
        'o',
        extension_hooks::opnsense_status,
        extension_hooks::opnsense_status_color,
        extension_hooks::opnsense_logo,
        extension_hooks::opnsense_initialize,
        extension_hooks::opnsense_open,
        extension_hooks::opnsense_settings,
        nullptr,
        nullptr,
        false,
    },
    {
        "OPENMEDIAVAULT",
        'm',
        extension_hooks::omv_status,
        extension_hooks::omv_status_color,
        extension_hooks::omv_logo,
        extension_hooks::omv_initialize,
        extension_hooks::omv_open,
        extension_hooks::omv_settings,
        nullptr,
        nullptr,
        false,
    },
    {
        "NUT UPS",
        'n',
        nut_extension::extension.status,
        nut_extension::extension.status_color,
        nut_extension::extension.draw_logo,
        nut_extension::extension.initialize,
        nut_extension::extension.open,
        nut_extension::extension.settings_provider,
        nut_extension::extension.draw,
        nut_extension::extension.handle_key,
        true,
    },
    {
        "SETTINGS",
        's',
        extension_hooks::settings_status,
        extension_hooks::settings_status_color,
        extension_hooks::settings_logo,
        nullptr,
        extension_hooks::settings_open,
        nullptr,
        nullptr,
        nullptr,
        false,
    },
};

extern const size_t service_extension_count =
    sizeof(service_extensions) / sizeof(service_extensions[0]);
