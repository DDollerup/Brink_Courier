# Brink Courier work log

Append an entry at the end when you hand off or finish work. Keep it to a few lines. Use the date and a short task name as the heading. Include the branch or commit when useful, the affected files, verification, and any remaining work. For a build, distinguish what was built locally from what was installed and tested on hardware.

## 2026-12-12 · Chapter 1 freight delivery · 02.07

- Vale tows the Ferrite Plates and dock supplies from Cinder Works to Breakwater, then boards the Cutter for the check ride. Cinder Works’ two local towing contracts open after Chapter 1.
- Changed the chapter flow, station UI, radio dialogue, and checkpoint handling in `src/`. Updated `tests/chapter.c` and built Vita VPK 02.07.
- The full chapter and both optional contracts passed locally. On Vita, verified both gate legs, trailer release, the 160-credit payout, Cutter launch, and availability of both optional contracts. Removed temporary Slot 2 and verified the original save byte-for-byte.
