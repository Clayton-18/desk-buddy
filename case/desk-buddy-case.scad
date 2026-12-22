// Desk Buddy case, v2: a small retro TV.
// Holds a Waveshare ESP32-C6-LCD-1.47, a USB-C screw-terminal plug
// (Amazon B0H6L3Q6T3) and a 702030 LiPo (about 7 x 20 x 32 mm).
// v2 is about 7.5 mm taller than v1, all of it added at the bottom: the
// battery now lies flat in that space, under the plug and the board. That
// leaves room behind the plug, whose screw end is thicker on one side, and
// the end space holds the jumper-wire join (the battery's plug with two
// jumper pins pushed in, about 23 mm long and stiff).
//
// Parts (print each STL once, no supports):
//   front      body: screen window, top press-button, board pocket
//   back       back plate: 4 posts hold the board against the window
//   cap        left end door: battery and plug slide out here
//   cap_cable  same door with a hole, for running on a USB cable
//
// Model space: X = right (seen from the front), Y = up, and the third axis
// is depth D (0 = front of the screen glass, growing toward the back).
// Everything is drawn in that space and mirrored once at the end, so the
// real object comes out the right way round.
//
// Board numbers come from Waveshare's drawing:
// https://www.waveshare.com/wiki/ESP32-C6-LCD-1.47

part = "assembly";  // assembly | exploded | front | back | cap | cap_cable | check_*
$fn = 56;
e = 0.01;

// ---------------- board ----------------
PCB_L = 36.37;  PCB_W = 20.32;  PCB_T = 0.84;
PCB_BACK = 5.10;                // screen glass front -> back of the PCB
PCB_FRONT = PCB_BACK - PCB_T;
SO_H = 2.5;  SO_TOP = PCB_BACK + SO_H;  SO_D = 3.7;  SO_HOLE = 1.6;   // M2 nuts on the back
STANDOFFS = [[2.40, 2.00], [2.40, 18.32], [34.40, 3.52], [34.40, 16.80]];
LCM_W = 19.39;  LCM_L = 36.28;
LCM_X0 = (PCB_L - LCM_L) / 2;  LCM_Y0 = (PCB_W - LCM_W) / 2;
AA_X1 = LCM_X0 + LCM_L - 1.00;  AA_X0 = AA_X1 - 32.35;   // visible screen area
AA_Y0 = LCM_Y0 + 1.00;          AA_Y1 = AA_Y0 + 17.39;
USB_X0 = -1.25;  USB_X1 = 6.10;  USB_YC = PCB_W / 2;  USB_W = 9.14;
USB_D0 = PCB_BACK;  USB_D1 = 8.38;  USB_DC = (USB_D0 + USB_D1) / 2;
BTN_X = 7.035;  BTN_OUT = 1.43;  BTN_D0 = 5.46;  BTN_D1 = 6.53;  BTN_LEN = 2.07;
BOOT_TIP = PCB_W + BTN_OUT;     // top button plunger tip (Y)

// ---------------- USB-C screw-terminal plug ----------------
// 31.5 x 13 x 12 mm (listing). Measured from a side photo of the same part:
// the USB-C tip sits 3.1 mm from its flat face; the other face is 3.1 mm
// away along the neck and 8.6 mm away at the screw end (the screws are on
// that thick side). Modeled 0.4 mm bigger on every side. It goes in with
// the screws toward the back plate; the other way round it hits the front.
AD_LEN = 31.5;  AD_PLUG = 6.65;  AD_W = 13.0;
AD_FRONT = 3.5;   AD_NECK = 3.5;   AD_BACK = 9.0;   AD_NECK_L = 10.5;
AD_X1 = USB_X0;                         // plug body face meets the port face
AD_X0 = AD_X1 - (AD_LEN - AD_PLUG);

// ---------------- battery ----------------
// Qimoo 702030: 7 x 20 x 32 mm in the listing's size chart. It lies flat in
// the bottom of the case (thickness up, width front to back).
BAT_L = 32.0;  BAT_W = 20.0;  BAT_T = 7.0;
BAT_T_MAX = 7.4;  BAT_W_MAX = 20.6;  BAT_L_MAX = 33.0;   // what the space allows

// ---------------- case ----------------
FIT = 0.25;
FW = 1.2;   W = 1.6;   BP = 1.6;        // front wall, side walls, back plate
XL = -32.5; XR = PCB_L + FIT;           // inside faces
SHELF_T = 1.6;                          // shelf under the board's bottom edge
SHELF_Y = -0.23 - SHELF_T;              // its underside: 0.4 mm below the RESET plunger
YB = SHELF_Y - 0.4 - BAT_T_MAX - 0.05;  // floor: room for the flat battery under the shelf
GROW = -2.2 - YB;                       // how much taller than v1 (about 7.5 mm)
YT = 22.3;
DB = 21.0;                              // inside face of the back plate
X0 = XL - W;  X1 = XR + W;
Y0 = YB - W;  Y1 = YT + W;
D0 = -FW;     D1 = DB + BP;
RC = 3;   CH = 1.0;                     // corner radius, edge chamfer
CAP_X = -31.0;                          // seam between body and end door
RAIL_D = 13.0;                          // plug guide rails stop here
CT_X1 = -25.0;  CT_D0 = 1.0;  CT_D1 = 11.0;   // the door's snap tabs reach in to here
BAT_X0 = CT_X1 + 0.2;                   // battery's door end sits just past the door's bottom tab
BSTOP_X = BAT_X0 + BAT_L_MAX + 0.3;     // floor rib that stops the battery sliding under the board

// top press-button (a springy tongue cut into the top wall)
TX0 = BTN_X - 4;  TX1 = BTN_X + 4;  TD0 = 0.2;  TD1 = 15.0;
SLOT = 0.6;  TT = 1.0;  PRESS_D = 6.0;
NUB_Y = BOOT_TIP + 0.4;                 // 0.4 mm gap above the plunger at rest

TAB_L = 6.0;  TAB_T = 1.0;  BUMP = 0.35;

// ================= helpers =================
module rrect(x0, x1, y0, y1, r)
    translate([x0 + r, y0 + r]) offset(r = r) square([x1 - x0 - 2 * r, y1 - y0 - 2 * r]);

module slab(d0, d1) translate([0, 0, d0]) linear_extrude(d1 - d0) children();

module outer() hull() {
    slab(D0, D0 + e)       rrect(X0 + CH, X1 - CH, Y0 + CH, Y1 - CH, RC - CH);
    slab(D0 + CH, D1 - CH) rrect(X0, X1, Y0, Y1, RC);
    slab(D1 - e, D1)       rrect(X0 + CH, X1 - CH, Y0 + CH, Y1 - CH, RC - CH);
}

module cavity() slab(0, DB + e) rrect(XL, XR, YB, YT, 0.5);   // tight inside corners leave room for the battery

// Ramped snap bumps: a long gentle slope on the leading side (the side that
// goes in first) and a short steep side that holds the part in place.
// bump_x: part travels along +X (the door), bump grows along +Y or -Y
module bump_x(x0, len, y0, d0, dlen, h, up) {
    hull() {
        translate([x0, up ? y0 : y0 - e, d0]) cube([e, e, dlen]);
        translate([x0 + len * 0.15, up ? y0 : y0 - h, d0]) cube([len * 0.2, h, dlen]);
        translate([x0 + len, up ? y0 : y0 - e, d0]) cube([e, e, dlen]);
    }
}
// bump_d: part travels along -D (the back plate), bump grows along +Y or -Y
module bump_d(x0, xlen, y0, d0, len, h, up) {
    hull() {
        translate([x0, up ? y0 : y0 - e, d0 + len]) cube([xlen, e, e]);
        translate([x0, up ? y0 : y0 - h, d0 + len * 0.65]) cube([xlen, h, len * 0.2]);
        translate([x0, up ? y0 : y0 - e, d0]) cube([xlen, e, e]);
    }
}

// ================= front body =================
FOOT_H = 3.5;
FEET = [(X0 + X1) / 2 - 25, (X0 + X1) / 2 + 25];
module feet() for (cx = FEET) slab(D0, DB - 0.4)
    polygon([[cx - 6, Y0 + 1.2], [cx + 6, Y0 + 1.2], [cx + 4.5, Y0 - FOOT_H], [cx - 4.5, Y0 - FOOT_H]]);

module window2d() rrect(AA_X0 - 0.4, AA_X1 + 0.4, AA_Y0 - 0.4, AA_Y1 + 0.4, 2.0);
module window_cut() {
    hull() {
        slab(D0 - e, D0) offset(r = 0.8) window2d();
        slab(D0 + 0.8, D0 + 0.8 + e) window2d();
    }
    slab(D0 + 0.7, 0.5) window2d();
}

GD = 0.5;  // depth of the face markings
GRILLE_N = 8;  GRILLE_TOP = 20.0;
GRILLE_BOT = GRILLE_TOP - 1.1 - (GRILLE_N - 1) * 2.3;
DIAL_Y = (GRILLE_BOT + Y0 + 2.0) / 2;   // dials centred under the grille
module front_marks() {
    // speaker grille
    for (i = [0:GRILLE_N - 1]) slab(D0 - e, D0 + GD)
        rrect(-28.5, -4.5, GRILLE_TOP - 1.1 - i * 2.3, GRILLE_TOP - i * 2.3, 0.5);
    // two dials
    for (cx = [-22.5, -10.5]) translate([cx, DIAL_Y, 0]) slab(D0 - e, D0 + GD) {
        difference() { circle(d = 6.6); circle(d = 5.0); }
        rotate(45) translate([-0.4, 0]) square([0.8, 2.2]);
    }
    // line between the panel and the screen
    slab(D0 - e, D0 + GD) rrect(-0.95, -0.35, Y0 + 2.5, Y1 - 2.5, 0.25);
    // name badge under the screen
    translate([(AA_X0 + AA_X1) / 2, (Y0 + 1.6 + AA_Y0 - 1.2) / 2, 0]) slab(D0 - e, D0 + GD)
        text("BUDDY", size = 3.4, halign = "center", valign = "center", spacing = 1.15,
             font = "Liberation Sans:style=Bold");
}

module tongue_cuts() {
    translate([TX0 - SLOT, YT - 0.3, TD0 - SLOT]) cube([SLOT, W + 1, TD1 - TD0 + SLOT]);
    translate([TX1, YT - 0.3, TD0 - SLOT]) cube([SLOT, W + 1, TD1 - TD0 + SLOT]);
    translate([TX0 - SLOT, YT - 0.3, TD0 - SLOT]) cube([TX1 - TX0 + 2 * SLOT, W + 1, SLOT]);
    translate([TX0, YT - e, TD0]) cube([TX1 - TX0, W - TT + e, TD1 - TD0]);   // thin it from inside
}
module nub() translate([BTN_X - 1.25, NUB_Y, PRESS_D - 1.4]) cube([2.5, YT + (W - TT) - NUB_Y + e, 2.8]);

DOME_D = 7;  DOME_H = 0.9;  DOME_R = (pow(DOME_D / 2, 2) + DOME_H * DOME_H) / (2 * DOME_H);
module dome() intersection() {
    translate([BTN_X, Y1 + DOME_H - DOME_R, PRESS_D]) sphere(r = DOME_R, $fn = 120);
    translate([BTN_X, Y1 - e, PRESS_D]) rotate([-90, 0, 0]) cylinder(d = DOME_D + 0.2, h = DOME_H + 1);
}

RIB_D = 5.0;   // pocket ribs stop just short of the PCB's back face
module ribs() difference() {
    union() {
        translate([-2.15, PCB_W + 0.23, 0]) cube([XR + 2.15, YT - (PCB_W + 0.23) + e, RIB_D]);
        translate([-2.15, SHELF_Y, 0])       cube([XR + 2.15 + e, SHELF_T, RIB_D]);   // the battery passes under it
        translate([-2.15, SHELF_Y, 0])       cube([0.8, 3.0 - SHELF_Y, RIB_D]);
        translate([-2.15, 17.3, 0])          cube([0.8, YT - 17.3 + e, RIB_D]);
    }
    translate([TX0 - SLOT - 0.4, 0, -1]) cube([TX1 - TX0 + 2 * SLOT + 0.8, 40, RIB_D + 2]);  // room for the tongue
    translate([4.0, -10, -1]) cube([6.0, 12, RIB_D + 2]);                                    // keep clear of RESET
}

module battery_stop() translate([BSTOP_X, YB - e, 0]) cube([1.2, 2.5 + e, DB - 0.4]);

module rails() {   // guide the plug (and a cable) straight into the port
    translate([-16, USB_YC - AD_W / 2 - 0.5 - 1.0, 0]) cube([16 - 2.15, 1.0, RAIL_D]);
    translate([-16, USB_YC + AD_W / 2 + 0.5, 0])       cube([16 - 2.15, 1.0, RAIL_D]);
}

module bp_grooves() {   // catches for the back plate's snap tabs
    for (x = [-26, 16]) translate([x - 0.3, YT - e, DB - TAB_L - 0.2]) cube([8.6, 0.5, 1.9]);
    translate([16 - 0.3, YB - 0.5, DB - TAB_L - 0.2]) cube([8.6, 0.5 + e, 1.9]);
    translate([XR - e, 6 - 0.3, DB - TAB_L - 0.2]) cube([0.5, 8.6, 1.9]);
}
module cap_dimples() {  // catches for the door's snap tabs
    translate([-26.9, YT - e, 0.8]) cube([1.9, 0.5, 10.4]);
    translate([-26.9, YB - 0.5, 0.8]) cube([1.9, 0.5 + e, 10.4]);
}

module front_d() {
    difference() {
        union() {
            difference() {
                intersection() { outer(); translate([CAP_X, -50, D0 - 1]) cube([100, 100, DB - D0 + 1]); }
                cavity();
            }
            feet(); ribs(); rails(); dome(); battery_stop();
        }
        window_cut(); front_marks(); tongue_cuts(); bp_grooves(); cap_dimples();
    }
    nub();
}

// ================= back plate =================
POST_D = 3.4;
module posts() for (p = STANDOFFS) translate([p[0], p[1], 0]) {
    translate([0, 0, SO_TOP + 0.05]) cylinder(d = POST_D, h = DB - (SO_TOP + 0.05) + e);
    translate([0, 0, SO_TOP + 0.05 - 1.0]) cylinder(d1 = 1.0, d2 = 1.4, h = 1.0 + e);   // finds the nut's hole
}
module bp_tab_y(x0, top) {
    yy = top ? YT - 0.1 - TAB_T : YB + 0.1;
    translate([x0, yy, DB - TAB_L]) cube([8, TAB_T, TAB_L + e]);
    bump_d(x0, 8, top ? yy + TAB_T : yy, DB - TAB_L + 0.1, 1.4, BUMP, top);
}
module bp_tab_x() {
    xx = XR - 0.1 - TAB_T;
    translate([xx, 6, DB - TAB_L]) cube([TAB_T, 8, TAB_L + e]);
    // bump along +X
    hull() {
        translate([xx + TAB_T, 6, DB - TAB_L + 0.1 + 1.4]) cube([e, 8, e]);
        translate([xx + TAB_T, 6, DB - TAB_L + 0.1 + 0.91]) cube([BUMP, 8, 0.28]);
        translate([xx + TAB_T, 6, DB - TAB_L + 0.1]) cube([e, 8, e]);
    }
}
module back_text() translate([(CAP_X + X1) / 2, (YB + YT) / 2, D1 - 0.45]) linear_extrude(1)
    mirror([1, 0, 0]) text("desk buddy", size = 4.4, halign = "center", valign = "center",
                           font = "Liberation Sans:style=Bold");

module back_d() {
    difference() {
        intersection() { outer(); translate([CAP_X, -50, DB]) cube([100, 100, 10]); }
        back_text();
    }
    posts();
    bp_tab_y(-26, true); bp_tab_y(16, true); bp_tab_y(16, false); bp_tab_x();
}

// ================= end door =================
module cap_tabs() {
    for (top = [true, false]) {
        yy = top ? YT - 0.1 - TAB_T : YB + 0.1;
        translate([XL - e, yy, CT_D0]) cube([CT_X1 - XL + e, TAB_T, CT_D1 - CT_D0]);
        translate([XL - e, top ? yy + TAB_T - e : YB - e, CT_D0]) cube([CAP_X - XL + e, 0.1 + 2 * e, CT_D1 - CT_D0]);
        bump_x(CT_X1 - 1.6, 1.4, top ? yy + TAB_T : yy, CT_D0, CT_D1 - CT_D0, BUMP, top);
    }
    translate([XL - e, YB + 2.0, 0.1]) cube([-27.0 - XL + e, 18.0 - (YB + 2.0), 0.8]);   // keeps the door square to the front
}
// "RED TO RED" cut into the inside of the door: it's what you see when the
// battery comes out to charge, which is when the jumpers get pushed back in.
module door_note() translate([XL - 0.5, (YB + YT) / 2, (D0 + D1) / 2]) rotate([90, 0, 90]) linear_extrude(1)
    mirror([1, 0, 0]) text("RED TO RED", size = 2.9, halign = "center", valign = "center", font = "Liberation Sans:style=Bold");
module cable_cut() {
    translate([X0 - 1, USB_YC, USB_DC]) rotate([0, 90, 0]) cylinder(d = 6.5, h = CAP_X - X0 + 2);
    translate([X0 - 1, Y0 - 5, USB_DC - 2.6]) cube([CAP_X - X0 + 2, USB_YC - (Y0 - 5), 5.2]);
}
module cap_d(cable = false) {
    difference() {
        union() {
            difference() {
                intersection() { outer(); translate([X0 - 5, -50, D0 - 5]) cube([CAP_X - X0 + 5, 100, 50]); }
                cavity();
            }
            cap_tabs();
        }
        if (cable) cable_cut();
        else door_note();     // the cable door has no battery behind it
        // fingernail notch under the seam
        translate([CAP_X - 1.4, Y0 - 1, 7]) cube([1.4 + e, 1.0 + 1, 8]);
    }
}

// ================= parts you buy (for checking and pictures) =================
module board(face = true) {
    color("#151515") translate([LCM_X0, LCM_Y0, 0]) cube([LCM_L, LCM_W, PCB_FRONT]);
    color("#0d4f2a") translate([0, 0, PCB_FRONT]) linear_extrude(PCB_T) rrect(0, PCB_L, 0, PCB_W, 1.2);
    color("gold") for (p = STANDOFFS) translate([p[0], p[1], PCB_BACK])
        difference() { cylinder(d = SO_D, h = SO_H); translate([0, 0, -1]) cylinder(d = SO_HOLE, h = SO_H + 2); }
    color("silver") translate([USB_X0, USB_YC - USB_W / 2, USB_D0]) cube([USB_X1 - USB_X0, USB_W, USB_D1 - USB_D0]);
    for (top = [true, false]) {
        color("#dddddd") translate([BTN_X - 2.15, top ? PCB_W - 2.2 : 0, PCB_BACK]) cube([4.3, 2.2, 1.83]);
        color("#444444") translate([BTN_X - BTN_LEN / 2, top ? PCB_W : -BTN_OUT, BTN_D0]) cube([BTN_LEN, BTN_OUT, BTN_D1 - BTN_D0]);
    }
    color("#333333") translate([-0.95, 4, 0.1]) cube([1.0, 12.3, 2.1]);       // screen ribbon loop
    color("#c8c8c8") translate([8.0, 4.1, PCB_BACK]) cube([5.7, 12.2, 1.5]);   // SD slot
    if (face) color("#7fe3ff") translate([0, 0, -0.06]) linear_extrude(0.05)
        for (x = [12.5, 25.5]) translate([x, 10.2]) offset(r = 2.2) square([3.2, 6.5], center = true);
}
module adapter() {
    color("silver")  translate([AD_X1, USB_YC - 4.15, USB_DC - 1.3]) cube([AD_PLUG, 8.3, 2.6]);
    color("#1b1b1b") translate([AD_X1 - AD_NECK_L, USB_YC - AD_W / 2, USB_DC - AD_FRONT]) cube([AD_NECK_L, AD_W, AD_FRONT + AD_NECK]);
    color("#1b1b1b") translate([AD_X0 + 6.4, USB_YC - AD_W / 2, USB_DC - AD_FRONT]) cube([AD_X1 - AD_NECK_L - AD_X0 - 6.4 + e, AD_W, AD_FRONT + AD_BACK]);
    color("#1f9d3a") translate([AD_X0, USB_YC - AD_W / 2, USB_DC - AD_FRONT]) cube([6.4 + e, AD_W, AD_FRONT + AD_BACK]);
    color("red")   translate([AD_X0 - 3, USB_YC - 2.5, USB_DC]) rotate([0, 90, 0]) cylinder(d = 1.4, h = 3 + e);
    color("black") translate([AD_X0 - 3, USB_YC + 2.5, USB_DC]) rotate([0, 90, 0]) cylinder(d = 1.4, h = 3 + e);
}
// lying flat on the floor: length along X, thickness up, width front to back
module battery(l = BAT_L, w = BAT_W, t = BAT_T)
    color("#9aa3b5") translate([BAT_X0, YB + 0.05, 0.3]) cube([l, t, w]);
// The battery's JST-PH plug with two jumper pins pushed in. PHR-2 housing
// 6.85 x 5.8 x 4.5 mm (JST datasheet), about 2 mm of bare pin, then the
// jumpers' 14 mm black sleeves, which lean apart a little: modeled as a
// 23.5 x 6.2 x 5.0 mm block standing up in the space at the door end.
JN_L = 23.5;  JN_W = 6.2;  JN_T = 5.0;
JN_Y0 = (YB + 1.1 + YT - 1.1) / 2 - JN_L / 2;   // centred between the door's tabs
module join_standing() translate([XL + 0.7, JN_Y0, 12.0]) {
    color("#f2f2ea") cube([JN_T, 6.85, JN_W]);
    color("#111111") translate([0, 6.85, 0]) cube([JN_T, JN_L - 6.85, JN_W]);
}
module bought(face = true) { board(face); adapter(); battery(); join_standing(); }

// ================= output =================
module physical() mirror([0, 0, 1]) children();   // model space -> real object
CASE = "#f3e3c3";  DOOR = "#e9784d";

if (part == "front")     mirror([1, 0, 0]) translate([0, 0, FW]) front_d();                // face down
if (part == "back")      translate([0, 0, D1]) physical() back_d();                          // outside face down
if (part == "cap")       translate([0, 0, -X0]) rotate([0, -90, 0]) physical() cap_d(false); // outside face down
if (part == "cap_cable") translate([0, 0, -X0]) rotate([0, -90, 0]) physical() cap_d(true);

if (part == "plate") {   // everything on one print bed
    mirror([1, 0, 0]) translate([0, 0, FW]) front_d();
    translate([0, 43, D1]) physical() back_d();
    translate([42, 0, -X0]) rotate([0, -90, 0]) physical() cap_d(false);
    translate([42, 43, -X0]) rotate([0, -90, 0]) physical() cap_d(true);
}

if (part == "assembly") physical() {
    color(CASE) front_d(); color(CASE) back_d(); color(DOOR) cap_d(false); bought();
}
if (part == "exploded") physical() {
    color(CASE) front_d();
    color(CASE) translate([0, 0, 30]) back_d();
    color(DOOR) translate([-28, 0, 0]) cap_d(false);
    board(); translate([-14, 0, 0]) adapter(); translate([0, -16, 0]) battery(); translate([-28, 0, 0]) join_standing();
}
if (part == "inside") physical() { color(CASE) front_d(); bought(); }

// interference checks: each should render as an empty object
if (part == "check_front") intersection() { front_d(); bought(false); }
if (part == "check_back")  intersection() { back_d();  bought(false); }
if (part == "check_cap")   intersection() { cap_d(false); bought(false); }
if (part == "check_join")  intersection() {   // the join against everything else
    join_standing();
    union() { front_d(); back_d(); cap_d(false); adapter(); battery(); }
}
if (part == "check_bigbat") intersection() {   // the biggest battery the space allows
    battery(BAT_L_MAX, BAT_W_MAX, BAT_T_MAX);
    union() { front_d(); back_d(); cap_d(false); board(false); adapter(); join_standing(); }
}
if (part == "check_parts") union() {
    intersection() { front_d(); back_d(); }
    intersection() { front_d(); cap_d(false); }
    intersection() { back_d();  cap_d(false); }
}
