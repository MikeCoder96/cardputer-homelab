# Instructions for AI agents

This repository is the PlatformIO firmware shell for an M5Stack Cardputer (ESP32-S3, 240x135 display) that controls a local homelab. It holds Wi-Fi and its setup, the home carousel, Settings, the UI toolkit, the extension contract and the loader for JSON file apps. **It contains no service.** Every service and app lives in [`cardputer-homelab-extensions`](https://github.com/MikeCoder96/cardputer-homelab-extensions), which the build pulls in through `lib_deps`.

| You are asked to | Work in | Guide |
| --- | --- | --- |
| Add or change a service (Proxmox, a new API, a custom screen, actions) | The extensions repository, as a compiled extension | Its `README.md#create-an-extension` and `AGENTS.md` |
| Add or change a read-only dashboard for an HTTP JSON API | The extensions repository, as a file app | Its `apps/README.md` |
| Change the shell, Settings, Wi-Fi setup, UI toolkit, `host::` services or the extension contract | This repository | Below |

Do not add a service here. Do not add service-specific branches to the shell: if an extension needs something from the shell, add a generic hook to `ServiceExtension` (the optional `draw_header_badge` and `boot_wait` are examples) and use it from the extension.

## Changing the extension contract

`include/extensions/framework/service_extension.h`, `settings_extension.h`, `extension_registry.h`, `include/app/host.h` and `include/ui/ui.h` are the API extensions build against.

- Adding an optional field at the end of `ServiceExtension` is compatible: existing aggregate initializers leave it null.
- Anything that breaks an extension (renamed or removed symbols, changed signatures or semantics) bumps `HOMELAB_EXTENSION_API` in `service_extension.h`. The extensions library checks it at compile time, so it needs a matching release; tell the user.
- Keep the extension guide in the extensions repository in step with the contract.

## Build and test

- Build with `pio run` after every change. To test against local extensions, set `lib_deps` to `symlink://../cardputer-homelab-extensions` temporarily; do not commit that.
- Flash with `pio run -t upload` only when the user asks, and report the command and its result.
- Do not claim on-device behavior from a compile alone.

## Repository rules

- Never print, paste or commit values from `include/secrets.h`. Add placeholders only to `include/secrets.example.h`. `data/apps/*` holds installed file apps with local addresses and is git-ignored.
- The device works on the local network only. Do not add cloud services.
- Keep the documentation synchronized with the code.
