# Brink Courier

A PlayStation Vita homebrew space-trading and combat prototype. The playable build covers Chapter 1, **First Light at Breakwater**. The design covers all 16 chapters.

- [Working across computers and running cloud tests](docs/development.md)
- [Game design, campaign, and tutorial](docs/game-design.md)
- [Chapter 1 screenplay and cutscene cues](docs/chapter-one-screenplay.md)
- [Visual guide, interface captures, and model references](docs/visual-guide.md)
- [Editable Solid Craft models and OBJ/MTL exports](art/models/)
- [Built Vita package](build-vita/brink-courier.vpk)

## Build for Vita

Install VitaSDK with its SDL2 package and put the toolkit binaries on your path. A Vita that can run homebrew can install the resulting VPK. The LiveArea title is **Brink Courier**, with application ID `BKCR00001`. [VitaSDK setup](https://vitasdk.org/)

```sh
export VITASDK="$HOME/.local/share/vitasdk"
export PATH="$VITASDK/bin:$PATH"
cmake -S . -B build-vita -G Ninja -DBRINK_VITA=ON -DCMAKE_BUILD_TYPE=Release
cmake --build build-vita
```

The VPK includes the opening comic, visual and mesh packs, and font notice. New Game plays the comic before the tug sequence. Start pauses or resumes it, and Circle skips just the comic. Loading a save bypasses it. Campaigns are saved under `ux0:/data/BrinkCourier`. Each of the three campaign slots has a rotating pair of checkpoints for interrupted-write recovery. Save 1 reads the original checkpoint filenames.

The Vita build uses a native C compiler (`cc`, or set `BRINK_HOST_CC` in CMake) to generate `arrivals.bin` from the station meshes, sky and camera paths. This 10.6 MiB cache covers arrivals at Breakwater and Cinder Works, plus the opening camera swing when leaving Cinder Works. The ship, fittings and transition to the chase camera render live. Changes to framing, launch physics or ship size should pass the desktop `arrival-rendering` test, which compares every frame against the live depth-tested renderer.

## Desktop build and walkthrough

Use a C11 compiler, CMake, and the SDL2 development package that supplies `SDL2Config.cmake`. On Linux, install FFmpeg for the comic or pass `-DBRINK_FFMPEG=/path/to/ffmpeg` when configuring. The Vita uses its native video player. To regenerate the packaged movie from the master, run `sh tools/pack_intro.sh` from the repository root.

```sh
cmake -S . -B build-host -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build-host
ctest --test-dir build-host --output-on-failure
./build-host/brink-courier ./assets/visuals.bin
```

| Action | Vita | Desktop keyboard |
| --- | --- | --- |
| Move the sight and steer | Left stick | W, A, S, D |
| Adjust throttle or menu selection | D-pad Up and Down | Up and Down |
| Strafe left/right and up/down relative to the ship | Right stick | J/L and I/K |
| Reverse thrust | Hold Triangle and D-pad Down | X |
| Boost | L | Left Shift |
| Brake | Triangle | Left Ctrl |
| Toggle Local Map | D-pad Left | Z |
| Toggle steering or Aim mode | D-pad Right | V |
| Toggle Auto Approach for a selected target | Tap Select | Tap C |
| Resume interrupted Auto Travel or toggle cruise | Hold Select | Hold C |
| Fire armed energy guns | R | Space |
| Launch a Kite missile at a tracked target | Hold R and press Square | Q |
| Open the weapons panel | Hold L and press Circle | G |
| Use a shield battery | Hold L and press Square | F |
| Select a waypoint or contact, confirm, salvage, or dock | Cross | Enter |
| Repair hull in flight | Square | E |
| Clear the current target in flight | Circle | Tab |
| Pause flight or cutscene | Start | Escape |
| Advance a cutscene cue | Cross | Enter |
| Skip the current cutscene | Circle | Tab |

In sight steering, move the reticle where you want the ship to turn. Hold the stick up or down for a full vertical loop. Release it and the ship eases its roll toward the sector horizon while holding its heading. In Aim mode, the left stick moves the reticle independently. Releasing it leaves the reticle in place. Tracking a contact gives you a hexagonal lead marker. Move the reticle onto that marker to intercept a moving ship. Cross selects the highlighted contact. The lock stays active until you select a different contact, clear it with Circle, or lose the target. With a target selected, Auto Approach guides the ship to it and slows near arrival. It matches a moving ship’s course and speed alongside friendly ships or behind hostile ships, with clearance based on the hull. Hold Select to cruise on the current heading or with Auto Approach when a target is selected. Steering, strafing, or braking cancels Auto Approach. Auto Approach requests docking automatically when the dock is selected. Cross still requests docking manually and confirms cargo recovery.

On the main menu, use D-pad Up and Down to move, Cross to select, and Circle to go back. Start creates a campaign in an empty slot. Continue opens the last-played campaign, and Load lets you pick a slot. Delete asks for confirmation before removing a campaign. Options saves the pitch direction and lists the Vita flight controls. Use the Options tab in the ship menu to return to the main menu. Exiting asks for confirmation.

New campaigns open on Vale’s last tug job. Follow the prompts to steer, raise throttle, brake, and latch with Cross within 26 m at under 16 m/s relative speed. At Breakwater, collect the assigned repair cell from Cargo & Supplies and use it to start the Cutter at Flight Operations. On launch, select the pier buoy with Cross and tap Select to try Auto Approach. Once the buoy is clear, the Cutter stops while you select the range relay and hold Select to engage cruise.

Chapter 1 takes the Cutter about 170 km along the marked outbound and return routes. Boost is useful while clearing Breakwater. Hold Select for cruise between relays. The stock Cutter cruises at about 1.5 seconds per kilometer, and the Courier Drive is faster. Drop below 65 m/s at the training range. After the return relay, select the dock with Cross and use Auto Approach to request docking in range. For manual docking, press Cross within 1.2 km of the dock. The Cutter brakes automatically in either case.

At Breakwater, at Cinder Works, and in the in-flight Ship Menu, move the circular cursor with the left stick or snap between controls with the D-pad. Tap Cross to select and hold Cross until the ring fills to confirm an action. Releasing early or leaving the control cancels the hold. Circle goes back. In flight, Start opens and closes the Ship Menu. On a desktop keyboard, use W, A, S, D to move the cursor, Up and Down or Z and V to snap, and hold Enter to confirm.

At the Outfitter, select a spare weapon to see which hardpoints can fit it. Select a highlighted hardpoint and hold Cross on **Fit weapon**. The Needle needs the center class 3 mount.

After Chapter 1, use **Buy for Fleet** at the Shipyard to add a ship at full price and stay aboard your current ship. **Trade in** exchanges your boarded ship. The new ship starts with its factory fit, and the exchange shows where your old gear and cargo will go. Board an owned ship through **Fleet**. Use **Storage** at either station to deposit or withdraw ore, spare equipment, and supplies from the same shared inventory.

On the **Sector View**, select a destination and choose **Plot route**, or open a mission or contract location on the map first. To choose a point in open space, select **Place pin**. Move the pin with the left stick and press Cross to plot. Plotting replaces the previous route. Review the path and confirm **Auto Travel** when you are ready to fly it. To take over during Auto Travel, hold Triangle or hold the left stick firmly in the direction you want to steer. Hold Select in flight to resume the interrupted route whenever Auto Travel is available again.

In flight, select a hardpoint with Up or Down in the weapons panel, toggle it with Cross, and close the panel with Circle.

The Cutter starts with two Pulse Repeaters and an empty center mount. Fitted weapons are visible on the ship, and the dealer shows the selected weapon beside the ship preview. The barrels pivot toward the moving reticle and energy fire draws from its own rechargeable reserve. The Kite uses purchased rounds and requires the reticle near a tracked contact. It leaves the launcher along the reticle line before homing. Shields rebuild after collapsing. A shield battery restores shield charge, and a repair cell restores hull.

The rendering test checks all fourteen meshes, freighter and station scale, the distant planet and moon, fitted-weapon swaps, continuous rotation, depth order, and near-plane clipping. The flight test checks aim-to-muzzle alignment, missile launch and tracking, momentum, strafe, reverse, cruise, and projectile hits. The integration test flies the tutorial to debrief and exercises the sale, equipment purchases and swaps, lost-sortie retry, and interrupted-save recovery. Desktop SDL game controllers also map to the equivalent buttons.

## Rebuild the visuals

The editable `.sc` sources and OBJ/MTL exports are in `art/models`. The shipped meshes and interface textures are packed separately. Standard builds use the checked-in packs. Regeneration needs Solid Craft's `solidcraft-cli`, Python with Pillow, and DejaVu Sans Mono and DejaVu Sans Condensed Bold at the font paths in `tools/pack_visuals.py`.

```sh
python3 tools/bake_models.py
python3 tools/pack_meshes.py
python3 tools/pack_visuals.py
python3 tools/pack_sky.py
```

Name a model after `tools/bake_models.py` to rebuild only that model. Use `--previews-only` to regenerate the art-guide renders from the existing CAD sources. Rebuild the target after repacking. To refresh desktop screenshots, run the desktop binary with the visual pack path followed by `--screenshots` and an existing destination directory. Use `--cutscene-screenshots` to capture a frame from each cinematic shot.

Chapter 1 renders the Solid Craft meshes, dock tug, and cargo lighter in real time. The shared renderer projects and depth-tests the polygons at 450×255 in Vita flight and 480×272 in cutscenes, then SDL composites the scene, sky, and HUD at the Vita’s native 960×544. The dock uses the same meshes for the equipment preview. Cutscenes and flight radio show speaker portraits and use word-count timing at 91 words per minute, with a four-second minimum. The rest of the campaign is a design outline. See the [hardware test notes](docs/vita-test.md) for the controls exercised, frame timing, and remaining validation.
