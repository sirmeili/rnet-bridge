// =====================================================================
//  Cut-and-sand jig for Bivar PLP5-2 light pipes (5 mm flange, 3.9 mm body)
//
//  Use:
//   1. Push each pipe in from the TOP, flange first into the recess.
//      The dome stands slightly proud so your palm keeps it seated.
//   2. Flip the jig over (domes on a cloth), saw the stub off ~1 mm
//      proud of the bottom face with a fine razor saw.
//   3. Turn the jig back upright, bottom face on wet sandpaper laid on
//      glass or a flat tile, palm on top. Sand in figure-8s until the
//      pipe ends are flush with the bottom face. That face sets the length.
//   4. Keep going through finer grits, then plastic polish, for a clear end.
//   5. Push the pipes out from below with a pencil eraser.
//
//  Result: body length (flange underside to cut end) = pipe_len.
// =====================================================================

// Which pipes to cut. Lengths match rnet-bridge.scad: keep them in sync when the enclosure changes.
pipe_set     = "status"; // [status, lit_button]
status_len   = 20.9;    // PWR/LNK/ACT pipes: pipe_body_length in rnet-bridge.scad
lit_len      = 20.1;    // lit button pipe: the "cut the light pipe body to" echo of rnet-bridge.scad
pipe_len     = pipe_set == "lit_button" ? lit_len : status_len;   // finished body length
n_pipes      = pipe_set == "lit_button" ? 1 : 3;
pitch        = 10;      // spacing between holes

hole_d       = 4.1;     // body 3.9, ribs 4.0 -> ribs just snug when printed
flange_d     = 5.3;     // 5.0 flange + print clearance
flange_seat  = 1.1;     // recess depth (flange is 1.3 tall -> 0.2 mm proud)

end_margin   = 7;
depth        = 16;      // front-to-back
label        = true;

function hole_x(i) = W/2 + (i - (n_pipes - 1)/2)*pitch;   // holes centred

$fn = 64;

W = max((n_pipes - 1)*pitch + 2*end_margin, 24);   // min width fits the label
H = pipe_len + flange_seat;     // flange underside sits pipe_len above the bottom

echo(str("Jig: ", W, " x ", depth, " x ", H, " mm, finished pipe body = ", pipe_len, " mm"));

module cbox(s, c) {             // box with chamfered vertical edges
    hull() for (x = [c, s[0] - c], y = [c, s[1] - c])
        translate([x, y, 0]) cylinder(r=c, h=s[2], $fn=16);
}

difference() {
    cbox([W, depth, H], 1.5);
    for (i = [0:n_pipes - 1]) translate([hole_x(i), depth/2, 0]) {
        // body hole (no chamfer at the bottom: the face supports the cut end while sanding)
        translate([0, 0, -1]) cylinder(d=hole_d, h=H + 2);
        // flange seat
        translate([0, 0, H - flange_seat]) cylinder(d=flange_d, h=flange_seat + 1);
    }
    // length marking on the front face
    if (label)
        translate([W/2, 0.5, H/2]) rotate([90, 0, 0]) linear_extrude(1)
            text(str(pipe_len, " mm"), size=3.5, halign="center", valign="center",
                 font="Liberation Sans:style=Bold");
}

// preview with pipes in place (not for printing)
show_pipes = false;
if (show_pipes) for (i = [0:n_pipes - 1])
    color("lightblue", 0.7) translate([hole_x(i), depth/2, H - flange_seat]) {
        translate([0, 0, -pipe_len - 14]) cylinder(d=3.9, h=pipe_len + 14);
        cylinder(d=5.0, h=0.6);
        translate([0, 0, 0.6]) scale([1, 1, 0.28]) sphere(d=5.0);
    }
