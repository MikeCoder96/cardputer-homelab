#pragma once

#include <Arduino.h>

#if __has_include("secrets.h")
#include "secrets.h"
#else
#define HOMELAB_WIFI_SSID ""
#define HOMELAB_WIFI_PASSWORD ""
#define HOMELAB_PROXMOX_HOST ""
#define HOMELAB_PROXMOX_PORT 8006
#define HOMELAB_PROXMOX_TLS_INSECURE 1
#define HOMELAB_PROXMOX_CA_CERT ""
#define HOMELAB_PROXMOX_TOKEN_ID ""
#define HOMELAB_PROXMOX_TOKEN_SECRET ""
#define HOMELAB_OPNSENSE_HOST ""
#endif

#ifndef HOMELAB_PROXMOX_HOST
#define HOMELAB_PROXMOX_HOST ""
#endif
#ifndef HOMELAB_PROXMOX_PORT
#define HOMELAB_PROXMOX_PORT 8006
#endif
#ifndef HOMELAB_PROXMOX_TLS_INSECURE
#define HOMELAB_PROXMOX_TLS_INSECURE 1
#endif
#ifndef HOMELAB_PROXMOX_CA_CERT
#define HOMELAB_PROXMOX_CA_CERT ""
#endif
#ifndef HOMELAB_PROXMOX_TOKEN_ID
#define HOMELAB_PROXMOX_TOKEN_ID ""
#endif
#ifndef HOMELAB_PROXMOX_TOKEN_SECRET
#define HOMELAB_PROXMOX_TOKEN_SECRET ""
#endif
#ifndef HOMELAB_OPNSENSE_HOST
#define HOMELAB_OPNSENSE_HOST ""
#endif
#ifndef HOMELAB_OPNSENSE_PORT
#define HOMELAB_OPNSENSE_PORT 443
#endif
#ifndef HOMELAB_OPNSENSE_TLS_INSECURE
#define HOMELAB_OPNSENSE_TLS_INSECURE 1
#endif
#ifndef HOMELAB_OPNSENSE_CA_CERT
#define HOMELAB_OPNSENSE_CA_CERT ""
#endif
#ifndef HOMELAB_OPNSENSE_API_KEY
#define HOMELAB_OPNSENSE_API_KEY ""
#endif
#ifndef HOMELAB_OPNSENSE_API_SECRET
#define HOMELAB_OPNSENSE_API_SECRET ""
#endif
#ifndef HOMELAB_OMV_HOST
#define HOMELAB_OMV_HOST ""
#endif
#ifndef HOMELAB_OMV_PORT
#define HOMELAB_OMV_PORT 80
#endif
#ifndef HOMELAB_OMV_TLS
#define HOMELAB_OMV_TLS 0
#endif
#ifndef HOMELAB_OMV_TLS_INSECURE
#define HOMELAB_OMV_TLS_INSECURE 1
#endif
#ifndef HOMELAB_OMV_CA_CERT
#define HOMELAB_OMV_CA_CERT ""
#endif
#ifndef HOMELAB_WG_LOCAL_IP
#define HOMELAB_WG_LOCAL_IP ""
#endif
#ifndef HOMELAB_WG_ENDPOINT
#define HOMELAB_WG_ENDPOINT ""
#endif
#ifndef HOMELAB_WG_PORT
#define HOMELAB_WG_PORT 51820
#endif
#ifndef HOMELAB_WG_SERVER_PUBLIC_KEY
#define HOMELAB_WG_SERVER_PUBLIC_KEY ""
#endif
#ifndef HOMELAB_WG_PRIVATE_KEY
#define HOMELAB_WG_PRIVATE_KEY ""
#endif
#ifndef HOMELAB_WG_PRESHARED_KEY
#define HOMELAB_WG_PRESHARED_KEY ""
#endif
#ifndef HOMELAB_WG_KEEPALIVE
#define HOMELAB_WG_KEEPALIVE 25
#endif

namespace app_config {

// Static service endpoints and API credentials belong in secrets.h.
constexpr const char* wifi_ssid = HOMELAB_WIFI_SSID;
constexpr const char* wifi_password = HOMELAB_WIFI_PASSWORD;
constexpr const char* wireguard_local_ip = HOMELAB_WG_LOCAL_IP;
constexpr const char* wireguard_endpoint = HOMELAB_WG_ENDPOINT;
constexpr uint16_t wireguard_port = HOMELAB_WG_PORT;
constexpr const char* wireguard_server_public_key = HOMELAB_WG_SERVER_PUBLIC_KEY;
constexpr const char* wireguard_private_key = HOMELAB_WG_PRIVATE_KEY;
constexpr const char* wireguard_preshared_key = HOMELAB_WG_PRESHARED_KEY;
constexpr uint16_t wireguard_keepalive = HOMELAB_WG_KEEPALIVE;
constexpr const char* proxmox_host = HOMELAB_PROXMOX_HOST;
constexpr uint16_t proxmox_port = HOMELAB_PROXMOX_PORT;
constexpr bool proxmox_tls_insecure = HOMELAB_PROXMOX_TLS_INSECURE != 0;
constexpr const char* proxmox_ca_cert = HOMELAB_PROXMOX_CA_CERT;
constexpr const char* proxmox_token_id = HOMELAB_PROXMOX_TOKEN_ID;
constexpr const char* proxmox_token_secret = HOMELAB_PROXMOX_TOKEN_SECRET;
constexpr const char* opnsense_host = HOMELAB_OPNSENSE_HOST;
constexpr uint16_t opnsense_port = HOMELAB_OPNSENSE_PORT;
constexpr bool opnsense_tls_insecure = HOMELAB_OPNSENSE_TLS_INSECURE != 0;
constexpr const char* opnsense_ca_cert = HOMELAB_OPNSENSE_CA_CERT;
constexpr const char* opnsense_api_key = HOMELAB_OPNSENSE_API_KEY;
constexpr const char* opnsense_api_secret = HOMELAB_OPNSENSE_API_SECRET;
constexpr const char* omv_host = HOMELAB_OMV_HOST;
constexpr uint16_t omv_port = HOMELAB_OMV_PORT;
constexpr bool omv_tls = HOMELAB_OMV_TLS != 0;
constexpr bool omv_tls_insecure = HOMELAB_OMV_TLS_INSECURE != 0;
constexpr const char* omv_ca_cert = HOMELAB_OMV_CA_CERT;

constexpr unsigned long wifi_timeout_ms = 20000;
// Longest wait for the WireGuard tunnel at boot and after a Wi-Fi change.
constexpr unsigned long vpn_timeout_ms = 20000;
constexpr unsigned int max_setup_input_length = 64;

}  // namespace app_config
