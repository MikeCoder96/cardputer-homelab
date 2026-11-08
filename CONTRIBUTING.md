# Contributing

Thanks for contributing to Cardputer Homelab Control.

## Before opening a pull request

- Build the firmware with `pio run`.
- Keep `include/secrets.h` local; never commit Wi-Fi credentials, API keys, tokens, or service passwords.
- Keep service code in its own `include/extensions/<id>/` and `src/extensions/<id>/` folders.
- Register new services in `src/extensions/extension_registry.cpp`.
- Update `extensions/README.md` when changing the extension contract.
- Explain hardware-specific behavior that was tested and the Cardputer model used.

## Extension changes

Read [`extensions/README.md`](extensions/README.md) first. New extensions should use the existing `ServiceExtension` and `ExtensionSettingField` contracts rather than adding service-specific branches to the core UI.

## Pull requests

Include:

- What changed and why.
- Build result.
- Device test result, or state that hardware testing was not available.
- Screenshots for display or navigation changes.
- Any migration or configuration step required by users.

Keep pull requests focused. Do not bundle formatting-only changes with behavior changes.
