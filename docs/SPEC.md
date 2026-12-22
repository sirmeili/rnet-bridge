# RNET Bridge — Project Specification

**Status:** v1 specification
**Target hardware:** Russound CAA6.6 (should work with other RNET controllers: CAS44, CAM6.6, CAV6.6)
**Deliverables:** ESP32 firmware + Home Assistant custom integration (HACS-ready), in one monorepo

---

## 1. Overview

Russound CAA-series controllers expose an RS-232 port that speaks the RNET™ protocol. Today, the
controller reaches Home Assistant through a Moxa NPort serial-to-IP converter and the core
`russound_rnet` integration. That setup is unreliable and exposes only a subset of features
(no bass, treble, balance, loudness, or turn-on volume).

This project replaces it with two pieces:

1. **Firmware** for an Olimex ESP32-POE-ISO + MOD-RS232 plugged directly into the controller's DB9 port. The
   firmware owns all RNET timing (framing, escaping, checksums, handshake ACKs, pacing, retries,
   polling). It keeps a live model of zone state and exposes that state over a **WebSocket/JSON API**
   on the LAN. It advertises itself over **mDNS/zeroconf**.
2. **A Home Assistant custom integration** that discovers the bridge and creates one device per zone.
   Each zone device gets a real `media_player` (power, volume, mute, source select) plus configuration
   entities for tone and turn-on volume. A parent controller device holds the global controls.

Design principle: **the firmware is generic and config-free** apart from network settings. It always
models all 6 zones and reports raw zone and source numbers. All naming, enabling of zones/sources, and
presentation live in the HA integration's config flow and options flow. No reflash is needed to rename
a zone or enable zone 5.

### 1.1 Goals (v1)
- Reliable, low-latency control and state sync for one RNET controller with up to 6 zones and 6 sources.
- Per-zone: power, source, volume (set/step), mute (emulated), bass, treble, balance, loudness, turn-on volume.
- Global: All Zones On, All Zones Off, Resync.
- State changes made at a keypad show up in HA within a few seconds.
- Zero-config discovery in HA. Ethernet (PoE) networking with Wi-Fi fallback; Wi-Fi provisioning via captive
  portal. OTA firmware updates.
- Users choose which zones and sources are enabled, and their names, in the HA UI.
- Integration is structured so it can be published on HACS.

### 1.2 Non-goals (v1) — candidate future work
- Pushing text to keypad displays (protocol §9).
- Source control / keypad button events to sources (play, next, etc.; protocol §6.2).
- Multiple linked controllers (protocol supports up to 6; design should not preclude it).
- Do Not Disturb, Party Mode, Background Color. Per the protocol's feature table these are not
  supported on the CAA6.6, and all-zone-info marks Party/DND as unavailable on CAS44/CAA66.
- Getting the integration into HA core (that would require publishing the client as a PyPI library).

---

## 2. Hardware

### 2.1 Bill of materials (v1)
| Part | Notes |
|---|---|
| Olimex **ESP32-POE-ISO** (WROOM, **not** the WROVER variant) | ESP32-D0WD, 4 MB flash, CH340 USB-serial, Ethernet + isolated PoE. PlatformIO board: `esp32-poe-iso` |
| Olimex **MOD-RS232** | MAX3232 at 3.3 V, **female** DB9, plugs into the board's UEXT connector |
| UEXT 10-pin IDC cable | If not included with the MOD-RS232 |
| DB9 **male-to-male null-modem** cable | 2↔3 crossed, 5↔5. Extra handshake wires are harmless (see §2.3) |
| Power | PoE (802.3af) from the switch, or USB during development |

**Decision (2026-10-24): hardware changed** from an ESP32 D1 Mini + generic MAX3232 module to the
ESP32-POE-ISO + MOD-RS232. The reasons: no soldering, plug-together wiring, and a path to wired
Ethernet/PoE. The WROOM variant is required: WROVER modules use GPIO16/17 for PSRAM, and PSRAM is not
needed (firmware RAM use is well under 100 KB of 320 KB). The **ISO** variant is required because the
board's ground is tied to the controller's via RS-232 and, during development, to a PC via USB. On the
non-ISO board, PoE power is not isolated from those grounds. An earlier ESP8266 board was ruled out:
it has only one full UART, which USB already uses.

**Decision (2026-11-02): networking is Ethernet with Wi-Fi fallback** (§4.4).

### 2.2 Wiring (ESP32-POE-ISO ↔ MOD-RS232)
The MOD-RS232 plugs into the board's UEXT connector. No loose wires. Verified against the Olimex
schematics (ESP32-POE-ISO Rev O, MOD-RS232 Rev A):

| UEXT pin | ESP32-POE-ISO | MOD-RS232 | Notes |
|---|---|---|---|
| 1 | +3.3 V | VCC | MAX3232 runs at 3.3 V |
| 2 | GND | GND | |
| 3 | **GPIO4** (U1TXD) | TXD → MAX3232 T1IN | ESP32 transmit. Requires MOD-RS232 jumper `3_TX` closed (default) |
| 4 | **GPIO36** (U1RXD) | RXD ← MAX3232 R1OUT (330 Ω) | ESP32 receive. Input-only pin; the board adds a Schottky diode + 10 kΩ pull-up. Requires jumper `4_RX` closed (default) |

Firmware uses hardware UART1 on these pins (`config.h`). GPIO16/17 are **not** available on this board
(GPIO17 is the Ethernet clock output). GPIO36 is input-only, so TX and RX cannot be swapped in firmware.

Pins taken by Ethernet (Olimex demo, tested with Arduino core 3.3.8); do not use them for anything else:
PHY LAN8720 at address 0, GPIO17 = 50 MHz RMII clock **output** (`ETH_CLOCK_GPIO17_OUT`), GPIO12 = PHY power,
GPIO23 = MDC, GPIO18 = MDIO, plus the ESP32's fixed RMII data pins (GPIO19, 21, 22, 25, 26, 27). Keep the PHY
powered off (GPIO12 low) until the clock on GPIO17 is running, per Olimex. GPIO34 is the user button.

### 2.3 RS-232 side (module ↔ controller)
- Controller port: female DB9. Pin 2 = controller **transmit**, pin 3 = controller **receive**,
  pin 5 = ground (protocol doc §3.2). This is DCE-style wiring, which is why a straight cable to the
  Moxa (a male DTE device) works today.
- MOD-RS232: female DB9, also DCE-style. MAX3232 T1OUT drives **pin 2** and R1IN reads **pin 3**,
  per its schematic. Both ends transmit on pin 2, so a **male-to-male null-modem** cable (2↔3 crossed,
  5↔5) is required. The controller leaves pins 1, 4, 6, 7, 8 and 9 unconnected, so a "full handshake"
  null-modem cable works as well as a 3-wire one.
- **Optional check:** with each device powered, measure DB9 pins 2 and 3 against pin 5. The transmit
  pin idles at roughly −5 to −9 V, and the receive pin reads near 0 V.
- Only one device can own the controller's RS-232 port, so the Moxa must be disconnected. Remove or
  disable the existing `russound_rnet` integration in HA as well.

### 2.4 Serial settings
19200 baud, 8 data bits, no parity, 1 stop bit, no flow control.

---

## 3. RNET protocol — what the firmware implements

The reference PDF is `docs/reference/russound-rnet-protocol.pdf` (RNET protocol doc v1.00.04). A Markdown
transcription with errata callouts is at `docs/reference/russound-rnet-protocol.md`, and that is the version
to edit and annotate. This section is the authoritative implementation summary, and **corrects known errors
in the PDF** (see §3.9).
All hex values; `zz` = zone − 1 (0–5), `ss` = source − 1 (0–5).

### 3.1 Framing
```
F0 | target(ctrl, zone, keypad) | source(ctrl, zone, keypad) | type | body... | checksum | F7
```
- `0xF0` start, `0xF7` end. All bytes between them have MSB = 0, except the invert character.
- **Escaping:** any body byte > 0x7F is transmitted as `F1` followed by the bitwise-inverted byte
  (`~b & 0xFF`, which yields a value ≤ 0x7F). On receive, drop `F1` and invert the next byte.
- **Checksum:** sum every byte **as transmitted** from `F0` through the last body byte (including any
  `F1` and the escaped byte), add the count of those bytes, then `& 0x7F`. Checksum and `F7` are excluded.
- Message types: `00` Set Data, `01` Request Data, `02` Handshake, `05` Event.

### 3.2 Device IDs
- Controller: `00 00 7F` (controller 1, "the controller itself").
- Bridge (us): source `00 zz 70` — controller 0, zone field = the zone being addressed, keypad `0x70`.
  This follows the doc's templates and hex tables. Replies come back targeted to `00 zz 70`.
- All controllers: target controller byte `7E` (used by All On/Off).

### 3.3 Command templates (bytes before checksum)
| Operation | Frame (before checksum + F7) |
|---|---|
| Zone power on/off | `F0 00 00 7F 00 00 70 05 02 02 00 00 F1 23 00 pp 00 zz 00 01` (pp: 00 off, 01 on; source zone byte is `00`, see note) |
| All zones on/off | `F0 7E 00 7F 00 00 70 05 02 02 00 00 F1 22 00 pp 00 00 00 01` |
| Select source | `F0 00 00 7F 00 zz 70 05 02 00 00 00 F1 3E 00 00 00 ss 00 01` (note byte 10 = `00`, unlike the others) |
| Set volume | `F0 00 00 7F 00 zz 70 05 02 02 00 00 F1 21 00 vv 00 zz 00 01` (vv 0x00–0x32) |
| Keypad event (e.g. vol up 7F / vol down 80) | `F0 00 00 7F 00 zz 70 05 02 02 00 00 ee 00 00 00 00 00 01` (`80` must be escaped as `F1 7F`) |
| Set zone param | `F0 00 00 7F 00 zz 70 00 05 02 00 zz 00 pp 00 00 00 01 00 01 00 vv` |
| Get zone param | `F0 00 00 7F 00 zz 70 01 05 02 00 zz 00 pp 00 00` |
| Get all zone info | `F0 00 00 7F 00 zz 70 01 04 02 00 zz 07 00 00` |

**Zone power source zone byte (decision 2026-10-21).** Zone On/Off sends source `00 00 70` (byte 6 = `00`) for
every zone. The zone is carried in byte 18 only. This matches the PDF §13 hex table verbatim. The PDF's §8.1.1
template puts `zz` in byte 6 instead. The §3.10 "Zone 2 On" vector previously mixed the two forms (byte 6 =
`01` with the table's checksum `13`), and has been corrected to the table's frame. Verified 2026-11-02: the
CAA6.6 accepts both `00` and `zz` in byte 6 (§11 item 8); keep `00`. Every other zone command keeps `zz` in
byte 6, and Source Select needs it, because byte 6 is its only zone field.

Zone param ids `pp`: `00` bass, `01` treble, `02` loudness, `03` balance, `04` turn-on volume.
**Turn-on volume on a playing zone (verified 2026-11-04):** the CAA6.6 also sets the zone's current volume to the new
turn-on volume, with both the Set Data and the §8.8.1 Event forms. The engine therefore follows a turn-on volume
change on a zone that is on with a Set Volume back to the zone's current volume, as the next frame
(`EngineConfig::restore_volume_after_turn_on_volume`, on by default). Evidence: `docs/rnet-notes.md`.
Value encodings:
- Volume and turn-on volume: 0x00–0x32 (0–50; keypad shows ×2, i.e. 0–100).
- Bass, treble, balance: 0x00–0x14 (0x0A = flat/center). Bass/treble: value − 10 = dB step. Balance: 0x00 = full left.
- Loudness: 0/1.

Prefer the discrete **Set Volume** event over Volume Up/Down keypad events. Implement volume step as
read-modify-write of the cached volume.

### 3.4 Replies
**All zone info** (reply to `Get all zone info`), after unescaping:
```
F0 00 zz 70 00 00 7F 00 00 04 02 00 zz 07 00 00 01 00 0C 00 [d0..d10] 00 cs F7
```
1-based bytes 21–31 (`d0..d10`):

| Byte | Field |
|---|---|
| 21 | power (0/1) |
| 22 | source − 1 |
| 23 | volume 0–50 |
| 24 | bass 0–20 |
| 25 | treble 0–20 |
| 26 | loudness 0/1 |
| 27 | balance 0–20 |
| 28 | system on (any zone on) |
| 29 | shared source |
| 30 | party mode (N/A on CAA6.6 — ignore) |
| 31 | DND (N/A on CAA6.6 — ignore) |

The source byte is only meaningful while the zone is on. On the CAA6.6, a zone that was off read source 1, came
on at source 4, and then read 4 when off again (`docs/rnet-notes.md` M2.3). **For a zone that is off, the volume
byte reports the zone's turn-on volume**: setting zone 2's turn-on volume to 20 while it was off changed its
all-zone-info volume to 20 as well (`docs/rnet-notes.md`, M3 check).

Turn-on volume is **not** in all-zone-info. Fetch it with `Get zone param pp=04`. The reply, verified on
hardware, is `F0 00 zz 70 00 00 7F 00 00 05 02 00 zz 00 04 00 00 01 00 01 00 vv cs F7`.

**Parse replies by message type + path bytes, never by fixed total length.** Handle unknown frames by
logging and discarding them.

### 3.5 Handshake / ACK (verified on hardware 2026-11-02)
**Decision (2026-11-02): the bridge sends no data ACKs.** With keypad ID `0x70`, the CAA6.6 never retransmitted a
reply that was not acknowledged, across 40+ requests and commands in M2 (`docs/rnet-notes.md` M2.4). This matches
PDF §11: a peripheral using keypad `0x70` does not require handshaking.
- `config::kSendDataAck = false`. `config::kDataHandshakeType = 0x02` stays as the type to use if ACKs are ever
  re-enabled. Keypads on the bus ACK the controller's Set Data with that type:
  `F0 00 00 7F 00 zz kk 02 02 cs F7` (target = controller, source = the keypad).
- **The controller ACKs our Set Data**: `F0 00 zz 70 00 00 7F 02 02 cs F7` (target = us, handshake type `02`),
  within about 25 ms. It sends no handshake after our events (power, source, volume, All Off). Accept these
  ACKs without replying, and use them as link-health signals.
- The doc's *event* handshake example `F0 00 00 60 00 7D 00 02 06 5E F7` (target = the device being
  acknowledged, source = acknowledger, handshake type `06` = event) remains a codec vector only.
- `duplicate_replies` counts a reply to one of **our** requests that arrives again with identical content. The
  port also repeats keypad bus traffic (§3.8), and repeated keypad frames must not be counted.

### 3.6 Session start
**Not needed on the CAA6.6 (verified 2026-11-02).** The PDF says at least one Event must be sent before
zone-specific Get/Set works. On hardware, the bridge's first frame after a controller power-cycle (`Get all zone
info`, with no keypad use and nothing sent before it) was answered in 40 ms. `config::kSessionStartEvent =
kNone`. The **Device Restart event** builder stays available for other controllers and for the M2 console:
`F0 00 00 7F 00 00 70 05 02 02 00 00 55 01 03 00 35 00 01 cs F7` (the doc specifies keypad `71` for ACA-E5;
use `70` here).

### 3.7 Timing
- One outstanding request at a time. Wait for its reply (default timeout 500 ms), then proceed. No ACK is sent (§3.5).
- Minimum inter-frame gap: 50 ms (configurable; the doc suggests about 100 ms when not handshaking).
- Retries: up to 2 for requests. Commands (events/sets) are not retried blindly. Correctness comes from the follow-up poll.
- Link considered **down** after 5 consecutive timeouts. On recovery, send the session-start event if one is
  configured (none by default, §3.6).

### 3.8 Polling strategy
- Round-robin `Get all zone info` across **all 6 zones**. Default: one zone every 500 ms, so a full cycle is about 3 s.
  The firmware does not know which zones the user has enabled, so it always polls all six. This is cheap.
- After any command to zone N, schedule an **immediate priority poll** of zone N about 150 ms later, so HA
  sees confirmed state quickly. Commands jump ahead of routine polls in the queue.
- Turn-on volume: poll on session start, after a set, and every 60 s per zone.
- Only publish `zone_state` to clients when something changed. Also publish a full snapshot on client connect.
- **The controller's RS-232 port repeats keypad bus traffic** (verified 2026-11-02, `docs/rnet-notes.md` M2.1):
  keypad button events, the controller's updates to keypads, handshakes, and a status broadcast every 60 s. v1
  does not use them: polling stays the source of truth. The parser must accept and discard frames that aren't
  replies to us without counting errors.

### 3.9 Known errors in the PDF (do not copy these)
The full list, with evidence, is in Appendix A of `docs/reference/russound-rnet-protocol.md`. The ones that
matter for implementation:
- §6.2 "Zone 1, Menu" breakdown lists checksum `7B`. The correct value is `4E`, as shown in the example line.
- §6.2 "Zone 3, Record" example prints checksum `49`. The correct value is `4F`.
- §8.8.3 Get Turn On Volume reply template shows path `04 02 00 zz 01 00 ...` (copied from Volume). The
  real path is `05 02 00 zz 00 04` (confirmed on hardware 2026-11-02).
- §8.8.1 describes Plus/Minus for turn-on volume as "More Left/More Right" (copy-paste error).
- §8.3.2 Get Volume reply says "Volume Level -1". This is a copy-paste from Get Source: on hardware the value
  equals all-zone-info's raw volume, with no offset (confirmed 2026-11-02).
- §3.1 omits the data bits. The port is 8N1.
- The §13 hex table's Zone Vol Down rows render ambiguously. The correct Zone 1 frame is in §3.10 below.
- §8.1.1 (Zone On/Off template) puts the zone in the Source Zone ID (byte 6), but the §13 hex table sends
  `00` there for every zone. Both have valid checksums. See §11.
- The Quick Reference table marks **Set All Zones On as unsupported on the CAA66** (All Off is supported).
  Consistent with hardware: on the CAA6.6 tested, All On did nothing and All Off worked (2026-11-02).
- (Removed 2026-10-21: an earlier entry said §3.2 reads "DB-96". The PDF reads "Female DB-9". The "6" came
  from text extraction.)

### 3.10 Codec test vectors (verified by hand from the PDF)
Each must encode to exactly these bytes, and decode back:
```
Zone 1 Volume Up    F0 00 00 7F 00 00 70 05 02 02 00 00 7F 00 00 00 00 00 01 7B F7
Zone 1 Volume Down  F0 00 00 7F 00 00 70 05 02 02 00 00 F1 7F 00 00 00 00 00 01 6D F7
Zone 1 On           F0 00 00 7F 00 00 70 05 02 02 00 00 F1 23 00 01 00 00 00 01 12 F7
Zone 1 Off          F0 00 00 7F 00 00 70 05 02 02 00 00 F1 23 00 00 00 00 00 01 11 F7
Zone 2 On           F0 00 00 7F 00 00 70 05 02 02 00 00 F1 23 00 01 00 01 00 01 13 F7
All On              F0 7E 00 7F 00 00 70 05 02 02 00 00 F1 22 00 01 00 00 00 01 0F F7
All Off             F0 7E 00 7F 00 00 70 05 02 02 00 00 F1 22 00 00 00 00 00 01 0E F7
Zone 1 Source 1     F0 00 00 7F 00 00 70 05 02 00 00 00 F1 3E 00 00 00 00 00 01 2A F7
Zone 6 Source 6     F0 00 00 7F 00 05 70 05 02 00 00 00 F1 3E 00 00 00 05 00 01 34 F7
Zone 1 Menu (remote key)  F0 00 00 7F 00 00 70 05 02 02 00 00 F1 40 00 00 00 20 00 01 4E F7
Event handshake (doc)     F0 00 00 60 00 7D 00 02 06 5E F7
Checksum example (doc)    F0 00 67 7C F1 0F 59 F7
```

---

## 4. Firmware

### 4.1 Platform
- PlatformIO, `espressif32` platform, **Arduino framework**, board `esp32-poe-iso` (§2.1).
- Olimex's Ethernet example targets Arduino core 3.x (`ETH.begin(type, addr, mdc, mdio, power, clk_mode)`).
  The current platform pin (`espressif32@7.1.3`) bundles core 2.0.17, whose `ETH.begin` takes its arguments in
  a different order. **Decision (2026-11-03, human): stay on core 2.0.17** (the official PlatformIO platform,
  already in CI), using 2.0.17's `ETH.begin(addr, power, mdc, mdio, type, clk_mode)`. Revisit if a library needs
  3.x. The pinned libraries (ESPAsyncWebServer 3.12.1, AsyncTCP 3.5.0) support both cores.
- Libraries (pin versions in `platformio.ini`):
  - `ESP32Async/ESPAsyncWebServer` + `ESP32Async/AsyncTCP` (maintained forks) — HTTP + WebSocket
  - `bblanchon/ArduinoJson` v7
  - `tzapu/WiFiManager` — captive-portal provisioning for the Wi-Fi fallback
  - Built-in: `ETH` (LAN8720), `ESPmDNS`, `Preferences` (NVS), `Update` (OTA), `ArduinoOTA` (dev convenience)
- Environments: `esp32` (device) and `native` (host unit tests with Unity, for the codec and engine logic).

### 4.2 Module layout (`firmware/`)
```
firmware/
  platformio.ini
  include/config.h            # pins, timings, constants (handshake type, keypad id)
  src/main.cpp                # setup/loop wiring only (env esp32)
  src/usb_cli.{h,cpp}         # USB serial state dump + typed commands (stand-in for the network API until M4)
  src/console/                # M2 bring-up console, built only by env esp32-console (decision 2026-11-02:
                              #   kept for bring-up on other controller models and for rechecking protocol details)
  lib/rnet/                   # PURE C++, no Arduino deps -> testable on native
    rnet_codec.{h,cpp}        # escape/unescape, checksum, frame builder, frame parser (byte-at-a-time state machine)
    rnet_messages.{h,cpp}     # builders for each template in §3.3, reply parsers for §3.4
    rnet_engine.{h,cpp}       # queue, single-outstanding request, timeouts, handshakes, polling scheduler, link state
    zone_model.{h,cpp}        # 6-zone state cache, change detection, mute emulation
    rnet_text, rnet_duplicate # hex/decode text and duplicate detection for the M2 console
  lib/bridge/                 # PURE C++ network-side logic, native-tested
    api_protocol.{h,cpp}      # proto 1 JSON encoders + client message parser (ArduinoJson)
    network_policy.{h,cpp}    # Ethernet-first / Wi-Fi-fallback / portal rules (§4.4)
    double_reset.h            # double-reset decision
  src/net/
    network.{h,cpp}           # applies network_policy: LAN8720 Ethernet, Wi-Fi station, WiFiManager portal, hostname
    settings.{h,cpp}          # NVS: hostname, API token, OTA password, double-reset flag
    api_server.{h,cpp}        # WebSocket + HTTP endpoints; WS events cross to the main loop via a FreeRTOS queue
    mdns.{h,cpp}
    ota.{h,cpp}
  src/platform/
    serial_port.h             # adapter between HardwareSerial and the engine's byte I/O interface
                              # (the esp32 env uses the min_spiffs partition table: 2 x 1.9 MB OTA app slots)
    log.{h,cpp}               # ring buffer + level filtering, mirrored to USB serial and WS subscribers
  test/                       # Unity tests run with `pio test -e native`
```
The engine takes injected interfaces for byte I/O and a millisecond clock, so it can be tested on the
host with a scripted fake controller.

### 4.3 Runtime model
- Non-blocking cooperative loop: no `delay()` in the main path. The engine runs as a state machine ticked from `loop()`.
- The UART RX is drained every tick into the codec's streaming parser. It resyncs on `F0` and drops partial
  frames on timeout or a bad checksum (increment `checksum_errors`).
- Commands arriving from WebSocket clients go onto a bounded queue (depth 32). If full, reply with error `busy`.
- **A command's result is `ok` once its frame is sent** (decision 2026-11-02). The controller doesn't
  acknowledge events, so the follow-up priority poll is the confirmation (§5.4). A command fails with
  `link_down` if the link is down when it comes up for sending, and with `invalid` if its arguments are out of
  range, or if a volume step or mute is sent before the zone's first poll.
- **Mute emulation** (in `zone_model`): `mute=true` stores the current volume and sets volume to 0. `mute=false`
  restores it (or 10 if the stored value was 0). If a poll shows volume ≠ 0 while muted, clear mute
  (someone changed volume at the keypad). Mute state is RAM-only. It resets on reboot, which is acceptable.
- Volume up/down commands are applied as set-volume ±1 (raw units) on the cached value, clamped to 0–50.
  Until a poll confirms a Set Volume, the next step builds on the commanded value, so quick repeated steps
  add up. **A volume step while muted steps from the stored volume and unmutes** (decision 2026-11-02): from a
  stored 30, volume up sends 31, not 1.

### 4.4 Network, provisioning & settings
**Ethernet first, Wi-Fi fallback (decision 2026-11-02; the rules below were confirmed by the human on
2026-11-03).**
- Ethernet (DHCP) is the primary interface and needs no setup.
- At boot, if Ethernet has no link and IP within 10 s (configurable), connect to Wi-Fi with the saved credentials.
- While on Wi-Fi, keep watching Ethernet. When it has an IP, switch to it and disconnect Wi-Fi. If Ethernet drops,
  fall back to Wi-Fi again. The device serves on one interface at a time.
- Re-announce mDNS on every interface change. The address changes, and the integration follows it through
  zeroconf rediscovery (§5.3).
- **No mDNS while the portal is open** (2026-11-05, M8). Saving Wi-Fi in the portal joins Wi-Fi to test it, and
  the bridge was announced at its Wi-Fi address while serving on Ethernet; Home Assistant kept that address after
  the restart. mDNS stops when the portal opens and is announced again when it closes (the API is paused anyway).
- Captive portal: start an AP `RNET-Bridge-XXXX` (last 4 of MAC) when there is no Ethernet and either no saved
  Wi-Fi credentials or Wi-Fi fails to connect for 60 s. A board running on Ethernet with no Wi-Fi saved does not
  start the portal. Portal fields: Wi-Fi SSID/password, hostname (default `rnet-bridge-xxxx`), optional API token,
  OTA password.
- **While the portal is open, the API server is paused** (implementation note, 2026-11-03). WiFiManager's portal
  runs its own web server on port 80, the same port as the API. This only happens with no network at all, or for
  up to 5 minutes after a double reset. Saving the portal form restarts the bridge.
- **The portal AP uses channel 6** (2026-11-03). On this board an AP on WiFiManager's default channel 1 was
  invisible, and Ethernet dropped several times while the AP ran alongside it. Both are recorded in
  `docs/rnet-notes.md` (M4 network check). Only the forced portal runs both radios at once.
- The rules live in `lib/bridge/network_policy` (pure C++, native-tested). Saved Wi-Fi credentials are read once
  at boot, because the Wi-Fi driver is off while on Ethernet.
- Settings are stored in NVS (`Preferences`).
- Factory reset / re-enter portal: **double-reset detection** (press reset twice within 3 s), which also forces
  the portal so Wi-Fi can be set while Ethernet is connected. Also expose a `factory_reset` HTTP endpoint (authenticated).

### 4.5 Network API (contract — also written to `docs/protocol.md`)
**`docs/protocol.md` is the authoritative, detailed contract** (auth sequencing, every field, error names).
This section is the summary. Changes 2026-11-03, when `protocol.md` was written for proto 1: `/api/info` adds
`network` (`"ethernet"` | `"wifi"`), and `wifi_rssi` is `null` on Ethernet (human decision). `hello` adds
`auth_required`. Result errors are `busy` | `invalid` | `link_down`; `timeout` is dropped, because the bridge
never waits on the controller for a command, and the integration applies its own 5 s timeout. The `link` stats
add `dropped` and `handshakes_rx`.

**Discovery:** mDNS service `_rnetbridge._tcp`, port 80. TXT records: `id` (MAC-based, stable),
`fw` (firmware version), `proto` (API protocol version, integer, starts at `1`).

**HTTP:**
| Method | Path | Purpose |
|---|---|---|
| GET | `/api/info` | `{id, name, fw, proto, model:"rnet", zones:6, sources:6, uptime_s, network, wifi_rssi}` |
| POST | `/api/ota` | Firmware upload (multipart). Requires OTA password if set |
| POST | `/api/factory_reset` | Clears settings, reboots into portal. Requires token if set |
| GET | `/` | Minimal status page (link state, zones table, stats) for troubleshooting |

**WebSocket** at `/ws`. All messages are JSON objects with a `type`. If an API token is configured,
the client must send `{"type":"auth","token":"..."}` first, or it is disconnected.

Server → client:
```jsonc
{"type":"hello","proto":1,"id":"a1b2c3d4e5f6","fw":"1.0.0","zones":6,"sources":6}
{"type":"snapshot","link":{...},"zones":[ {zone_state}, ... 6 entries ]}   // after hello/auth
{"type":"zone_state","zone":3,"valid":true,"power":true,"source":2,"volume":24,
 "muted":false,"bass":0,"treble":-2,"balance":0,"loudness":false,"turn_on_volume":20,
 "shared_source":false,"system_on":true}
{"type":"link","up":true,"stats":{"tx":0,"rx":0,"checksum_errors":0,"timeouts":0,
 "retries":0,"duplicate_replies":0,"queue_depth":0}}
{"type":"result","id":17,"ok":true}                        // or "ok":false,"error":"busy|invalid|link_down"
{"type":"log","level":"debug","msg":"..."}               // only when subscribed
{"type":"frame","dir":"rx","hex":"F0 00 ..."}            // only when frame tracing enabled
```
Notes:
- `zone` and `source` are **1-based** in the API (the firmware converts to 0-based on the wire).
- `volume` and `turn_on_volume` are raw 0–50. `bass`, `treble`, and `balance` are signed −10…+10 (negative balance = left).
- `valid:false` until the first successful poll of that zone.

Client → server:
```jsonc
{"type":"command","id":17,"cmd":"set_power","zone":3,"value":true}
// cmd ∈ set_power | set_source | set_volume | volume_up | volume_down | set_mute |
//       set_bass | set_treble | set_balance | set_loudness | set_turn_on_volume |
//       all_on | all_off | refresh (zone optional; omitted = all zones)
{"type":"subscribe_logs","level":"info"}      // or "off"
{"type":"trace_frames","enabled":true}
{"type":"raw_send","id":18,"hex":"F0 00 00 7F ..."}   // debug: firmware recomputes checksum if "fix_checksum":true
```
- Heartbeat: the server sends WS ping every 15 s. Clients that don't answer within 30 s are dropped.
- Max 4 simultaneous WS clients.
- **Versioning:** any breaking change bumps `proto`. The integration refuses to connect to an unsupported
  `proto` and raises a repair issue telling the user to update firmware or integration.

### 4.6 OTA
- `POST /api/ota` (used by the integration's future update entity and by `curl`).
- `ArduinoOTA` enabled for `pio run -t upload --upload-port <host>` during development.
- Release builds: GitHub Actions builds `firmware.bin` and attaches it to the release.

---

## 5. Home Assistant integration

### 5.1 Identity
- Domain: `rnet_bridge`. Name: "Russound RNET Bridge". This deliberately avoids clashing with core's
  `russound_rnet` and `russound_rio`.
- `iot_class: local_push`, `config_flow: true`, `integration_type: hub`, `zeroconf: ["_rnetbridge._tcp.local."]`.
- No external `requirements`: the WebSocket client lives in `api.py` and uses `aiohttp` from HA.

### 5.2 Layout
```
custom_components/rnet_bridge/
  __init__.py          # setup/unload entry, create client + coordinator, forward platforms, stale-device cleanup
  manifest.json
  const.py
  api.py               # RnetBridgeClient: connect, auth, hello/proto check, send_command(+await result), listener callbacks
  coordinator.py       # push coordinator: owns client, reconnect w/ exponential backoff (1s→60s), exposes zone states
  config_flow.py       # zeroconf discovery + manual host; options flow for zones/sources
  entity.py            # base entity classes (controller entity, zone entity) and device_info helpers
  media_player.py
  number.py
  switch.py
  button.py
  binary_sensor.py
  sensor.py
  diagnostics.py       # config entry diagnostics: info, link stats, last zone states (redact token)
  strings.json
  translations/en.json
  icons.json
  brand/icon.png, brand/icon@2x.png   # required for HACS (see §5.6)
hacs.json              # repo root
```

**Implementation notes (M5, 2026-11-03):**
- **Connection liveness:** the client doesn't use aiohttp's WebSocket heartbeat (its timer outlived the socket in
  tests). The bridge pings every 15 s, and aiohttp answers automatically. The client treats 75 s without any
  message as a dead connection, because the bridge sends `link` at least every 30 s.
- **Schema library:** Home Assistant 2026.9 replaced `voluptuous` with `probatio`, which has the same API. The
  config flow imports `probatio` and falls back to `voluptuous` on 2026.3–2026.8.
- **Token or proto refused at setup:** setup fails with a translated `ConfigEntryError`. Reauth and the proto
  repair issue arrive in M7. On reconnect, the coordinator logs the error and retries every 60 s.

### 5.3 Config flow
1. **Discovery:** zeroconf finds `_rnetbridge._tcp` → confirm step showing name and id. The unique id is the
   bridge `id`, so rediscovery with a new IP updates the host. **Manual:** host (+ optional port, token).
2. Validate by connecting, completing hello/auth, and checking `proto`.
3. **Zones step:** for zones 1–6, an "enabled" toggle and a name (defaults "Zone N"). Default: all enabled.
4. **Sources step:** for sources 1–6, an "enabled" toggle and a name (defaults "Source N"). Default: all enabled.
5. **Options flow** re-opens steps 3–4 at any time. Saving reloads the entry. Devices for disabled zones are
   removed from the device registry.
6. **Reconfigure** (2026-11-05, M8): change host/port by hand. The address must answer as the same bridge `id`;
   the token, zones and sources are kept.
7. **Missed rediscovery** (2026-11-05, M8): Home Assistant once kept a stale address for minutes after the setup
   portal (`docs/rnet-notes.md`, R6). If the stored address doesn't answer at setup, or after every 3 failed
   reconnects, the integration browses `_rnetbridge._tcp` for 3 s, keeps the bridge with the entry's `id`, and
   tries each address it announces. One that answers is saved to `entry.data` (the entry reloads onto it).

Use `selector`-based schemas. Store zone/source config in `entry.options`. Store host/token in `entry.data`.

### 5.4 Devices & entities
**Controller device** — identifiers `(rnet_bridge, <id>)`, name "Russound Controller", model "RNET Bridge",
`sw_version` = firmware version, configuration_url = `http://<host>/`.
| Entity | Platform | Notes |
|---|---|---|
| All Zones On | button | **Disabled by default** (`entity_registry_enabled_default = False`). Only affects zones with "System On Enable" in controller programming; it did nothing on the CAA6.6 tested (§11 item 9). Users whose controller supports it enable the entity in HA |
| All Zones Off | button | |
| Resync | button | Sends `refresh` for all zones |
| RNET Link | binary_sensor | device_class `connectivity`, entity_category `diagnostic` |
| Checksum errors, Timeouts, Duplicate replies | sensor | diagnostic, disabled by default, state_class `total_increasing` |

**Zone device** (one per *enabled* zone) — identifiers `(rnet_bridge, <id>_zone<N>)`, name = configured zone name,
`via_device` = controller device, `suggested_area` = zone name.
| Entity | Platform | Details |
|---|---|---|
| (zone name) | media_player | device_class `speaker`; features TURN_ON, TURN_OFF, VOLUME_SET, VOLUME_STEP, VOLUME_MUTE, SELECT_SOURCE; state ON/OFF; `volume_level` = volume/50; `volume_step` = 0.02; `source_list` = enabled source names in input order |
| Bass | number | −10…10 step 1, mode slider, entity_category `config` |
| Treble | number | same |
| Balance | number | −10…10 (negative = left), `config` |
| Turn-on volume | number | 0–100 step 2, unit `%`, `config` (convert ÷2 to raw) |
| Loudness | switch | `config` |

Rules:
- The media player uses `_attr_has_entity_name = True` with `name=None`, so the entity is named after the zone device.
- If a zone's source is not an enabled source (e.g. selected at the keypad), report `source` = `"Source N"`.
- All entities become **unavailable** when the WS connection is down, the RNET link is down, or `valid:false`.
- Commands await the `result` message (timeout 5 s). On error, raise `HomeAssistantError` with a translated message.
- No optimistic state. Wait for the confirming `zone_state` (it arrives about 150 ms after the command thanks to the priority poll).

Implementation notes (M6, 2026-11-03):
- **`source` is `None` while a zone is off**, because the controller's source byte isn't meaningful then (§3.4).
  For the same reason, `volume_level` of an off zone shows its turn-on volume.
- Selecting a source name that isn't enabled raises a translated `ServiceValidationError` (`unknown_source`).
- The RNET Link binary sensor stays available while the WebSocket is connected, so a down link reads "off", not
  "unavailable". The counters and buttons follow the same rule; buttons also need the link up.
- **Zone device linking:** HA 2026.8 replaced `DeviceInfo.via_device` (identifier tuple, removed in 2027.8) with
  `via_device_id` (registry id). The integration uses whichever the running HA has; 2026.3 only has the old one.
- **`suggested_area`** is only set on HA before 2026.9, which deprecates it ("use code which ignores
  suggested_area"). On newer HA, users assign areas themselves.
- The RNET Link sensor and the counters update from the `link` push (on change and every 30 s); nothing polls.

### 5.5 Services
- `rnet_bridge.send_raw` (developer/debug): `config_entry_id`, `hex`, `fix_checksum`. Logs the result.

### 5.6 HACS compatibility (required)
The repo must be installable as a HACS **custom repository** from day one, and eligible for the HACS default
store later. Requirements (per hacs.xyz "Publish → Integration"; re-check the current page before release):
- **Exactly one** integration under `custom_components/` at the repo root (`custom_components/rnet_bridge/`).
  Every file the integration needs at runtime lives inside that folder. `firmware/`, `tools/`, and `docs/` at
  the root are ignored by HACS, so the monorepo is fine.
- **`hacs.json`** at the repo root:
  ```json
  {
    "name": "Russound RNET Bridge",
    "homeassistant": "2026.3.0",
    "render_readme": true
  }
  ```
  Set `homeassistant` to the minimum HA version actually tested. 2026.3 is the floor because of inline brand assets (below).
  CI runs the tests on 2026.3.1 (`pytest-homeassistant-custom-component==0.13.317`, the earliest 2026.3 build)
  as well as on the version pinned in `requirements_test.txt`.
- **`manifest.json`** must include at least `domain`, `name`, `version`, `documentation`, `issue_tracker`,
  `codeowners`. Keys are ordered `domain`, `name`, then alphabetical (hassfest enforces this):
  ```json
  {
    "domain": "rnet_bridge",
    "name": "Russound RNET Bridge",
    "codeowners": ["@<github-user>"],
    "config_flow": true,
    "dependencies": [],
    "documentation": "https://github.com/<github-user>/rnet-bridge",
    "integration_type": "hub",
    "iot_class": "local_push",
    "issue_tracker": "https://github.com/<github-user>/rnet-bridge/issues",
    "requirements": [],
    "version": "0.1.0",
    "zeroconf": ["_rnetbridge._tcp.local."]
  }
  ```
- **Brand assets:** HACS requires them. Ship them inline at `custom_components/rnet_bridge/brand/icon.png`
  (256×256) and `icon@2x.png` (512×512), plus optional `logo.png` / `logo@2x.png`. Use an original icon
  (e.g. a generic speaker/zones glyph), **not** Russound's logo or trademark. If inline brands turn out not to
  satisfy the HACS validator at release time, fall back to a PR to `home-assistant/brands`.
- **Versioning & releases:** SemVer. `manifest.json` `version` must equal the GitHub Release tag (`v0.1.0` ↔ `0.1.0`).
  HACS shows the latest 5 releases. Publish real GitHub Releases, not just tags.
  The same release attaches the matching `firmware.bin` (one repo version = matched firmware + integration).
  Release notes state the API `proto` version.
- **Repo hygiene:** public GitHub repo with a description and topics (`home-assistant`, `hacs`, `integration`,
  `russound`, `esp32`), a README with HACS install steps (custom repository → Integration) and a "My Home Assistant" badge, and a LICENSE (MIT).
- **CI:** `.github/workflows/validate.yml` runs `hacs/action` (category `integration`) and `home-assistant/actions/hassfest`
  on push, PR, and a weekly schedule. Both must pass before any release.
- **Release automation:** `.github/workflows/release.yml`, on a published release: verify tag == manifest version,
  build firmware, attach `firmware.bin` and `rnet_bridge.zip` (zip of the integration folder).
  Optionally set `"zip_release": true` + `"filename": "rnet_bridge.zip"` in `hacs.json` later.
  **Additions (M7, 2026-11-03):** the workflow also checks that the firmware version (`config.h`
  `kFirmwareVersion`) equals the manifest version, so firmware and integration stay matched. It also attaches
  `firmware-factory.bin`, a merged bootloader + partitions + app image for the first USB flash
  (`esptool.py write_flash 0x0`). `firmware.bin` alone only suits OTA updates.
- Because the integration has no PyPI dependency (`requirements: []`), nothing outside this repo needs publishing.

### 5.7 Quality bar
Aim for HA integration quality scale "silver" practices: config flow tests, unique ids, `has_entity_name`,
entity translations, diagnostics, reauth if a token is added later, unavailable handling, no blocking I/O, strict typing.

---

## 6. Dev tools (`tools/`)
- `fake_bridge.py` — asyncio WebSocket server implementing the §4.5 API with a simulated 6-zone controller.
  Lets the HA integration be built and tested with no hardware. It is also used as a pytest fixture.
- `rnet_decode.py` — decode hex dumps (from USB serial logs or frame traces) into annotated RNET frames.
- `rnet_cli.py` (optional) — talk to the bridge's WS from a terminal (send commands, tail logs/frames).

---

## 7. Repository layout
```
/
  CLAUDE.md
  README.md
  LICENSE
  hacs.json
  custom_components/rnet_bridge/...   # the ONLY folder under custom_components/
  firmware/...
  tools/...
  tests/                       # pytest for the integration (pytest-homeassistant-custom-component)
  docs/
    SPEC.md                    # this specification
    protocol.md                # §4.5 network API contract (source of truth for both halves)
    rnet-notes.md              # hardware-verified RNET findings (ACK format, quirks, captures)
    hardware.md                # wiring, cable verification, photos
    reference/russound-rnet-protocol.pdf
    reference/russound-rnet-protocol.md   # editable transcription of the PDF, with errata
  .github/workflows/
    validate.yml               # hacs/action + hassfest (push, PR, weekly)
    ci.yml                     # firmware build + native tests; ruff, mypy, pytest
    release.yml                # tag==manifest check, attach firmware.bin + rnet_bridge.zip
  pyproject.toml               # ruff, mypy, pytest config
```

---

## 8. Testing strategy
- **Firmware unit tests** (`pio test -e native`): all §3.10 vectors; escape round-trip for every byte 0x80–0xFF;
  streaming parser resync (garbage before F0, truncated frames, bad checksum); all-zone-info parsing;
  engine behaviour with a scripted fake controller (no ACK sent after replies, controller handshakes accepted
  and counted as link health, keypad traffic ignored, timeout → retry → link down,
  priority poll after command, queue-full error, mute emulation edge cases).
- **Integration tests** (pytest): config flow (zeroconf, manual, invalid host, unsupported proto), options flow
  removing a zone removes its device, entity states from fake bridge snapshots, command → result path,
  reconnect after server drop, unavailable states.
- **Hardware-in-the-loop** (manual, documented checklists in `docs/rnet-notes.md`): see milestones below.
- **Soak test:** 48 h running with HA connected. Zero stuck states, zero firmware resets, stats reviewed.
  **Measured by `tools/soak_monitor.py`** (Docker image in `tools/soak/`), which runs beside HA on a separate host.
  Pass criteria (defined 2026-11-03, human-approved), all over the whole run:

  | Criterion | Measured as |
  |---|---|
  | No bridge resets | `/api/info` `uptime_s` checked every 5 min; any drop counts as a reset |
  | No duplicate replies | `duplicate_replies` in `link` stats never increases |
  | RNET link up ≥ 99.9 % | Time with `link.up` true / time the monitor was connected |
  | Every liveness check passes | Every 10 min a `refresh` command must be answered `ok` within 5 s |
  | No polling stalls ("stuck") | While the link is up, `link` stats `rx` must grow between the periodic `link` messages (30 s) |
  | No unplanned WebSocket disconnects | The monitor's connection never drops (don't run planned recovery tests during the soak) |

  A run that restarts the monitor (e.g. a host reboot) continues the same totals and records the gap. A criterion
  with no data yet (nothing monitored, or no liveness check run) reports `null`, and so does `pass`: pending, not
  failed (2026-11-07).

---

## 9. Milestones / bring-up plan
Each milestone ends in something testable. Hardware steps need the human.

- **M0 — Wiring.** Confirm the board (chip, flash) and obtain the null-modem cable (§2.3). Do a MOD-RS232 loopback
  test: short the module's DB9 pins 2–3 and run the M2 console's `loopback` command.
- **M1 — Codec.** `lib/rnet` codec + message builders/parsers + native tests passing on all vectors.
- **M2 — First contact.** Firmware in "serial console" mode: commands typed over USB serial send frames,
  and all RX frames are hex-dumped and decoded. Confirm: Zone 1 power on/off works, all-zone-info reply parses,
  **determine the correct data-handshake format (§3.5)**, check whether the session-start event is needed
  (§3.6), and check the turn-on-volume reply format. Also run the M2 checks in §11 items 7–10. Record findings in
  `docs/rnet-notes.md` and update the constants.
- **M3 — Engine.** Queue, handshake handling (§3.5), polling, link state, zone model, mute emulation. Keypad changes show up in the
  USB-serial state dump within one poll cycle.
- **M4 — Network.** Ethernet with Wi-Fi fallback (§4.4), WiFiManager portal, NVS settings, mDNS, `/api/info`, WebSocket API per `docs/protocol.md`,
  status page, OTA. Exercise with `tools/rnet_cli.py`.
- **M5 — Integration skeleton.** `fake_bridge.py`, `api.py`, coordinator, config flow (zeroconf + manual), controller device.
  Create `hacs.json`, a complete `manifest.json`, placeholder brand icons, and `validate.yml` **now**, so HACS/hassfest
  validation runs green from the first integration commit. The repo can be added to HACS as a custom repository from here on.
- **M6 — Entities.** Media players, numbers, switch, buttons, sensors; options flow for zones/sources; stale-device cleanup.
- **M7 — Polish & release.** Diagnostics, translations, `send_raw`, repair issue for proto mismatch, final brand icons,
  README with HACS install instructions, `release.yml`, first GitHub Release `v0.1.0` installed via HACS on the real HA instance.
- **M8 — Hardening.** Soak test; Ethernet unplug/replug (fallback to Wi-Fi and back), Wi-Fi drop, and controller
  power-cycle recovery; HA restart; firmware OTA from HA host. **Done 2026-11-07:** recovery tests R1–R7 and the
  48 h soak passed (`docs/rnet-notes.md`).
- **M9 — Status LED (planned).** A WS2812 (Bambu KB003) in the lit user button shows the bridge state. Enclosure
  parts are done. The LED and button were verified on hardware 2026-12-21 (GPIO32 data, 5 V supply, button on
  GPIO34) with the `esp32-ledtest` bring-up firmware; the status firmware isn't written yet. Plan:
  `docs/plans/status-led.md`.

---

## 10. Acceptance criteria (v1)
- From HA, every enabled zone can be powered, have its source selected, have volume set/stepped, and be muted/unmuted.
  The UI reflects confirmed state within 1 s.
- Bass, treble, balance, loudness, and turn-on volume can be read and set from the zone device page.
- A change made at the keypad appears in HA within 5 s.
- Enabling/disabling zones or sources and renaming them in the options flow requires no firmware change.
- After a controller power cycle, an Ethernet or Wi-Fi outage, or an HA restart, everything recovers without manual action.
- No 2.5 s stalls during normal operation (`duplicate_replies` stays at 0 in the soak test).
- Native tests and integration tests pass in CI. hassfest and HACS validation pass.
- The integration installs, updates, and uninstalls cleanly through HACS as a custom repository from a GitHub Release,
  and that release carries the matching `firmware.bin`.

---

## 11. Open questions to resolve during bring-up
Items 1–10 were answered on hardware in M2 (2026-11-02). Evidence is in `docs/rnet-notes.md`.

1. Exact data-handshake (ACK) frame (§3.5). **Answered:** no ACK is needed (see item 7). The controller ACKs our
   Set Data with handshake type `02`.
2. Whether the CAA6.6 requires/accepts the Device Restart event to unlock zone Get/Set (§3.6). **Answered:** not
   required, even straight after a power-cycle.
3. Turn-on volume Get reply format (§3.4, §3.9). **Answered:** path `05 02 00 zz 00 04`, as expected.
4. Whether tone/turn-on-volume Set Data works while a zone is off. **Answered:** yes (bass tested).
5. Whether the controller emits any unsolicited frames when keypads are used (could reduce polling).
   **Answered:** yes, the port repeats keypad bus traffic (§3.8). Not used in v1.
6. Whether keypad displays need a nudge to refresh after a Set Data change (doc says they won't auto-update).
   **Answered:** after a bass Set Data, the keypad showed the new value when its bass setting was opened. No
   nudge is needed.
7. **Is the ACK needed at all with keypad ID `0x70`?** PDF §11 says a Peripheral Source "does not require
   Handshaking when the keypad ID used to send data is 0x70", and recommends `0x60` when handshaking is wanted.
   **Answered:** no. Replies were never retransmitted without an ACK.
8. **Zone On/Off Source Zone ID (byte 6).** Does the controller accept `zz` (PDF §8.1.1 template, SPEC §3.3)
   and `00` (PDF §13 hex table)? **Answered:** both work; keep `00`.
9. **All Zones On on the CAA6.6.** The PDF Quick Reference says it is unsupported on the CAA66. **Answered:** All
   On does nothing on the CAA6.6 tested; All Off works. The All Zones On button is disabled by default (§5.4).
10. **Get Volume reply value.** Check whether PDF §8.3.2's "Volume Level -1" is real. **Answered:** no offset.
11. **`/api/info` on Ethernet (M4).** `wifi_rssi` has no meaning on Ethernet. **Answered (2026-11-03, human):**
    add `network: "ethernet" | "wifi"`, and send `wifi_rssi: null` on Ethernet (`docs/protocol.md`).
