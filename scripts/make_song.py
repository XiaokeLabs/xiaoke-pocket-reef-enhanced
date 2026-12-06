"""Render Tide Duet, an original four-bar call and response at 125 BPM.
Two vowel-formant voices, a breathy recorder, plucked bass and hand percussion.
The 32 eighth notes last exactly 122880 frames. No samples or services required.
"""
from array import array
from math import exp, pi, sin
from pathlib import Path
import sys

RATE = 16000
STEP = 3840
LEAD = (72, 76, 79, 0, 79, 77, 76, 74, 0, 0, 0, 0, 0, 0, 0, 0,
        76, 79, 81, 79, 77, 76, 74, 72, 0, 76, 79, 81, 79, 76, 74, 72)
LOW = (0, 0, 0, 0, 0, 0, 0, 0, 60, 64, 67, 65, 64, 62, 60, 55,
       60, 0, 65, 0, 62, 0, 55, 0, 60, 64, 67, 65, 64, 60, 55, 60)
PIPE = (0, 0, 0, 84, 0, 0, 0, 81, 0, 0, 79, 0, 0, 0, 77, 79,
        0, 0, 84, 0, 0, 0, 81, 79, 84, 0, 0, 0, 0, 0, 79, 72)
VOWELS = ((720, 1210, 2440), (310, 890, 2210), (480, 1880, 2600))
def frequency(note):
    return 440 * 2 ** ((note-69)/12)
def voice(note, step, low):
    if not note:
        return [0.] * 512
    hz = frequency(note)
    formants = VOWELS[(step//2 + int(low)) % 3]
    weights = [(0.5 if h == 1 else 0) + sum(exp(-((h*hz-f)/(145+30*k))**2)
               for k,f in enumerate(formants))/h**0.45 for h in range(1,13)]
    return [sum(w*sin(2*pi*i*h/512) for h,w in enumerate(weights,1))/sum(weights) for i in range(512)]
def main():
    samples = array('h')
    for step, (hi,lo,pipe) in enumerate(zip(LEAD,LOW,PIPE)):
        a,b = voice(hi,step,False),voice(lo,step,True)
        bass = frequency((48,53,50,55)[(step//4)%4])
        for i in range(STEP):
            t = i/RATE
            env = min(1,t/.018,(STEP-i)/(RATE*.045))
            vib = t + .00025*sin(2*pi*5*t)
            singers = .33*a[int(vib*frequency(hi)*512)%512]+.33*b[int(vib*frequency(lo)*512)%512]
            flute = .16*(sin(2*pi*frequency(pipe)*t)+.22*sin(4*pi*frequency(pipe)*t)) if pipe else 0
            rhythm = .19*sin(2*pi*bass*t)*exp(-14*t) if step%2==0 else .06*sin(2*pi*(830+550*t)*t)*exp(-65*t)
            samples.append(round(26000*env*(singers+flute+rhythm)))
    if sys.byteorder != 'little':
        samples.byteswap()
    main_dir=Path(__file__).resolve().parents[1]/'main'
    (main_dir/'tide_song.pcm').write_bytes(samples.tobytes())
    cues=['#pragma once','namespace band {','struct Cue { int lead,low,pipe; };',
          f'inline constexpr int samplesPerStep={STEP};','inline constexpr Cue songCues[]={']
    cues += ['    {%d,%d,%d},' % notes for notes in zip(LEAD,LOW,PIPE)]
    (main_dir/'song_cues.hpp').write_text('\n'.join(cues+['};','}'])+'\n')
if __name__ == '__main__':
    main()
