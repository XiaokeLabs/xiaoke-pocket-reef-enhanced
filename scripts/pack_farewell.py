"""Pack the 8.2 s farewell excerpt from a local media file for speaker and LAN playback.

Usage: python3 scripts/pack_farewell.py FILE [START_SECONDS]
The checked-in mono track is sufficient for building the firmware.
"""
import struct
import subprocess
import sys
from pathlib import Path

# IMA ADPCM, low nibble first. Each 100 ms block starts with the
# predictor and step index from the previous block for bounded seeks.
STEPS = (7,8,9,10,11,12,13,14,16,17,19,21,23,25,28,31,34,37,41,45,50,55,60,66,
         73,80,88,97,107,118,130,143,157,173,190,209,230,253,279,307,337,
         371,408,449,494,544,598,658,724,796,876,963,1060,1166,1282,1411,
         1552,1707,1878,2066,2272,2499,2749,3024,3327,3660,4026,4428,4871,
         5358,5894,6484,7132,7845,8630,9493,10442,11487,12635,13899,15289,
         16818,18500,20350,22385,24623,27086,29794,32767)


def pack(pcm):
    result = bytearray(struct.pack('<89H', *STEPS))
    prediction = index = 0
    gain = 26000 / max(map(abs, pcm))
    for i, sample in enumerate(pcm):
        if i % 800 == 0:
            result.extend(struct.pack('<hB', prediction, index))
        error = round(sample * gain) - prediction
        step = STEPS[index]
        code = 8 if error < 0 else 0
        residual = abs(error)
        delta = step >> 3
        for shift in range(3):
            part = step >> shift
            if residual >= part:
                residual -= part
                code |= 4 >> shift
                delta += part
        prediction = max(-32768, min(32767, prediction + (-delta if code & 8 else delta)))
        index = max(0, min(88, index + (-1,-1,-1,-1,2,4,6,8)[code & 7]))
        if i % 2:
            result[-1] |= code << 4
        else:
            result.append(code)
    return result


if __name__ == '__main__':
    start = sys.argv[2] if len(sys.argv) > 2 else '0'
    data = subprocess.check_output(['ffmpeg', '-v', 'error', '-i', sys.argv[1], '-ss', start,
                                    '-t', '8.2', '-map', '0:a:0', '-ar', '8000', '-ac', '1',
                                    '-f', 's16le', '-'])
    if len(data) != 65600 * 2:
        raise SystemExit('Expected an 8.2 second excerpt')
    packed = pack(struct.unpack('<65600h', data))
    lines = [','.join(map(str, packed[i:i+32])) + ',\n' for i in range(0, len(packed), 32)]
    (Path(__file__).resolve().parents[1] / 'main/farewell_data.inc').write_text(''.join(lines))
