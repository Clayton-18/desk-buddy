# Desk Buddy case v2: a tiny retro TV

![front](images/angled.png)

A 3D-printed case for the desk buddy. The screen sits on the right. The panel on the left has a grille and two dials, and the USB-C plug lives behind it. The battery lies flat along the bottom. The orange door on the left end comes off to get at the battery.

Assembled size: **72 × 40 × 24 mm** (width × height with feet × depth). It uses about 22 g of filament.

**What changed from v1:** the case is about 7.5 mm taller, all of it added at the bottom (the top button and screen fit are unchanged). The battery now lies flat in that new space, under the plug and the board, and joins the plug with two jumper wires instead of click-together leads. The stiff join (the battery's plug with two jumper pins pushed in, about 23 mm long) stands up in the space at the open end. The front gained a "BUDDY" badge under the screen, and the inside of the battery door says "RED TO RED". v1 is in the git history.

| | |
|---|---|
| ![exploded](images/exploded.png) | ![inside](images/inside.png) |
| Parts | Inside, from the back (back plate off): battery flat in the bottom, plug above it, the join standing at the open end |

## What you need

| Part | What it's for | Price |
|---|---|---|
| Waveshare ESP32-C6-LCD-1.47 | The buddy | have it |
| 702030 LiPo, 380 mAh, JST-PH plug | Battery | have it |
| Blomiky 6-port PH2.0 charger | Charges the battery outside the case (0.2 A) | have it |
| ELEGOO jumper wires, one red and one black | Carry the battery's power to the plug. Their pins push into the battery's plug | have them |
| [USB-C plug with screw terminals](https://www.amazon.com/dp/B0H6L3Q6T3) (5-pack) | Carries battery power into the board's USB port, no solder | $6.09 (bought) |
| Small screwdriver, scissors or a wire stripper | Strip the wire ends and tighten the plug's two screws | |

Nothing else to buy: the only new part is the plug, **$6.09**.

Why the USB port, not the pin holes: the board's pins only work if they're soldered. Pushed in loose, they'd press on the back of the screen and lose contact when you pick the buddy up. Powering through the USB port has another advantage: the port can hold the battery plug or a cable, never both. That rules out the one dangerous mistake, a cable plugged in while the battery is connected.

## Printing

The files are in [`stl/`](stl/), and each one is already turned the right way for printing:

| File | Prints | Notes |
|---|---|---|
| `desk-buddy-front.stl` | Screen side down | The body |
| `desk-buddy-back.stl` | Outside face down | Its four posts point up |
| `desk-buddy-cap.stl` | Outside face down | Door for battery use ("RED TO RED" inside) |
| `desk-buddy-cap_cable.stl` | Outside face down | Door with a cable hole, for running on a USB cable |
| `desk-buddy-plate.stl` | All four on one bed | 103 × 82 mm |

- **No supports.** The only overhangs are thin bridges over the shallow face grooves and the back lettering.
- **Settings:** PLA or PETG, 0.2 mm layers, 3 walls, 15–20 % infill.
- **Two colors look best:** cream body, orange door. One color works fine too.

## Putting it together

1. **Make the two battery wires.** Take a red and a black jumper (male-to-female or male-to-male). Keep a pin end: measure **6 cm** of wire from that end's black sleeve and cut. Strip **5 mm** of insulation off the cut end (a wire stripper, or nick it gently with scissors and pull it off) and twist the bare strands tight.
2. **Wire the plug.** Screw the **red** wire into **+** and the **black** wire into **−**. Tighten firmly, then tug each wire to make sure it holds.
3. **Board in.** Lay the body face down. Drop the board in screen first, with its USB port toward the open end, on the grille side. It sits in a snug pocket.
4. **Plug in.** Slide the green-ended plug between the two rails, **screws facing up** (toward you, away from the screen), and push it into the board's USB port. It only fits that way round: the screw side is the thick side. The two jumpers hang out of the open end.
5. **Back plate.** Press it on until it clicks at four points. Its posts hold the board against the window.
6. **Join the battery, red to red.** Push the red jumper's pin into the battery plug's hole on its **red** wire, and the black pin into the hole on its **black** wire. Push them all the way in. The two black sleeves lean apart a little because the plug's holes are closer together than the sleeves are wide. That's normal, but don't let the two bare pins touch each other. **If red meets black, pull the pins out straight away**: reversed power would damage the board. The buddy wakes up when the second pin goes in.
7. **Battery in.** Lay the battery flat and slide it into the bottom of the case, under the plug, **wire end last** (toward the open end). Push until it stops.
8. **Join in.** Stand the join (the battery's plug and the two sleeves) up in the space at the open end, beside the plug's screws, and tuck the loose wire around it.
9. **Door.** Push the orange door on until it clicks.

## Everyday use

- **The button on top** presses the board's top button: tap to poke, hold to change the eye color.
- **Charging:** pull the door off (there's a fingernail notch underneath it). Lift the join out and pull the two pins out, holding the battery's plug, not its wires. Tip the buddy open end down and the battery slides out. Never pull the battery out by its wires. Charge it on the Blomiky at 0.2 A. To put it back, do steps 6–9 again. Every time, check **red to red**: the inside of the door says so.
- **Running on a cable:** take the door off and pull the battery's plug off the jumper pins. Then pull the green plug out of the board and push a USB-C cable into the same opening. Fit the door with the hole.
- **The bottom button (restart) is sealed inside**, so it can't get bumped. A shelf sits just under it, so the battery can't press it either. To restart, Claude can send `restart` over Wi-Fi, or you can pull one jumper pin out for a second.
- **If the buddy flickers or keeps restarting**, a jumper pin is probably loose in the battery's plug: push both pins in fully, and check the plug's two screws are tight. A low battery does the same thing, so charge it if that doesn't help.
- **If the eyes show upside down** in the case, Claude can flip them with a Wi-Fi update.

## If something doesn't fit

Every size is a named number at the top of [`desk-buddy-case.scad`](desk-buddy-case.scad), and [OpenSCAD](https://openscad.org) (free) re-exports the files. Tell Claude what's tight or loose and it will adjust them. The ones most likely to need changing:

- `FIT` (0.25 mm): gap around the board
- `BAT_L`, `BAT_W`, `BAT_T`: the battery (32 × 20 × 7 mm, from the listing's size chart). `BAT_*_MAX` is the biggest battery the space takes (33 × 20.6 × 7.4 mm), and the case height (`GROW`, about 7.5 mm over v1) is worked out from it
- `AD_LEN`, `AD_W`: the USB-C plug's size (31.5 × 13 mm). `AD_FRONT` and `AD_BACK`: how far its body reaches either side of the USB-C tip (3.5 mm on the flat side, 9 mm on the screw side)
- `NUB_Y`: the top button's gap above the board's button (0.4 mm)

## How it was checked

- **Board:** sizes from Waveshare's drawing ([wiki](https://www.waveshare.com/wiki/ESP32-C6-LCD-1.47)): 36.37 × 20.32 mm, 7.6 mm deep including the four M2 nuts on the back.
- **Plug:** the listing only gives 31.5 × 13 × 12 mm. A side photo of the same plug showed the USB-C tip is **not centered**: its body reaches 3.1 mm to the flat side and 8.6 mm to the screw side. A centered model would have hit the battery by 2 mm, so the battery moved down to lie flat in the bottom. The model adds 0.4 mm to each side.
- **Battery:** 32 × 20 × 7 mm from the listing's size chart. The space takes up to 33 × 20.6 × 7.4 mm, so there is about 1 mm spare each way.
- **Join:** JST's datasheet gives the battery's plug (PHR-2) as 5.8 × 4.5 × 6.85 mm. With 2 mm of bare pin and a 14 mm jumper sleeve, it's modeled as a 23.5 × 6.2 × 5 mm block standing at the open end.
- OpenSCAD intersected each printed part with models of the board, plug, battery and join, plus the biggest battery the space allows. Each result came out empty, or touching with zero volume where the screen glass rests on the window.
- To prove the checks catch problems, two wrong versions were tested on purpose: a battery 1 mm too wide, and the plug turned the wrong way round. Both showed collisions.
- All five files export as clean, watertight solids.
- **Not checkable from here:** the plug's offset was measured from a photo (about ±0.5 mm), and how accurately your printer prints. If something's tight, see above.

To re-export (OpenSCAD 2025 or newer, which has the fast `manifold` engine):

```sh
openscad --backend=manifold --export-format=binstl -D 'part="front"' -o stl/desk-buddy-front.stl desk-buddy-case.scad
# part = front | back | cap | cap_cable | plate   (pictures: assembly | exploded | inside; checks: check_front | check_back | check_cap | check_join | check_bigbat | check_parts)
```
