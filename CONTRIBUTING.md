# Contributing

Thanks for contributing to Cardputer Homelab Control.

## What goes where

- **This repository** is the shell: Wi-Fi and its setup, the home carousel, Settings, the UI toolkit, the extension contract and the file-app loader.
- **[cardputer-homelab-extensions](https://github.com/MikeCoder96/cardputer-homelab-extensions)** holds every service and file app. New services, API support and example apps belong there; see its `CONTRIBUTING.md`.

## Before opening a pull request

- Build the firmware with `pio run`.
- Keep `include/secrets.h` local; never commit Wi-Fi credentials, API keys, tokens, or service passwords.
- Do not add service-specific code to the shell. If an extension needs something from it, add a generic hook to the contract.
- Changing what extensions build against (`include/extensions/framework/`, `include/app/host.h`, `include/ui/ui.h`) can break them. If it does, bump `HOMELAB_EXTENSION_API` and say so in the pull request.
- Explain hardware-specific behavior that was tested and the Cardputer model used.

## Pull requests

Include:

- What changed and why.
- Build result.
- Device test result, or state that hardware testing was not available.
- Screenshots for display or navigation changes.
- Any migration or configuration step required by users.

Keep pull requests focused. Do not bundle formatting-only changes with behavior changes.
