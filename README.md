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
- **Yours to extend.** Add a read-only dashboard by dropping a JSON file on an SD card, or a full C++ service by adding one folder.
- **Works anywhere.** A guided Wi-Fi setup and an optional WireGuard VPN, both configured on the device.

## What it controls

| Service | You see | You can |
| --- | --- | --- |
| **Proxmox** | Node CPU, RAM and uptime; VM and container counts; a guest list with per-guest CPU, RAM and disk | Start, shut down, stop and reset guests; reboot or shut down the node (all confirmed) |
| **OPNsense** | Uptime, load, CPU temperature, memory, interfaces, gateways, firewall counters | Read-only |
| **OpenMediaVault** | Total storage ring, per-volume gauges with their shares, per-disk temperatures | Read-only |
| **NUT UPS** | Battery gauge, load, power in watts, input voltage, runtime | Read-only |
| **LED strip** | Power, brightness, color presets, 22 effects (HappyLighting/Triones BLE strip through an HTTP bridge) | Control all of it |
| **Lab fan** | Duty ring, RPM, live UPS power, the power-to-speed curve with the current operating point | Auto or Manual, set the speed, edit the curve (2 to 8 points; needs the LabFanControl controller firmware with custom curves) |
| **Maintenance** | Which hosts a shutdown or reboot would touch, countdown, per-host progress | Dry-run, then shut down or reboot Proxmox, OPNsense and the Raspberry Pi in order |
| **Your apps** | Whatever a JSON file describes | Read-only dashboards, no rebuild |
| **Settings** | Everything above, plus Wi-Fi, WireGuard, brightness and refresh rate | Edit it all on the device |

## Quick start

Requirements: a Cardputer or Cardputer-Adv, a USB data cable, Python, and [PlatformIO](https://platformio.org).

```sh
git clone https://github.com/MikeCoder96/cardputer-homelab.git
cd cardputer-homelab
cp include/secrets.example.h include/secrets.h
# Edit include/secrets.h with your Wi-Fi and service values.
pio run -t upload
pio device monitor
```

`include/secrets.h` is git-ignored and must stay local. The first boot uses its values and stores everything you edit afterwards in the ESP32's flash (NVS).

On the very first boot a short wizard asks for Wi-Fi, through the [guided setup](#wi-fi-setup), then your OpenMediaVault username and password. Everything else is in Settings.

### Build and flash

```sh
pio run                 # compile only
pio run -t upload       # compile and flash the connected Cardputer
pio run -t uploadfs     # copy data/apps/ to the internal flash filesystem
pio device monitor      # serial output
```

The GitHub Actions workflow only compiles, using the public template. It never flashes anything and uses no repository secrets.

## Configuration

`include/secrets.h` holds the static endpoints and API credentials. The template documents every macro:

- **Proxmox**: host, port, TLS mode, CA certificate, token ID and secret.
- **OPNsense**: host, port, TLS mode, CA certificate, API key and secret (HTTP Basic, the key as username).
- **OpenMediaVault**: host, port and TLS mode; it uses the wizard's username and password through its read-only JSON-RPC API. It defaults to HTTP on port 80; set `HOMELAB_OMV_TLS` and a CA certificate for HTTPS.
- **WireGuard**: an optional profile (see [WireGuard VPN](#wireguard-vpn)).

Editable runtime values live in flash and are changed in **Settings**: Wi-Fi, brightness and refresh interval, the OMV login, NUT, LED strip, Lab fan and Maintenance hosts, and the WireGuard fields. Proxmox and OPNsense appear there read-only, since their credentials stay in `secrets.h`.

Home appears as soon as Wi-Fi connects. The firmware then checks the services one by one on a background task, starting with the one on screen (`CHECKING` until done). The UI stays responsive, opening a service that is being checked waits for that check, and checks pause while Settings is open.

## Wi-Fi setup

The first-boot wizard starts with it, and in Settings it opens from the **Network** row. Choose a mode:

- **Guided**: the board scans and lists the networks in range, strongest first, with signal bars and a lock on secured ones. Pick one with Up/Down and Enter; **R** rescans. The last row, **Other network...**, is for a hidden network. Secured networks then ask for the password, which is shown while you type so you can check it.
- **Manual**: type the network name, then the password. An empty password means an open network.

Either way the board then connects to test the credentials. On success it shows the IP address and signal, and **Enter** accepts them. On failure it says why (network not found, wrong password, no answer) and offers **Enter** to retry, **P** to retype the password, or **S** to save anyway, for a network that is out of range right now. **Esc** steps back one screen; on the first screen it cancels (Settings) or skips Wi-Fi (wizard). The Cardputer only sees 2.4 GHz networks. Names are limited to 32 characters and passwords to 63.

**In a new place, with the saved network out of range:** at boot, the "Connecting to ..." screen ends as soon as you press any key, and holding the side button (BtnA) opens Settings straight away instead of waiting out the 20 s timeout. From Home, hold BtnA or open SETTINGS at the end of the carousel; the services just show OFFLINE meanwhile. The guided scan stops the board's retries of the old network (the radio refuses to scan while retrying), and leaving without saving reconnects to the saved network. The same skip works on the "Connecting the VPN..." screen.

## WireGuard VPN

Take the console with you: the optional WireGuard client connects back to your own server so every service stays reachable away from home. It has no menu entry. Settings > **WIREGUARD** holds everything:

| Field | Meaning |
| --- | --- |
| **VPN** | Off or On |
| **Status** | Read-only and live: `Connected`, `Waiting for handshake`, `Endpoint not found`, `Private key invalid`, ... |
| **Local IP** | This device's tunnel address, without `/32` |
| **Endpoint**, **Port** | The server's host name or IP and UDP port |
| **Server key**, **Private key**, **Preshared key** | Base64, as in a `wg-quick` file; shown while you type; the preshared key is optional |
| **Keepalive** | Seconds; 0 turns it off, 25 keeps a NAT mapping open |

To ship a profile without typing keys, put the `HOMELAB_WG_*` values from `include/secrets.example.h` into `include/secrets.h`. They apply until something is saved in Settings and never switch the VPN on by themselves. They are stored unencrypted in the firmware image, like the other secrets. On the server, add the Cardputer as a peer with its public key and its tunnel address as the only allowed IP (for example `10.0.0.9/32`).

How it behaves:

- It brings the tunnel up on its own task as soon as Wi-Fi is connected, and again after Wi-Fi changes. It first sets the clock over NTP (the handshake carries a timestamp) and looks the endpoint up again on every attempt, so a dynamic-DNS name that moved is found. With no handshake after 30 s it starts over.
- At boot the first service checks wait for the tunnel (up to 20 s), because with the VPN on every service is reached through it.
- **Everything** the Cardputer sends goes through the tunnel, and the server must route to your networks; there is no split tunnel. Traffic to the same local subnet as the Wi-Fi still goes direct. While the tunnel is down, other traffic is dropped, not sent over the Wi-Fi.
- A shield next to HOMELAB on Home shows the state: green connected, amber coming up or waiting for Wi-Fi, red when it cannot start. With the VPN off there is no icon.
- IPv4 only, one peer. At home, on the server's own network, use its LAN address as the endpoint, since a public DDNS name often does not loop back.

## Maintenance

Maintenance shuts down or reboots your lab in the right order. Tick the hosts (Proxmox, OPNsense, the Raspberry Pi), optionally WhatsApp, and run a **dry run** to check that everything is reachable. Then start the shutdown or reboot, watch the countdown and each host's progress, and stop it with **Enter**. Every host must be really off (or back) before the next one is touched; if one fails, the rest are left as they are. The Pi always goes last, since it is the one running the show.

It checks all three hosts with a dry run at every boot, so the carousel already tells you whether a shutdown would work. The ordered work and the Discord/WhatsApp announcements are done by the NUT dashboard / `homelab-maint` service on the Raspberry Pi; the Cardputer is only the remote control, so Maintenance itself needs no Proxmox or OPNsense credentials on the device.

## Controls

| Key | Action |
| --- | --- |
| Fn arrows, or `;` `.` `,` `/` | Up, Down, Left, Right |
| Enter | Open / select |
| Esc (the top-left key, no Fn needed; Fn+key while typing text) | Return to the main menu from any service (in Settings: save and return; while editing a field: cancel the edit). While typing text the key types a backtick, so there Esc needs Fn |
| `B`, Backspace, or Left | Back one level inside a screen; never leaves the service |
| `P` `O` `M` `N` `X` `L` `F` `S` on Home | Open Proxmox, OPNsense, OpenMediaVault, NUT, Maintenance, LED strip, Lab fan, Settings |
| `R` | Refresh the current service |
| Proxmox | `S` guests, `N` node; guest `S`/`H`/`X`/`R` start/shutdown/stop/reset; node `R`/`S` reboot/shutdown. Actions ask for `Y`/`N` |
| OPNsense | `I` interfaces, `G` gateways |
| OpenMediaVault | `F` volumes, `D` disks; Up/Down cycles items |
| LED strip | Enter or Space power, Up/Down brightness, `1`-`8` color presets (`8` white), `]`/`[` or Right next/previous effect, `=`/`-` faster/slower |
| Lab fan | Enter or Space toggle Auto/Manual, `A` auto, `M` manual, Up/Down manual speed ±5%, `1`-`9` 10-90%, `0` 100%, `C` curve editor |
| Lab fan curve editor | Left/Right (`,` `/`) choose a point, Up/Down fan % ±5 (or `1`-`9`, `0` = 100%), `-` / `=` watts ∓/± 5 W, `[` / `]` ∓/± 25 W, `A` add a point after the selected one, `D` delete it, Enter save to the controller, Esc leave without saving |
| Maintenance | Up/Down choose a row, Enter or Space tick/untick, `M` shutdown or reboot, `W` WhatsApp, `T` dry run, `S` start (asks `Y`/`N`), `R` refresh, `V` last run; during a run Enter stops it, Left goes back to the host list |
| Hold BtnA | Open Settings (also while booting) |

In Settings, **Enter** edits a field and **Enter** again keeps the value, Esc cancels; Esc in the field list saves any changes, reconnects if needed, and returns to the menu. The setup wizard runs on first boot only.

## Extend it

Every carousel entry, including Settings, is a service extension. Compiled extensions register themselves; file apps are loaded from `/apps` at boot.

- **File app, no rebuild.** Write a JSON file describing HTTP requests and the values to show, then copy it to `/apps/` on the SD card, or to `data/apps/` and run `pio run -t uploadfs`. See [`apps/README.md`](apps/README.md).
- **Compiled extension.** Create `src/extensions/<id>/` and `include/extensions/<id>/`, implement `ServiceExtension`, and add `HOMELAB_REGISTER_EXTENSION(extension, order)`. Nothing else changes. Extensions with no screen, like WireGuard, register as background extensions. See [`extensions/README.md`](extensions/README.md).
- **With an AI assistant.** Paste [`apps/AI_PROMPT.md`](apps/AI_PROMPT.md) into ChatGPT, Claude or Gemini and describe the service. Coding agents read [`AGENTS.md`](AGENTS.md). Check a generated app with `python3 tools/validate_app.py data/apps/<app>.json`; add `--fetch` to query the service and preview the values the device will show.

### Architecture

| Path | Responsibility |
| --- | --- |
| `src/main.cpp` | Shell: Wi-Fi, first-boot wizard, home carousel, key translation, confirmation dialog |
| `src/app/` | Settings screen and the Wi-Fi setup flow |
| `include/app/host.h` | Services the shell offers to extensions: settings, confirmation, text input, navigation |
| `include/ui/ui.h`, `src/ui/ui.cpp` | Off-screen canvas, layout grid, palette, fonts and widgets |
| `include/extensions/framework/`, `src/extensions/framework/` | `ServiceExtension` and settings-field contracts, the registry, status helpers |
| `src/extensions/<service>/` | One self-registering module per service: client, state, screens, keys, settings fields |
| `src/extensions/wireguard/` | The WireGuard background extension and the vendored `esp_wireguard/` library |
| `src/extensions/file_apps/` | Loader and renderer for JSON file apps |
| `apps/`, `data/apps/` | File-app format and examples; apps uploaded to flash (git-ignored) |
| `tools/validate_app.py` | Validates and previews a file app |
| `assets/` | Logo, icon and the social preview image (SVG sources and the PNG) |

Static endpoints and API credentials stay in `include/secrets.h`; editable runtime credentials belong in NVS through each extension's settings provider.

## Security

- `include/secrets.h` is ignored by git and never leaves your machine. Never commit Wi-Fi credentials, API keys, tokens or VPN keys.
- Flash encryption is not enabled by this project, so credentials compiled into the firmware or stored in flash can be read by someone with physical access to the device.
- Report vulnerabilities as described in [`SECURITY.md`](SECURITY.md).

## Contributing

Build with `pio run` before opening a pull request, and keep each service in its own extension folder. See [`CONTRIBUTING.md`](CONTRIBUTING.md).

## Built with Claude

This project is built in collaboration with [Claude](https://claude.com) (Anthropic), through Claude Code. Claude and the maintainer worked together on the Maintenance shutdown and reboot, the guided and manual Wi-Fi setup, the WireGuard client, the Lab fan curve editor, Esc-to-menu navigation, and this README and logo. The commits made with Claude carry a `Co-authored-by` trailer, and [`AGENTS.md`](AGENTS.md) tells coding agents how to work in this repository.

## License and credits

[MIT](LICENSE). The WireGuard support builds on [`esp_wireguard`](https://github.com/trombik/esp_wireguard) (BSD-3-Clause, vendored with local changes documented in `src/extensions/wireguard/esp_wireguard/README.md`). The logo wordmark is set in [JetBrains Mono](https://www.jetbrains.com/lp/mono/) (SIL Open Font License), converted to outlines.
