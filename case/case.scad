// SPDX-License-Identifier: CC0-1.0
// Snap-fit case for zz-si468x-dab-usb, all dimensions in mm
part = "both"; // ["base", "lid", "light", "both", "assembly"]

/* [Board] */
pcb = [55, 32, 1.6];  // length, width, thickness
holes = [[2.5, 2.5], [52.5, 2.5], [2.5, 29.5], [52.5, 29.5]]; // mount holes
hole_d = 2.2;         // mount hole diameter

/* [Case] */
gap = 0.3;            // PCB to wall
wall = 2.4;           // side walls
floor_t = 1.6;        // bottom thickness
roof_t = 1.6;         // top thickness
under = 2.5;          // room below PCB, SMA legs 1.9
over = 9.9;           // room above PCB, SMA body 9.5
corner = 3;           // outer corner radius

/* [Mounting] */
post_d = 4.4;         // post diameter
peg_d = 1.9;          // peg diameter
peg_h = 1.5;          // peg length below PCB
peg_tip = 0.5;        // peg chamfer height
peg_taper = 0.8;      // peg tip diameter reduction
bore_play = 0.5;      // bore diameter over peg
bore_extra = 0.5;     // bore depth below peg
press = 0.05;         // bottom post preload on PCB

/* [Snap] */
skirt_h = 4;          // lid skirt overlap
skirt_t = 1.1;        // lid skirt thickness
fit = 0.15;           // skirt to base clearance
snap = 0.5;           // bump height
snap_w = 8;           // bump width
snap_x = [14, 41];    // bump positions on long sides
snap_z = 1.2;         // bump above skirt edge
snap_half = 0.8;      // bump half height
groove_play = 0.6;    // groove width over bump
groove_extra = 0.15;  // groove depth over engagement
slit_w = 0.8;         // flex slit width
slit_off = 0.5;       // slit centre from bump end
notch = [0.8, 6, 1.2]; // pry notch depth, width, height
notch_y = 3;          // pry notch position

/* [USB] */
usb_y = 16;           // centre
usb = [9.5, 3.6];     // opening width, height above PCB
usb_z = 1.63;         // plug axis above PCB
plug = [12.8, 7];     // plug recess width, height
plug_depth = 1;       // plug recess depth

/* [SMA] */
sma_y = 17.75;        // centre
sma_axis = 6.4;       // axis above PCB
sma_d = 6.8;          // thread slot, thread 6.2
sma_nut = 10.5;       // plug nut recess diameter
sma_wall = 1;         // wall left in recess

/* [LEDs] */
leds = [11.4, 16.4, 21.4]; // x positions
led_y = 2.4;          // y position
led_d = 2;            // light pipe diameter
led_wall = 0.8;       // guide tube wall
led_gap = 1.5;        // pipe end above PCB

/* [Hidden] */
$fn = 48;
eps = 0.01;           // cut overlap
z_pcb = floor_t + under;   // PCB bottom
z_top = z_pcb + pcb.z;     // PCB top = seam
z_roof = z_top + over;     // ceiling
inner = [pcb.x + 2 * gap, pcb.y + 2 * gap];
outer = inner + 2 * [wall, wall];
y_lo = -gap - wall + skirt_t; // skirt inner face
y_hi = pcb.y + gap + wall - skirt_t;

module rrect(size, r, h) {
  translate([r, r, 0]) linear_extrude(h) offset(r) square(size - 2 * [r, r]);
}

// outline inset from the outer wall
module outline(inset, h) {
  translate([-gap - wall + inset, -gap - wall + inset, 0])
    rrect(outer - 2 * [inset, inset], max(corner - inset, 0.4), h);
}

module cavity(z, h) {
  translate([-gap, -gap, z]) cube([inner.x, inner.y, h]);
}

// snap ridge on a long wall; y = face, dir = into the case
module ridge(x, y, dir, w, d) {
  translate([x - w / 2, y, z_top - skirt_h + snap_z])
    rotate([0, 90, 0]) linear_extrude(w)
      polygon([[-snap_half, -dir * eps], [0, dir * d],
               [snap_half, -dir * eps]]);
}

module usb_cut() {
  translate([-gap - wall - 1, usb_y - usb.x / 2, z_top - eps])
    cube([wall + 2, usb.x, usb.y]);
  translate([-gap - wall - 1, usb_y - plug.x / 2, z_top + usb_z - plug.y / 2])
    cube([plug_depth + 1, plug.x, plug.y]);
}

// thread slot, nut recess
module sma_cut() {
  x0 = pcb.x + gap;
  translate([x0 - 1, sma_y - sma_d / 2, z_top - eps])
    cube([wall + 2, sma_d, sma_axis]);
  translate([x0 - 1, sma_y, z_top + sma_axis]) rotate([0, 90, 0])
    cylinder(d = sma_d, h = wall + 2);
  translate([x0 + sma_wall, sma_y, z_top + sma_axis]) {
    rotate([0, 90, 0]) cylinder(d = sma_nut, h = wall);
    translate([0, -sma_nut / 2, 0]) cube([wall, sma_nut, 10]);
  }
}

module base() {
  difference() {
    union() {
      outline(0, z_top - skirt_h);
      translate([0, 0, z_top - skirt_h - eps])
        outline(skirt_t + fit, skirt_h + eps);
    }
    cavity(floor_t, z_top);
    usb_cut();
    for (x = snap_x) {
      ridge(x, y_lo + fit, 1, snap_w + groove_play,
            snap - fit + groove_extra);
      ridge(x, y_hi - fit, -1, snap_w + groove_play,
            snap - fit + groove_extra);
    }
  }
  // support posts with peg bores
  for (h = holes) translate([h.x, h.y, floor_t - eps]) difference() {
    cylinder(d = post_d, h = under + press + eps);
    translate([0, 0, under - peg_h - bore_extra])
      cylinder(d = peg_d + bore_play, h = peg_h + 1);
  }
}

// solid light pipes, second material
module lights() {
  for (x = leds) translate([x, led_y, z_top + led_gap])
    cylinder(d = led_d, h = over + roof_t - led_gap);
}

module lid() {
  difference() {
    union() {
      difference() {
        translate([0, 0, z_top]) outline(0, over + roof_t);
        cavity(z_top - 1, over + 1);
      }
      // skirt
      difference() {
        translate([0, 0, z_top - skirt_h]) outline(0, skirt_h + eps);
        translate([0, 0, z_top - skirt_h - 1]) outline(skirt_t, skirt_h + 2);
      }
      for (x = snap_x) {
        ridge(x, y_lo, 1, snap_w, snap);
        ridge(x, y_hi, -1, snap_w, snap);
      }
      // posts and pegs
      for (h = holes) translate([h.x, h.y, 0]) {
        translate([0, 0, z_top]) cylinder(d = post_d, h = over + eps);
        translate([0, 0, z_pcb - peg_h + peg_tip])
          cylinder(d = peg_d, h = pcb.z + peg_h - peg_tip + eps);
        translate([0, 0, z_pcb - peg_h])
          cylinder(d1 = peg_d - peg_taper, d2 = peg_d, h = peg_tip + eps);
      }
      // light guides
      for (x = leds) translate([x, led_y, z_top + led_gap])
        cylinder(d = led_d + 2 * led_wall,
                 h = over - led_gap + eps);
    }
    lights();
    usb_cut();
    sma_cut();
    // slits to let the snap tabs flex
    for (x = snap_x, s = [-1, 1], y = [-gap - wall - 1, y_hi - 0.5])
      translate([x + s * (snap_w / 2 + slit_off) - slit_w / 2, y, z_top - skirt_h - 1])
        cube([slit_w, skirt_t + 1.5, skirt_h + 1]);
    // pry notch
    translate([pcb.x + gap + wall - notch.x, notch_y, z_top - skirt_h - eps])
      cube([notch.x + 0.2, notch.y, notch.z]);
  }
}

// print orientation: roof on the bed
module print_pos() {
  translate([0, pcb.y, z_roof + roof_t]) rotate([180, 0, 0]) children();
}

// rough part envelopes for fit checks
module board() {
  translate([0, 0, z_pcb]) difference() {
    cube(pcb);
    for (h = holes) translate([h.x, h.y, -1]) cylinder(d = hole_d, h = 4);
  }
  translate([0, 0, z_top]) {
    translate([-0.5, usb_y - 4.47, 0]) cube([7.35, 8.94, 3.26]); // J1
    translate([48, sma_y - 3, 0]) cube([6, 6, 9.5]);             // J2
    translate([54, sma_y, sma_axis]) rotate([0, 90, 0])
      cylinder(d = 6.2, h = 8.5);
  }
}

if (part == "base") base();
if (part == "lid") print_pos() lid();
if (part == "light") print_pos() lights();
if (part == "both") {
  base();
  translate([0, outer.y + 5, 0]) print_pos() {
    lid();
    color("white") lights();
  }
}
if (part == "assembly") {
  base();
  color("green") board();
  %lid();
  color("white") lights();
}
if (part == "chk_base") intersection() { base(); board(); }
if (part == "chk_lid") intersection() { lid(); board(); }
if (part == "chk_case") intersection() { base(); lid(); }
if (part == "chk_light") intersection() { lid(); lights(); }
