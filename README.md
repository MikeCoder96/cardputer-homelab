<p align="center">
  <img src="assets/logo.svg" alt="Cardputer Homelab Control" width="720">
</p>

<p align="center">
  <strong>A pocket control panel for your homelab.</strong><br>
  Firmware for the M5Stack Cardputer and Cardputer-Adv: check your servers, control them, and shut the whole lab down in order, from a keyboard that fits in your hand.
</p>

<p align="center">
  <img alt="Device" src="https://img.shields.io/badge/device-M5Stack%20Cardputer-409CFF">
  <img alt="Chip" src="https://img.shields.io/badge/chip-ESP32--S3-34C759">
  <img alt="Built with" src="https://img.shields.io/badge/built%20with-PlatformIO-FFB800">
  <a href="https://github.com/MikeCoder96/cardputer-homelab/actions/workflows/build.yml"><img alt="Build firmware" src="https://github.com/MikeCoder96/cardputer-homelab/actions/workflows/build.yml/badge.svg"></a>
  <img alt="License" src="https://img.shields.io/badge/license-MIT-8692A6">
  <img alt="Built with Claude" src="https://img.shields.io/badge/built%20with-Claude-D97757">
</p>

<p align="center">
  <a href="#quick-start">Quick start</a> ·
  <a href="#what-it-controls">Services</a> ·
  <a href="#wi-fi-setup">Wi-Fi</a> ·
  <a href="#wireguard-vpn">WireGuard</a> ·
  <a href="#maintenance">Maintenance</a> ·
  <a href="#controls">Controls</a> ·
  <a href="#extend-it">Extend it</a>
</p>

---

## Why

A homelab is easy to check from a laptop and awkward from anywhere else. This firmware turns a Cardputer into a dedicated, always-ready console: a home carousel with one card per service, live status, confirmed actions for the risky ones, and nothing to log in to. Everything runs on your local network, and optionally through your own WireGuard server when you are away.

- **Glanceable.** A carousel of services with a status pill each, drawn flicker-free on the 240x135 screen.
- **Safe by design.** Shutdowns and resets ask for confirmation, and the maintenance shutdown needs no Proxmox or OPNsense credentials on the Cardputer.
- **Yours to extend.** The firmware is only the shell; every service is an extension in [its own repository](https://github.com/MikeCoder96/cardputer-homelab-extensions). Add a read-only dashboard by dropping a JSON file on an SD card, or a full C++ service by adding one folder.
- **Works anywhere.** A guided Wi-Fi setup and an optional WireGuard VPN, both configured on the device.

## What it controls

| Service | You see | You can |
| --- | --- | --- |
| [**Proxmox**](https://github.com/MikeCoder96/cardputer-homelab-extensions/tree/main/extensions/proxmox) | Node CPU, RAM and uptime; VM and container counts; a guest list with per-guest CPU, RAM and disk | Start, shut down, stop and reset guests; reboot or shut down the node (all confirmed) |
| [**OPNsense**](https://github.com/MikeCoder96/cardputer-homelab-extensions/tree/main/extensions/opnsense) | Uptime, load, CPU temperature, memory, interfaces, gateways, firewall counters | Read-only |
| [**OpenMediaVault**](https://github.com/MikeCoder96/cardputer-homelab-extensions/tree/main/extensions/omv) | Total storage ring, per-volume gauges with their shares, per-disk temperatures | Read-only |
| [**NUT UPS**](https://github.com/MikeCoder96/cardputer-homelab-extensions/tree/main/extensions/nut) | Battery gauge, load, power in watts, input voltage, runtime | Read-only |
| [**LED strip**](https://github.com/MikeCoder96/cardputer-homelab-extensions/tree/main/extensions/ledstrip) | Power, brightness, color presets, 22 effects (HappyLighting/Triones BLE strip through an HTTP bridge) | Control all of it |
| [**Lab fan**](https://github.com/MikeCoder96/cardputer-homelab-extensions/tree/main/extensions/labfan) | Duty ring, RPM, live UPS power, the power-to-speed curve with the current operating point | Auto or Manual, set the speed, edit the curve (2 to 8 points; needs the LabFanControl controller firmware with custom curves) |
| [**Maintenance**](https://github.com/MikeCoder96/cardputer-homelab-extensions/tree/main/extensions/maintenance) | Which hosts a shutdown or reboot would touch, countdown, per-host progress | Dry-run, then shut down or reboot Proxmox, OPNsense and the Raspberry Pi in order |
| [**Your apps**](https://github.com/MikeCoder96/cardputer-homelab-extensions/tree/main/apps) | Whatever a JSON file describes | Read-only dashboards, no rebuild |
| **Settings** | Everything above, plus Wi-Fi, WireGuard, brightness and refresh rate | Edit it all on the device |

## Two repositories

| Repository | Holds |
| --- | --- |
| **cardputer-homelab** (this one) | The shell: Wi-Fi and its setup, the home carousel, Settings, the UI toolkit, the extension contract and the loader for JSON file apps |
| [**cardputer-homelab-extensions**](https://github.com/MikeCoder96/cardputer-homelab-extensions) | Every service and app: Proxmox, OPNsense, OpenMediaVault, NUT, Maintenance, LED strip, Lab fan, WireGuard and the example file apps, each with its own README, plus the guide to writing your own |

```mermaid
flowchart LR
  FW["<b>cardputer-homelab</b><br/>shell · UI · Settings · Wi-Fi"] -- "lib_deps" --> EX["<b>cardputer-homelab-extensions</b><br/>services · file apps"]
  EX -- "register at boot" --> FW
```

The firmware pulls the extensions in at build time (`lib_deps` in `platformio.ini`), pinned to a release. Nothing in the shell knows about a particular service.

## Quick start

Requirements: a Cardputer or Cardputer-Adv, a USB data cable, Python, and [PlatformIO](https://platformio.org).

```sh
git clone https://github.com/MikeCoder96/cardputer-homelab.git
cd cardputer-homelab
cp include/secrets.example.h include/secrets.h
# Edit include/secrets.h: your Wi-Fi, and optionally your services (see Configuration).
pio run -t upload
pio device monitor
```

`include/secrets.h` is git-ignored and must stay local. The first boot uses its values and stores everything you edit afterwards in the ESP32's flash (NVS).

On the very first boot a short wizard asks for Wi-Fi, through the [guided setup](#wi-fi-setup). Everything else, including each service's host and login, is in Settings.

### Build and flash

```sh
pio run                 # compile only
pio run -t upload       # compile and flash the connected Cardputer
pio run -t uploadfs     # copy data/apps/ to the internal flash filesystem
pio device monitor      # serial output
```

The GitHub Actions workflow only compiles, using the public template. It never flashes anything and uses no repository secrets.

### Choose which extensions to build

Every extension is built by default. To build only some, name them in `platformio.ini`:

```ini
custom_homelab_extensions =
    proxmox
    opnsense
    nut
```

The rest are not compiled and use no flash. The names are the folders of the [extensions repository](https://github.com/MikeCoder96/cardputer-homelab-extensions/tree/main/extensions). To work on an extension, point `lib_deps` at a local checkout with `symlink://../cardputer-homelab-extensions`.

## Configuration

`include/secrets.h` holds the Wi-Fi defaults and the static endpoints and credentials of your services. The firmware's template has only Wi-Fi; copy the lines you need from the extensions repository's [`secrets.example.h`](https://github.com/MikeCoder96/cardputer-homelab-extensions/blob/main/secrets.example.h) (Proxmox, OPNsense, OpenMediaVault, NUT, Maintenance, LED strip, Lab fan, WireGuard). Each extension's README lists its macros and its Settings fields. Every macro is optional.

Editable runtime values live in flash and are changed in **Settings**: Wi-Fi, brightness and refresh interval, plus the fields each extension offers. Credentials that stay in `secrets.h` (Proxmox, OPNsense) appear there read-only.

Home appears as soon as Wi-Fi connects. The firmware then checks the services one by one on a background task, starting with the one on screen (`CHECKING` until done). The UI stays responsive, opening a service that is being checked waits for that check, and checks pause while Settings is open.

## Wi-Fi setup

The first-boot wizard starts with it, and in Settings it opens from the **Network** row. Choose a mode:

- **Guided**: the board scans and lists the networks in range, strongest first, with signal bars and a lock on secured ones. Pick one with Up/Down and Enter; **R** rescans. The last row, **Other network...**, is for a hidden network. Secured networks then ask for the password, which is shown while you type so you can check it.
- **Manual**: type the network name, then the password. An empty password means an open network.

Either way the board then connects to test the credentials. On success it shows the IP address and signal, and **Enter** accepts them. On failure it says why (network not found, wrong password, no answer) and offers **Enter** to retry, **P** to retype the password, or **S** to save anyway, for a network that is out of range right now. **Esc** steps back one screen; on the first screen it cancels (Settings) or skips Wi-Fi (wizard). The Cardputer only sees 2.4 GHz networks. Names are limited to 32 characters and passwords to 63.

**In a new place, with the saved network out of range:** at boot, the "Connecting to ..." screen ends as soon as you press any key, and holding the side button (BtnA) opens Settings straight away instead of waiting out the 20 s timeout. From Home, hold BtnA or open SETTINGS at the end of the carousel; the services just show OFFLINE meanwhile. The guided scan stops the board's retries of the old network (the radio refuses to scan while retrying), and leaving without saving reconnects to the saved network. The same skip works on the "Connecting the VPN..." screen.

## WireGuard VPN

Take the console with you: the optional [WireGuard extension](https://github.com/MikeCoder96/cardputer-homelab-extensions/tree/main/extensions/wireguard) connects back to your own server so every service stays reachable away from home. It has no menu entry: switch it on in Settings > **WIREGUARD**. A shield next to HOMELAB on Home shows its state (green connected, amber coming up, red cannot start), and the first service checks at boot wait for the tunnel. The shell knows nothing about WireGuard; the extension draws its own shield and holds the boot wait through two generic hooks that any background extension can use. Setup, fields and behavior are in its README.

## Maintenance

The [Maintenance extension](https://github.com/MikeCoder96/cardputer-homelab-extensions/tree/main/extensions/maintenance) shuts down or reboots your lab in order: tick the hosts, run a dry run, start, and watch the countdown. It does a dry run of every host at each boot, so the carousel already says whether a shutdown would work. It is a remote control for the maintenance dashboard on the Raspberry Pi, so it needs no Proxmox or OPNsense credentials on the Cardputer.

## Controls

| Key | Action |
| --- | --- |
| Fn arrows, or `;` `.` `,` `/` | Up, Down, Left, Right |
| Enter | Open / select |
| Esc (the top-left key, no Fn needed; Fn+key while typing text) | Return to the main menu from any service (in Settings: save and return; while editing a field: cancel the edit). While typing text the key types a backtick, so there Esc needs Fn |
| `B`, Backspace, or Left | Back one level inside a screen; never leaves the service |
| `P` `O` `M` `N` `X` `L` `F` `S` on Home | Open Proxmox, OPNsense, OpenMediaVault, NUT, Maintenance, LED strip, Lab fan, Settings |
| `R` | Refresh the current service |
| Inside a service | Each service has its own keys, listed in its [README](https://github.com/MikeCoder96/cardputer-homelab-extensions/tree/main/extensions) |
| Hold BtnA | Open Settings (also while booting) |

In Settings, **Enter** edits a field and **Enter** again keeps the value, Esc cancels; Esc in the field list saves any changes, reconnects if needed, and returns to the menu. The setup wizard runs on first boot only.

## Extend it

Every carousel entry, including Settings, is a service extension. Compiled extensions register themselves; file apps are loaded from `/apps` at boot. Everything you need to write either is in the [extensions repository](https://github.com/MikeCoder96/cardputer-homelab-extensions).

- **File app, no rebuild.** Write a JSON file describing HTTP requests and the values to show, then copy it to `/apps/` on the SD card, or to this repository's `data/apps/` and run `pio run -t uploadfs`. Format and examples: [`apps/README.md`](https://github.com/MikeCoder96/cardputer-homelab-extensions/blob/main/apps/README.md).
- **Compiled extension.** Run `python3 tools/new_extension.py` in the extensions repository to scaffold one, or follow [the guide](https://github.com/MikeCoder96/cardputer-homelab-extensions#create-an-extension). The contract it implements is in `include/extensions/framework/service_extension.h` here, versioned by `HOMELAB_EXTENSION_API`.
- **With an AI assistant.** Paste [`AI_PROMPT.md`](https://github.com/MikeCoder96/cardputer-homelab-extensions/blob/main/apps/AI_PROMPT.md) into ChatGPT, Claude or Gemini and describe the service. Coding agents read [`AGENTS.md`](AGENTS.md).

### Architecture

| Path | Responsibility |
| --- | --- |
| `src/main.cpp` | Shell: Wi-Fi, first-boot wizard, home carousel, key translation, confirmation dialog |
| `src/app/` | Settings screen and the Wi-Fi setup flow |
| `include/app/host.h` | Services the shell offers to extensions: settings, confirmation, text input, navigation |
| `include/ui/ui.h`, `src/ui/ui.cpp` | Off-screen canvas, layout grid, palette, fonts and widgets |
| `include/extensions/framework/`, `src/extensions/framework/` | `ServiceExtension` and settings-field contracts, the registry, status helpers |
| `src/extensions/file_apps/` | Loader and renderer for JSON file apps |
| `data/apps/` | File apps uploaded to flash with `pio run -t uploadfs` (git-ignored) |
| `assets/` | Logo, icon and the social preview image (SVG sources and the PNG) |

Static endpoints and credentials stay in `include/secrets.h`; editable runtime values belong in NVS, through each extension's settings provider and its own Preferences namespace.

## Security

- `include/secrets.h` is ignored by git and never leaves your machine. Never commit Wi-Fi credentials, API keys, tokens or VPN keys.
- Flash encryption is not enabled by this project, so credentials compiled into the firmware or stored in flash can be read by someone with physical access to the device.
- Report vulnerabilities as described in [`SECURITY.md`](SECURITY.md).

## Contributing

Build with `pio run` before opening a pull request. Shell changes go here; services and file apps go to the [extensions repository](https://github.com/MikeCoder96/cardputer-homelab-extensions). See [`CONTRIBUTING.md`](CONTRIBUTING.md).

## Built with Claude

This project is built in collaboration with [Claude](https://claude.com) (Anthropic), through Claude Code. Claude and the maintainer worked together on the Maintenance shutdown and reboot, the guided and manual Wi-Fi setup, the WireGuard client, the Lab fan curve editor, Esc-to-menu navigation, and this README and logo. The commits made with Claude carry a `Co-authored-by` trailer, and [`AGENTS.md`](AGENTS.md) tells coding agents how to work in this repository.

## License and credits

[MIT](LICENSE). The WireGuard extension builds on [`esp_wireguard`](https://github.com/trombik/esp_wireguard) (BSD-3-Clause, vendored in the extensions repository with local changes documented there). The logo wordmark is set in [JetBrains Mono](https://www.jetbrains.com/lp/mono/) (SIL Open Font License), converted to outlines.
