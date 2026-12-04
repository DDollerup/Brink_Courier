# Brink Courier visual guide

Brink Courier’s first sector is a working port after dusk. Blue-black space frames cold painted metal, with amber guidance lamps and restrained cyan instrumentation. Vessels read as recognizable silhouettes before surface detail enters view.

![Brink Courier flight HUD on a 960×544 frame](flight-hud.png)

![Brink Courier service berth on a 960×544 frame](service-berth.png)

## Visual tokens

| Role | Color | Application |
| --- | --- | --- |
| Deep space | `#050A14` | Near-black field, cool haze, sparse stars |
| Instrument panel | `#0D1C2C` | Opaque local panels with clipped corners |
| Panel edge | `#38566A` | One-pixel structure and quiet dividers |
| Steel | `#758A9C` | Primary dockworker hull panels |
| Active and allied | `#87E8E5` | Focus, systems, friendly pips, shield |
| Objective and cargo | `#EFB76A` | Waypoints, cargo clamps, credits, mission strip |
| Hostile | `#FA8F83` | Enemy brackets and critical readouts |
| Primary text | `#E8EDF2` | Objectives, menus, ship status |

Use the text label and shape alongside the color. An amber diamond identifies navigation, a red square bracket marks hostiles, and a cyan bracket identifies the selected contact. Cyan focus also has a filled leading edge. Stars remain small enough that the reticle and signal lamps stay easy to find.

## Models and materials

| Asset | Recognition cue | Reference |
| --- | --- | --- |
| Kestrel courier cutter | Long central prow, swept deck, two cyan drives | [Solid Craft source](../art/models/cutter.sc) · [render](../art/models/cutter.png) |
| Ash Fleet raider | Rust-colored split prongs and compact armor | [Solid Craft source](../art/models/raider.sc) · [render](../art/models/raider.png) |
| Orel’s hauler | Four rectangular cargo blocks around a center keel | [Solid Craft source](../art/models/barge.sc) · [render](../art/models/barge.png) |
| Breakwater berth | Thick docking collar, asymmetric pylon, paired approach lamps | [Solid Craft source](../art/models/station.sc) · [render](../art/models/station.png) |
| Recorder canister | Dark box, twin amber clamps, cyan transponder | [Solid Craft source](../art/models/cache.sc) · [render](../art/models/cache.png) |
| Survey beacon | Open survey ring, amber guide lights, raised cyan transmitter | [Solid Craft source](../art/models/beacon.sc) · [render](../art/models/beacon.png) |
| Pulse Repeater | Compact receiver and amber muzzle collar | [Solid Craft source](../art/models/pulse.sc) · [render](../art/models/pulse.png) |
| Needle Repeater | Long twin rails and cyan tips | [Solid Craft source](../art/models/needle.sc) · [render](../art/models/needle.png) |
| Kite Launcher | Enclosed magazine, recessed launch channel, amber top plate | [Solid Craft source](../art/models/kite.sc) · [render](../art/models/kite.png) |
| Breakwater planet | Muted blue sphere with tilted double rings | [Solid Craft source](../art/models/planet.sc) · [render](../art/models/planet.png) |
| Breakwater moon | Muted ice-gray surface with craters | [Solid Craft source](../art/models/moon.sc) · [render](../art/models/moon.png) |

Author all physical models in Solid Craft. Face the bow toward CAD +Y and use CAD +Z as up. Keep trim accents large enough to hold their shape at distance. Keep rough painted steel, dark engine housings, and small contrasting lights as the starting material vocabulary. The OBJ/MTL exports supply geometry and surface colors.

The chase camera follows the courier’s local flight orientation while easing its position. The hull banks separately, and the space background rotates with the camera through climbs, dives, and inverted flight. The renderer projects, clips, lights, and depth-tests the exported meshes each frame. Directional lighting gives the hull plates depth during turns. The berth uses the same geometry in a fixed three-quarter perspective. The sky, interface textures, and bitmap glyphs composite over or behind the mesh layer as appropriate.

## Flight interface

- Use 10/30/60 as a rough composition target. The Cutter and sight anchor the foreground. Local ships, stations, and obstacles provide midground context. Leave most of the view to the distant planet, moon, and starfield. Keep distant surfaces muted so they support scale and preserve contact readability.
- Reserve the central field for steering, target acquisition, and fire. The sight moves with the left stick and the chase camera follows the courier. A separate cyan hexagon marks where to aim for a tracked target’s lead.
- Place the current objective in the upper-left strip. Use the lower-left strip for radio lines and control hints. Keep hull, shield, boost, weapon power, and speed together in the lower-right status panel. Stack the hardpoint list above it so arming state and missile rounds can be read without looking through the sight.
- Put optional radar on Circle. It uses concentric rings, a center arrow, and distinct contact pips. The flight marker remains readable when radar is closed.
- Put the off-screen marker near the view edge and rotate an arrow toward its bearing. Retain the waypoint label and distance.
- Use DejaVu Sans for the prototype wordmark and DejaVu Sans Mono for cockpit labels and measurements. Keep task-critical text in the larger sizes. Review the smallest support labels on the handheld before finalizing typography.

## Docked interface

Use a dealer list on the left and the ship and its hardpoints on the right. D-pad Left and Right change panels. Up and Down move the focus bar within a panel. Dealer rows distinguish prices, gear in the hold, and mounted gear. Keep the selected hardpoint highlighted while shopping so the player can see where a compatible weapon will go. The Cutter preview shows the current loadout and renders the highlighted weapon separately for inspection. Show the mount class beside its name and leave feedback beneath the dealer list.

## Art acceptance

Check the ship and scenery silhouettes at roughly 32, 96, and 240 screen pixels. Check the weapons at their fitted flight size and in the dealer close-up. Check the hostile bracket against a bright station light and the amber marker against a bright cargo panel. Check every menu row in focus, ordinary, owned, and fitted states at native resolution. Rebuild the mesh pack after CAD or hull material changes. Rebuild the visual pack after sky, interface, or glyph changes.
