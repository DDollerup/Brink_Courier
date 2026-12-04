# PlayStation Vita Chapter 1 test

## Version 01.09 distant scenery

The local build renders a ringed planet and cratered moon behind Breakwater's flight and cutscene geometry. The renderer test verified that both bodies appear in the sector-facing view and leave the frame when the camera turns away. The flight-controls and Chapter 1 walkthrough tests passed, and the 01.09 VPK passed its archive check. These checks ran on the Deck.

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
