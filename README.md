# Cardputer Homelab Control

Firmware for a local Wi-Fi homelab console running on the M5Stack Cardputer/Cardputer-Adv.

## Quick start

Requirements: a Cardputer/Cardputer-Adv, a USB data cable, Python, and PlatformIO.

```sh
git clone <your-github-repository-url>
cd cardputer-homelab
cp include/secrets.example.h include/secrets.h
# Edit include/secrets.h with local Wi-Fi and service values.
pio run -t upload
pio device monitor
```

`include/secrets.h` is ignored and must remain local. The first boot uses the configured values and stores editable runtime settings in ESP32 NVS.

- Uses landscape display orientation automatically.
- Opens a first-boot setup wizard.
- Stores Wi-Fi and service settings in ESP32 NVS.
- Connects to the configured local Wi-Fi network.
- Displays Wi-Fi connection state, IP address, and signal strength.
- Uses the supplied Proxmox and OPNsense artwork as embedded 64x64 firmware logos.
- Shows service status in the top-right corner of the carousel.
- Provides a Proxmox node and VM/LXC dashboard.
- Shows CPU, memory, disk, and status information.
- Supports VM/LXC start, shutdown, stop, and reset actions.
- Supports Proxmox node reboot and shutdown actions.
- Provides a read-only OPNsense dashboard for memory, uptime, load, interfaces, gateways, and firewall counters.
- Provides a read-only OpenMediaVault storage dashboard for mounted filesystems and physical disks.

## Service extensions

The home carousel uses the `ServiceExtension` contract in `include/extensions/framework/service_extension.h`. Service clients live under `src/extensions/<service>/` with matching headers under `include/extensions/<service>/`. Each service contributes its display name, shortcut, status provider, status color, logo renderer, open handler, and optional settings provider. The registry is the `service_extensions[]` array in `src/extensions/extension_registry.cpp`; its length is calculated automatically.

To add a service:

1. Create a dedicated header/source pair under the matching `include/extensions/<service>/` and `src/extensions/<service>/` folders.
2. Implement the `ServiceExtension` callbacks and keep service state/settings inside that module.
3. Add one registry entry in `src/extensions/extension_registry.cpp`.
4. Add static endpoints and API credentials to the configuration path it needs; never commit secrets.

The carousel dispatches selection, status, logo, shortcut, and integrated settings contributions through the registry. Static endpoints and API credentials remain in `include/secrets.h`; editable runtime credentials belong in NVS through the extension settings provider. See [`extensions/README.md`](extensions/README.md) for the complete developer and AI-agent workflow.

The integrated Settings screen includes:

- Wi-Fi SSID and password
- Cardputer display brightness
- Dashboard refresh interval
- Runtime OMV username and password
- Read-only endpoint/auth-source information for Proxmox and OPNsense, which remain in `include/secrets.h`

The first-boot wizard collects:

- Wi-Fi SSID and password
- OpenMediaVault username and password

Copy the public configuration template before building:

```sh
cp include/secrets.example.h include/secrets.h
```

Edit `include/secrets.h` with the local Wi-Fi SSID/password, service addresses, and API credentials. The template documents every supported macro:

- Proxmox host, port, TLS mode, CA certificate, token ID, and token secret.
- OPNsense host, port, TLS mode, CA certificate, API key, and API secret.
- OpenMediaVault host, port, and TLS mode.

Proxmox uses a token ID and secret. OPNsense uses HTTP Basic authentication with the API key as the username and API secret as the password. OpenMediaVault uses the setup wizard's username and password through its read-only JSON-RPC API. OMV defaults to HTTP on port 80; enable `HOMELAB_OMV_TLS` and configure a CA certificate when using HTTPS.

After Wi-Fi connects at boot, the firmware initializes Proxmox, OPNsense, and OpenMediaVault once. The carousel then shows their current statuses and service screens open from cached data. Use **Left/Right** to select a service and **Enter** to open it. The physical arrow layer remains supported with **Fn**, but the firmware also accepts **`,`** as Left, **`.`** as Down, **`/`** as Right, and **`;`** as Up without Fn. In Proxmox, press **S** for guests, **N** for node actions, and **R** to refresh. In OPNsense, press **I** for interfaces, **G** for gateways, and **R** to refresh. In OpenMediaVault, press **F** for filesystem gauges, **D** for disk temperature carousels, and **R** to refresh; use **Up/Down** or **`;`/`.`** to move between items and **Left** to go back. Filesystem gauges show total, used, free, and linked shared folders. Disk pages show the disk identity and temperature.

Type with the keyboard. Press **Enter** to continue and **Backspace** to edit first-boot fields. The setup wizard runs on first boot only. After that, select the **SETTINGS** card from the home carousel with Left/Right and press **Enter**; **S** opens it directly. Settings combines core Wi‑Fi/Cardputer options with fields contributed by each service extension. Hold **BtnA** while booting or on the dashboard to open the integrated Settings screen.

Flash encryption is not enabled by this project.

## Repository layout

- `src/` — firmware core and extension implementations.
- `include/` — public headers, assets, and the local-only secrets template.
- `extensions/README.md` — extension development and AI-agent instructions.
- `.github/` — CI build, issue templates, and pull request guidance.

## Build and flash

Install PlatformIO, copy and edit `include/secrets.example.h` as described above, then run:

```sh
pio run                 # compile only
pio run -t upload       # compile and flash the connected Cardputer
pio device monitor      # view serial output
```

The GitHub Actions workflow performs a compile-only build using the public configuration template. It never uploads firmware or uses repository secrets.

See [`CONTRIBUTING.md`](CONTRIBUTING.md) for pull requests and [`SECURITY.md`](SECURITY.md) for credential handling and vulnerability reports.
