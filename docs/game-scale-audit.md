# Brink Courier scale audit

Use the Kestrel Cutter as the reference for playable craft. It is a basic courier with room for one or two people and a small cargo compartment. The Golf II reference is about 4.0 m long and 1.67 m wide. With the original canopy and fuselage restored, the Cutter is 4.08 m long, 4.42 m across the wings, and 0.96 m high. Volume and seating are design targets for the exterior model.

Source for the car dimensions [Volkswagen Golf II vehicle data](https://www.volkswagen-newsroom.com/en/vehicle-data-golf-2-profile-19471).

## Models in the game

Measurements come from the runtime mesh bounds and use the scale applied in flight. Dimensions are width × height × length. Nominal bands below are proposals for a future pass.

| Model or role | Current size | Assessment |
|---|---:|---|
| Kestrel Cutter | 4.42 × 0.96 × 4.08 m | Reference courier. Chase camera, hardpoint placement and player hit volume use the small-ship scale. |
| Range drone | 34.0 × 10.4 × 31.5 m | Shares the Cutter mesh at a separate scale. A purpose-built 2–6 m drone would read more clearly as a training target. |
| Raider interceptor | 34.3 × 8.8 × 29.0 m | Large for an agile fighter beside the Cutter. Review against an 8–15 m design and retune its collision and formation spacing together. |
| Salvage tug | 32 × 13 × 36 m | Plausible as a workboat towing the lighter. Decide whether Vale’s opening tug is a one-person craft or a larger workboat before resizing the tutorial. |
| Lighter | 54 × 23 × 86 m | Plausible as a substantial unmanned load. Keep the tow point, line length and gate clearance tied to the hull. |
| Plover and background barge | 167 × 60 × 519 m | Reads as a bulk freighter. Current size supports the rescue and the need to fly around it. Give ships in this class external freight berths. |
| Lark Prospector | 28.9 × 11.0 × 28.2 m | Large step up from a two-seat courier. Decide whether this is a compact solo miner or a small industrial ship. |
| Mule Excavator | 48.8 × 13.8 × 32.4 m | An industrial miner. Keep its silhouette and hold advantage distinct from the Lark when revisiting both. |
| Line freighter | 106 × 47 × 214 m | Fits a regional freight class. Uses exterior freight approaches. |
| Ore shuttle | 114 × 40.5 × 123 m | Industrial traffic. Check its route and berth type against its width before giving it interior docking. |
| Dock tender | 86 × 24 × 82 m | Reads as a sizable service ship. Review the class and name if its intended role is a small dockside runabout. |
| Breakwater and Cargo Docks station core | 3.86 km wide, 833 m high, 2.29 km deep | Plausible main structures for freight and a large port. The bay is a separate module connected to the core. |
| Breakwater, Cargo Docks and Cinder Works docking bay | About 123 m clear width, 47 m clear height, and 120 m clear depth | The ten-Cutter reference envelope is about 44 × 10 × 41 m. Check the actual geometry and collision envelope for any future warship when its design exists. |
| Cinder Works refinery | 2.08 km wide, 824 m high, 1.59 km deep | The refinery remains an industrial landmark. The recessed bay now connects to the refinery keel. |
| Cruise Gate | 1.64 km wide, 1.58 km high, 285 m deep | Sized as lane infrastructure with ample room for freight. Gameplay capture uses a 410 m centre radius. |
| Jump Gate | 4.60 km wide, 3.67 km high, 928 m deep | Intentionally monumental inter-system infrastructure. Its aperture can accommodate the current freighter class. |
| Recovery recorder | 29 × 19 × 27.5 m | Reads as a large cargo pod. A small recorder inside a larger recovery shell would fit the dialogue and preserve a visible pickup target. |
| Pier buoy and range relay | Pier buoy about 50 m across. Relays about 372 m across. Tug marker about 186 m across. | One mesh carries three very different jobs. Split the compact navigation light from the large relay installation, and give the tug handoff a distinct marker. |
| Pulse, Needle and Kite | Model lengths 28, 38 and 32.5 units. About 1.34, 1.82 and 1.56 m on the Cutter. | Mounted placement follows the ship’s current scale. Miner versions are about 19, 26 and 22 m long under the current shared scale. Treat mounting class and weapon dimensions as separate data in a future pass. |
| Survey and Deep-Cut Laser | Model lengths 23 and 26.5 units. About 15.9 and 18.3 m on the miners. | Large industrial tools. Review alongside revised miner footprints, mining reach and hardpoint positions. |
| Shipyard hangar | 272 × 144 × 340 preview units | The menus use an inspection camera and normalized display scale for readability. A fixed-size walkable hangar would need its own calibrated set. |
| Planet and moon | Camera-relative render meshes | Their apparent size is art direction. They have no local collision or orbital distance in the current sector. |
| Split Crown, Blue Needle, Hollow Ridge, Hammerback, Long Shadow | AABB widths about 816, 459, 956, 848 and 1,383 m | The rocks read as industrial sites. Confirm if ships should work at standoff or up close before changing mining reach. The five breakup meshes inherit the same scale. The ten vein patterns follow the surfaces. |

Cruise streaks, sockets, lock reticles, route markers, pickups’ HUD glyphs, and mining beams are effects or UI elements. Their visibility can be tuned independently of model dimensions.

## Distances and what they do

| Interaction | Current scale | Assessment |
|---|---|---|
| Chase camera | 13.6 m behind the Cutter and about 3.4 m above. Existing workboat and miner framing uses 136 m and 34 m. | The small courier still fills the frame without changing the world’s physical dimensions. |
| Station departure and local routing | 1.5 km spawn clearance. Breakwater front approach at sector z = 2.3 km, side clearance at x = 4 km. Cinder frontal guide 1.9 km ahead of its dock. | These are navigation and collision-clearance markers for whole station structures. Use a much closer visual start inside the docking sequence. |
| Final docking | Request radius 1.2 km at Breakwater and 600 m at Cinder Works. The three-second handoff precedes the cut to a staged pose 45 m outside the bay. | Separate dock clearance, lineup and final capture if flight is later expected to cover the last metres. |
| Tug tutorial | Tow interaction about 26 m, handoff gate 125 m, and clearance marker 160 m. The tow’s first lane is 410 km. | Local prompts belong to the tug and its tow geometry. The long lane is a separate traversal scale. |
| Chapter 1 | Pier buoy about 4.1 km out in sector coordinates. Check ride at roughly 29, 54 and 81 km from the start region. Plover scene at 5 km. Recorder pickup radius 100 m. | Preserve travel pacing while reviewing exact visual positions for the pickup, trainer and recovery. The recovery radius is generous for a physical handoff. |
| Combat | Pulse 600 m, Needle 720 m, Kite lock 850 m, laser combat reach 500–700 m. Hostile markers can appear at 15 km. | Keep contact awareness distinct from engagement range. Shrinking a model changes how readable it is at range and how difficult it is to hit. |
| Mining | Survey reach 1.55 km and Deep-Cut reach 2.10 km. Contract approach targets about 1.35–1.52 km from each rock centre along the approach axis. Field activity radius 8.5 km. | The industrial standoff works with the large rocks. Keep the vein sight, rock collision and extraction reach aligned if any scale changes. |
| Sector travel | Five Cruise Gate links of 330–410 km at 10 km/s. Blue lane markers are spaced 4.2 km, with a physical gate after every ten markers. Gate exit offset 1.23 km. | Preserve the difference between flight around a site and crossing the sector. A global multiplier would also change route pacing and radio beats. |
| Rendering and targeting | Mesh draw cutoff 12.5 km, cruise-gate contact range 12.5 km, traffic contact range 14.5 km, local area labels use anchors out to 18 km. | Give small contacts a readable HUD signature and large structures suitable distance detail. Especially relevant to a 4 m ship and an approximately 4 km station in the same scene. |

The most visible next decisions are the drone and raider scale, what a compact solo miner should look like, and whether the Cutter’s 1,200 kg hold should include cargo outside its cabin. The new port openings and the Cutter dimensions can serve as references for those decisions.
