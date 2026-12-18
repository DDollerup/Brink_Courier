"""Pack the Audio thread's dry WAVs. Run with the directory containing Outbound.wav."""
from pathlib import Path
import struct
import sys
import wave
import math

# These audition reels start with one isolated event at 0.5 s, then repeat
# it in bursts and over an engine bed. Keep only the first natural decay.
single_events = {
    'Brink Courier - Pulse v2.wav': 560,
    'Brink Courier - Needle v2.wav': 250,
    'Brink Courier - Shield Hit v2.wav': 250,
    'Brink Courier - Hull Hit v2.wav': 250,
}


def read_clip(path, wav):
    duration_ms = single_events.get(path.name)
    if duration_ms is None:
        return wav.readframes(wav.getnframes())
    rate = wav.getframerate()
    if wav.getnframes() != 8 * rate or wav.getnchannels() != 1:
        raise ValueError(f'Expected the eight-second mono preview: {path}')
    wav.setpos(rate // 2)
    pcm = bytearray(wav.readframes(rate * duration_ms // 1000))
    fade = rate // 50
    for frame in range(fade):
        offset = len(pcm) - 2 * (fade - frame)
        sample, = struct.unpack_from('<h', pcm, offset)
        gain = .5 + .5 * math.cos(math.pi * frame / (fade - 1))
        struct.pack_into('<h', pcm, offset, round(sample * gain))
    return pcm

base = Path(sys.argv[1])
variations = base / 'Variations'
tracks = []
for family, names in [
    ('Horizon', ['First Light', 'The Long Crossing', 'Homebound']),
    ('Drift', ['Blue Dust', 'Quiet Orbit', 'Far Signals']),
    ('Breakaway', ['Hot Pursuit', 'Last Reserve', 'Hard Burn']),
    ('Loose Cargo', ['Odd Jobs', 'Misplaced Freight', 'On the House']),
]:
    tracks.append(base / f'Outbound - {family}.wav')
    tracks.extend(variations / 'music' / f'{family} - {name}.wav' for name in names)
tracks.extend(variations / f'{name}.wav' for name in ['Cold Signal', 'Afterglow', 'Portside'])
effects = ['Tow Latch', 'Cruise Gate Entry', 'Cruise Gate Exit', 'Dock Capture',
           'Purchase Success', 'Credits Received', 'Fitting Change Success', 'Action Denied',
           'Mining Laser Contact', 'Ore Recovered', 'Hold Full', 'Pulse v2', 'Needle v2',
           'Kite Lock', 'Kite Launch', 'Shield Hit v2', 'Hull Hit v2', 'Ship Destroyed v2',
           'Explosion A - Pressure Rupture', 'Explosion B - Cascading Breakup',
           'Explosion C - Vent and Collapse', 'Shield Depleted - Direct Voice',
           'Hull Damaged - Direct Voice', 'Incoming Missile', 'Docking Request Accepted',
           'Docking Request Canceled', 'Entering Cruise Gate', 'Cruise Gate Transit Complete']
tracks.extend(base / f'Brink Courier - {name}.wav' for name in effects)
for filename, group in [('score.bin', tracks[:9]), ('score2.bin', tracks[9:])]:
    output = Path(__file__).resolve().parents[1] / 'assets' / filename
    with output.with_suffix('.tmp').open('wb') as bank:
        bank.write(b'BCM1' + bytes(8 * len(group)))
        index = []
        for path in group:
            with wave.open(str(path)) as wav:
                assert wav.getframerate() == 44100 and wav.getsampwidth() == 2
                data = read_clip(path, wav)
                frames = len(data) // (2 * wav.getnchannels())
                if wav.getnchannels() == 1:
                    stereo = bytearray(len(data)*2)
                    for i in range(2):
                        stereo[i::4] = stereo[i+2::4] = data[i::2]
                    data = stereo
                assert len(data) == 4 * frames
                index.append((bank.tell(), frames))
                bank.write(data)
        bank.seek(4)
        for entry in index:
            bank.write(struct.pack('<II', *entry))
    output.with_suffix('.tmp').replace(output)
