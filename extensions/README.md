# Service extensions

This firmware is a compile-time extension host. A service is a small module under `src/extensions/<id>/` with a matching public header under `include/extensions/<id>/`. The home carousel, initialization pass, service status, selection, and Settings screen consume the common `ServiceExtension` contract.

`src/extensions/nut/` is the reference implementation. It provides a read-only NUT UPS dashboard, automatic UPS-name discovery when the name is blank, and three settings fields.

## Add an extension

1. Create the module folders and files:

   ```text
   include/extensions/<id>/<id>_extension.h
   src/extensions/<id>/<id>_extension.cpp
   ```

2. Put all service state, network requests, parsing, drawing, and settings storage in that module. Use a unique `Preferences` namespace such as `<id>`.
3. Implement these callbacks:

   | Callback | Requirement |
   | --- | --- |
   | `status()` | Return a short stable label such as `ONLINE`, `OFFLINE`, or `NOT CHECKED`. |
   | `status_color()` | Return a TFT color matching the status. |
   | `draw_logo()` | Draw the logo inside the current carousel card; do not clear the screen. |
   | `initialize()` | Refresh cached service data once after Wi-Fi connects. Keep it bounded and return. |
   | `open()` | Refresh or use cached data, then draw the service screen. |
   | `settings_provider()` | Fill `ExtensionSettingField` entries and return the count; return `0` if `capacity` is insufficient. |
   | `draw()` | Draw the service-owned screen when `owns_screen` is `true`. |
   | `handle_key()` | Handle only keys owned by the extension, such as `r` for refresh. |

4. Export one `ServiceExtension` descriptor from the module:

   ```cpp
   namespace my_extension {
   extern const ServiceExtension extension;
   }
   ```

5. Add one entry to `src/extensions/extension_registry.cpp`. Use `nullptr` for callbacks that do not apply. Set `owns_screen` to `true` when the extension owns its event loop screen; otherwise the common host displays the extension's status text.
6. Add static endpoints or immutable API credentials to the appropriate ignored configuration header. Never put secrets in source, documentation, screenshots, or commits. Runtime-editable values belong in NVS through `settings_provider()`.
7. Build before flashing:

   ```sh
   pio run
   ```

## Settings fields

`ExtensionSettingField` contains a category, label, secret flag, read-only flag, and read/write callbacks. The callbacks must use the extension's own storage. Do not modify the core Settings screen to add service-specific fields; the host discovers them from the registry.

Use `read_only = true` for endpoint/auth-source information that is compiled into `include/secrets.h`. Use `secret = true` for passwords or tokens. Keep writes bounded and validate ports, intervals, and enum values before storing them.

## Runtime rules

- The firmware operates on the local Wi-Fi network. Do not add a cloud fallback or WireGuard dependency.
- Do not block indefinitely in `initialize()`, `open()`, or key handlers. Network calls need timeouts and failure text.
- A failed request must preserve a usable screen and expose a retry path.
- Avoid heap-heavy polling or large response buffers on the ESP32.
- Do not duplicate home-carousel navigation, Settings navigation, Wi-Fi handling, or confirmation dialogs in an extension.
- Use the existing display orientation, keyboard conventions, and colors.
- Keep extensions independent. A service must not reach into another service's private state.

## Instructions for AI agents

When modifying this repository as an AI agent:

1. Read this file, `include/extensions/framework/service_extension.h`, `include/extensions/framework/settings_extension.h`, and the NUT implementation before changing architecture.
2. Inspect existing callers and registry entries before changing a callback signature. Preserve the common host contract.
3. Put new service code only in its own `include/extensions/<id>/` and `src/extensions/<id>/` folders, then make the smallest registry change in `src/extensions/extension_registry.cpp`.
4. Reuse existing HTTP, Wi-Fi, Preferences, display, and keyboard patterns. Do not create a second settings system or a service-specific home-menu switch.
5. Never invent credentials, commit `include/secrets.h`, or print secret values. Add placeholders only to `include/secrets.example.h` when needed.
6. Handle Wi-Fi loss, HTTP/auth errors, malformed responses, empty lists, and timeouts without crashing or leaving the display blank.
7. After implementation, run `pio run`. For device-facing behavior, flash only when explicitly requested and report the exact command/result. Do not claim hardware behavior from a compile alone.
8. Keep documentation and registry entries synchronized. Remove obsolete service-specific branches after migrating to the extension contract.

The registry is explicit by design: Arduino/PlatformIO does not safely discover arbitrary source folders at runtime. One descriptor entry is the predictable, reviewable integration point for each extension.
