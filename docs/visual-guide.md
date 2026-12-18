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
| Orel’s freighter | Five paired cargo blocks along a long keel, with a bridge and twin drives | [Solid Craft source](../art/models/barge.sc) · [render](../art/models/barge.png) |
| Breakwater approach berth | A local docking collar with paired approach lights at the end of a service pier | [Solid Craft source](../art/models/station.sc) · [render](../art/models/station.png) |
| Breakwater station | A transfer hub flanked by stacked freight terminals and long habitat galleries | [Solid Craft source](../art/models/station_core.sc) · [render](../art/models/station_core.png) |
| Recorder canister | Dark box, twin amber clamps, cyan transponder | [Solid Craft source](../art/models/cache.sc) · [render](../art/models/cache.png) |
| Survey beacon | Open survey ring, amber guide lights, raised cyan transmitter | [Solid Craft source](../art/models/beacon.sc) · [render](../art/models/beacon.png) |
| Pulse Repeater | Compact receiver and amber muzzle collar | [Solid Craft source](../art/models/pulse.sc) · [render](../art/models/pulse.png) |
| Needle Repeater | Long twin rails and cyan tips | [Solid Craft source](../art/models/needle.sc) · [render](../art/models/needle.png) |
| Kite Launcher | Enclosed magazine, recessed launch channel, amber top plate | [Solid Craft source](../art/models/kite.sc) · [render](../art/models/kite.png) |
| Breakwater planet | Muted blue sphere with tilted double rings | [Solid Craft source](../art/models/planet.sc) · [render](../art/models/planet.png) |
| Breakwater moon | Muted ice-gray surface with craters | [Solid Craft source](../art/models/moon.sc) · [render](../art/models/moon.png) |

Author all physical models in Solid Craft. Face the bow toward CAD +Y and use CAD +Z as up. Keep trim accents large enough to hold their shape at distance. Keep rough painted steel, dark engine housings, and small contrasting lights as the starting material vocabulary. The OBJ/MTL exports supply geometry and surface colors.

The Cutter is about 59 m long. Orel’s freighter is about 520 m long and 167 m wide, with five pairs of cargo blocks for a repeatable size reference. Breakwater is about 3.9 km wide. Its exterior freight bays and stacked habitat galleries give the station a visible scale above the docking collar.

The chase camera follows the courier’s local flight orientation while easing its position. The hull banks separately, and the space background rotates with the camera through climbs, dives, and inverted flight. The renderer projects, clips, lights, and depth-tests the exported meshes each frame. Directional lighting gives the hull plates depth during turns. The berth uses the same geometry in a fixed three-quarter perspective. The sky, interface textures, and bitmap glyphs composite over or behind the mesh layer as appropriate.

## Flight interface

- Use 10/30/60 as a rough composition target. The Cutter and sight anchor the foreground. Local ships, stations, and obstacles provide midground context. Leave most of the view to the distant planet, moon, and starfield. Keep distant surfaces muted so they support scale and preserve contact readability.
- At the Vein Field, the ship and sight anchor the foreground and the asteroid silhouette sits in the midground. Contract Auto Travel stops roughly 1.1 km beyond the rock’s near edge. The Survey and Deep-Cut lasers reach 1.55 km and 2.10 km, so mining leaves room to see the far side of the silhouette and plan the next pass.
- On the Breakwater approach, the Cutter is the foreground reference, the illuminated collar and pier are the midground, and the station’s main structure and surrounding space fill the distance. Docking range is measured to the approach berth. The main hull sits roughly 2 km behind it.
- Use the chase lens for local mesh and HUD projection. Target brackets grow as contacts approach, with a minimum size for distant contacts. The HUD reports range from the Cutter. The planet and moon hold their angular size and position against the stars as the Cutter travels within the sector, and respond to camera rotation.
- Reserve the central field for steering, target acquisition, and fire. The sight moves with the left stick and the chase camera follows the courier. A separate cyan hexagon marks where to aim for a tracked target’s lead.
- Place the current objective in the upper-left strip. Use the lower-left strip for radio lines and control hints. Keep hull, shield, boost, weapon power, and speed together in the lower-right status panel. Stack the hardpoint list above it so arming state and missile rounds can be read without looking through the sight.
- Toggle the Local Map with D-pad Left. In flight, Circle clears the selected target. It uses concentric rings, a center arrow, and distinct contact pips. The flight marker remains readable when radar is closed.
- Put the off-screen marker near the view edge and rotate an arrow toward its bearing. Retain the waypoint label and distance.
- Use DejaVu Sans for the prototype wordmark and DejaVu Sans Mono for cockpit labels and measurements. Keep task-critical text in the larger sizes. Review the smallest support labels on the handheld before finalizing typography.

### Navigation markers

Use the steel-blue split ring for a Cruise Gate, a violet double hexagon for a Jump Gate, and an ice-white open bay for a dockable station or ship. Hostiles use a coral triangle with brackets, which are thicker when locked. The amber diamond marks an objective. A mint double diamond and chevron mark the plotted route's next leg.

An object that owns the next route leg displays the mint glyph in place of its ordinary travel marker. Nearby off-route gates stay quiet until aimed at or selected. Keep the route destination and any intermediate gate exit under the top-left objective. Reserve top center for a player-selected target or docking progress. Selecting a route gate shows its own gate details there. Clearing the target leaves the route plotted and the center empty. The gate's actual activation ring remains visible separately from the HUD glyph.

In the full Sector View, surround a route that projects too small for separate ship and waypoint symbols with a mint ring and a Local Route label. Keep the route line at its true chart coordinates.

During docking, the center card shows the port and docking status. The left card keeps the sector and current objective. The white bay stays visible and its ring fills during the steerable handoff. Circle or leaving the approach cancels docking and preserves a plotted route. When port clearance is waiting on a story transmission, the card shows Waiting for Clearance and the ring starts after the call.

### Cross action preview

Show what pressing Cross would do with icon and outline changes in the existing flight HUD. Give the candidate a thin, open outline and the confirmed selection solid brackets. If a candidate and a selected contact are visible together, show both states. Keep route and objective markers visually distinct from both outlines.

Place the existing Cross glyph beside the candidate with a small icon for the action it will perform. Use a selection bracket for a friendly such as the Plover, a lock symbol for a hostile raider, and an interaction icon for recovering the recorder or requesting docking. Show the interaction icon only when the action is ready, and use the same priority as the Cross input so the preview identifies the actual recipient. Use the existing contact labels and button glyphs without adding new HUD text.

## Docked interface

The station directory gives the Outfitter, Cargo & Supplies, and Flight Operations their own entries. The Outfitter handles weapons, mounts, shields, and drives. Cargo & Supplies shows the hold and rack capacities and handles salvage and consumables. Flight Operations shows the briefing, launch controls, and recorder report requirements.

Both shops keep inventory on the left, the transaction in the middle, and dealer stock on the right. D-pad Left and Right change panels, and Up and Down move within the lists. Cross selects a hardpoint or opens a transaction, then confirms the action in the middle. The Outfitter previews the fitted Cutter and the highlighted weapon. Shop transactions show the credit change, resulting balance, and any compatibility or capacity limits.

## Art acceptance

Check the ship and scenery silhouettes at roughly 32, 96, and 240 screen pixels. Check the weapons at their fitted flight size and in the dealer close-up. Check the hostile bracket against a bright station light and the amber marker against a bright cargo panel. Check every menu row in focus, ordinary, owned, and fitted states at native resolution. Rebuild the mesh pack after CAD or hull material changes. Rebuild the visual pack after sky, interface, or glyph changes.
