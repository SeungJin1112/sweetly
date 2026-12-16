import os
import sys

import numpy as np
import scipy.signal as signal
import soundfile

HERE   = os.path.dirname(os.path.abspath(__file__))
STEMS  = os.path.join(HERE, '..', '..', 'backup', 'output', 'sweetly_stems.wav')
BPM    = 126.0
OFFSET = 3.898
BARS   = 70
NAMES  = 'C C# D D# E F F# G G# A A# B'.split()

def band(x, rate, low, high):
    if low <= 0:
        sos = signal.butter(4, high, 'lowpass', fs=rate, output='sos')
    elif high >= rate / 2:
        sos = signal.butter(4, low, 'highpass', fs=rate, output='sos')
    else:
        sos = signal.butter(4, [low, high], 'bandpass', fs=rate, output='sos')
    return signal.sosfiltfilt(sos, x)

def grid(x, rate, step):
    env   = np.abs(x)
    flux  = np.maximum(0.0, np.diff(env, prepend=0.0))
    hop   = int(step * rate)
    out   = np.zeros((BARS, 16))
    for b in range(BARS):
        for s in range(16):
            start = int((OFFSET + (b * 16 + s) * step) * rate) - hop // 4
            if start < 0 or start + hop // 2 > len(x):
                continue
            out[b, s] = flux[start:start + hop // 2].sum()
    return out / (np.percentile(out[out > 0], 95) + 1e-9)

def pattern(row, cut):
    return ''.join('x' if v > cut else ('o' if v > cut * 0.55 else '.') for v in row)

def bassline(tonal, rate, step):
    low   = band(tonal, rate, 0, 260)
    notes = []
    for b in range(BARS):
        bar = []
        for e in range(8):
            start = int((OFFSET + (b * 16 + e * 2) * step) * rate)
            chunk = low[start:start + int(2 * step * rate)]
            if len(chunk) < 2048 or np.sqrt((chunk ** 2).mean()) < 0.004:
                bar.append('.')
                continue
            spec  = np.abs(np.fft.rfft(chunk * np.hanning(len(chunk)), 1 << 16))
            freqs = np.fft.rfftfreq(1 << 16, 1 / rate)
            keep  = (freqs > 30) & (freqs < 200)
            f     = freqs[keep][np.argmax(spec[keep])]
            midi  = int(round(69 + 12 * np.log2(f / 440.0)))
            bar.append(NAMES[midi % 12] + str(midi // 12 - 1))
        notes.append(bar)
    return notes

def main():
    data, rate = soundfile.read(STEMS, dtype='float32')
    whole = data[:, 0:2].mean(axis=1)
    drums = data[:, 2:4].mean(axis=1)
    tonal = whole - drums
    step  = 60.0 / BPM / 4.0
    kick  = grid(band(drums, rate, 0, 140), rate, step)
    snare = grid(band(drums, rate, 180, 3000), rate, step)
    hats  = grid(band(drums, rate, 6000, rate / 2), rate, step)
    bass  = bassline(tonal, rate, step)
    for b in range(BARS):
        print('drums %d %s %s %s' % (b + 1, pattern(kick[b], 0.5), pattern(snare[b], 0.5), pattern(hats[b], 0.45)))
    for b in range(BARS):
        print('bass %d %s' % (b + 1, ' '.join(bass[b])))

if __name__ == '__main__':
    sys.exit(main())
