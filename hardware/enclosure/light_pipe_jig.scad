// =====================================================================
//  Cut and polish jigs for Bivar PLP5-2 light pipes (5 mm flange, 3.9 mm body)
//
//  Two jigs per pipe set (jig = "cut" / "polish"). The cut jig is
//  cut_allowance longer, so the saw cut leaves stock to sand away.
//
//  Use:
//   1. CUT jig: push each pipe in from the TOP, flange first into the
//      recess. Flip it over (domes on a cloth) and saw the stub off flush
//      with the bottom face with a fine razor saw.
//   2. Move the pipes to the POLISH jig. Bottom face on wet sandpaper laid
//      on glass or a flat tile, palm on top so the domes stay seated. Sand
//      in figure-8s until the pipe ends are flush with the bottom face.
//      That face sets the length.
//   3. Keep going through finer grits, then plastic polish, for a clear end.
//   4. Push the pipes out from below with a pencil eraser.
//
//  Result: body length (flange underside to cut end) = pipe_len.
// =====================================================================

// Which pipes to cut. Lengths match rnet-bridge.scad: keep them in sync when the enclosure changes.
pipe_set     = "status"; // [status, lit_button]
status_len   = 20.9;    // board LED (PWR/LNK/ACT) pipes: pipe_body_length in rnet-bridge.scad
lit_len      = 20.1;    // lit button pipe: the "cut the light pipe body to" echo of rnet-bridge.scad
pipe_len     = pipe_set == "lit_button" ? lit_len : status_len;   // finished body length
n_pipes      = pipe_set == "lit_button" ? 1 : 3;
jig          = "cut";    // [cut, polish]
cut_allowance = 1.0;    // cut jig is this much longer than the polish jig
jig_len      = jig == "cut" ? pipe_len + cut_allowance : pipe_len;   // body length this jig sets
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
H = jig_len + flange_seat;      // flange underside sits jig_len above the bottom

echo(str(jig == "cut" ? "Cut" : "Polish", " jig: ", W, " x ", depth, " x ", H,
         " mm, pipe body = ", jig_len, " mm (finished ", pipe_len, " mm)"));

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
            text(str(jig == "cut" ? "CUT " : "POL ", jig_len), size=3.5, halign="center", valign="center",
                 font="Liberation Sans:style=Bold");
}

// preview with pipes in place (not for printing)
show_pipes = false;
if (show_pipes) for (i = [0:n_pipes - 1])
    color("lightblue", 0.7) translate([hole_x(i), depth/2, H - flange_seat]) {
        translate([0, 0, -jig_len - 14]) cylinder(d=3.9, h=jig_len + 14);
        cylinder(d=5.0, h=0.6);
        translate([0, 0, 0.6]) scale([1, 1, 0.28]) sphere(d=5.0);
    }
