# Service extensions

There are two ways to add an app to the home carousel:

| | File app | Compiled extension |
| --- | --- | --- |
| What you write | One JSON file | A C++ module in its own folder |
| Install | Copy to the SD card or `data/apps/`; no rebuild | Drop the folder in `src/extensions/` and rebuild |
| Capabilities | Read-only dashboards for HTTP JSON APIs | Anything: custom screens, protocols, confirmed actions |
| Guide | [`apps/README.md`](../apps/README.md) | This file |

Every compiled service, including Proxmox, OPNsense, OpenMediaVault, NUT, and Settings, implements the `ServiceExtension` contract in `include/extensions/framework/service_extension.h` and registers itself; file apps are loaded at boot and registered the same way.

The shell in `src/main.cpp` owns Wi-Fi, the first-boot wizard, the home carousel, keyboard translation, and the shared confirmation dialog. Extensions own their screens, state, network requests, and settings fields.

`src/extensions/nut/` is the smallest complete reference: a read-only NUT UPS dashboard with automatic UPS-name discovery and three settings fields. `src/extensions/proxmox/` shows multi-screen navigation and confirmed actions.

## Add an extension

1. Create the module files:

   ```text
   include/extensions/<id>/<id>_extension.h
   src/extensions/<id>/<id>_extension.cpp
   ```

2. Keep all service state, network requests, parsing, drawing, and settings storage in that module. Use a unique `Preferences` namespace such as `<id>`.
3. Implement the descriptor fields:

   | Field | Requirement |
   | --- | --- |
   | `name` | Carousel title. Keep it short enough for the 168 px carousel card. |
   | `shortcut` | Lowercase home-screen key. Must be unique. |
   | `accent` | Service color, built with `ui::rgb(r, g, b)`. |
   | `status()` | Return a `ServiceStatus`. Network services should return `network_service_status(checked, online)`. |
   | `draw_logo(gfx, x, y)` | Draw the logo inside the 64x64 box at `(x, y)` on `gfx`. Do not clear or present. |
   | `initialize()` | Optional. Refresh cached data once after Wi-Fi connects. Runs on a background task while the shell keeps drawing, so it must not draw or touch other extensions' state. The shell calls only `status()` on the extension while it runs, and `open()` waits for it. Keep it bounded. |
   | `open()` | Reset the extension to its first screen. Refresh only when there is no cached data. Do not draw the final frame; the host calls `draw()`. |
   | `draw()` | Render the current screen into `ui::gfx()` with the `ui::` widgets, then call `ui::present()`. |
   | `handle_key(key)` | Return `true` when the key was consumed; the host then calls `draw()`. Return `false` for an unhandled `ext_key::kLeft` on the first screen to return home. |
   | `settings_provider` | Optional. Fill `ExtensionSettingField` entries and return the count; return `0` if `capacity` is insufficient. |
   | `tick()` | Optional. Called every Home-refresh interval (Settings, 1-60 s) while the extension's screen is open; refresh live data and return `true` to redraw. Use short HTTP timeouts so the keyboard stays responsive. |

4. Export the descriptor and register it at the end of the `.cpp` file. No other file changes:

   ```cpp
   // include/extensions/my_service/my_service_extension.h
   namespace my_service_extension {
   extern const ServiceExtension extension;
   }

   // src/extensions/my_service/my_service_extension.cpp
   #include "extensions/framework/extension_registry.h"

   namespace my_service_extension {
   // ... callbacks ...
   const ServiceExtension extension = {"MY SERVICE", 'y', ui::rgb(0, 160, 255), status,
                                       draw_logo, initialize, open, draw, handle_key,
                                       settings_provider};
   HOMELAB_REGISTER_EXTENSION(extension, 50)
   }  // namespace my_service_extension
   ```

5. The second argument of `HOMELAB_REGISTER_EXTENSION` is the carousel order: built-ins use 10 (Proxmox), 20 (OPNsense), 30 (OpenMediaVault), 40 (NUT), 45 (Maintenance), 50 (LED strip), 55 (Lab fan), file apps default to 100, and Settings is 1000. Equal orders sort by name. Keep extensions under `src/`; code in `lib/` is linked as an archive and its registration would be dropped.
6. Add static endpoints or immutable API credentials to `include/secrets.example.h` placeholders and the ignored `include/secrets.h`. Runtime-editable values belong in NVS through `settings_provider`.
7. Build before flashing:

   ```sh
   pio run
   ```

## Keys

The host normalizes input before calling `handle_key`:

| Physical input | Key code |
| --- | --- |
| Fn arrows, `;` `.` `,` `/` | `ext_key::kUp`, `kDown`, `kLeft`, `kRight` |
| `B`, Backspace, Left | `ext_key::kLeft` (back one level inside your screen; if you do not handle it, nothing happens) |
| Esc (top-left key; plain outside text entry, Fn while typing) | `ext_key::kEscape`: if `handle_key` returns false, the host returns to the home carousel, so most extensions need no code for it. Handle it only to do something first (Settings cancels an edit) |
| Enter | `ext_key::kEnter` |
| Letters and digits | Lowercase character |

For text entry, call `host::set_text_input(true)`. The extension then receives raw typed characters, Backspace as `ext_key::kBackspace`, and only the Fn arrows and Enter as navigation codes. Call `host::set_text_input(false)` when editing ends.

## Drawing

Use `include/ui/ui.h` instead of drawing directly to `M5Cardputer.Display`. All frames render off-screen and are pushed once, which prevents flicker.

- Layout grid: 240x135, header `0-21`, content `ui::kContentTop` to `ui::kContentBottom`, footer from `ui::kFooterTop`, side margin `ui::kMargin`.
- Fonts: `ui::font_title()` for headers, `ui::font_body()` for primary values, `ui::font_small()` for labels.
- Palette: `ui::color::*` plus the extension accent. Use `ui::level_color()`, `ui::state_color()`, and `ui::temperature_color()` for semantic colors.
- Widgets: `header`, `header_pill`, `header_counter`, `footer`, `card`, `tile`, `metric`, `bar`, `slider`, `ring`, `button`, `row_highlight`, `scrollbar`, `banner`, `message`, and `input_box`.
- Before a blocking request, call `ui::loading(title, accent, detail)` so the user sees progress.
- Truncate with `ui::fit(text, max_width, font)`; never let text overflow its column.

## Confirmations

Destructive actions must use `host::confirm({title, subject, detail, action_label, on_confirm})`. The host draws the dialog, handles `Y`/`N`, runs `on_confirm` after `Y`, and redraws the extension.

## Settings fields

`ExtensionSettingField` contains a category, label, secret flag, read-only flag, and read/write callbacks. The callbacks must use the extension's own storage. The host discovers fields from the registry; do not modify the Settings screen for service-specific fields.

Use `read_only = true` for endpoint/auth-source information compiled from `include/secrets.h`. Use `secret = true` for passwords or tokens: they show as `********` in the list and are masked while typed. Add `reveal_when_editing = true` (the last member, after the four slider members, which can be `0, 0, 0, nullptr`) to show the text while it is being edited, for a secret that is easy to mistype; the list still masks it. Validate ports, intervals, and enum values before storing them.

Numeric fields can be sliders: set `min`, `max`, `step`, and an optional `unit` (for example `" s"` or `"%"`). The Settings screen then edits the field with Left/Right (Up/Down move five steps), writes each value live through `write()` for instant preview, and restores the original value on cancel. Omit these four members for text fields.

Fixed choices (an on/off switch, a mode) use the last two members, `choices` and `choice_count`: for example `{"WIREGUARD", "VPN", false, false, read, write, 0, 0, 0, nullptr, false, kOnOff, 2}` with `const char* const kOnOff[] = {"Off", "On"}`. The list shows the chosen label, Left/Right pick another, and Enter calls `write()` once with the choice index as text (`"0"`, `"1"`); `read()` returns the index the same way. Esc cancels without writing.

## Background extensions

An extension that only needs settings fields and a task of its own (WireGuard) registers with `HOMELAB_REGISTER_BACKGROUND_EXTENSION(extension)` instead of `HOMELAB_REGISTER_EXTENSION`. It gets no carousel entry, shortcut, or screens, so `draw`, `open`, `handle_key`, `tick`, `status`, and `draw_logo` stay `nullptr`. The shell calls `initialize()` once at boot, before Wi-Fi is up, so start your task there and let it wait for Wi-Fi itself; its `settings_provider` fields appear in Settings after the carousel services'. If the shell needs to show something about it (the VPN icon), expose a small header such as `include/extensions/wireguard/wireguard_extension.h`.

## Runtime rules

- The firmware operates on the local Wi-Fi network. Do not add a cloud fallback. WireGuard is an optional background extension that is off until switched on in Settings; no other extension may depend on it.
- Do not block indefinitely in `initialize()`, `open()`, or key handlers. Network calls need timeouts and failure text.
- A failed request must keep a usable screen with a retry path (`ui::message` plus an `R` hint).
- Avoid heap-heavy polling or large response buffers on the ESP32.
- Keep extensions independent. A service must not reach into another service's private state.

## Instructions for AI agents

When modifying this repository as an AI agent:

1. Read this file, `include/extensions/framework/service_extension.h`, `include/app/host.h`, `include/ui/ui.h`, and the NUT implementation before changing architecture.
2. Prefer a file app (`apps/README.md`) when the service is a read-only HTTP JSON dashboard; write a compiled extension only for actions, custom protocols, or custom screens.
3. Inspect existing extensions before changing a callback signature. Preserve the host contract.
4. Put new compiled service code only in its own `include/extensions/<id>/` and `src/extensions/<id>/` folders and register it with `HOMELAB_REGISTER_EXTENSION`. Do not edit the shell to add a service.
5. Reuse the `ui::` widgets, palette, and grid. Do not create a second settings system, a service-specific home-menu switch, or a custom confirmation dialog.
6. Never invent credentials, commit `include/secrets.h` or `data/apps/*`, or print secret values. Add placeholders only to `include/secrets.example.h` and `apps/examples/`.
7. Handle Wi-Fi loss, HTTP/auth errors, malformed responses, empty lists, and timeouts without crashing or leaving the display blank.
8. After implementation, run `pio run`. Flash only when explicitly requested and report the exact command and result. Do not claim hardware behavior from a compile alone.
9. Keep documentation synchronized with the contracts.

Registration happens at static initialization: each module adds its descriptor to a fixed, zero-initialized table, and the shell sorts the table once at boot after loading file apps. Native code cannot be loaded from storage at runtime on the ESP32, which is why file apps are declarative JSON.
