import colorsys
import os
import sys

import numpy as np
from PIL import Image

#----------------------------------------------------------------------
GRID     = 0x1E0
BUDGET   = {'flower': 9000, 'leaf': 9000, 'sky': 6000, 'wall': 7000}
KINDS    = {'leaf': 7, 'sky': 8, 'wall': 9}
SECTIONS = 7
SEED     = 0x5EED

#----------------------------------------------------------------------
def square(image):
    rgb    = np.asarray(image.convert('RGB'), np.float32) / 255.0
    border = rgb[:, :8].mean(axis=(0, 1))
    differ = np.abs(rgb - border).sum(axis=2).mean(axis=0) > 0.12
    left   = int(np.argmax(differ))
    right  = len(differ) - int(np.argmax(differ[::-1]))
    return image.crop((left, 0, right, image.height))

def classify(r, g, b):
    h, s, v = colorsys.rgb_to_hsv(r, g, b)
    if (h < 0.06 or h > 0.88) and s > 0.30 and v > 0.24 and r > g * 1.45:
        return 'flower'
    if b >= r and v > 0.48:
        return 'sky'
    if v < 0.30 or (g >= r * 0.95 and g >= b):
        return 'leaf'
    return 'wall'

def clusters(points, count, rng):
    centers = points[rng.choice(len(points), count, replace=False)]
    for _ in range(40):
        labels  = np.argmin(((points[:, None, :] - centers[None]) ** 2).sum(axis=2), axis=1)
        centers = np.array([points[labels == k].mean(axis=0) if np.any(labels == k) else centers[k] for k in range(count)])
    order = np.argsort([-np.sum(labels == k) for k in range(count)])
    rank  = np.empty(count, int)
    rank[order] = np.arange(count)
    return rank[labels]

#----------------------------------------------------------------------
def main(source, target):
    rng   = np.random.default_rng(SEED)
    image = square(Image.open(source)).resize((GRID, GRID), Image.LANCZOS)
    rgb   = np.asarray(image.convert('RGB'), np.float32) / 255.0
    cells = {name: [] for name in BUDGET}
    for y in range(GRID):
        for x in range(GRID):
            r, g, b = rgb[y, x]
            cells[classify(r, g, b)].append((x, y))

    rows = []
    for name, items in cells.items():
        items = np.array(items)
        pick  = rng.choice(len(items), min(BUDGET[name], len(items)), replace=False)
        items = items[pick]
        jitter = rng.random((len(items), 2))
        uv     = (items + jitter) / GRID
        colors = rgb[items[:, 1], items[:, 0]]
        kinds  = clusters(uv, SECTIONS, rng) if name == 'flower' else np.full(len(items), KINDS[name])
        for (u, v), (r, g, b), kind in zip(uv, colors, kinds):
            rows.append('%.4f %.4f %.3f %.3f %.3f %d' % (u - 0.5, 0.5 - v, r, g, b, kind))
        print('%-6s %5d of %5d' % (name, len(items), len(cells[name])))

    with open(target, 'w', newline='\n') as file:
        file.write('\n'.join(rows))

#----------------------------------------------------------------------
if __name__ == '__main__':
    main(sys.argv[0x01], sys.argv[0x02])
#----------------------------------------------------------------------