# RNET Bridge enclosure

3D-printable case for the [bridge hardware](../../docs/hardware.md): an Olimex ESP32-POE-ISO (rev J+) and
an Olimex MOD-RS232 (rev A), mounted in a line.

```
front wall                                         back wall
[RJ45]=== ESP32-POE-ISO ===|=== MOD-RS232 ===[DB9]
          micro-USB through the left wall
```

Outside size: 37 × 146.6 × 33 mm (W × L × H, lid included).

## Files

| File | What it is |
|---|---|
| `rnet-bridge.scad` | The model (OpenSCAD). Every dimension is a named variable at the top of the file. |
| `fonts/Overpass-Bold.ttf`, `fonts/Overpass-Regular.ttf` | The lid lettering fonts ([Overpass](https://github.com/RedHatOfficial/Overpass), SIL Open Font License, `fonts/OFL.txt`): Bold for the main lid text, Regular for the small PWR/LNK/ACT and button labels. The model loads them itself, so they don't need installing. |
| `manifest.json` | Parts list for an external 3D model viewer (used to share a viewable link). Not used by the firmware or the integration. |

## Rendering

Choose the part with `part`, either in the OpenSCAD Customizer or on the command line:

```powershell
openscad -D 'part="base"' -o base.stl rnet-bridge.scad
```

| `part` | Print? | Notes |
|---|---|---|
| `base` | yes | Flat bottom, printed as modelled. |
| `lid` | yes | Already flipped into print orientation. |
| `plunger` | yes, ×2 (×1 with `lit_button`) | Reset/user button plungers. Print standing on the cap end, with a brim. |
| `lit_boot` | yes, with `lit_button` | Boot for the lit button. A PLP5 light pipe, cut to the length OpenSCAD echoes, is glued into it. Print wide end down. |
| `lid_inlay` | optional | The lid text and board LED labels as separate bodies, for a second-colour inlay. |
| `test_front`, `test_back`, `test_lid_leds` | optional | Small slices for checking the RJ45, DB9, and light-pipe fit before a full print. |
| `test_button_led` | optional | Everything for a lit-button test on one plate: `test_lit_base`, `test_lit_lid`, a `lit_boot`, a board prop, and (with `lit_hub`) `test_hub_base` / `test_hub_lid`. See below. |
| `test_hub_base`, `test_hub_lid` | optional | Short strips of the right wall and lid edge around the LED hub cradle, the same as in `test_button_led`. |
| `test_labels` | optional | Just the flat lid plate around the ACT/LNK/PWR and RST/USR labels, for checking small-label legibility (`small_label_grow`, `small_label_spacing`) with a colour inlay. |
| `test_led_slot` | optional | Just the LED slot (pocket, rails, wire slot) on a small foot plate, for tuning `lit_slot_trim`. |
| `test_lit_base`, `test_lit_lid` | optional | Matching ~32 mm sections of the base and lid around the lit button, the same as in `test_button_led`. |
| `assembly`, `fit`, `inlay_check` | no | Previews with stand-in boards. |
| `lid_asm`, `plunger_asm`, `g_*` | no | Parts in assembled position, for the viewer (`manifest.json`). |

Exported STL/3MF files aren't committed. Generate them from the `.scad` file.

### Light-pipe cutting jigs

`light_pipe_jig.scad` is a separate model: a block that holds PLP5-2 light pipes so they can be cut and sanded
to one length. Two settings pick the jig:

- `pipe_set`: `status` (3 holes, 20.9 mm finished, the pipes for the PWR/LNK/ACT board LEDs) or
  `lit_button` (1 hole, 20.1 mm).
  These lengths are copied from `rnet-bridge.scad` (`pipe_body_length` and the lit-button cut length it
  echoes), so update the jig whenever those change.
- `jig`: `cut` or `polish`. The cut jig is `cut_allowance` (1 mm) longer. Saw the pipes flush with the cut
  jig's bottom face, then move them to the polish jig and sand them flush with its bottom face on wet paper over
  a flat surface. The polish jig sets the finished length.

Each jig's front face is labelled `CUT` or `POL` with the body length it sets. The usage steps are in the file
header.

```powershell
openscad -D 'pipe_set="status"' -D 'jig="cut"' -o jig_status_cut.stl light_pipe_jig.scad
openscad -D 'pipe_set="status"' -D 'jig="polish"' -o jig_status_polish.stl light_pipe_jig.scad
openscad -D 'pipe_set="lit_button"' -D 'jig="cut"' -o jig_lit_button_cut.stl light_pipe_jig.scad
openscad -D 'pipe_set="lit_button"' -D 'jig="polish"' -o jig_lit_button_polish.stl light_pipe_jig.scad
```

## Hardware

- 6 × M2.5 self-tapping screws hold the lid on (3 per side).
- The boards need no screws. The ESP32 sits on 3 locating pins and the MOD-RS232 on 4, and posts on the
  lid clamp both boards down.
- Optional: 3 × Bivar PLP5-2-625 light pipes over the board LEDs, PWR, LNK and ACT (`light_pipes`).
- Optional: lit user button (`lit_button`). One more PLP5 light pipe acts as the button plunger. The status
  light's RGB LED sits in a pocket on the inside of the base's right wall and shines into the pipe through a
  window in the lid's guide tube, so the lid still comes off without the LED. Its wires run down a groove in the wall to the
  floor. The planned LED is a Bambu Lab WS2812 RGB LED (KB003), with the wires soldered to the board and an
  IDC 0.8 mm 4-pin plug on the other end.
- Optional, only with `lit_button`: a cradle for a Bambu Lab WS2812 LED Hub (XA006) (`lit_hub`), so the KB003
  plugs into the hub and nothing needs soldering. A JST-SH 3-pin to Dupont cable runs from the hub to the
  ESP32's header. See "LED hub" below.
- Optional: two 12.7 mm hook-and-loop straps or zip ties through the floor slots for rail mounting
  (`strap_slots`). The flat bottom also suits adhesive strips. Screw tabs are available as `mount_ears`.

## Measure before printing

These values in `rnet-bridge.scad` are marked `<-- measure` / `<-- check`. Confirm them on the real
boards, or print the test slices:

- `db9_above_pcb`: height of the DB9 centre above the bottom of the MOD-RS232 PCB.
- `db9_wide_up`: which way up the DB9's D shape faces.
- `btn_switch_h`, `plunger_tip_d`: button height and actuator size, for the plungers.
- `pipe_leds`: board LED positions, taken from the Olimex rev J drawing.

### Lit button LED (KB003)

The pocket and groove were first modelled from Bambu's STL. Measured on the part (2026-12-15):

- [x] **Board** 6 × 6 mm, 3.3 mm thick including the LED and the solder joints → `lit_led_board`. The board plus
  its rear solder joints is 1.75 mm (`lit_led_pcb`), and the LED package is 1 mm in from each side edge
  (`lit_led_margin`). The echoed
  "LED board to guide tube clearance" is now 0.34 mm (the model refuses to render below 0.3).
- [x] **Wires**: a flat bundle about 3.5 mm wide where they leave the board, twisting down to 0.67 mm. A 4 mm wide,
  3 mm tall slot under the pocket (`wire_exit_width`, `wire_exit_height`) takes the flat part and tapers into the
  1.2 mm groove (`wire_groove_width`, `wire_groove_depth`), which runs to the floor between two side vents.
- [x] **Wire exit position** → `wire_exit_offset` = 0: the wires leave the middle of the board's bottom edge.
  (Positive would mean toward the DB9 end of the case, your left when you look at the LED from inside the case.)
- [x] **Window height**: `led_window_offset` = 0.5 mm above the LED centre. The first print looked low, but the
  board probably wasn't seated all the way down; raising it 2 mm then came out 1.5 mm too high.
- [ ] **Light through the window**: with the boot and pipe fitted, check the colour is visible on top of the
  button, and adjust `led_window_offset` / `led_window_diameter` if it's dim.

#### Holding the LED (`lit_led_rails`)

The LED board slides down into its pocket from the top of the wall, so nothing presses on it:

- A channel runs from the top of the wall down into the pocket, the width of the board.
- Two rails beside it have lips that reach 0.6 mm over the bare edges of the board's face (`lit_rail_overlap`),
  clear of the LED package. The lips taper at the top to guide the board in. The board's face stands 0.35 mm
  proud of the wall, and the lips sit 0.15 mm in front of it.
- A tongue on the lid fills the channel and stops 0.1 mm above the board's top edge, so the board can't ride up.
  The lid's edge strip has a wider notch for the rails.
- **Fitting:** feed the wires down the channel first (they go into the wire slot below the pocket), then slide
  the board down, face out, until it sits on the bottom of the pocket.
- The back of the pocket comes forward by `lit_slot_trim` to take up the board's play front to back; the lips
  don't move. With no trim the board rocked about 0.5 mm; 0.5 and 0.4 mm were too tight, and 0.3 mm fits,
  leaving a 1.6 mm slot between the pocket back and the lips.
- To tune it, print `test_led_slot`: just this piece of the wall (pocket, rails, wire slot) on a foot plate, 8 × 14.4 mm
  and 14.7 mm tall. Slide the LED board in to check the fit.
- Underneath, the rails and lips have 45° chamfers back to the wall, so they print without supports.

With `lit_led_rails = false`, the pocket is a plain recess, as before.

#### Test print

`test_button_led` puts everything for the test on one plate, already in print orientation:

- `test_lit_base`: the base from just in front of the ESP32's two rear locating pins to just past the LED pocket.
- `test_lit_lid`: the matching lid section, with both button guide tubes.
- `lit_boot`: wide end down.
- A board prop: a standoff and pin on a small foot, standing in for the ESP32's front standoff, which is outside
  the slice.

```powershell
openscad -D 'part="test_button_led"' -o test_button_led.stl rnet-bridge.scad
```

The pipe comes from the `lit_button` cut and polish jigs (above), which are a separate file. Print the boot with a
brim, or print it separately if your slicer struggles with a small part on a shared plate.

What it checks: the LED board fits the pocket, the wires lie in the slot and groove, the lid section drops over
the LED without hitting it, light from the LED reaches the top of the pipe, and the pipe slides freely in its
bore. With `lit_hub`, the hub strips check the hub's fit on its ledge and pin, and that the lid fingers hold it
(lay the lid strip on the base strip's wall). For a click test, set the base slice and the prop on a flat surface, seat the ESP32 on the two rear pins, and put
the prop's pin through the board's front mounting hole (by the RJ45). The board then sits level at its real
height, and the lid section rests on the base slice's walls.

### LED hub (XA006)

With `lit_hub` (and `lit_button`), the hub sits flat against the inside of the right wall, just behind the RJ45,
about 11.7 mm above the ESP32 (clear of the parts on its top face). Its SH plug comes out over the RJ45, and it
leaves the ESP32's EXT2 header clear from GPIO15 back (GPIO13 and GPIO14 are under it). Its LED sockets face into the case. The SH end points to the front
wall, and the rounded end with the mounting hole points back toward the LED. It is well clear of the ESP32's
antenna, which is at the other end of the board.

- **Base:** a ledge under the hub's lower edge (chamfered underneath so it prints without support) and a pin
  into its mounting hole, its underside cut back at 45° so it prints without support either. Neither reaches
  more than 2.2 mm from the wall, so the ESP32 still drops in past them.
- **Lid:** two fingers. One covers the front of the rounded end, over the pin. The other caps the SH housing's top
  and front. With the lid on, the hub can't come off the pin or lift. The SH end stays open for its cable.
- **Fitting:** put the ESP32 in first. Then press the hub's hole onto the pin, sit its lower edge on the ledge,
  plug in the LED and the SH cable, and fit the lid.

The hub's sizes come from Bambu's STL (`hub_*` settings). `hub_y_front` and `hub_above_pcb` move it. Before
moving it, check the ESP32's right edge under the new spot for tall parts.

Before wiring it to the ESP32-POE-ISO (not part of the model, but needed for the firmware):

- [x] **Wire functions**: which colour is power, GND, data in and data out. Use Bambu's KB003
  documentation and/or a meter. Don't go by colour alone.
- [x] **Supply voltage** the KB003 needs (3.3 V or 5 V). Verified 2026-12-21: on 5 V it accepts the ESP32's
  3.3 V data on GPIO32 (`pio run -e esp32-ledtest`). 3.3 V data is below the WS2812's 0.7 × VDD spec at 5 V,
  so if it ever glitches, power it from 3.3 V or add a level shifter.
- [ ] **Connector**: the 0.8 mm plug doesn't fit the board's 2.54 mm EXT header. Cut it off and crimp
  Dupont pins, or use an adapter or the WS2812 hub (see [issue
  28](https://github.com/sirmeili/rnet-bridge/issues/28)). Inside the case, solder the wires to the 5V, GND
  and GPIO32 holes rather than using Dupont jumpers (the hub's Dupont cable included): the middle lid screw
  pad sits 17.9 mm above the board, over those pins, and a header plus Dupont housing stands about 20 mm.
