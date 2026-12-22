# Plan: status LED in the lit user button (M9)

**Status:** planned, not implemented. The enclosure side (wall pocket, wire slot, light-pipe plunger, test slices)
is in `hardware/enclosure/`. Written 2026-12-15 at the human's request.

**Hardware check, 2026-12-21** (`pio run -e esp32-ledtest -t upload`, `firmware/src/ledtest/`): the KB003 works with
data on GPIO32 and a 5 V supply, taking the ESP32's 3.3 V data directly, and the lit button is the user button on
GPIO34. That answers questions 1–3 below. Still open: where 5 V comes from on PoE, and the final connector (see the
enclosure README).

## Goal
The user button on the lid (GPIO34) doubles as a status light. A Bambu Lab WS2812 RGB LED (KB003) sits in a
pocket in the base's right wall and shines into the PLP5 light pipe that serves as the button plunger. The colour
shows the bridge's state at a glance, with no HA needed.

## Hardware questions (human, before any firmware)
Each answer goes in `docs/rnet-notes.md` (or §2 of SPEC, for wiring) and becomes a named constant in `config.h`.

1. **Wire functions.** Which KB003 wire is VDD, GND, DIN and DOUT. Check Bambu's KB003 documentation and/or use a
   meter. Don't go by colour.
2. **Supply voltage.** 3.3 V or 5 V? At 5 V, a WS2812's data input needs about 3.5 V for a high bit, so the
   ESP32's 3.3 V output is marginal. Either run the LED from 3.3 V (try this first: most WS2812s work at 3.3 V
   with slightly dimmer blue), or add a level shifter / a diode drop on VDD. Where does 5 V come from on the
   ESP32-POE-ISO when it runs on PoE? Check the Olimex schematic. The UEXT has only 3.3 V.
3. **Data GPIO.** It must be output-capable, not a strapping pin that a WS2812 could pull the wrong way at boot,
   and not used by Ethernet (§2.2) or UART1 (GPIO4/36). Pick it from the Olimex Rev O schematic and EXT header
   pinout, then confirm it on the board. Don't take a pin from this plan without checking it.
4. **Connector.** The KB003's wires are very fine (0.67 mm bundle) and end in a 0.8 mm IDC 4-pin plug, which does
   not fit the board's 2.54 mm header. Options:
   - **(a)** cut the plug off and crimp Dupont pins (or solder to a short 2.54 mm pigtail, with heat-shrink),
   - **(b)** an IDC 0.8 mm → 2.54 mm adapter,
   - **(c)** the WS2812 LED hub the human has. It probably gives the KB003 a mating socket and a larger connector
     on the other side. To use it inside the case it needs a mount. **Needed: the hub's size (L × W × H), its
     connectors, and where its cable exits.** There is open space above the MOD-RS232 and beside the ESP32 module,
     but this has to be checked against the hub's size.
5. **Wire exit point on the LED board** → `wire_exit_offset` in `rnet-bridge.scad` (see the enclosure README).

## Test hardware
A second board means LED work never touches the bridge that runs the house.

- **Recommended: a second Olimex ESP32-POE-ISO (WROOM).** Same pins, same Ethernet, so the `esp32` env runs on
  it unchanged, and it doubles as a spare for the bridge. Without a MOD-RS232 and controller, the engine shows
  the link as down, which is one of the LED states to test anyway. A MOD-RS232 loopback plug (DB9 pins 2–3
  shorted) gives a "serial alive" test without a controller.
- *Alternative:* any ESP32 dev board. It's cheaper, but has no Ethernet, so it needs its own env and pin map, and the
  network states can only be tested over Wi-Fi.

## Firmware design
Follows the golden rules: no blocking in the main loop, pure logic in `lib/`, no new config apart from network
settings.

- **`lib/bridge/status_led.{h,cpp}`** — pure C++. Input: a snapshot of state (network mode, portal active,
  controller link up/down, API clients connected, OTA in progress, identify request) and `now_ms`. Output: the
  colour (RGB) to show. Patterns (steady, slow blink, fast blink, breathe) come from `now_ms`, never from
  `delay()`. Native unit tests cover every state → colour/pattern rule and the pattern timing.
- **`src/platform/rgb_led.{h,cpp}`** — writes one pixel using the Arduino core's RMT-based `rgbLedWrite()` (core
  3.x). It writes only when the colour changes, and at most every 20 ms. One WS2812 frame is about 30 µs, so
  this doesn't count as blocking.
- **Button (GPIO34):** no change in this milestone. The button's existing role (if any) stays as it is.
  Giving it a function (e.g. a long press for the Wi-Fi portal) is a separate decision.

### Proposed colours (for the human to change)
| State | LED |
|---|---|
| Booting | white, steady |
| Wi-Fi portal open (no network configured) | blue, slow blink |
| Network up, controller link down | amber, slow blink |
| Network up, link up, no API client | green, slow breathe |
| Normal (link up, HA connected) | green, dim steady, or off (decide: some people want no light in a rack) |
| OTA in progress | purple, fast blink |
| Identify (from HA, optional) | white, fast blink for 10 s |

### API (optional, decide before building)
Brightness or on/off from HA, and an "Identify" button, need a new WebSocket command. That's a `docs/protocol.md`
change, done in one change with the firmware, the integration and `fake_bridge.py` (golden rule 1). It's additive, so
no `proto` bump. Brightness is a runtime setting pushed by HA, not stored in the firmware, which keeps the
firmware config-free (rule 4). Without the API, the LED is fixed: green-dim when normal.

## Steps
1. Hardware questions 1–5 answered; LED lit from the second board with a 10-line sketch (no repo change).
2. `status_led` logic + native tests.
3. Platform driver, wired into `main.cpp`; check every state on the second board (unplug Ethernet, no controller,
   portal, OTA).
4. Optional API + HA entities (`light` or `number` for brightness, `button` for identify).
5. Install in the bridge; check the light through the pipe in the printed case.
