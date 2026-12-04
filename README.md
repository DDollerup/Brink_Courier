# Brink Courier

A PlayStation Vita homebrew space-trading and combat prototype. The playable build covers Chapter 1, **First Light at Breakwater**. The design covers all 16 chapters.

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

The VPK includes its visual and mesh packs and font notice. Save slots are under `ux0:/data/BrinkCourier`. The two slots retain the last complete docked state if the next write is interrupted. Accepting replay on the debrief starts a new run.

## Desktop build and walkthrough

Use a C11 compiler, CMake, and the SDL2 development package that supplies `SDL2Config.cmake`.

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
| Strafe | Right stick Left or Right | J or L |
| Reverse thrust | Right stick Down | X |
| Boost | L | Left Shift |
| Brake | Triangle | Left Ctrl |
| Toggle engine cut | D-pad Left | Z |
| Toggle steering or independent aim | D-pad Right | V |
| Toggle cruise | Select | C |
| Fire armed energy guns | R | Space |
| Launch a Kite missile at a tracked target | Hold R and press Square | Q |
| Open the weapons panel | Hold L and press Circle | G |
| Use a shield battery | Hold L and press Square | F |
| Track a contact, confirm, salvage, or dock | Cross | Enter |
| Repair hull in flight or use the berth's secondary action | Square | E |
| Local radar | Circle | Tab |
| Pause flight or cutscene | Start | Escape |
| Advance a cutscene cue | Cross | Enter |
| Skip the current cutscene | Circle | Tab |

In sight steering, move the reticle where you want the ship to turn. Hold the stick up or down for a full vertical loop. Release it and the ship eases its roll toward the sector horizon while holding its heading. Tracking a contact gives you a hexagonal lead marker. Move the reticle onto that marker to intercept a moving ship. Engine cut preserves your course while you turn, and cruise builds speed after a brief charge. Braking, reversing, or boosting cancels cruise.

In the service berth, D-pad Left selects the dealer and Right selects the ship's hardpoints. Up and Down move within the selected panel. For a paid weapon, Cross buys it into the hold first. Cross again to fit it to the selected hardpoint. The Needle needs the center class 3 mount. In the hardpoints panel, Cross fits a spare Pulse and Square stows the mounted weapon. Square on the corresponding dealer row sells a spare Needle or Kite. In flight, select a hardpoint with Up or Down in the weapons panel, toggle it with Cross, and close the panel with Circle.

The Cutter starts with two Pulse Repeaters and an empty center mount. Fitted weapons are visible on the ship, and the dealer shows the selected weapon beside the ship preview. The barrels pivot toward the moving reticle and energy fire draws from its own rechargeable reserve. The Kite uses purchased rounds and requires the reticle near a tracked contact. It leaves the launcher along the reticle line before homing. Shields rebuild after collapsing. A shield battery restores shield charge, and a repair cell restores hull.

The rendering test checks all eleven meshes, the distant planet and moon, fitted-weapon swaps, continuous rotation, depth order, and near-plane clipping. The flight test checks aim-to-muzzle alignment, missile launch and tracking, momentum, strafe, reverse, cruise, and projectile hits. The integration test flies the tutorial to debrief and exercises the sale, equipment purchases and swaps, lost-sortie retry, and interrupted-save recovery. Desktop SDL game controllers also map to the equivalent buttons.

## Rebuild the visuals

The editable `.sc` sources and OBJ/MTL exports are in `art/models`. The shipped meshes and interface textures are packed separately. Standard builds use the checked-in packs. Regeneration needs Solid Craft's `solidcraft-cli`, Python with Pillow, and DejaVu Sans Mono and DejaVu Sans Condensed Bold at the font paths in `tools/pack_visuals.py`.

```sh
python3 tools/bake_models.py
python3 tools/pack_meshes.py
python3 tools/pack_visuals.py
python3 tools/pack_sky.py
```

Name a model after `tools/bake_models.py` to rebuild only that model. Use `--previews-only` to regenerate the art-guide renders from the existing CAD sources. Rebuild the target after repacking. To refresh desktop screenshots, run the desktop binary with the visual pack path followed by `--screenshots` and an existing destination directory. Use `--cutscene-screenshots` to capture a frame from each cinematic shot.

Chapter 1 renders eleven Solid Craft meshes in real time, including the mounted weapons and the distant planet and moon. The shared renderer projects and depth-tests the polygons at 480×272, then SDL composites the scene, sky, and HUD at the Vita’s native 960×544. The berth uses the same meshes for the equipment preview. Five in-engine cutscenes connect launch, ambush, recovery, docking, and debrief with timed subtitle dialogue. The rest of the campaign is a design outline. See the [hardware test notes](docs/vita-test.md) for the controls exercised, frame timing, and remaining validation.
