# Brink Courier audio

Host and Vita use the same SDL output at 44.1 kHz stereo. The engine is mixed first at its original gain. Master, music, engine, effects and computer voice adjustments are stored in the existing options file. Older two-field preferences default to full volume on all five channels.

## Updating the music

Run `python3 tools/pack_audio.py /path/to/masters` with the directory containing the dry Outbound WAVs, Brink Courier effects and Variations folder. Use PCM16 at 44.1 kHz. Keep the original stereo music and mono or stereo effects. The packer duplicates mono into both channels. The two score banks must be updated together. The game reads the packed banks directly and does not need the masters installed.

The track order in `src/score.h` matches the packer. If adding a track, update both lists and check the bank split in `src/soundtrack.c`. Each bank starts with BCM1 followed by little-endian pairs of byte offset and stereo frame count. The first nine songs are in the first bank. The rest of the score and all short cues are in the second bank. The engine bank is separate.

## Playback

- New Game temporarily hands the output to the opening comic. Its AAC stream uses the master and music settings. Finishing or skipping restarts the gameplay mixer with the tug scene at time zero. Continue and Load Game use the normal mixer throughout.
- Short station visits keep the current music for up to 20 seconds. Story cues still take priority. Ambient music waits on a closing gate approach, and the mining theme starts on the first vein contact. Field rests last 10–25 seconds.
- Computer speech uses a 0.98 multiplier. The mixer checks each block against the existing mix and lowers only speech when it would exceed the peak ceiling.
- `score_step` chooses music from story scenes, radio state, threats and travel. The music clock uses consumed audio frames. Gameplay timers use simulation time.
- The streaming worker reads at most two music tracks at once and produces 512-frame blocks. The callback consumes a 12-block queue. Music gain drops for dialogue and computer voice. Engine gain stays independent.
- Short cues use ten effects channels, one looping contact channel and a sequential computer voice channel. Shield depletion precedes hull damage when one hit causes both.
- To review a change, run CTest in a fresh host build. Check the full title transition as well as a quick start, a skipped scene, dock cancellation, and a fight followed by calm flight. Test actual speaker balance separately from output PCM.
