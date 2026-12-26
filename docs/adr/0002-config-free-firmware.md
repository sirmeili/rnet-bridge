# The firmware is config-free; names and enablement live in Home Assistant

The firmware stores network settings only: hostname, Wi-Fi, API token and OTA password. It always models all six zones
and reports zones and sources by number, not by name. Which zones and sources are enabled, and what they are called,
is set in the Home Assistant integration, so renaming a zone or enabling another one never needs a reflash.

## Consequences

The bridge doesn't know which zones are enabled, so it polls all six all the time. That is cheap.
