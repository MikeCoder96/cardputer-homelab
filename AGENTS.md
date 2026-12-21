# Instructions for AI agents

This repository is PlatformIO firmware for an M5Stack Cardputer (ESP32-S3, 240x135 display) that controls a local homelab. Users add services ("apps") to the home carousel in one of two ways. Choose the right one before writing anything.

| Need | Build | Guide |
| --- | --- | --- |
| Read-only dashboard from an HTTP GET JSON API (status, counters, usage, lists) | **File app**: one JSON file, no firmware rebuild | [`apps/README.md`](apps/README.md), [`apps/app.schema.json`](apps/app.schema.json) |
| Actions (start, stop, toggle), POST or session logins, non-JSON protocols, custom screens | **Compiled extension**: a C++ module in `src/extensions/<id>/` | [`extensions/README.md`](extensions/README.md) |

## Creating a file app

1. Read `apps/README.md` and `apps/app.schema.json`. Use `apps/examples/*.json` as templates.
2. Get real JSON responses for the endpoints you plan to use, either from the user or with `curl` if you have network access to the service. Do not guess field names.
3. Write the app to `data/apps/<id>.json` for internal flash, or tell the user to copy it to `/apps/` on the SD card. Address-free reusable versions belong in `apps/examples/`.
4. Validate it, and preview it whenever possible:

   ```sh
   python3 tools/validate_app.py data/apps/<id>.json
   python3 tools/validate_app.py data/apps/<id>.json --sample stats=stats.json
   python3 tools/validate_app.py data/apps/<id>.json --fetch --set api_key=...
   ```

   Fix every error. Treat "does not fit on screen" and "path is not present" warnings as bugs.
5. Install it: `pio run -t uploadfs` writes `data/apps/` to the Cardputer. A firmware rebuild is not needed.
6. Tell the user which Settings fields to fill in on the device.

Credentials never go in the JSON file. Declare a `settings` entry with `"secret": true` and reference it as `{key}`. `data/apps/*` is git-ignored because installed apps contain local addresses; do not commit those files.

## Creating a compiled extension

Follow [`extensions/README.md`](extensions/README.md):

- Create `include/extensions/<id>/<id>_extension.h` and `src/extensions/<id>/<id>_extension.cpp`.
- Implement `ServiceExtension`.
- Register it with `HOMELAB_REGISTER_EXTENSION(extension, order)` at the end of the `.cpp` file.
- Draw only with the `ui::` toolkit (`include/ui/ui.h`).
- Use `host::confirm` for destructive actions.
- Do not edit `src/main.cpp`, the Settings screen, or other extensions to add a service.

## Repository rules

- Build with `pio run` after every firmware change. Flash with `pio run -t upload` only when the user asks, and report the command and its result.
- Do not claim on-device behavior from a compile alone.
- Never print, paste, or commit values from `include/secrets.h`. Add placeholders only to `include/secrets.example.h`.
- The device works on the local network only. Do not add cloud services or WireGuard.
