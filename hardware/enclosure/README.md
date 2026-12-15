# RNET Bridge enclosure

3D-printable case for the bridge hardware (SPEC §2): an Olimex ESP32-POE-ISO (rev J+) and an Olimex
MOD-RS232 (rev A), mounted in a line.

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
| `lid_inlay` | optional | The lid text and LED labels as separate bodies, for a second-colour inlay. |
| `test_front`, `test_back`, `test_lid_leds` | optional | Small slices for checking the RJ45, DB9, and light-pipe fit before a full print. |
| `test_lit_base`, `test_lit_lid` | optional | Matching ~32 mm sections of the base and lid around the lit button, for testing the LED, wires, boot, and pipe without a full print. See below. |
| `assembly`, `fit`, `inlay_check` | no | Previews with stand-in boards. |
| `lid_asm`, `plunger_asm`, `g_*` | no | Parts in assembled position, for the viewer (`manifest.json`). |

Exported STL/3MF files aren't committed. Generate them from the `.scad` file.

### Light-pipe cutting jigs

`light_pipe_jig.scad` is a separate model: a block that holds PLP5-2 light pipes so they can be cut and sanded
to one length. Two settings pick the jig:

- `pipe_set`: `status` (3 holes, 20.9 mm finished, the PWR/LNK/ACT pipes) or `lit_button` (1 hole, 20.1 mm).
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
- Optional: 3 × Bivar PLP5-2-625 light pipes over the PWR/LNK/ACT LEDs (`light_pipes`).
- Optional: lit user button (`lit_button`). One more PLP5 light pipe acts as the button plunger. An RGB status
  LED sits in a pocket on the inside of the base's right wall and shines into the pipe through a window in the
  lid's guide tube, so the lid still comes off without the LED. Its wires run down a groove in the wall to the
  floor. The planned LED is a Bambu Lab WS2812 RGB LED (KB003), with the wires soldered to the board and an
  IDC 0.8 mm 4-pin plug on the other end.
- Optional: two 12.7 mm hook-and-loop straps or zip ties through the floor slots for rail mounting
  (`strap_slots`). The flat bottom also suits adhesive strips. Screw tabs are available as `mount_ears`.

## Measure before printing

These values in `rnet-bridge.scad` are marked `<-- measure` / `<-- check`. Confirm them on the real
boards, or print the test slices:

- `db9_above_pcb`: height of the DB9 centre above the bottom of the MOD-RS232 PCB.
- `db9_wide_up`: which way up the DB9's D shape faces.
- `btn_switch_h`, `plunger_tip_d`: button height and actuator size, for the plungers.
- `pipe_leds`: LED positions, taken from the Olimex rev J drawing.

### Lit button LED (KB003)

The pocket and groove were first modelled from Bambu's STL. Measured on the part (2026-12-15):

- [x] **Board** 6 × 6 mm, 3.3 mm thick including the LED and the solder joints → `lit_led_board`. The echoed
  "LED board to guide tube clearance" is now 0.49 mm (the model refuses to render below 0.3).
- [x] **Wires**: a flat bundle about 3.5 mm wide where they leave the board, twisting down to 0.67 mm. A 4 mm wide,
  3 mm tall slot under the pocket (`wire_exit_width`, `wire_exit_height`) takes the flat part and tapers into the
  1.2 mm groove (`wire_groove_width`, `wire_groove_depth`), which runs to the floor between two side vents.
- [ ] **Wire exit position** → `wire_exit_offset`. Hold the board with the LED facing you and the wires hanging
  down, as it sits in the wall. Measure how far the middle of the wire bundle is from the board's centre line,
  left or right. Positive = toward the DB9 end of the case, which is your left when you look at the LED from
  inside the case. 0 = centred (the current guess).
- [ ] **Light through the window**: with the boot and pipe fitted, check the colour is visible on top of the
  button, and adjust `lit_led_case_z` / `lit_window_d` if it's dim.

#### Test print

`test_lit_base` and `test_lit_lid` cut the base and lid from just in front of the ESP32's two rear locating pins
to just past the LED pocket. Print both (the lid section is already flipped), plus one `lit_boot` and a pipe cut
with the `lit_button` jigs.

```powershell
openscad -D 'part="test_lit_base"' -o test_lit_base.stl rnet-bridge.scad
openscad -D 'part="test_lit_lid"' -o test_lit_lid.stl rnet-bridge.scad
```

What it checks: the LED board fits the pocket, the wires lie in the slot and groove, the lid section drops over
the LED without hitting it, light from the LED reaches the top of the pipe, and the pipe slides freely in its
bore. For a rough click test, seat the ESP32 on the two rear pins and prop its front end up 5 mm (the standoff
height) so it sits level. The front pin and standoff aren't in the slice.

Before wiring it to the ESP32-POE-ISO (not part of the model, but needed for the firmware):

- [ ] **Wire functions**: which colour is power, GND, data in and data out. Use Bambu's KB003
  documentation and/or a meter. Don't go by colour alone.
- [ ] **Supply voltage** the KB003 needs (3.3 V or 5 V). With a 5 V supply, check the LED accepts the ESP32's
  3.3 V data signal.
- [ ] **Connector**: the 0.8 mm plug doesn't fit the board's 2.54 mm EXT header. Cut it off and crimp
  Dupont pins, or use an adapter or the WS2812 hub. See `docs/plans/status-led.md`.
