#pragma once

#define HOMELAB_WIFI_SSID "your-local-wifi"
#define HOMELAB_WIFI_PASSWORD "your-wifi-password"

// Extensions read their own endpoints and credentials from this file too. Copy the lines you need
// from secrets.example.h in the cardputer-homelab-extensions repository (Proxmox, OPNsense,
// OpenMediaVault, NUT, Maintenance, LED strip, Lab fan, WireGuard); each extension's README lists
// its macros. Anything you leave out falls back to an empty or conventional default.
