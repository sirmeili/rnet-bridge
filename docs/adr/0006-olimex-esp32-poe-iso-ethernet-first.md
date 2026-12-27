# Olimex ESP32-POE-ISO (WROOM), with Ethernet first and Wi-Fi as fallback

The bridge runs on an Olimex ESP32-POE-ISO with a MOD-RS232 module, decided on 2026-10-24. It replaced an ESP32 D1
Mini with a generic MAX3232 module because it needs no soldering, plugs together, and offers wired Ethernet and PoE.
Ethernet is the primary network interface and needs no setup. Wi-Fi is the fallback, decided on 2026-11-02.

Only this variant will do:

- **ISO**, because the board's ground is tied to the controller's through RS-232 and to a PC's through USB. On the
  non-ISO board, PoE power isn't isolated from those grounds.
- **WROOM**, because WROVER modules use GPIO16 and GPIO17 for PSRAM, and GPIO17 is the Ethernet clock. The firmware
  doesn't need PSRAM.

## Considered options

- **ESP32 D1 Mini with a MAX3232 module:** the first choice, replaced for the reasons above.
- **ESP8266:** ruled out. It has only one full UART, and USB already uses it.

## Consequences

- The bridge serves on one interface at a time, and Ethernet wins whenever it has an address. The address changes
  when it switches, so the integration has to follow it over mDNS.
- The serial pins are fixed by the board. [`docs/hardware.md`](../hardware.md) has the wiring and the reserved pins.
