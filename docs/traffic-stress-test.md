# Civilian traffic stress test

Compare the existing flight scene against 16, 32, and 64 additional civilian ships. Run each density at Breakwater, Cinder Works, and the Vein Field. Every pass at a site repeats the same six-second approach and camera sweep after 60 warm-up frames. Ship lanes cover several depth bands, with close cross-traffic and more distant contacts. The lower-density tiers use subsets of the same lanes.

The extra ships use the existing freighter, ore shuttle and tender hulls and go through the flight renderer, radar and target selection. Their motion uses simple straight lanes and the existing traffic position update. This measures the cost of many local contacts at full mesh detail, without combining the density change with new hulls or a level-of-detail change. The scripted approach isolates the traffic workload from player input and campaign events.

## Vita run

Build in a separate directory when ready to run the test.

```sh
cmake -S . -B build-vita-traffic -DBRINK_VITA=ON -DBRINK_TRAFFIC_STRESS=ON -DBRINK_VITA_QA=OFF -DCMAKE_BUILD_TYPE=Release
cmake --build build-vita-traffic
```

Install the benchmark VPK as **Brink Courier Traffic Test** (`BKCR00002`). It runs on launch and exits after all 12 passes. It bypasses campaign loading and checkpoint writes. Retrieve `ux0:/data/BrinkCourierTraffic.csv` before rerunning, since each completed run replaces the file. A host stress build writes `BrinkCourierTraffic.csv` in its working directory. Leave the CMake option off for the normal game.

## Host video capture

From the host stress build directory, run `./brink-courier visuals.bin --traffic-video-raw passes.rgb` to capture footage in a separate run. The file contains packed 960×544 RGB24 frames at 60 fps, with 360 frames per pass and no warm-up frames. Passes are in the same site and density order as the CSV. The raw capture is about 6.8 GB. The 60 fps encoding rate shows the scripted motion at its intended speed.

## Compare the passes

- Expect 360 rows per site and density, for 4,320 rows total. Check the clock column and keep the same clock, device and renderer settings for comparisons.
- Check the contact and radar counts across the approach. These are counts within their respective ranges. The mesh renderer applies its own camera culling.
- Compare median, 95th-percentile, and 99th-percentile frame intervals with the baseline at each site. Count intervals above 25 ms as likely missed 60 Hz refreshes when VSync is active. The CSV measures time between returns from present. Use display-side sampling if actual missed refreshes need confirmation.
- Compare the traffic update and draw timings separately. Draw time includes the normal flight view and HUD. These timings can show whether to prioritize cheaper ship meshes or traffic update work.
- Use the busiest site to select a candidate density. Repeat promising tiers on hardware for a longer run before choosing a shipping limit. After choosing a candidate, verify target lock and route yielding in ordinary flight with the actual scheduled routes.

The first run establishes the full-detail baseline. A later level-of-detail test should keep the same paths, hull mix and densities so its timings can be compared directly.
