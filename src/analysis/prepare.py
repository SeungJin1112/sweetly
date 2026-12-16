import os
import subprocess
import sys

import librosa
import numpy as np
import soundfile

#----------------------------------------------------------------------
FFMPEG    = os.environ.get('FFMPEG', r'C:\Program Files\Derivative\TouchDesigner\bin\ffmpeg.exe')
RATE      = 48000
ANALYSIS  = 22050
NAMES     = ['C', 'C#', 'D', 'D#', 'E', 'F', 'F#', 'G', 'G#', 'A', 'A#', 'B']
QUALITIES = {'': [0, 4, 7], 'm': [0, 3, 7], 'maj7': [0, 4, 7, 11], 'm7': [0, 3, 7, 10], '7': [0, 4, 7, 10], '7sus4': [0, 5, 7, 10]}
MAJOR     = np.array([6.35, 2.23, 3.48, 2.33, 4.38, 4.09, 2.52, 5.19, 2.39, 3.66, 2.29, 2.88])
MINOR     = np.array([6.33, 2.68, 3.52, 5.38, 2.60, 3.53, 2.54, 4.75, 3.98, 2.69, 3.34, 3.17])
MOTIF     = [(1,), None, (2,), None, (3,), None, (2,), None]

#----------------------------------------------------------------------
def decode(source, target):
    subprocess.run([FFMPEG, '-v', 'error', '-y', '-i', source, '-ar', str(RATE), '-ac', '2', '-f', 'wav', target], check=True)

def cover(source, target):
    subprocess.run([FFMPEG, '-v', 'error', '-y', '-i', source, '-an', '-vcodec', 'copy', target], check=False)

def templates():
    vectors = []
    labels  = []
    for root in range(12):
        for suffix, tones in QUALITIES.items():
            vector = np.zeros(12)
            for index, tone in enumerate(tones):
                vector[(root + tone) % 12] = 1.0 if index < 3 else 0.6
            vector[root] += 0.3
            vectors.append(vector / np.linalg.norm(vector))
            labels.append((root, suffix))
    return np.array(vectors), labels

#----------------------------------------------------------------------
def percussive(stereo):
    left  = librosa.stft(stereo[:, 0], n_fft=4096, hop_length=1024)
    right = librosa.stft(stereo[:, 1], n_fft=4096, hop_length=1024)
    power = np.abs(left) + np.abs(right)
    harm, perc = librosa.decompose.hpss(power, kernel_size=31, power=2.0, mask=True, margin=1.0)
    total = harm + perc + 1e-9
    mask  = perc / total
    out   = np.stack([
        librosa.istft(left  * mask, hop_length=1024, length=len(stereo)),
        librosa.istft(right * mask, hop_length=1024, length=len(stereo))], axis=1)
    return out

def analyse(mono):
    harmonic       = librosa.effects.harmonic(mono, margin=3)
    tempo, beats   = librosa.beat.beat_track(y=mono, sr=ANALYSIS, start_bpm=120, tightness=200)
    times          = librosa.frames_to_time(beats, sr=ANALYSIS)
    interval       = float(np.median(np.diff(times)))
    chroma         = librosa.feature.chroma_cqt(y=harmonic, sr=ANALYSIS, bins_per_octave=36)
    sync           = librosa.util.sync(chroma, beats, aggregate=np.median)
    vectors, labels = templates()

    change = np.zeros(4)
    best   = [int(np.argmax(vectors @ (sync[:, i] / (np.linalg.norm(sync[:, i]) + 1e-9)))) for i in range(sync.shape[1])]
    for i in range(1, len(best)):
        if best[i] != best[i - 1]:
            change[i % 4] += 1
    phase = int(np.argmax(change))

    mean  = chroma.mean(axis=1)
    keys  = [(np.corrcoef(np.roll(MAJOR, k), mean)[0, 1], NAMES[k], '') for k in range(12)]
    keys += [(np.corrcoef(np.roll(MINOR, k), mean)[0, 1], NAMES[k], 'm') for k in range(12)]
    key   = max(keys)

    bars = []
    for start in range(phase, sync.shape[1] - 3, 4):
        block  = sync[:, start:start + 3].mean(axis=1)
        block /= np.linalg.norm(block) + 1e-9
        root, suffix = labels[int(np.argmax(vectors @ block))]
        bars.append((root, suffix))

    return 60.0 / interval, float(times[phase]), key[1] + key[2], bars

def motif(root, suffix):
    tones = QUALITIES[suffix]
    base  = 0x3C + root - (0x0C if root > 0x05 else 0x00)
    line  = []
    for item in MOTIF:
        if item is None:
            line.append('-')
            continue
        note = base + tones[item[0x00] % len(tones)] + 0x0C
        line.append('%s%d' % (NAMES[note % 0x0C], note // 0x0C - 0x01))
    return ' '.join(line)

#----------------------------------------------------------------------
def prepare(source, folder):
    os.makedirs(folder, exist_ok=True)
    temp = os.path.join(folder, 'decoded.tmp.wav')
    decode(source, temp)
    cover(source, os.path.join(folder, 'cover.jpg'))

    stereo, rate = soundfile.read(temp, dtype='float32')
    os.remove(temp)

    drums = percussive(stereo)
    stems = np.concatenate([stereo, drums], axis=1)
    peak  = max(1.0, float(np.abs(stems).max()))
    soundfile.write(os.path.join(folder, 'sweetly_stems.wav'), stems / peak, RATE, subtype='PCM_16')

    mono = librosa.resample(stereo.mean(axis=1), orig_sr=RATE, target_sr=ANALYSIS)
    bpm, offset, key, bars = analyse(mono)

    lines = ['title Sweetly', 'bpm %.2f' % bpm, 'offset %.4f' % offset, '# key %s, %d bars detected' % (key, len(bars))]
    for root, suffix in bars:
        lines.append('bar %-7s %s' % (NAMES[root] + suffix, motif(root, suffix)))
    with open(os.path.join(folder, 'sweetly.txt'), 'w', newline='\n') as file:
        file.write('\n'.join(lines) + '\n')

    print('bpm %.2f offset %.3f key %s bars %d' % (bpm, offset, key, len(bars)))

#----------------------------------------------------------------------
if __name__ == '__main__':
    prepare(os.path.abspath(sys.argv[0x01]), os.path.abspath(sys.argv[0x02]))
#----------------------------------------------------------------------