# C++ rather than Rust for the firmware, for now

The firmware is C++ on the Arduino framework, built with PlatformIO. The maintainer believes C++ has better support
on ESP32 devices. A Rust port was researched and deferred on 2026-10-21. This is provisional: a move to Rust later
is possible.

## Considered options

- **Rust:** C++ had ready-made libraries for the Wi-Fi setup portal, the web server and over-the-air updates. Rust
  needed a custom portal, a change to the firmware upload format, a workaround for the WebSocket heartbeat, and a
  heavier toolchain.
- **ESPHome:** not used. The firmware is a standalone Arduino project.
