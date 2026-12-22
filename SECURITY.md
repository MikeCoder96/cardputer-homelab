# Security policy

This firmware is intended for trusted local networks. It stores runtime settings in ESP32 NVS and can communicate with the services its extensions support (Proxmox, OPNsense, OpenMediaVault, NUT and others, see the extensions repository).

## Do not publish secrets

- Never commit `include/secrets.h`.
- Never include Wi-Fi passwords, API keys, API secrets, Proxmox token secrets, OMV passwords, or private TLS certificates in issues, pull requests, logs, or screenshots.
- If a secret was exposed, rotate it immediately on the affected service.

## Reporting a vulnerability

For a private report, use GitHub Security Advisories after enabling them for the repository. Do not open a public issue for an unpatched vulnerability or an exposed credential.

For ordinary bugs and feature requests, use the repository issue templates.
