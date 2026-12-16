import math
import os
import subprocess
import tempfile

#----------------------------------------------------------------------
HERE   = os.path.dirname(os.path.abspath(__file__))
OUTPUT = os.path.abspath(os.path.join(HERE, '..', '..', 'output', '문서.pdf'))
CHROME = r'C:\Program Files\Google\Chrome\Application\chrome.exe'
CURVES = [(0.10, '#9b8f93'), (0.40, '#e07a96'), (0.70, '#d63a5a'), (0.95, '#7a1430')]
BPM    = 123.05

#----------------------------------------------------------------------
def smooth(edge0, edge1, x):
    t = min(max((x - edge0) / (edge1 - edge0), 0.0), 1.0)
    return t * t * (3.0 - 2.0 * t)

def gate(level):
    points = []
    opened = smooth(0.45, 0.85, level)
    tau    = 0.18 + 0.5 * level
    span   = 2.0 if level < 0.2 else 1.0
    for i in range(401):
        beat  = 4.0 * i / 400.0
        since = beat % span
        pulse = min(1.0, since * 60.0 / BPM / 0.004) * math.exp(-since / tau)
        value = (opened + (1.0 - opened) * (0.12 + 0.88 * pulse)) * level ** 0.8
        points.append('%.1f,%.1f' % (40.0 + i * 500.0 / 400.0, 130.0 - value * 110.0))
    return ' '.join(points)

def curves():
    return '\n'.join('<polyline fill="none" stroke="%s" stroke-width="1.6" points="%s"/>' % (color, gate(level)) for level, color in CURVES)

#----------------------------------------------------------------------
def main():
    with open(os.path.join(HERE, 'report.html'), encoding='utf-8') as file:
        html = file.read().replace('<!--GATE-->', curves())
    page = os.path.join(HERE, '_print.html')
    with open(page, 'w', encoding='utf-8', newline='\n') as file:
        file.write(html)
    try:
        with tempfile.TemporaryDirectory() as profile:
            subprocess.run([CHROME, '--headless=new', '--disable-gpu', '--no-pdf-header-footer', '--user-data-dir=' + profile,
                            '--print-to-pdf=' + OUTPUT, 'file:///' + page.replace('\\', '/')], check=True, timeout=120)
    finally:
        os.remove(page)
    print('pdf ok' if os.path.exists(OUTPUT) else 'pdf missing')

#----------------------------------------------------------------------
if __name__ == '__main__':
    main()
#----------------------------------------------------------------------