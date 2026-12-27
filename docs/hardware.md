# Hardware

How to build and wire the bridge: an ESP32 board and an RS-232 module that plug together, and one cable to the
Russound controller. What was tested on real hardware, with the evidence, is in [`rnet-notes.md`](rnet-notes.md).
A 3D-printable case is in [`hardware/enclosure/`](../hardware/enclosure/).

## Parts

| Part | Notes |
|---|---|
| Olimex **ESP32-POE-ISO** (WROOM, **not** WROVER) | ESP32-D0WD, 4 MB flash, CH340 USB-serial, Ethernet and isolated PoE. PlatformIO board `esp32-poe-iso` |
| Olimex **MOD-RS232** | MAX3232 at 3.3 V, **female** DB9. Plugs into the board's UEXT connector |
| UEXT 10-pin IDC cable | If the MOD-RS232 doesn't come with one |
| DB9 **male-to-male null-modem** cable | 2↔3 crossed, 5↔5. Extra handshake wires do no harm (see [below](#cable-to-the-controller)) |
| WS2812 RGB LED (optional) | The [status light](#status-light-optional). Bambu Lab KB003 fits the case |
| Power | PoE (802.3af) from the switch, or USB during development |

### Why this exact board

- **ISO:** the board's ground is tied to the controller's through RS-232 and, during development, to a PC's through
  USB. On the non-ISO board, PoE power isn't isolated from those grounds.
- **WROOM:** WROVER modules use GPIO16 and GPIO17 for PSRAM, and GPIO17 is the Ethernet clock on this board. The
  firmware doesn't need PSRAM: it uses well under 100 KB of the 320 KB of RAM.

[ADR 0006](adr/0006-olimex-esp32-poe-iso-ethernet-first.md) has the decision and the boards it replaced.

## UEXT wiring

The MOD-RS232 plugs into the board's UEXT connector, so there are no loose wires. Checked against the Olimex
schematics (ESP32-POE-ISO Rev O, MOD-RS232 Rev A):

| UEXT pin | ESP32-POE-ISO | MOD-RS232 | Notes |
|---|---|---|---|
| 1 | +3.3 V | VCC | The MAX3232 runs at 3.3 V |
| 2 | GND | GND | |
| 3 | **GPIO4** (U1TXD) | TXD → MAX3232 T1IN | ESP32 transmit. Needs the MOD-RS232 jumper `3_TX` closed (default) |
| 4 | **GPIO36** (U1RXD) | RXD ← MAX3232 R1OUT (330 Ω) | ESP32 receive. Needs the jumper `4_RX` closed (default). The board adds a Schottky diode and a 10 kΩ pull-up |

The firmware uses hardware UART1 on these pins (`firmware/include/config.h`). GPIO36 is input-only, so TX and RX
can't be swapped in firmware.

## Reserved pins

Ethernet uses these. Don't use them for anything else:

| Pin | Use |
|---|---|
| GPIO17 | 50 MHz RMII clock **output** (`ETH_CLOCK_GPIO17_OUT`) |
| GPIO12 | PHY power |
| GPIO23 | MDC |
| GPIO18 | MDIO |
| GPIO19, 21, 22, 25, 26, 27 | RMII data, fixed by the ESP32 |

The PHY is a LAN8720 at address 0. Per Olimex, keep it powered off (GPIO12 low) until the clock on GPIO17 is running.

Also in use or unavailable:

- GPIO4 and GPIO36: the RS-232 UART (above).
- GPIO16: not available, like GPIO17.
- GPIO32: the status light's data line ([below](#status-light-optional)).
- GPIO34: the board's user button. Input-only, pulled up on the board, low when pressed.

## Status light (optional)

One WS2812 LED behind the user button. The firmware always drives it, so there is nothing to set, and the bridge
works the same without it. What the colours mean is in the [README](../README.md#status-light).

| LED | ESP32-POE-ISO | Notes |
|---|---|---|
| Power | 5V | |
| GND | GND | |
| Data in | **GPIO32** | 3.3 V data, `kStatusLightPin` in `firmware/include/config.h` |
| Data out | not connected | |

Identify the LED's wires from its documentation or with a meter, not by colour. This was tested on 2026-12-21 with the
LED test firmware (`pio run -e esp32-ledtest`). 3.3 V data is below the WS2812's specification at 5 V (0.7 × VDD), so
if the LED ever glitches, power it from 3.3 V or add a level shifter. Fitting it in the case is covered in the
[enclosure README](../hardware/enclosure/README.md#lit-button-led-kb003).

## Cable to the controller

| DB9 pin | Controller (female) | MOD-RS232 (female) |
|---|---|---|
| 2 | Transmit | Transmit (MAX3232 T1OUT) |
| 3 | Receive | Receive (MAX3232 R1IN) |
| 5 | Ground | Ground |

Both ends are wired as DCE and transmit on pin 2. A straight cable would join the two transmitters, so the cable
must be a **null-modem** one, with 2 and 3 crossed. Both connectors are female, so it must be male-to-male. The
controller leaves pins 1, 4, 6, 7, 8 and 9 unconnected, so a "full handshake" null-modem cable works as well as a
3-wire one.

A straight cable is right for a DTE device, such as a serial-to-network adapter with a male DB9. Don't reuse
that cable here.

**Optional check:** with each device powered, measure DB9 pins 2 and 3 against pin 5. The transmit pin idles at
roughly −5 to −9 V, and the receive pin reads near 0 V.

**One client only.** Only one device can use the controller's RS-232 port. Disconnect any serial-to-network
adapter, and remove or disable Home Assistant's built-in `russound_rnet` integration.

## Serial settings

19200 baud, 8 data bits, no parity, 1 stop bit, no flow control.
