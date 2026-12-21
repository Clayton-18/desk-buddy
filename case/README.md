# Desk Buddy case v1: a tiny retro TV

![front](images/angled.png)

A 3D-printed case for the desk buddy. The screen sits on the right. The panel on the left has a grille and two dials, and the USB-C plug and battery live behind it. The orange door on the left end comes off to get at the battery.

Assembled size: **72 × 32 × 24 mm** (width × height with feet × depth). It uses about 19 g of filament.

| | |
|---|---|
| ![exploded](images/exploded.png) | ![inside](images/inside.png) |
| Parts | Inside, from the back (back plate off) |

## What you need

| Part | What it's for | Price |
|---|---|---|
| Waveshare ESP32-C6-LCD-1.47 | The buddy | have it |
| 702030 LiPo, 380 mAh, JST-PH plug | Battery | have it |
| Blomiky 6-port PH2.0 charger | Charges the battery outside the case (0.2 A) | have it |
| [USB-C plug with screw terminals](https://www.amazon.com/dp/B0H6L3Q6T3) (5-pack) | Carries battery power into the board's USB port, no solder | $6.09 |
| [JST-PH 2.0 leads](https://www.amazon.com/dp/B0H4LZSBXB) (10 male + 10 female) | Lets the battery click on and off the plug | $6.99 |
| Small screwdriver | Tightens the plug's two screws | |

The new parts total **$13.08**. The jumper wires from the first order aren't used in this design.

Why the USB port, not the pin holes: the board's pins only work if they're soldered. Pushed in loose, they'd press on the back of the screen and lose contact when you pick the buddy up. Powering through the USB port has another advantage: the port can hold the battery plug or a cable, never both. That rules out the one dangerous mistake, a cable plugged in while the battery is connected.

## Printing

The files are in [`stl/`](stl/), and each one is already turned the right way for printing:

| File | Prints | Notes |
|---|---|---|
| `desk-buddy-front.stl` | Screen side down | The body |
| `desk-buddy-back.stl` | Outside face down | Its four posts point up |
| `desk-buddy-cap.stl` | Outside face down | Door for battery use |
| `desk-buddy-cap_cable.stl` | Outside face down | Door with a cable hole, for running on a USB cable |
| `desk-buddy-plate.stl` | All four on one bed | 103 × 67 mm |

- **No supports.** The only overhangs are thin bridges over the shallow face grooves and the back lettering.
- **Settings:** PLA or PETG, 0.2 mm layers, 3 walls, 15–20 % infill.
- **Two colors look best:** cream body, orange door. One color works fine too.

## Putting it together

1. **Wire the plug.** Find the lead that clicks into your battery's plug. Screw its **red** wire into **+** and its **black** wire into **−**, and tighten firmly.
2. **Check the colors.** Click the battery onto the lead and look at the join: red must meet red. If red meets black, **stop**, because reversed power would damage the board. Then unclick the battery.
3. **Board in.** Lay the body face down. Drop the board in screen first, with its USB port toward the open end, on the grille side. It sits in a snug pocket.
4. **Plug in.** Slide the green-ended plug between the two rails and push it into the board's USB port.
5. **Back plate.** Press it on until it clicks at four points. Its posts hold the board against the window.
6. **Battery.** Click the battery onto its lead and slide it in through the open end, behind the plug. Tuck the wires into the space at the end. The buddy wakes up.
7. **Door.** Push the orange door on until it clicks.

## Everyday use

- **The button on top** presses the board's top button: tap to poke, hold to change the eye color.
- **Charging:** pull the door off (there's a fingernail notch underneath it). Slide the battery out, unclick it, and charge it on the Blomiky at 0.2 A. Click it back on, slide it in and close the door.
- **Running on a cable:** take the door off, pull the green plug out of the board, and push a USB-C cable into the same opening. Then fit the door with the hole.
- **The bottom button (restart) is sealed inside**, so it can't get bumped. To restart, Claude can send `restart` over Wi-Fi, or you can take the battery out for a second.
- **If the eyes show upside down** in the case, Claude can flip them with a Wi-Fi update.

## If something doesn't fit

Every size is a named number at the top of [`desk-buddy-case.scad`](desk-buddy-case.scad), and [OpenSCAD](https://openscad.org) (free) re-exports the files. Tell Claude what's tight or loose and it will adjust them. The ones most likely to need changing:

- `FIT` (0.25 mm): gap around the board
- `AD_LEN`, `AD_W`, `AD_T`: the USB-C plug's size (31.5 × 13 × 12 mm, from the listing)
- `BAT_L`, `BAT_W`, `BAT_T`: the battery (6.9 × 19.9 × 31.7 mm ± 5 %)
- `NUB_Y`: the top button's gap above the board's button (0.4 mm)

## How it was checked

- Board sizes come from Waveshare's drawing ([wiki](https://www.waveshare.com/wiki/ESP32-C6-LCD-1.47)): 36.37 × 20.32 mm, 7.6 mm deep including the four M2 nuts on the back.
- OpenSCAD intersected each printed part with models of the board, plug and battery. Each result came out empty, or touching with zero volume where the screen glass rests on the window.
- All five files export as clean, watertight solids.

To re-export (OpenSCAD 2025 or newer, which has the fast `manifold` engine):

```sh
openscad --backend=manifold --export-format=binstl -D 'part="front"' -o stl/desk-buddy-front.stl desk-buddy-case.scad
# part = front | back | cap | cap_cable | plate   (pictures: assembly | exploded | inside)
```
