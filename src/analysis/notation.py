import os
import sys

import pymupdf

HERE   = os.path.dirname(os.path.abspath(__file__))
ROOT   = os.path.join(HERE, '..', '..')
PDF    = os.path.join(ROOT, 'generate.pdf')
TARGET = os.path.join(ROOT, 'output', 'sweetly.txt')

GAP    = 4.25
TICKS  = 48
NAMES  = 'C C# D D# E F F# G G# A A# B'.split()
STEPS  = [0, 2, 4, 5, 7, 9, 11]
FLATS  = set('BEADGC')
HEADS  = {0xE0A4: 'q', 0xE0A3: 'h', 0xE0A2: 'w'}
NATURAL = 0xE261
DOT     = 0xE1E7

SYSTEMS = [
    (0, 166.86, 222.81, [64.16, 192.63, 278.23, 378.56, 473.05, 552.54], 1),
    (0, 343.61, 398.88, [99.06, 193.75, 297.29, 431.14, 552.54], 6),
    (0, 500.93, 556.21, [42.9, 185.96, 291.36, 427.65, 551.75], 10),
    (0, 658.25, 714.73, [99.06, 193.75, 297.29, 431.14, 552.54], 14),
    (1, 99.41, 154.68, [42.9, 184.76, 288.8, 423.3, 551.75], 18),
    (1, 256.73, 312.01, [42.9, 180.0, 334.16, 433.46, 552.54], 22),
    (1, 414.05, 475.83, [42.9, 223.39, 349.55, 467.55, 548.63], 26),
]

KIND = {}
for b in (1, 6, 10, 14, 18): KIND[b] = 'open'
for b in (2, 7, 11, 15, 19): KIND[b] = 'turn'
for b in (3, 8, 12, 16, 20): KIND[b] = 'line'
for b in (4, 9, 17, 21):     KIND[b] = 'fall'

RIGHT = {
    'open': [0, 24, 36], 'turn': [0, 12, 24, 36], 'line': [0, 12, 18, 24, 32, 40], 'fall': [0, 8, 16, 24, 32, 40],
    5: [0, 8, 16], 13: [0, 8, 16, 24], 22: [0, 36], 23: [0, 8, 16, 24, 27, 31, 34, 38, 41, 45], 24: [0, 0],
    25: [12, 24, 30, 36, 42], 26: [0, 12, 24, 36], 27: [0, 12, 24, 42], 28: [0, 12, 36], 29: [0],
}
LEFT = {
    'open': [0, 24, 36], 'turn': [0, 12, 24], 'line': [0, 12, 18, 24, 28, 32, 36, 42], 'fall': [0, 8, 16, 24],
    2: [0, 24], 5: [0, 8, 16], 13: [0, 8, 16, 24], 22: [0, 24], 23: [0, 24], 24: [0, 24, 36, 42],
    25: [0, 24], 26: [0, 24], 27: [0, 24], 28: [0, 24], 29: [0],
}
CHORDS = {'open': 'Bmaj9', 'turn': 'A#7', 'line': 'D#m9', 'fall': 'D#m9', 5: 'D#m9', 13: 'D#m9',
          22: 'Bmaj9', 23: 'A#7', 24: 'D#m9', 25: 'D#m9', 26: 'Bmaj9', 27: 'G#m7', 28: 'A#m7', 29: 'A#m7'}
OTTAVA = {1: 24, 6: 24, 10: 24, 14: 24, 18: 24, 22: 36, 23: 0, 24: 0}
for b in (2, 3, 4, 5, 7, 8, 9, 11, 12, 13, 15, 16, 17, 19, 20, 21): OTTAVA[b] = 0
FORM   = [1, 2, 3, 4, 1, 2, 3, 5] + list(range(6, 14)) * 2 + list(range(14, 22)) * 2 + list(range(22, 30))
CALM   = list(range(0, 8)) + [24] + list(range(40, 48))
DRUMS  = [
    'kick 0 x...............', 'kick 1 x...............', 'kick 2 x..............x', 'kick 3 x...............',
    'snare 0 ........x...x...', 'snare 1 ....o...x...o...', 'snare 2 ....o...xo.x..o.', 'snare 3 ...o..oox..o....',
    'hats 0 ........x.......', 'hats 1 ........x.......', 'hats 2 ........x.......', 'hats 3 ........x.......',
]

def step(y, top, treble):
    bottom = top + 4 * GAP
    return round((bottom - y) / (GAP / 2)) + (30 if treble else 18)

def midi(index, natural):
    letter = 'CDEFGAB'[index % 7]
    flat = letter in FLATS and index not in natural
    return 12 * (index // 7 + 1) + STEPS[index % 7] - (1 if flat else 0)

def collect():
    document = pymupdf.open(PDF)
    bars = {}
    for page, top, low, edges, first in SYSTEMS:
        middle = (top + 4 * GAP + low) / 2
        for block in document[page].get_text('rawdict')['blocks']:
            for line in block.get('lines', []):
                for span in line['spans']:
                    if span['font'] != 'Leland':
                        continue
                    for char in span['chars']:
                        code = ord(char['c'])
                        x, y = char['origin']
                        if y < top - 40 or y > low + 40:
                            continue
                        index = next((i for i in range(len(edges) - 1) if edges[i] <= x < edges[i + 1]), None)
                        if index is None or (index == 0 and x < edges[0] + 12 and code not in HEADS):
                            continue
                        treble = y < middle
                        entry = bars.setdefault(first + index, {'t': [], 'b': [], 'nat': {'t': [], 'b': []}, 'dot': []})
                        staff = 't' if treble else 'b'
                        if code in HEADS:
                            entry[staff].append((x, y, HEADS[code], step(y, top if treble else low, treble)))
                        elif code == NATURAL:
                            entry['nat'][staff].append((x, step(y, top if treble else low, treble)))
                        elif code == DOT:
                            entry['dot'].append((x, y))
    return bars

def clusters(heads):
    out = []
    for head in sorted(heads):
        if out and head[0] - out[-1][0][0] <= 6:
            out[-1].append(head)
        else:
            out.append([head])
    return out

def staff(bar, entry, key, table):
    groups = clusters(entry[key])
    ticks = table.get(bar, table.get(KIND.get(bar)))
    if key == 'b' and KIND.get(bar) == 'turn' and len(groups) == 2:
        ticks = table[2]
    if bar == 24 and key == 't':
        return [(t, 3, 82 if (t // 3) % 2 == 0 else 70) for t in range(0, TICKS, 3)]
    if len(groups) != len(ticks):
        sys.exit('bar %d %s: %d groups for %d ticks' % (bar, key, len(groups), len(ticks)))
    notes = []
    for g, (group, tick) in enumerate(zip(groups, ticks)):
        after = ticks[g + 1] if g + 1 < len(ticks) else TICKS
        for x, y, shape, index in group:
            natural = {i for nx, i in entry['nat'][key] if nx <= x + 1}
            length = {'w': 48, 'h': 24}.get(shape, min(12, after - tick))
            if any(0 < dx - x < 14 and abs(dy - y) < 3 for dx, dy in entry['dot']):
                length = length * 3 // 2
            notes.append((tick, length, midi(index, natural)))
    return notes

def name(note):
    return NAMES[note % 12] + str(note // 12 - 1)

def main():
    bars = collect()
    sheet = {}
    for bar in range(1, 30):
        right = staff(bar, bars[bar], 't', RIGHT)
        if bar in OTTAVA:
            right = [(t, l, n + 12 if t >= OTTAVA[bar] else n) for t, l, n in right]
        notes = right + staff(bar, bars[bar], 'b', LEFT)
        if bar == 28:
            notes = [(t, l + (TICKS if t + l >= TICKS else 0), n) for t, l, n in notes]
        if bar == 29:
            notes = []
        sheet[bar] = notes
    lines = ['title Sweetly', 'bpm 118',
             '# Lord Kael - Sweetly, purchased MuseScore sheet (29 bars), sounding pitch with 8va, 48 ticks per bar',
             '# form: intro 1-4 | 1-3 5 | theme 6-13 x2 | 14-21 x2 | outro 22-29',
             'anchor 1', 'calm ' + ' '.join(map(str, CALM))] + DRUMS
    for index, bar in enumerate(FORM):
        lines.append('bar %s' % CHORDS.get(bar, CHORDS.get(KIND.get(bar))))
    for index, bar in enumerate(FORM):
        groups = {}
        for tick, length, note in sheet[bar]:
            groups.setdefault((tick, length), []).append(note)
        for (tick, length), notes in sorted(groups.items()):
            lines.append('piano %d:%d:%d %s' % (index, tick, length, ' '.join(name(n) for n in sorted(set(notes)))))
    open(TARGET, 'w', newline='\n').write('\n'.join(lines) + '\n')
    for bar in range(1, 30):
        print(bar, ' '.join('%d:%d:%s' % (t, l, name(n)) for t, l, n in sorted(sheet[bar])))

if __name__ == '__main__':
    main()
