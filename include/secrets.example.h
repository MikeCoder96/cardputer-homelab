#pragma once

#define HOMELAB_WIFI_SSID "your-local-wifi"
#define HOMELAB_WIFI_PASSWORD "your-wifi-password"

#define HOMELAB_PROXMOX_HOST "192.168.1.10"
#define HOMELAB_PROXMOX_PORT 8006
// Set to 1 for the usual self-signed local Proxmox certificate.
#define HOMELAB_PROXMOX_TLS_INSECURE 1
// Set TLS_INSECURE to 0 and provide the PEM certificate to validate TLS.
#define HOMELAB_PROXMOX_CA_CERT ""
// Proxmox API token: user@realm!token-name and its secret.
#define HOMELAB_PROXMOX_TOKEN_ID "your-proxmox-token-id"
#define HOMELAB_PROXMOX_TOKEN_SECRET "your-proxmox-token-secret"

#define HOMELAB_OPNSENSE_HOST "192.168.1.1"
#define HOMELAB_OPNSENSE_PORT 443
// Set to 1 for the usual self-signed local OPNsense certificate.
#define HOMELAB_OPNSENSE_TLS_INSECURE 1
// Set TLS_INSECURE to 0 and provide the PEM certificate to validate TLS.
#define HOMELAB_OPNSENSE_CA_CERT ""
// OPNsense API credentials are a key and a matching secret.
#define HOMELAB_OPNSENSE_API_KEY "your-opnsense-api-key"
#define HOMELAB_OPNSENSE_API_SECRET "your-opnsense-api-secret"

#define HOMELAB_OMV_HOST "192.168.1.20"
#define HOMELAB_OMV_PORT 80
// Set to 1 when OMV is served over HTTPS.
#define HOMELAB_OMV_TLS 0
#define HOMELAB_OMV_TLS_INSECURE 1
#define HOMELAB_OMV_CA_CERT ""
