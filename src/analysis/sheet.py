import os
import sys

HERE  = os.path.dirname(os.path.abspath(__file__))
SHEET = os.path.join(HERE, '..', 'music', 'sweetly_sheet.txt')
WHITE = '1234567890qwertyuiopasdfghjklzxcvbnm'
SHARP = {'!': '1', '@': '2', '$': '4', '%': '5', '^': '6', '*': '8', '(': '9'}
STEPS = [0, 2, 4, 5, 7, 9, 11]
NAMES = 'C C# D D# E F F# G G# A A# B'.split()
SHIFT = 1
UNITS = 32

def pitch(key):
    up = key in SHARP or (key.isalpha() and key.isupper())
    key = SHARP.get(key, key).lower()
    octave, degree = divmod(WHITE.index(key), 7)
    return 36 + 12 * octave + STEPS[degree] + (1 if up else 0) + SHIFT

def name(note):
    return NAMES[note % 12] + str(note // 12 - 1)

def units(text):
    out, i = [], 0
    while i < len(text):
        if text[i] == '[':
            j = text.index(']', i)
            out.append([pitch(k) for k in text[i + 1:j]])
            i = j + 1
        elif text[i] == '-':
            out.append([])
            i += 1
        else:
            out.append([pitch(text[i])])
            i += 1
    return out

def main():
    loop = units(open(SHEET, encoding='utf-8').read().strip())[:UNITS]
    print('anchor 7')
    for u, pile in enumerate(loop):
        if pile:
            print('piano %d %s' % (u, ' '.join(name(n) for n in sorted(set(pile)))))

if __name__ == '__main__':
    sys.exit(main())
