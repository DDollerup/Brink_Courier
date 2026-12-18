# Brink Courier work log

Append an entry at the end when you hand off or finish work. Keep it to a few lines. Use the date and a short task name as the heading. Include the branch or commit when useful, the affected files, verification, and any remaining work. For a build, distinguish what was built locally from what was installed and tested on hardware.

## 2026-12-12 · Chapter 1 freight delivery · 02.07

- Vale tows the Ferrite Plates and dock supplies from Cinder Works to Breakwater, then boards the Cutter for the check ride. Cinder Works’ two local towing contracts open after Chapter 1.
- Changed the chapter flow, station UI, radio dialogue, and checkpoint handling in `src/`. Updated `tests/chapter.c` and built Vita VPK 02.07.
- The full chapter and both optional contracts passed locally. On Vita, verified both gate legs, trailer release, the 160-credit payout, Cutter launch, and availability of both optional contracts. Removed temporary Slot 2 and verified the original save byte-for-byte.

## 2026-12-12 · Flight and combat audio prototypes

- Researched Brink Courier’s audio and made standalone WAV previews for thrusters and boost, Needle and Pulse, shield and hull hits, a stereo cockpit battle, and a “Shields down” alert with a local Piper female voice. Original and revised previews are in [the audio preview folder](/home/dollerp/.codex/visualizations/2026/12/12/01a26a4e-9a16-7c82-a4ba-e4b8b753169e) outside the repo.
- Verified WAV output on the host, including duration, peak levels, and stereo battle playback format. User feedback guided the weapon and hit revisions. The latest Piper voice is awaiting listening feedback.
- Game integration, in-game mixing, and Vita playback checks are pending. This thread made no game, build, or save changes.

## 2026-12-12 · Civilian traffic stress benchmark

- Reviewed traffic scheduling, culling, and packed hull costs. Added an opt-in benchmark and host capture mode in `CMakeLists.txt`, `src/{traffic.c,traffic.h,game.c,game.h,main.c}`, and `docs/traffic-stress-test.md`. The prototype uses existing hulls at baseline, +16, +32, and +64 ships across Breakwater, Cinder Works, and the Vein Field. The normal game uses the existing traffic schedules.
- Built and ran all 12 passes locally. Verified the 4,320-row timing CSV and 12 six-second MP4s under `~/.codex/visualizations/2026/12/12/01a26a4d-72f9-7a01-98bc-2d6f765f0a2b/`. At +64 ships, host 95th-percentile draw time rose 0.59–0.70 ms across the three sites.
- Pending Vita benchmark build and hardware timing, followed by selecting a density and validating scheduled routes in flight.

## 2026-12-12 · More direct shield alert

- Rendered standalone and cockpit-battle WAVs with the same local Piper female voice, a faster delivery, and the original alert tones. Verified both WAV durations and peak bounds on the host. Listening feedback and in-game and Vita checks are pending.

## 2026-12-12 · Hull damaged voice alert

- Rendered standalone and cockpit-battle WAVs using the same direct Piper female voice as “Shields down,” with a distinct low tone. The battle preview includes both alerts. Verified WAV duration and peak bounds on the host. Game integration and Vita playback remain pending.

## 2026-12-12 · Ship destruction audio

- Created a standalone stereo ship explosion WAV and a cockpit battle WAV that adds the explosion after the final exchange. Verified local WAV duration, stereo format, and peak bounds. Game integration and Vita playback remain pending.

## 2026-12-12 · Revised ship destruction audio

- Rendered standalone and cockpit-battle v2 WAVs with a softer rupture and smoother debris tail after listening feedback. Kept the original renders and matched the blast timing and standalone peak level. Verified stereo format, duration, and peak bounds on the host. Game integration and Vita playback remain pending.

## 2026-12-12 · Traffic performance budget recheck

- Rechecked the existing offscreen host CSV for 12 passes and 360 frames per pass. Across the three sites, +64 yielded 64–65 nearby contacts and 35–36 radar contacts. Compared with baseline, +64 raised draw p95 by 0.59–0.70 ms and draw p99 by 0.63–0.72 ms. The highest frame p99 was 4.68 ms at Breakwater +32. Traffic update p99 stayed at or below 0.021 ms.
- The draw timing includes the flight scene and HUD. The frame interval includes present. For the first Vita run, prioritize baseline/+32/+64 at Cinder Works and Vein Field, then Breakwater. Use +16 to narrow the limit if +32 misses the budget. Record frame, draw and update p95/p99, missed refreshes, render resolution, and nearby/radar counts. Host timings do not establish the Vita budget.

## 2026-12-12 · Host audio performance budget

- Timed a standalone C predecoded mixer on an AMD Ryzen 7 5800H at 44.1 kHz stereo, 512 frames per block (11.61 ms), for 500 real-time-paced blocks per voice count after warmup. The workload used the prototype engine, boost, weapons, impacts, alerts, and explosion with per-channel gain, float accumulation, clipping, and PCM16 output. The harness and inputs are in `/tmp/brink-audio-budget.Ta7V3n`.
- At 8, 12, and 16 concurrent voices, wall p50/p95/p99/max were 9.08/12.57/19.35/34.78, 10.76/15.85/24.51/33.80, and 11.94/16.69/28.15/42.53 µs, respectively. Mean thread CPU was 6.38, 8.14, and 9.52 µs per block. This excludes synthesis, decoding, resampling, gameplay scheduling, and SDL/device overhead.
- Proposed Vita acceptance test at 12 voices with real gameplay load is callback p99 ≤1 ms, observed max ≤2 ms, and zero underruns over a 10-minute combat run. Stress at 16 separately; these are test targets, not Vita measurements. No game, build, save, or hardware changes.

## 2026-12-12 · Vita traffic and 12-voice performance test

- Ran separate test title `BKCR00003` on Vita at 444 MHz with a 450×255 flight render. Two sweeps covered baseline and +16/+32/+64 at each of three sites. At +32, measured present rates were 45.2–45.3 fps at Cinder Works, 49.5 fps at the Vein Field, and 52.5 fps at Breakwater. Cinder Works baseline was 58.7–58.8 fps and +16 was 52.0–52.1 fps. At +32, Cinder Works draw p99 was 24.9–25.1 ms against traffic update p99 of 0.086–0.095 ms.
- The +32 combat replay averaged 56.49 fps silent and 56.22 fps with 12 voices over the matched first minute. The ten-minute playback submitted 51,681 successful 512-frame blocks at 44.1 kHz. Mixer p99 was 1.352 ms against a 1 ms target, and maximum was 1.529 ms against a 2 ms limit. The longest output submission gap after warm-up was 12.142 ms with an 11.610 ms nominal period. The Vita backend supplied no usable underrun counter, so audible continuity remains unverified.
- During the live Cinder approach, the ore shuttle locked and cleared correctly, yielded by 408 m, and Auto Travel reached and cleared the game’s resolved waypoint at 259.9 m. The first arrival assertion used the requested map coordinates. The rerun verified the resolved in-game waypoint.
- Keep +32 as a stress tier. For a 60 fps target, reduce the draw cost of distant traffic before increasing normal density and retest the 12-voice mixer against the 1 ms target. The test only changed the isolated title. Verified all 27 checked production and save-directory files byte-for-byte. The timing CSVs and summary are under local `build-vita/perf-vita.7LFR0p/`.

## 2026-12-12 · Player damage alert prototype

- Rendered [Shield Depleted](</home/dollerp/.codex/visualizations/2026/12/12/01a26a4e-9a16-7c82-a4ba-e4b8b753169e/Brink Courier - Shield Depleted - Direct Voice.wav>) in the existing direct Piper female voice with the same tones, and reused Hull Damaged in the [cockpit preview](</home/dollerp/.codex/visualizations/2026/12/12/01a26a4e-9a16-7c82-a4ba-e4b8b753169e/Brink Courier - Cockpit Battle - Player Damage Alerts.wav>).
- Six [standalone host tests](/home/dollerp/.codex/visualizations/2026/12/12/01a26a4e-9a16-7c82-a4ba-e4b8b753169e/alert_triggers.py) passed. They cover repeated hits, one-point and fractional shield recovery, shield-only depletion, actual hull damage, shield-first spillover ordering, enemy damage, repair, initial state, and ship/load resets. The cockpit alert sequence comes from the same trigger harness. Verified WAV duration and peak bounds.
- Production integration and Vita playback remain pending. No game source, assets, builds, saves, or staging changed.

## 2026-12-12 · Overlapping damage alerts

- Rendered the [cockpit spillover preview](</home/dollerp/.codex/visualizations/2026/12/12/01a26a4e-9a16-7c82-a4ba-e4b8b753169e/Brink Courier - Cockpit Battle - Overlapping Alerts.wav>) with the existing exact Shield Depleted and Hull Damaged WAVs. The standalone trigger returned both alerts in order for one player hit, and a repeated hull hit returned none.
- Verified Shield Depleted starts at 5.110 s and Hull Damaged at 5.910 s. The cue windows overlap by 0.552 s and contain simultaneous signal. Verified stereo output and peak bounds on the host. Preserved previous previews. Production integration and Vita playback remain pending.

## 2026-12-12 · Vita combat alert test with flight-driven engine audio

- In the separate `BKCR00004` test title, used the audio thread’s engine preview for idle, thrust and boost. The ship state controls the engine mix and real combat events trigger weapon and impact one-shots. The earlier stress mix continuously looped boost and effects, which changed the sound of the background.
- Passed 10 scripted damage cases and 90 seconds of rendered combat with six raiders and +32 civilian ships. All 14 queued warnings played in order, including eight from live raider hits. Shield Depleted played on positive-to-zero depletion, including one shield point after recovery. Hull Damaged required actual player hull loss and stayed quiet on subsequent hits until another depletion. Spillover started Hull Damaged 0.801 s after Shield Depleted and the audio overlapped.
- The final 44.1 kHz run submitted 9,260 audio blocks successfully. Mixer p99 was 0.547 ms for this event-driven mix. Verified all 27 checked production and save-directory files byte-for-byte. The alert and timing logs are under local `build-vita/alert-vita.WlLISQ/engine/`. Production integration remains pending.

## 2026-12-12 · Three ship explosion variants

- Rendered dry 2.6 s stereo 44.1 kHz PCM16 WAVs in [the audio preview folder](/home/dollerp/.codex/visualizations/2026/12/12/01a26a4e-9a16-7c82-a4ba-e4b8b753169e). A emphasizes pressure rupture, B staggered breakup, and C a vent followed by collapse. The ABC reel plays them in order at 0.0, 3.1, and 6.2 seconds.
- Verified format and matched first-second RMS against v2. Active RMS/peak in dBFS were A -14.65/-2.97, B -14.65/-2.65, C -14.65/-2.71 (v2 -14.65/-1.51). Preserved earlier versions. Perceived level and playback on Vita are pending.

## 2026-12-12 · Vita explosion A/B/C

- Installed the separate Brink Courier Explosion Test title `BKCR00005`. Tested all three 2.6 s variants against the same scripted Pulse kill with the flight-driven Cutter engine, then played each solo. Each pass started exactly one cue and captured its full tail. All 2,694 captured audio blocks submitted successfully and no captured samples clipped.
- The Vita solo recordings matched the packaged WAVs at the common gain within one PCM step. First-second RMS was −15.56 dBFS for all three solo clips and within 0.16 dB in flight. Captured the PCM submitted to the Vita output and saved the in-flight and solo A/B/C reels in local `build-vita/explosion-vita.24hjwt/results/`. This trace does not measure the Vita speaker’s acoustic response.
- Verified all 27 checked production and save-directory files byte-for-byte. The comparison title is installed, and production assets and source are untouched.

## 2026-12-12 · Tow, Cruise Gate, and dock cues

- Rendered four dry stereo PCM16 44.1 kHz WAVs in [the audio preview folder](/home/dollerp/.codex/visualizations/2026/12/12/01a26a4e-9a16-7c82-a4ba-e4b8b753169e). Cruise Gate entry rises into capture and exit falls away. Dock capture uses a lower, heavier impact than tow latch. The cues contain no engine bed or new ship engine variant.
- Verified format, duration, and peak on the host. Duration/peak: Tow Latch 0.43 s / -7.0 dBFS, Cruise Gate Entry 0.77 s / -5.5 dBFS, Cruise Gate Exit 0.67 s / -6.0 dBFS, Dock Capture 0.67 s / -4.5 dBFS. In-game placement, playback level, and Vita listening remain pending.

## 2026-12-12 · Cruise Gate and station voice previews

- Rendered dry mono 44.1 kHz PCM16 lines in [the audio preview folder](/home/dollerp/.codex/visualizations/2026/12/12/01a26a4e-9a16-7c82-a4ba-e4b8b753169e). The two gate lines share the calm onboard Piper voice. Station control is pitched lower with light radio filtering. Host-verified duration/peak: Entering Cruise Gate 1.46 s / -6.0 dBFS; Cruise Gate Transit Complete 2.01 s / -6.0 dBFS; Docking Request Accepted 1.85 s / -6.0 dBFS.
- The [stereo sequence](</home/dollerp/.codex/visualizations/2026/12/12/01a26a4e-9a16-7c82-a4ba-e4b8b753169e/Brink Courier - Cruise Gate and Dock Voice Preview.wav>) starts the entry sound 180 ms after the entry line starts, starts the exit line 280 ms after the exit effect starts, and plays dock capture separately after acceptance. No engine bed was added. In-game placement and Vita listening remain pending.

## 2026-12-12 · Vita Chapter 1 tow audio

- Installed a standalone Brink Courier Tow Audio Test as `BKCR00006`. Ran the Chapter 1 opening tow in real time through the 10,000 m/s Cruise Gate lane and the dock handoff. The four cues played once at the successful latch, gate capture, return of control, and dock commit. Trailer release stayed quiet.
- Verified a separate steerable docking approach could be canceled without a capture cue, then retried and played capture once. The Vita submitted 28,145 audio blocks without output errors. The five captured PCM windows peaked at −5.34 dBFS with no clipped samples. The four Chapter 1 cues are in the hardware-output reel under local `build-vita/tow-audio-vita.yfsoum/results/`.
- Reused the same engine recordings and gains for every ship. Verified all 27 checked production and save-directory files byte-for-byte. The three voice lines were created in parallel as host previews. Voice timing in gameplay and Vita playback remain to be tested.

## 2026-12-12 · Docking canceled voice cue

- Rendered [Docking Request Canceled](</home/dollerp/.codex/visualizations/2026/12/12/01a26a4e-9a16-7c82-a4ba-e4b8b753169e/Brink Courier - Docking Request Canceled.wav>) with the same lower Piper station voice and light radio filter as Docking Request Accepted. Verified dry mono PCM16 at 44.1 kHz, 1.722 s, and a matched -6.00 dBFS peak. Existing lines were preserved. In-game placement and Vita playback remain pending.

## 2026-12-12 · Vita Cruise Gate and dock voice test

- Added all four announcements to separate test title `BKCR00007`. The real-time test began just outside the Chapter 1 tug gate and used the normal transit logic. A missed approach stayed quiet. On a committed pass, Entering Cruise Gate led the entry effect by 185.76 ms. The exit effect started when control returned and Cruise Gate Transit Complete followed 278.64 ms later.
- Tested manual docking with Circle cancel, Auto Approach canceled by reversing out, and a successful retry. Docking Request Accepted played once per accepted request. Docking Request Canceled played once per canceled request and faded out the acceptance line when still playing. Only successful docking played capture.
- Recorded 6,323 successful audio blocks. Captured windows peaked at −5.47 dBFS without clipping. The unchanged shared engine mix was used throughout. The Vita-output listening reel and trace are under local `build-vita/gate-voice-vita.shjPCw/results/`. Verified all 27 checked production and save-directory files byte-for-byte.

## 2026-12-12 · Kite missile audio cues

- Rendered dry mono 44.1 kHz PCM16 WAVs in [the audio preview folder](/home/dollerp/.codex/visualizations/2026/12/12/01a26a4e-9a16-7c82-a4ba-e4b8b753169e). Kite Lock uses a short rising interval, Kite Launch pairs rack release with motor onset, and Incoming Missile uses an alarm doublet and the direct onboard female voice. Host-verified duration and peak: Kite Lock at 0.240 s / -10.0 dBFS and Kite Launch at 0.740 s / -5.5 dBFS and Incoming Missile at 1.377 s / -3.7 dBFS.
- The [Kite preview](</home/dollerp/.codex/visualizations/2026/12/12/01a26a4e-9a16-7c82-a4ba-e4b8b753169e/Brink Courier - Kite Cues Preview.wav>) plays all three in order. The shared engine audio and gain were untouched. In-game placement and Vita playback remain pending.

## 2026-12-12 · Vita Kite combat audio

- Installed a standalone Brink Courier Kite Audio Test as `BKCR00008`. Exercised actual lock and missile logic in scripted combat. The confirmed-lock tone played once per lock. Out-of-range fire, partial lock, and breaking an incomplete lock stayed quiet. One successful launch consumed one round and played one release/motor cue. Pressing again during cooldown stayed quiet.
- Verified an alert raider evaded after a confirmed lock without a shot. The incoming alert played once for the missile aimed at Vale and stayed quiet for an allied freighter threat. The Vita submitted 1,377 audio blocks without output errors, and the captured PCM peaked at −4.66 dBFS without clipping. The hardware-output reel and detailed trace are under local `build-vita/kite-audio-vita.t5Ab7a/results/`.
- Reused the same engine recordings and gains. Verified the installed production title and all 27 checked production and save-directory files byte-for-byte. The production game source and assets were untouched.

## 2026-12-12 · Mining audio prototypes

- Rendered dry mono 44.1 kHz PCM16 WAVs in [the audio preview folder](/home/dollerp/.codex/visualizations/2026/12/12/01a26a4e-9a16-7c82-a4ba-e4b8b753169e). Mining Laser Contact is a shared vein-contact loop for Survey and Deep-Cut Laser (2.000 s, −13.0 dBFS peak, loop frames 0 through 88,199). Ore Recovered is a grit-and-confirmation one-shot (0.430 s, −8.0 dBFS), and Hold Full is a low blocked-extraction tone (0.420 s, −8.5 dBFS).
- Verified WAV format, durations, peak levels, and the whole-file loop seam on the host. The [mining sequence](</home/dollerp/.codex/visualizations/2026/12/12/01a26a4e-9a16-7c82-a4ba-e4b8b753169e/Brink Courier - Mining Cues Preview.wav>) demonstrates looping contact, yield, and blocked extraction. No beam or engine bed was added. In-game placement and Vita playback remain pending.

## 2026-12-12 · Vita mining cue playback

- Installed separate title `BKCR00009` and tested the Survey Laser on the Lark and Deep-Cut Laser on the Mule. The shared loop followed active vein extraction and stopped on release or depletion. Firing into empty space and trying to extract with a full hold did not start the contact sound.
- Each laser recovered two veins and played one ore cue per confirmed deposit into cargo. Each full hold warned once while fire was held, warned once after release and retry, and allowed mining to resume after space was cleared. The Vita submitted 2,592 audio blocks without output errors, and the captured PCM peaked at −6.99 dBFS without clipping. The hardware-output reel and trace are under local `build-vita/mining-audio-vita.Fw8NCd/results/`.
- Reused the same engine recordings and gains. Verified all 27 checked production and save-directory files byte-for-byte. The production game source and assets were untouched.

## 2026-12-12 · Mining vein contact sparks

- Added six amber sparks around the projected beam hit in `src/main.c`, keyed to confirmed vein contact from `src/game.c` and `src/game.h`. The effect uses one rectangle batch per visible contact, with no textures or particle pool. It stays active on vein contact with a full hold.
- Host build and four test suites passed. Chapter 1 passed when rerun in a fresh directory after the shared test directory already contained a save. Visual tuning and frame timing on Vita remain pending.

## 2026-12-12 · Station UI sound cues

- Rendered dry mono 44.1 kHz PCM16 WAVs in [the audio preview folder](/home/dollerp/.codex/visualizations/2026/12/12/01a26a4e-9a16-7c82-a4ba-e4b8b753169e). Host-verified duration and peak: Purchase Success 0.260 s / -14 dBFS, Credits Received 0.420 s / -12.5 dBFS, Fitting Change Success 0.300 s / -13.5 dBFS, Action Denied 0.280 s / -14 dBFS. The four short cues share a soft tone palette, with a tactile click for fitting and a falling tone for denial.
- The [station preview](</home/dollerp/.codex/visualizations/2026/12/12/01a26a4e-9a16-7c82-a4ba-e4b8b753169e/Brink Courier - Station UI Cues Preview.wav>) plays purchase, payout, fitting, and denial in order. No ambience or engine bed was added. In-game placement and Vita playback remain pending.

## 2026-12-12 · Blue shield ripple

- Added hull-local impact tracking in `src/game.c` and `src/game.h` and a fading blue band on the existing mesh in `src/mesh.c`, `src/mesh.h`, and `src/main.c`. Player hulls and shielded hostiles share the effect. Each ship keeps one 360 ms ripple, and hull damage retains its impact flash.
- Updated `tests/mesh.c`, `tests/flight.c`, and `tests/chapter.c`. Verified localized tint and silhouette preservation on all four combat meshes, player shield and hull impact cues, expiration, and a raider shield-breaking hit. All five host suites passed with Chapter 1 in an isolated test directory. Vita executable linked locally. Hardware appearance and frame cost remain pending.

## 2026-12-12 · Vita station transaction audio

- Installed the separate Brink Courier Station Audio Test as `BKCR00010`. Replayed the station cursor and hold-to-confirm flow locally and on Vita. Breakwater denied a Needle purchase with insufficient credits, paid a bounty, bought the Needle, then fitted and stowed it. Cinder Works denied a report without its ore, paid a mining contract after the ore was present, and bought and sold Ferrite.
- Heard in the Vita output trace exactly two purchase cues, three credits-received cues, two fitting cues, and two denial cues. Hover and a canceled confirmation hold stayed quiet. One held blocked press did not repeat, and blocked transactions changed neither cargo nor credits. The Vita submitted 1,621 blocks without output errors, and the captured PCM peaked at −11.28 dBFS without clipping.
- Preserved the shared engine recordings and mixer gains. Verified all 27 checked production and save-directory files byte-for-byte. The hardware-output reel and detailed trace are under local `build-vita/station-audio-vita.qPIJ1n/results/`. Production integration remains pending.

## 2026-12-12 · Particle effects regression tests

- Checked in with the particle-effects thread and added local coverage in `tests/chapter.c`, `tests/flight.c`, and `tests/mesh.c`. Both mining lasers signal sparks for exposed vein contact, including a full hold, and suppress them on release, depletion, a miss, or a nearer hostile. Shield checks cover ripple replacement on a discrete hit, continuous-beam cadence, hull spillover, and the expanding band and expiry on four hulls.
- All five host suites passed in an isolated Release build. Chapter 1 used temporary saves. Vita appearance and frame cost remain unverified.

## 2026-12-12 · Vita particle effects review

- Installed and byte-verified the separate 02.07 Particles Test title `BKCR00011`. On the Vita, Survey on the Lark and Deep-Cut on the Mule produced small amber sparks at the vein, stopped on release and depletion, and recovered ore. Scripted bolt impacts produced a blue ripple on both the Cutter and the raider. The player's ripple read clearly at native resolution. The raider's was subtler.
- Measured 2,160 frames at 444 MHz using the GXM renderer with alternating effects-hidden and effects-visible runs. The Survey, Deep-Cut and combat scenes all held approximately 60 FPS. Median paired draw cost while active was +0.127 ms, +0.065 ms and +1.069 ms respectively. None of the sampled frames took over 20 ms. The two-ship combat fixture did not measure a dense traffic load.
- Reused the prior mining audio test's recordings and gains. All 27 audited production and save-directory files matched their baseline byte-for-byte. The diagnostic source, VPK, ten hardware screenshots and frame timings are under `build-vita/particle-effects.sOGbIS/`. Production code and assets received no changes in this pass.
- Audio, Traffic, and Particles independently reviewed their parts of the combined checkout. Audio verified the unchanged engine samples and gains in the diagnostic and identified the missing production mixer and cue wiring. Traffic confirmed the three regular schedules and flagged that +32 contacts with active effects have no matched hardware trace. Particles verified both laser contact captures and the two-hull ripple, with distant-raider readability still open. Full reviews are in `build-vita/particle-effects.sOGbIS/review-*.txt`.

## 2026-12-12 · Combined Vita traffic, audio and particle stress test

- Built and byte-verified the isolated 02.07 Combined Test title `BKCR00012`. Four matched passes per scene used +32 synthetic ships alongside scheduled traffic, 12 concurrent sampled SFX voices and the unchanged engine bus. The Survey/Lark and Deep-Cut/Mule fixtures fired at live veins and recovered ore. The scripted combat fixture registered 44 shield hits each on the Cutter and raider. Logged traffic range and camera cull counts on each timed frame.
- On 444 MHz GXM, 2,880 timed frames showed Survey at 50.81 FPS, Deep-Cut at 49.86 FPS and combat at 58.97 FPS with the effects visible. Matched hidden runs were 50.82, 49.81 and 59.98 FPS respectively. Active paired median draw overhead was +0.015 ms, +0.031 ms and +1.224 ms. Effects-on frame p95 was 20.27, 20.64 and 17.36 ms. No timed frame exceeded 25 ms.
- The Vita accepted all 5,404 audio blocks with no errors. With effects visible, mixer p99 was 0.84–0.87 ms and output submission p99 was 11.82–11.84 ms against an 11.61 ms nominal interval. Gameplay cue to first device submission took at most 12.18 ms in timed effects-on scenes. Timing measures the Vita audio API, not acoustic onset. The matched fixture advances one fixed simulation step per render.
- Verified all 27 audited production and save-directory files match the baseline byte-for-byte. The VPK, diagnostic source and raw CSVs are in `build-vita/combined-effects.LCqPez/`. No production code, engine samples or engine gains were changed.

## 2026-12-12 · Projected-size civilian ship detail

- `src/mesh.c`, `src/mesh.h`, and `src/main.c` derive a lower-detail mesh from each existing packed Solid Craft civilian hull at load time. Use it when the original hull projects to at most 16 scene pixels. Close passes use the original hull and camera culling uses the original bounds.
- All five host suites passed. A 32-ship renderer probe used simplified detail for 25 ships, reduced mean traffic draw from 0.301 to 0.182 ms, and verified pixel-identical close views for each hull across 12 angles. Handoff and camera submission counting are in `build-vita/traffic-render-handoff.txt`. Vita frame timing and the visual transition remain pending.

## 2026-12-12 · Civilian traffic render pass 2

- The first matched Vita LOD retest reached 59.86 FPS for Survey and 58.75 for Deep-Cut at +32. In `src/mesh.c`, pass 2 skips near clipping for traffic whose full bounds clear the near plane, shortcuts single-pixel triangles, and raises only the freighter LOD threshold from 16 to 20 internal pixels.
- All five host suites passed. The +32 probe averaged 0.153 ms traffic draw with 26 simplified submissions, down from 0.166–0.171 ms in first-pass samples. All three hulls matched regular mesh rendering pixel-for-pixel in the close test. Instructions are in `build-vita/traffic-render-handoff-pass2.txt`. Vita mining FPS and the freighter transition remain pending.

## 2026-12-12 · Combined Vita retest with traffic render pass 2

- Traffic thread's final renderer was built in standalone 02.07 title `BKCR00013` and tested on the physical Vita at 444 MHz. Repeated the original 2,880-frame +32-ship, 12-SFX-voice diagnostic with particles on and off. Matched traffic/radar counts, 32–33 camera submissions, and mining and combat event sequences to the original. The final pass used simplified hulls for 26–27 submissions while preserving full detail up close.
- With effects visible, Survey rose from 50.81 to 59.94 FPS, Deep-Cut from 49.86 to 60.08, and combat from 58.97 to 59.94. Final frame p95 was 16.75, 16.95 and 16.74 ms respectively. None of the 2,880 frames exceeded 20 ms. The freighter's threshold transition was checked in host angle samples. It was not visually reviewed on the Vita.
- The Vita accepted all 4,771 audio blocks with no errors or clipping. In the effects-visible scenes gameplay cue to device submission took at most 11.84 ms. The engine mixer and cue bank matched the previous combined test byte-for-byte. All 27 audited production and save-directory files matched the pre-test fingerprints. Final separate VPK and CSVs are in `build-vita/combined-traffic-lod.aYfhDy/pass2/`.

## 2026-12-12 · Vita ore shuttle detail transitions

- Ran the optimized renderer on Vita in the separate 02.07 Traffic Flight Test title `BKCR00014`. The Lark completed the Cinder Works–Vein Field round trip and redocked at Cinder Works. Two scripted sight-steering passes filmed the scheduled Kiln Six ore shuttle near each end of its run. Both crossed the 16-pixel detail threshold at about 2 km, with one switch and no repeated switching in either pass.
- The shuttle stayed visible and tracked smoothly through the change. The brighter orange roof strip appeared in one frame. It was easier to spot against open space at the Vein Field. Same-pose hull comparisons overlapped by 90% at Cinder Works and 87% at the Vein Field. No broad silhouette jump was evident. Video, consecutive hardware frames, and same-pose comparisons are under `build-vita/traffic-lod-flight.OewPvu/results/`. No renderer changes were made in this pass.
- Reused the prior engine recordings and mixer gains. All 10,109 audio submissions succeeded. All 27 audited production and save-directory files matched their pre-test fingerprints.

## 2026-12-12 · Ore shuttle roof continuity

- `src/mesh.c` preserves the packed Solid Craft Hopper_cover corners, normals and material in the ore shuttle's single simplified draw. The 16-pixel cutoff stays in place. The lit roof had collapsed into the same vertex cells as its underside.
- Matched both hardware transition frames in a host replay. The simplified roof went from zero amber pixels at either location to 5 at Cinder Works and 4 at the Vein Field, matching full-detail counts. All five host suites passed. Vita transition and +32 mining timing are pending. Handoff is in `build-vita/traffic-roof-handoff.txt`.

## 2026-12-12 · Vita verification of the ore shuttle roof fix

- Repeated the Cinder Works–Vein Field Lark round trip and both scheduled shuttle approaches in the separate 02.07 flight build. The roof stayed lit through both 16-pixel transitions. Same-pose hardware captures had identical roof colors and counts at both detail levels, five pixels at Cinder Works and four at the Vein Field. The prior simplified mesh showed zero at both positions. The full-detail images matched the previous build.
- Repeated the 2,880-frame 444 MHz GXM combined test with +32 ships, 12 active SFX voices and particles. Effects-on Survey averaged 59.94 FPS, Deep-Cut 59.97 and combat 59.95. No timed frame exceeded 20 ms. Traffic submissions and gameplay events matched the preceding run. No engine recordings or gains changed.
- Reverified the packaged test titles after recovering from the Vita storage interruption. Both hardware runs verified all 27 audited production and save-directory files against their baseline. VPKs and evidence are in `build-vita/traffic-roof.TL7xK4/`.

## 2026-12-12 · Normal Vita 02.07 release and diagnostic cleanup

- Built and installed the standard `BKCR00001` release with traffic optimization and the ore shuttle roof fix. Both QA and traffic stress options were off. The release includes the approved idle, thrust, boost, and boost-onset engine stems and gains in `src/engine_audio.c`, `src/engine_audio.h`, `assets/engine-cues.bin`, `src/main.c`, and `CMakeLists.txt`. A 650-block host comparison matched the approved mixer sample for sample. All five host suites passed.
- The first temporary diagnostic cleanup helper crashed during initialization. The corrected helper used the system package manager and removed 13 Brink Courier diagnostic titles. The regular game and the separate Plover Practice title remain. Verified the Vita application and LiveArea listings after cleanup.
- After restarting, byte-verified all seven files against the normal VPK, confirmed all 113 files under the campaign data directory matched the pre-deployment checksums, and left the Vita at the regular game's title screen. Backups and evidence are in `build-vita/release-02.07.ODcaTu/`.

## 2026-12-12 · 25-run host particle review

- Ran 25 isolated offscreen launches of an instrumented local game build. Both mining lasers passed five contact scenarios each, and 15 combat cases covered all three player hulls, a Raider, banked turns, hull-only hits, and shield spillover. All 25 and all five host suites passed.
- The distant Raider ripple at 1.32 km was faint. Run details, limits, and capture locations are in `build-host/review-25-particles.txt`. No shipping source, saves, or Vita state changed. Dense multi-ripple combat and handheld visibility at range remain unverified.

## 2026-12-12 · 25-run local audio review

- Completed 25 isolated offscreen host cases with the normal Linux game and a separate rendered probe using the unchanged release engine mixer and cue bank. Native opened no audio device. The probe captured 9,715 dummy SDL blocks and passed all 25 functional checks for idle, load, boost, transitions and UI silence.
- [Review](build-host/review-25-audio.txt) and artifacts under `build-host/audio-review.d1KtRG/`. The worst measured mute boundary stepped 0.182 full scale at a scripted boost-to-dock transition. Speaker audibility and Vita playback were not tested. No shipping source, assets, saves or staging changed.

## 2026-12-12 · 25-run local campaign and interface review

- Ran 25 isolated scripted game processes through Chapter 1 and post-story contracts, docking, refining, delivery, and save recovery. Added 25 different direct personal waypoints across five areas. All 25 and their mesh, flight, START overlay, and cursor checks passed. The game renderer drew 15,200 sampled frames. No shipping source, personal saves, or Vita were used.
- Captured 27 modern station and Launch Pad views. The bounty contract map drops the selected target name and payout when expanded, although the highlighted search area remains correct. Evidence and per-run results are in `build-host/review-25-campaign.SKOclY/`. This was a scripted review with sampled renders, not manual play or a hardware performance test.

## 2026-12-12 · 25-run host traffic review

- Ran 25 independent offscreen SDL launches from an isolated checkout snapshot, with 28,342 rendered frames and 25 passes. Checked eight ore-shuttle transitions, four Cinder Works–Vein Field round trips, ship schedules, targeting and yielding, and baseline/+16/+32/+64 at Cinder Works or with active mining beams. The simplified roof matched full-detail amber counts in all eight sampled poses.
- Results and limitations are in `build-host/review-25-traffic.txt`. Source snapshot, logs, timings and screenshots are in `build-host/traffic-review-25.VkunVa/`. Host-only scripted review. Shipping source, Vita and personal saves were untouched.

## 2026-12-13 · Engine fade at dock and UI transitions

- `src/engine_audio.c` now continues the current mix for one 512-frame block and tapers it to zero on the existing disabled transition. Approved clips, active gains, and main call sites were preserved.
- Verified 650 active blocks sample-for-sample, fade and resume from idle/thrust/boost, and three isolated offscreen dock replays. The replays ended the fade at exact zero and stayed silent. [Host handoff](build-host/fixes-1213-audio.txt). Vita listening and release integration remain pending.

## 2026-12-13 · Distant shield ripple readability

- In `src/mesh.c`, widened and brightened the existing band as an impacted hull shrinks below 24 scene pixels. `tests/mesh.c` now checks a banked Raider at 1.32 km and fails against the old renderer. All five host suites passed.
- In the matched offscreen replay, the distant Raider changed 52–58 native pixels in the early frame against 15–16 previously. All 16 close captures matched byte-for-byte. Handoff and Vita verification details are in `build-host/fixes-1213-particles.txt`. Vita readability and frame cost remain pending.

## 2026-12-13 · Traffic integration check for review fixes

- Reviewed `src/mesh.c`, `src/main.c`, `src/traffic.c`, and `src/engine_audio.c` against the 25-run snapshot. The ripple, bounty map, and audio edits bypass the normal civilian mesh path. No traffic code or assets changed.
- All five host suites and ten isolated offscreen launches passed. Ore roof, targeting and yielding matched the prior review. +32 mining retained 26 simplified submissions out of 32, and +32 combat had 203 timed frames with both ripples active. [Traffic handoff](build-host/fixes-1213-traffic.txt) records paths, raw timing and Vita checks still pending.

## 2026-12-13 · Bounty map and combined Vita review fixes

- `src/main.c` keeps the bounty target and payout in the expanded contract map header. The preview uses the selected listing and an accepted bounty uses its stored contract ID. Confirmed Rook and 120 cr on the physical Vita map. The follow-up replay missed its first display capture. The first Vita run captured the preview and active route.
- Tested the Audio and Particles changes together in separate title `BKCR00015`. At Breakwater the actual docking flow reached the berth and captured the last engine block tapering to zero, followed by 42 silent blocks. The approved cue bank and gains were kept. The banked Raider at 1.32 km showed a blue hit and the flight-layer comparison returned to zero differences after expiry. Vita measurements used rendered frames and audio-output PCM. Speaker playback and a fresh +32 Vita FPS run were outside this check. Traffic's +32 host integration passed.
- All five host suites passed. Verified 28 installed production and save-directory files byte-for-byte before and after the Vita runs. The regular Vita install remained in place. Evidence and isolated VPK are in `build-vita/review-fixes-1213.p0cPAx/`.

## 2026-12-13 · Normal 02.07 release with review fixes

- Built the regular BKCR00001 VPK from the bounty map, engine fade and distant ripple fixes in `src/main.c`, `src/engine_audio.c` and `src/mesh.c`. QA and stress modes were off. Only `eboot.bin` differed from the installed package. The engine bank and active gains stayed unchanged.
- Backed up the app, updated the executable and verified all seven package files on Vita. Confirmed the title screen over USB and all 113 save-directory files matched their pre-install hashes. Left the game at the menu for player testing. Package, rollback and checks are in `build-vita/release-02.07-fixes.OrlseL/`.

## 2026-12-13 · Instrumental theme sketch

- Wrote [Outbound](/home/dollerp/.codex/visualizations/2026/12/12/01a26a4e-9a16-7c82-a4ba-e4b8b753169e/Outbound.wav), a standalone 94 BPM title theme sketch with editable MIDI and rendering script in the same folder. Verified stereo 44.1 kHz PCM and peak headroom. Listening feedback pending.

## 2026-12-13 · Outbound cinematic arrangement

- Rendered [Outbound — Horizon](</home/dollerp/.codex/visualizations/2026/12/12/01a26a4e-9a16-7c82-a4ba-e4b8b753169e/Outbound - Horizon.wav>) with synthesized pads, percussion, and orchestral layers. Verified 82 s of stereo 44.1 kHz PCM with peak headroom. The script and orchestral MIDI are alongside the WAV. Listening feedback pending.

## 2026-12-13 · Outbound instrumental loops

- Rendered Drift, Breakaway and Loose Cargo as stereo PCM16 loops, plus a Horizon into Drift audition in [the music folder](/home/dollerp/.codex/visualizations/2026/12/12/01a26a4e-9a16-7c82-a4ba-e4b8b753169e). Verified levels, lengths and loop boundaries on the host. Game playback and listening feedback pending.

## 2026-12-13 · Full audio scene previews

- Mixed [four scenes](</home/dollerp/.codex/visualizations/2026/12/12/01a26a4e-9a16-7c82-a4ba-e4b8b753169e/Brink Courier - Four Scenes.wav>) using the four Horizon arrangements, release engine stems and prototype effects and voices. Verified 170 seconds of stereo PCM and peak headroom on the host. Script and individual WAVs are alongside the reel. These are offline mixes for listening review.

## 2026-12-13 · Outbound variations and scene reel

- Created 12 new instrumental loops and 12 corresponding scene mixes in [Variations](/home/dollerp/.codex/visualizations/2026/12/12/01a26a4e-9a16-7c82-a4ba-e4b8b753169e/Variations). The Three Voyages reel uses 1.5-second equal-power transitions. Checked format, peaks, transition levels and both ZIP archives on the host. Game switching and listening feedback remain pending.

## 2026-12-13 · Standalone opening movie

- Rendered [Last Shift](/home/dollerp/.codex/visualizations/2026/12/13/01a26f77-48b8-7980-aaa6-652467910df3/Brink-Courier-Last-Shift.mp4) from shift.png, daydream.png and movie.py beside the clip, using Outbound — Horizon. Checked framing, full 720-frame decode, 30-second stereo track and final black. Player review pending. No game integration requested or made.

## 2026-12-13 · Adaptive score and gameplay audio

- Agreed on the score with the Audio thread and included its Cold Signal, Afterglow and Portside masters. `tools/pack_audio.py`, `assets/score{,2}.bin`, `CMakeLists.txt`, `src/score.*`, `src/soundtrack.*`, `src/engine_audio.c`, `src/main.c`, `src/title.*` and `src/overlay.*` implement 19 streamed tracks, 28 resident cues, queued speech, music-only ducking and five saved levels. Engine recordings and default gains unchanged. See `docs/audio.md` and `tests/audio.c`.
- All six host suites passed. Chapter simulation exposed early suspense and stale combat music, both corrected. Timed the title transition from consumed samples and verified Horizon into Drift in captured host PCM. Evidence and two listening samples in `build-vita/score.RlaAuh/`.
- Isolated Vita BKCR00016 ran 14 scripted render and audio phases, 11,200 output blocks over 130 seconds at about 60 FPS. No measured clipping, output errors or music starvation. Verified 28 production and top-level save-directory files unchanged. Full real-time story playback, loaded combat stress and subjective speaker balance are still pending. Regular title was not updated.

## 2026-12-13 · Special Delivery opening comic

- Added the standalone 82-second [movie](docs/media/Brink-Courier-Special-Delivery.mp4) and matching backstory, dialogue, captions and video link in `docs/chapter-one-screenplay.md`. [Production files](/home/dollerp/.codex/visualizations/2026/12/13/01a26f77-48b8-7980-aaa6-652467910df3/comic.py) are beside the original short cut. No runtime changes.
- Reviewed panel framing, checked all 21 lines against the screenplay and decoded 1,968 frames with stereo music and final black. Story review pending.

## 2026-12-13 · Brink Courier opening revision

- Added [Brink Courier](docs/media/Brink-Courier.mp4) and revised the opening in `docs/chapter-one-screenplay.md`. [Production files](/home/dollerp/.codex/visualizations/2026/12/13/01a26f77-48b8-7980-aaa6-652467910df3/opening.py) include the page timing and lettering. Preserved the previous standalone movie. No runtime or build changes.
- Reviewed layouts, decoded 4,128 frames and stereo audio, checked the fade to black, and matched all 30 dialogue and caption cues to both the screenplay and encoded frames. Player review and subjective mix feedback pending.

## 2026-12-13 · Normal-speed Chapter 1 audio review

- Used isolated BKCR00016 and `build-vita/chapter-score.dh5zOj/` (pilot.inc, qa.inc, chapter.txt, analysis.txt, check.txt). No production source edits. Scripted inputs and direct station selections, real-time rendered flight and unskipped scenes through FILED and free flight. 117,258 frames in 1,962.427 s, 169,460 output blocks including title, zero measured clipping, output errors or empty music buffers. All 28 audited production and top-level save-folder files matched. Unchanged engine. Measured output and mix levels, no acoustic listening.
- Review rapid Portside restarts, a 0.3 s ambient selection before a gate, mining gaps, voice versus engine, and 36–44 FPS during generic arrivals. Finale music measured as Horizon despite the director reporting SILENT after one frame (zero-valued Horizon doubles as uninitialized mood). Pending fixes and retest. The render-every-tick harness can extend slow shots.

## 2026-12-13 · Computer voice level

- Raised the speech multiplier in `src/soundtrack.c` from 0.78 to 0.98 (+1.98 dB). A per-block speech-only ceiling reduces the voice when loud effects would overload the mix. Other channel gains and engine recordings are unchanged.
- Host SDL dummy mixer, 1,800 blocks per scenario and 11 queued voice starts. With boost, score, pulse fire, hits and alerts the peak was −0.258 dBFS. Adding three timed explosions clipped 10 samples at the old gain and 42 with the raw increase. The guard brought this to zero at −0.068 dBFS. Vita timing and subjective listening remain pending.

## 2026-12-13 · Returned letter expressions

- Updated the 00:54–01:03 panel in `docs/media/Brink-Courier.mp4` using [revised art and renderer](/home/dollerp/.codex/visualizations/2026/12/13/01a26f77-48b8-7980-aaa6-652467910df3/opening.py). Checked both expressions and balloon placement, all 30 cues, full decode and identical audio stream. [Scene preview](/home/dollerp/.codex/visualizations/2026/12/13/01a26f77-48b8-7980-aaa6-652467910df3/Returned-letter.mp4) ready for review. No runtime edits.

## 2026-12-13 · Score transitions and arrival profiling

- Coordinated with Audio. Updated `src/score.c`, `src/score.h`, `tests/audio.c` alongside Audio's `src/soundtrack.c`. Reserve the field theme for contact, shorten field rests to 10–25 s, defer ambient starts near gates and station music for 20 s, and distinguish zero-valued finale from uninitialized state. Six host suites and a full scripted Chapter 1 simulation passed.
- Separate BKCR00016 tests in `build-vita/score-retune.ydZJtx/results/` covered the 61 s finale, mining, gate speech and ports, then the final station timer and manual gate approach. No clipped samples, output errors or buffer starvation. Engine source and bank unchanged. All 28 audited live files matched. Measured PCM, no acoustic listening.
- Arrival station layer measured 14.06 ms at Breakwater and 17.74 ms at Cinder. Omitting that layer for comparison brought frame times from 22.47/27.42 ms to 16.34/16.28 ms. Renderer optimization remains pending.

## 2026-12-13 · New Game comic

- Agreed with the Comic thread on the revised 172 s master, pause, skip and black handoff. Added `assets/intro.mp4`, `tools/pack_intro.sh`, `src/intro.c`, `src/intro.h`, `tests/intro.c`. Updated CMake, main, title, chapter tests, README and audio notes. The copied AAC stream matches the master. Linux uses FFmpeg, Vita uses AVPlayer. Only successful New Game starts it.
- Seven host tests passed. Early BKCR00016 tests crashed when a valid signed video handle was treated as a failure. Corrected handle validation and cleanup, contiguous frame allocation, NV12 colour and audio pacing. Verified the Vita frame against the source, skipped to the opening, then played the complete comic with pause/resume. The full run presented 4,125/4,128 frames and queued 30,347,264 PCM bytes. All three buffers released. Both paths reached the tug at cue 0, elapsed 0.000. No new dumps during successful runs. See `build-vita/score-retune.ydZJtx/results/whole.txt`. Original 28 files matched after testing. Test VPK only, no production deployment.

## 2026-12-13 · Breakwater and Cinder Works arrival performance

- Updated CMakeLists.txt, README.md, src/main.c, src/mesh.[ch], src/cutscene_view.[ch], tools/pack_arrivals.c and tests/arrivals.c. Bake only the fixed station and sky layers at build time (7.2 MiB). Render the boarded ship and fittings live. Other shots and missing-cache fallback retain the full renderer.
- Nine host tests passed, including 870 pixel-exact live versus cached frames with different center fittings. Separate BKCR00016 on Vita, two runs per ship and port using scripted scene starts. Final 12 arrivals averaged about 60 FPS, max draw 7.79 ms. Cinder departures still peaked at 18.39 ms with Mule. Initial logging run had 20 empty music blocks between shots. Buffered run finished with zero empty blocks, clipping or output errors. See build-vita/port-perf/results/perf4.txt.
- Returned the QA title to the playable test executable and verified the packaged cache. Engine source and bank unchanged. All 28 audited production and save-folder files matched. No production deployment.

## 2026-12-13 · Cinder Works departure performance

- Extended the station and sky cache through the first half-second of the Cinder departure swing in src/mesh.[ch], src/cutscene_view.[ch], src/main.c and tools/pack_arrivals.c. Four paths cover both Cutter drives, Lark and Mule. Ship, fittings and chase camera remain live. Updated README.md and tests/arrivals.c. Cache grew by 3.4 MiB.
- Corrected the hardware benchmark to launch from the dock through game input. Previously it staged the ship facing the station. Nine host suites passed including pixel comparisons for manual and Auto Travel launches. Separate BKCR00016 Vita runs in build-vita/cinder-depart/results/cinderFinal.txt covered 16 departures, including ten Mule launches. All 1,824 draws under 16.67 ms. Mule mean 10.75 ms and peak 15.09 ms versus 14.70 and 17.77 ms before. No handoff failures, empty audio blocks, clipping or output errors.
- Restored the playable QA executable, verified package assets and checked all 28 audited production and save-folder files byte-for-byte. Engine source and cue bank unchanged. No production deployment.

### 2026-12-13 — Normal Vita release 02.07
- Built build-vita/release-02.07-ports.HVugox/build/brink-courier.vpk with QA and traffic stress disabled. Updated build-vita/brink-courier.vpk and current-release-02.07. No source changes.
- Backed up BKCR00001 and updated it in place from the release VPK. Verified all installed package files against the VPK by readback, including the intro, score and station cache. Shared engine level unchanged. All 63 audited campaign-folder files matched their previous hashes. Left the game closed for the player's test.

## 2026-12-13 · Longer engine loops

- Rebuilt `assets/engine-cues.bin` with `tools/pack_engine_loops.py` from the original [Thrusters and Boost WAV](</home/dollerp/.codex/visualizations/2026/12/12/01a26a4e-9a16-7c82-a4ba-e4b8b753169e/Brink Courier - Thrusters and Boost.wav>). Idle, thrust and sustained boost now run 6.00, 6.54 and 6.98 seconds. The 60-block boost onset continues through the former silent pad.
- Two renders matched byte-for-byte. The existing host engine-check mixer loaded all four stems. RMS matched within 0.001 dB and rolling 100 ms level variation fell on every loop. The original bank and host output are under `build-host/engine-loop-review/`. Runtime onset crossfade and Vita verification are separate work.

### 2026-12-13 — Normal 02.07 engine and pause music update
- src/engine_audio.c blends onset into boost across eight blocks and continues the release through short taps. Same gains for every ship. With the new engine bank the host mixer kept average output within 0.06 dB at 11 throttle settings plus boost. No block jumps over 0.05 full scale across 64 boost tests (previously 66).
- src/score.[ch], src/soundtrack.c and tests/audio.c keep music flowing in pause menus and bring the next title track in three seconds earlier. Adaptive audio test passed. Host mixer had no silent 250 ms windows during 199 paused seconds.
- Installed build-vita/engine-smooth-0207/build/brink-courier.vpk in place on BKCR00001. Verified original files against prior VPK and both changed files by readback. All 63 audited campaign-folder files unchanged. Left closed for player listening test on hardware.

### 2026-12-13 — Vita 02.07 engine and pause verification
- build-vita/engine-smooth-0207/vita-check recorded isolated Slot 2 on BKCR00016 with release mixer and bank. Six boost bursts, three paused transitions, no silent blocks during pause, clipping or output errors. The last in-flight log showed zero empty music buffers. The counter reached 220 by the end of the diagnostic file export. Restored the previous test executable and bank.
- Verified all 11 BKCR00001 files against the normal VPK. Loaded temporary Slot 2 there, flew 50%, full, five boosts and idle, paused over 133 seconds and resumed flight over USB video. No external audio input available. Production version and engine bank rechecked after exit, temporary save removed, all 63 audited files byte-identical. No shipping file changes.

## 2026-12-13 · Combat one-shots

- Updated `tools/pack_audio.py` and `assets/score2.bin` to take the first isolated Pulse (560 ms), Needle, shield and hull hits (250 ms each) from the eight-second previews, with a final 20 ms cosine taper. All four start at the first event and end at zero.
- Compared packed PCM on the host. All 34 other score2 entries and the entire score.bin matched byte-for-byte. The bank shrank by 5,413,716 bytes. Live overlap, final combat levels and Vita listening remain pending.

### 2026-12-13 — Combat audio and normal 02.07 install
- src/soundtrack.c and tests/audio.c reserve four player and three hostile voices within 16 effects slots, overlap shots and impacts, attenuate hostile volleys to silence at 1.2 km, and duck music briefly on shots and explosions. Measured −5 dB on all four combat tracks and no change on the other 15. Engine and gains unchanged. All eight host suites passed.
- build-vita/combat-sound-0207/device isolated Vita Slot 2 flight with both guns and a staged bounty, including one injected explosion. 4,028 output blocks, 178 Pulse, 29 Needle, 23 hostile, 14 shield and 10 hull events. No underruns, clipping or output errors. Peak −0.78 dBFS. Digital recording combat-vita.wav, no physical speaker check.
- Restored BKCR00016 and removed the temporary test directory. Installed normal BKCR00001 from build-vita/combat-sound-0207/build/brink-courier.vpk, verified score2.bin and eboot.bin by readback, all 64 audited campaign-folder files unchanged. Left closed for playtesting.

### 2026-12-13 — First bounty playtest save
- Used the Chapter 1 test pilot and release checkpoint code under build-vita/combat-sound-0207/first-bounty to create a permanent Slot 2 on BKCR00001. Verified the Vita readback, acceptance and encounter on a local copy, and Slot 2 selected in Load Game. Both Slot 1 files and options unchanged. No source changes.

### 2026-12-13 — Flight HUD target ownership
- Updated src/main.c and docs/visual-guide.md. Top center is reserved for selected contacts and docking progress. Route guidance stays on the mint marker and intermediate destinations appear under the objective. Clearing a lock leaves the route plotted.
- Eight host suites passed. Checked local 960×544 captures in build-host/target-only-0207 for locked and unlocked gates, a two-gate route, Auto Travel, station, bounty, object and tug. No Vita deployment or player save changes.

### 2026-12-13 — Target HUD installed on normal Vita app
- Built build-vita/target-only-0207/build/brink-courier.vpk with QA and stress disabled. Only eboot.bin changed from combat-sound-0207. Updated BKCR00001 and verified the executable by readback. Verified the active first bounty on an offline copy and left Continue on Slot 2 at the title screen. All 66 audited campaign-folder files matched. In-flight hardware review left for the player.

### 2026-12-13 — Constant cruise sound
- Added a fifth stem in tools/pack_engine_loops.py and assets/engine-cues.bin. src/main.c and src/engine_audio.[ch] crossfade to it in 255 ms for cruise and gate transit. The original four stems remain byte-identical. Fixed gain matches the prior half-throttle mix.
- build-host/cruise-audio-0207 contains before/after WAVs. Ten seconds of 100 ms readings varied by 0.09 dB versus 2.81 dB before. The packer checks sliding windows including the seam. All eight local suites passed, plus 4,429 steady blocks verified on a Bellwether Auto Travel run. Vita executable compiled, no hardware deployment or save changes.

### 2026-12-13 — Steady cruise installed on Vita
- Built build-vita/cruise-steady-0207/brink-courier.vpk for normal BKCR00001 02.07. Backed up and updated the two changed files, engine-cues.bin and eboot.bin. Both read back byte-identical to the VPK. All five save and options checksums unchanged. Left closed for player listening test.

### 2026-12-13 — Stable thrust and cruise, music at half gain
- tools/pack_engine_loops.py and assets/engine-cues.bin lock the entire motor spectrum to a common cycle. src/engine_audio.c blends correlated stems linearly. Boost samples and engine gains unchanged. src/soundtrack.[ch] and src/main.c halve music including the intro. All 19 score tracks measured 0.5×.
- All eight host suites passed. Audio thread independently confirmed no slow wobble in six 30 s host renders (build-host/stable207). Separate BKCR00016 Slot 2 run recorded 64 s of Vita digital output in build-vita/stable207/Vita-engine.wav. Stable cycles at 0/25/50/75/100% and cruise, no clipping or output errors. Music present through the recorded ending. Empty count rose from 0 at 60 s to 213 after diagnostic export. Physical speakers unmeasured.
- Restored test title and removed temporary data. Installed both changed normal BKCR00001 02.07 VPK files with readback verification. All five player save/settings checksums unchanged. Left closed for listening.

### 2026-12-18 — Multi-computer development
- Published the 02.07 game sources, packed assets, media, editable models and tests to origin/main in b6fc5ae. Added docs/development.md, README.md guidance, tools/test_desktop.sh and .github/workflows/desktop.yml for clean desktop builds on local and cloud machines.
- All nine host tests passed from a clean checkout with FFmpeg. First hosted test run pending at commit time. Saves, device backups and build directories remain local.
