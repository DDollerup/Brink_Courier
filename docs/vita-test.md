# PlayStation Vita Chapter 1 test

## Version 01.27 first Cutter startup

The installed release showed the rebuilt service panel and impound line at Berth Three in a fresh Save 2. After collecting the repair cell, Cross powered up the Cutter before the briefing. USB video showed the running lights, the rear camera cut, and Vale’s line on the first boost.

The separate on-device audio diagnostic opened an SDL output device and queued the same 261,120-byte clip at startup and on the first boost. Both queues drained. A second boost input registered without another queue event. The USB recorder captured video only, so the audio check used output telemetry rather than a speaker recording.

The release files matched the VPK. Both existing Save 1 checkpoints matched their original backups, the previous Continue selection and pitch were restored, and Save 2 remains at Flight Operations after startup.

## Version 01.25 Vector Assist and first launch

A fresh Save 3 on the Vita showed the tug waiting for steering, throttle, braking, and latching. Cargo & Supplies issued the first repair cell for no charge. Flight Operations opened with one cell and 90 credits. This run used 01.24, which contains the same tug and station flow as 01.25.

The installed 01.25 release loaded Save 3 and verified tap Select with and without a target, hold Select for straight-line and targeted cruise, left-stick takeover, and automatic handback after passing the pier buoy. On a separate 01.25 diagnostic run, the Cutter held an 11.0 m/s course alongside the turning Plover, 125.0 m clear of its hull envelope. Triangle disengaged the assist. Host tests exercised clearance around a moving hostile from the bow.

All installed release files matched the VPK. Saves 1 and 2 matched their original backups. The previous Continue selection and pitch preference were restored. Save 3 remains at the preflight briefing.

## Version 01.22 slower subtitles

The release was installed and byte-verified on the same Vita. A second USB video replay used Slot 2 and reached Flight Operations after steering, raising and lowering throttle, braking, and latching onto the lighter. The five timed subtitles held for 7.83, 4.00, 5.93, 9.17, and 5.30 seconds in the recorded frames, within 0.11 seconds of double the respective 01.21 holds. The original campaign and restored options matched the pre-test backups. The test campaign remains in Slot 2 at the berth.

## Version 01.21 tug opening

The release VPK was installed on the physical Vita as `BKCR00001`. All six installed package files matched the local VPK. VitaCompanion selected Start and the empty Slot 2. The first checkpoint recorded the tug prologue. A left-stick input, D-pad throttle up and down, Triangle braking, and Cross latched onto the lighter and advanced the slot to its berth checkpoint with 90 credits. The existing campaign save matched its backup byte for byte. The original options file was restored to keep the previous Continue selection and pitch preference.

A USB video replay of the release showed all five subtitles in Last Shift and Berth Three. Their measured holds were 3.90, 1.97, 2.97, 4.53, and 2.67 seconds at the 182-word-per-minute setting. The player found that pace too fast.

## Version 01.18 title and saves

The desktop integration test exercised Continue with the original checkpoint format, Start in an empty campaign slot, manual loading, option persistence, deletion cancellation, and confirmed deletion of both copies in a slot. It checked that the legacy save remained readable and that an unreadable slot could be removed. The main menu and load screen were checked in desktop renders.

The standard 01.18 release was installed and launched on the Vita. All installed files matched the VPK and both existing checkpoint files matched their pre-install backups byte for byte.

The Vita menu test used a separate directory seeded with copies of both original checkpoints. Vita controller inputs drove all six main-menu actions. Start rejected the occupied slot and created a new checkpoint. Continue loaded the legacy campaign and resumed the last-played campaign after relaunch. Manual Load restored the test campaign with its 70 credits and two repair cells. Leaving a paused flight showed a confirmation and resumed at the berth checkpoint after returning to the menu. Inverted pitch persisted after Exit and relaunch.

Both deletion cancellation paths preserved Test Save 2. Confirming Delete removed both of its checkpoint files. Save 1 and Save 3 remained readable.

## Version 01.17 Chapter 1 story

The desktop integration run took 12:29 from launch to debrief at the fixed 60 Hz simulation rate. It checked the longer cinematics, radio triggers along the route, and the complete sortie through report filing. The briefing and cinematic subtitles were reviewed in desktop renders.

## Version 01.16 Chapter 1 travel

The desktop integration run took 11:09 from launch to debrief at the game's fixed 60 Hz simulation rate. It followed the marked route using boost and cruise, slowed for both arrival gates, disabled the drone, defended the freighter, recovered the recorder, docked, refitted, and filed the report. The integration test also checks that entering either arrival gate too fast leaves the waypoint active.

The Vita replay covered 168.4 km and reached debrief in about 11:51 of wall-clock time, including a brief dockside test-script resumption after a stale telemetry sample. Peak boost was 215.2 m/s and cruise held 332.1 m/s on the long legs. Both arrival gates remained active at cruise speed and cleared below their 65 m/s and 95 m/s limits. Docking passed at 101.9 m and 0 m/s. The run finished with 185 credits, the Needle fitted, and both ships at full hull. The separate completion checkpoint passed its checksum.

The display observer found no repeated frames across 363 dogfight, 4,431 outer-approach, and 553 close-approach refreshes, with phase boundaries excluded. The standard release was installed and relaunched. Its files matched the VPK, and both original player save slots matched their backups byte for byte.

## Version 01.15 flight resolution

The Vita build renders the flight scene at 450×255, up from 360×204. Both dimensions scale together, preserving the field of view, HUD alignment, and relative sizes of the Cutter, docking collar, and station. The 960×544 HUD, ship geometry, steering, and auto-leveling match 01.14.

The Vita benchmark replayed the same recorded combat and approach views at four resolutions. The display observer sampled the framebuffer address after vertical blank. Transition boundaries were excluded.

| Internal flight resolution | Dogfight repeats | Outer approach repeats | Close approach repeats |
| --- | ---: | ---: | ---: |
| 480×272 | 0 | 0 | 2 |
| 450×255 | 0 | 0 | 0 |
| 420×238 | 0 | 0 | 0 |
| 360×204 | 0 | 0 | 0 |

The full Chapter 1 run at 450×255 delivered a new frame on every measured refresh in the dogfight and both approach sections. All three desktop tests also passed.

| Live flight section | New frames | Repeats |
| --- | ---: | ---: |
| Dogfight | 381 | 0 |
| Outer approach | 333 | 0 |
| Close approach | 677 | 0 |

Docking succeeded at 105.7 m and 9.1 m/s. The run reached debrief with 185 credits, the Needle fitted, and both ships at full hull. The separate completion checkpoint passed its checksum. The standard release was installed and relaunched. Its files matched the VPK, and both original player save slots matched their backups byte for byte.

## Version 01.14 rendering performance

The renderer clips wide triangles to their covered spans, rejects off-screen station geometry with tighter bounds, and reuses the sky image at the same camera orientation. The Vita build requests a 444 MHz CPU clock and renders the 3D flight scene at 360×204, with the original field of view and full-resolution HUD. The freighter and station meshes, steering, and auto-leveling match 01.13.

The hardware diagnostic run sent telemetry over Wi-Fi and sampled the framebuffer address on each vertical blank. After excluding phase transition boundaries, it measured a new frame on every refresh in the dogfight and both parts of the station approach.

| Phase | New frames | Repeated frames |
| --- | ---: | ---: |
| Dogfight | 362 | 0 |
| Outer station approach | 331 | 0 |
| Close station approach | 665 | 0 |

Docking succeeded at 98.1 m and 18.3 m/s. The run reached debrief with 185 credits, the Needle fitted, and both ships at full hull. The separate completion checkpoint passed its checksum. Desktop rendering, flight controls, and Chapter 1 tests also passed. After the run, the standard release was installed and relaunched. The installed files matched the VPK, and both original player save slots matched their backups byte for byte.

## Version 01.13 freighter and station

The physical Vita completed Chapter 1 with 185 credits, the Needle fitted, full Cutter hull, and 86% hauler integrity. The diagnostic run used Vita controller inputs sent via VitaCompanion and an isolated save. The dock request succeeded at 52.2 m and 0 m/s, and the recorder report advanced to the debrief.

The Vita ambush capture shows the freighter's long cargo deck beside the Cutter and raiders. The stern view in flight makes it read shorter, with its twin drives still much larger than the fighters. The 533 m and 320 m approach captures show the Cutter in the foreground, the collar in the midground, and the freight terminal behind it. The instrumented close approach had a median of 40.1 fps across 88 samples within 570 m of the berth, excluding long capture frames.

The file-transfer service stopped responding while the captures were being written. The Vita's game storage returned after a restart. All five captures were recovered, and the standard 01.13 release was reinstalled and relaunched. The installed files and both original player save slots matched their local copies byte for byte.

## Version 01.12 station services

The physical Vita completed Chapter 1 with 185 credits, the Needle fitted, full Cutter hull, and 58% hauler integrity. The run used Vita controller inputs sent via VitaCompanion and an isolated diagnostic save.

- The directory opened the Outfitter and Cargo & Supplies with the D-pad and Cross. Circle returned to the directory, and Start opened Flight Operations.
- Cargo & Supplies canceled an initial salvage quote without changing the balance, then sold the cargo seal once for 110 credits.
- The Outfitter bought the Needle for 140 credits. The class 2 port mount rejected it and the class 3 center mount accepted it.
- Flight Operations blocked the report before the sale and refit, then accepted it and saved the debrief.

The standard 01.12 release was restored and relaunched. All installed files and both original player save slots matched their local copies byte for byte.

## Version 01.11 approach scale

The physical Vita completed Chapter 1 with 185 credits, the Needle fitted, full Cutter hull, and 72% hauler integrity. The diagnostic run closed on the training drone from 230 to 146 m and returned to Breakwater from 1,267 m before docking at 94 m.

Vita framebuffer captures at the same camera heading showed the station and raider growing as the camera moved forward 440 m. The moon and planet sample regions matched byte for byte. The near station label could overlap the weapons panel in 01.11. The 01.12 station build moves the label to the other side of the marker when needed.

## Version 01.10 shop and fitting

The physical Vita reached the Chapter 1 debrief with full Cutter hull, 86% hauler integrity, 153 credits, and the Needle Repeater fitted. The run used VitaCompanion to send Vita button inputs and an instrumented build with a separate save directory. The completion checkpoint passed its checksum and recorded the fitted Needle and sold Kite.

| Shop action | Result on Vita |
| --- | --- |
| Preview and cancel a Kite purchase | Kept the original 90 credits and empty center mount. |
| Purchase and fit the Kite | Bought it for 64 credits and fitted it from the hold to the center mount at no charge. |
| Buy and fit a Needle after docking | Paid 140 credits. The class 2 port mount rejected it and the class 3 center mount accepted it. |
| Swap the Needle and Kite | Swapped in both directions. The displaced weapon returned to inventory and credits stayed at 121. |
| Preview, cancel, and confirm resale | Square showed the resale quote. Circle preserved the spare Kite. Cross confirmed a second quote for 32 credits. |

The standard 01.10 VPK was reinstalled and relaunched after the run. All installed package files and both original player save slots matched their local copies byte for byte.

## Version 01.09 distant scenery

The local build renders a ringed planet and cratered moon behind Breakwater's flight and cutscene geometry. The renderer test verified that both bodies appear in the sector-facing view and leave the frame when the camera turns away. The flight-controls and Chapter 1 walkthrough tests passed, and the 01.09 VPK passed its archive check. These checks ran on the Deck.

A physical Vita replay used the 01.09 game and assets with a separate diagnostic save. Both wing guns fired along the displaced crosshair and missed the locked training drone. The Kite launched along the centered crosshair before homing and reduced the drone from 42 to 10 hull. The Cutter cleared both raiders, recovered the recorder, docked, and reached debrief at full hull with 109 credits. The hauler survived at 65%.

Framebuffer captures showed the ringed planet and cratered moon as distinct background shapes in flight. They also showed the Needle and Kite alternately fitted on the center hardpoint, with the other weapon in the hold. The completion checkpoint recorded the Needle fitted and the Kite in the hold. The instrumented escort median was 48.84 fps.

The installed release matched the 01.09 VPK and was relaunched after the test. Both original save slots matched their pre-test backups byte for byte.

## Version 01.08 mounted weapons

Local desktop tests exercised the Needle-to-Kite swap and swap back, stowing a weapon, the changing Cutter mesh, and the complete Chapter 1 route. The aiming tests verified that both energy bolts leave their modeled muzzles along the reticle line, that an off-sight tracked target can be missed, and that the Kite leaves the launcher along that line before homing. Desktop renders confirmed the fitted weapons and dealer previews. The 01.08 VPK built and passed its archive check. These checks ran locally while the Vita charged.

## Version 01.07 equipment and interface

The physical Vita replay verified the weapons-panel shortcut, independent gun arming, and the complete sortie through debrief. At the dealer, the Needle remained in the hold after a purchase and an attempt to fit it to the class 2 port mount. It fitted on the class 3 center mount. The separate completion save recorded all three guns armed and 185 credits. The cutter finished at full hull and the hauler survived at 86% integrity.

Desktop tests covered class limits, weapon purchases and resale, missile lock and ammunition, shield batteries, per-mount fire, Chapter 1 progression, and 01.06 checkpoint migration. The installed 01.07 release matched the VPK, and both player save slots matched their pre-test backups.

## Version 01.06 dogfight rendering performance

The renderer now rejects backfaces and triangles that cover no pixels before computing their lighting. It also transforms mesh vertices directly in the hot loop. The Vita renders the same Solid Craft geometry at the same internal resolution. The steering and auto-leveling code matches 01.05.

On the Vita, the 95th-percentile frame interval in the same recorded combat workload improved from **22.36 ms** to **16.73 ms**. The mesh pass dropped from **14.69 ms** to **7.04 ms** at the 95th percentile. All 760 measured intervals in the optimized run were below 18 ms after warm-up.

An instrumented Chapter 1 replay ran all five cutscenes, defeated both raiders, recovered the recorder, docked, fitted the Needle Repeater, and reached debrief. The test checkpoint verified at 185 credits. The live fight averaged **59.27 fps** over 4,294 logged game-loop intervals with synchronous trace writes. Its longest interval was 62.82 ms.

A second hardware replay moved trace writes off the game thread and sampled the framebuffer at vertical blank. After trimming the transitions, the display showed a new frame on every refresh across **391 consecutive samples**, with zero repeats. The longest game-loop interval recorded during that fight was 17.46 ms. The release VPK runs without the diagnostic instrumentation.

The second replay also reached debrief with 185 credits and verified the completion checkpoint. The cutter finished at full hull and the hauler survived at 93% integrity. The desktop mesh-rendering, flight-controls, and Chapter 1 tests passed.

The installed 01.06 release matched the VPK and was relaunched. Both player save slots matched their pre-install backups byte for byte.

## Version 01.05 full pitch and idle horizon

The Vita completed a continuous vertical loop in both directions. The recorded ship and camera passed both vertical poles, flew inverted, and came back through the starting orientation while the stick stayed held. Releasing the stick during an inverted pass restored the sector horizon while preserving the nose direction. The diagnostic run reported a 59.7 fps median across 144 flight samples.

The desktop tests also cover local steering while inverted, near-vertical idle behavior, and the complete Chapter 1 route.

### Chapter 1 dogfight replay

The physical Vita ran the 01.05 steering and combat code with a separate test save. VitaCompanion supplied controller inputs. Both moving raiders took hits while tracked, including during small stick corrections, and the pilot reacquired the second contact after the first was disabled. The cutter finished the fight at full hull and the hauler survived at 44% integrity.

With one raider active, the pilot pitched through vertical into inverted flight and centered the stick. The ship began leveling after the 0.4-second idle delay, with its nose direction steady. A small stick correction interrupted the roll and moved the sight and nose. Centering the stick again restarted the delay. The idle timer stayed at zero in all 338 combat samples with active stick input.

The instrumented escort fight measured a median of 48 fps across 385 samples, with a longest frame of 44.7 ms. The instrumentation wrote traces while the Deck polled the Vita. These measurements describe the diagnostic run. Stick response was verified from the controller and game-state traces.

The pilot recovered the recorder, docked, sold the seal, fitted the Needle Repeater, and reached debrief with 185 credits. All five cutscenes ran to completion. The Deck verified the separate completion checkpoint. After the test, the installed release files matched the 01.05 VPK and both player save slots matched their pre-test backups.

## Version 01.04 chase camera and banking

The Vita test held the brake and commanded left and right turns at level pitch and at both pitch limits, about ±79°. It also crossed the ±180° heading boundary and ran a diagonal stick input. The camera recorded a level unbanked wing axis, and the correct wing dropped in both turn directions. The desktop mesh test also exercised five headings and all three pitches, and the Chapter 1 walkthrough passed.

## Version 01.03 sight steering and flight controls

The Vita run reached debrief after testing the new flight controls. Hardware traces confirmed that independent aim moved the sight while holding the ship's heading, the right stick produced lateral and reverse velocity, the left D-pad input engaged engine cut, and Select charged cruise. Triangle then canceled cruise. The same sortie cleared the training drone and both raiders, recovered the evidence, docked, fitted the Needle Repeater, and saved chapter completion with 185 credits. Two remote-control interruptions were recovered by continuing the same running sortie. The release files matched the installed VPK, and both pre-install save slots matched their backups.

The desktop regression confirms an unlocked projectile can travel to and hit its target, off-axis shots can miss, cruise blocks firing, and braking cancels cruise and restores weapon availability. The [controller map](../README.md) lists the flight and context actions.

## Version 01.02 Chapter 1 cutscenes

On 3 December 2026, the physical Vita completed Chapter 1 with all five cinematic triggers. The opening paused and resumed correctly. Cross advanced a cue while playing and held the cue while paused. The ambush, recorder, and report scenes finished on their timers. Circle skipped the docking scene and handed control back to the service berth with the 125-credit payout applied once. The closing scene handed off to debrief and the separate test save contained the completion flag, 185 credits, and the fitted Needle Repeater.

The desktop walkthrough also passed, including regular and skipped playback and checkpoint recovery. The release VPK was installed and relaunched after testing. Both pre-install save slots matched their backups. The [screenplay](chapter-one-screenplay.md) records the dialogue and handoffs for all five scenes.

![Vita framebuffer capture of the Live Contacts cutscene](vita-ambush-scene.png)

![Vita framebuffer capture of the closing report cutscene](vita-report-scene.png)

## Version 01.01 real-time 3D

The Vita rendered the Solid Craft meshes during a complete Chapter 1 run on 3 December 2026. The test flew the tutorial, paused and resumed, disabled the drone, defended the hauler, recovered the evidence, docked, sold the seal, fitted the Needle Repeater, and filed the recorder report. The Vita recorded the debrief state and wrote a valid completion checkpoint with 185 credits. The run used VitaCompanion controller input and a separate test checkpoint.

The flight median was **59.9 fps** across 347 timing samples in the diagnostic build. Escort combat measured a **52.3 fps** median. Capturing a screenshot on the Vita blocked the diagnostic build while it wrote the image. Those capture windows were excluded from the frame-rate figures. The release VPK omits tracing and screenshot capture. After the run, the release was installed and relaunched. Its executable and packaged assets matched the VPK byte for byte, and both original save slots were unchanged.

![Vita framebuffer capture during the escort encounter](vita-mesh-combat.png)

![Vita framebuffer capture after fitting the Needle Repeater](vita-mesh-outfitting.png)

The initial desktop checks cover all six meshes, depth order, model rotation, clipping, and chapter logic. USB video enumeration and suspend/resume remain outside this run.

## Version 01.00 first hardware test

On 3 December 2026, Brink Courier ran on the physical PS Vita as title `BKCR00001`. The VPK was installed by transferring its extracted application files and using VitaCompanion’s promotion command. Input went through VitaCompanion to the Vita controller API. The device recorded game state and frame timings locally. The Deck retrieved the trace and checked the completed save over FTP.

| Check | Result |
| --- | --- |
| Launch and flight controls | Cross launched from the berth. Analog yaw and pitch, D-pad throttle, L boost, and Triangle braking registered in flight. |
| Pause and resume | Start opened pause. The ship’s position stayed fixed while paused, and Start resumed flight. |
| Navigation and combat | The waypoint advanced the chapter. Cross acquired targets and R disabled the training drone and both raiders. The hauler survived. |
| Recovery and docking | Cross recovered one seal and the recorder at low speed. Docking paid 125 credits and restored the ship. |
| Shop and debrief | Selling the seal raised the balance to 325 credits. The Needle Repeater fitted for 140 credits. Filing the recorder reached debrief with 185 credits. |
| Saved progress | The latest save contained the completion flag, 185 credits, and the fitted Needle Repeater. The latest and previous slots passed their checksum checks. |

The median recorded rate was approximately 60 fps in each chapter phase. The longest observed frame was 58.2 ms during beacon navigation. Recording and polling the trace also used the console’s storage. The installed release build disables that instrumentation. After installing it, the Deck verified its executable and visual pack against the VPK and confirmed the completed save was still present.

Failed Vita controller reads now return neutral sticks and buttons. A read failure previously left zeroed stick coordinates that the input code interpreted as full deflection. The desktop walkthrough also passed after this change.

The USB video endpoint was unavailable for this run. Verification used the console’s state trace and save data. Feel at the physical controls, on-screen legibility, and suspend/resume remain separate checks.
