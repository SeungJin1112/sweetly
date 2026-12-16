import os
import subprocess
import sys

from pack import TD_BIN, pack

#----------------------------------------------------------------------
HERE   = os.path.dirname(os.path.abspath(__file__))
OUTPUT = os.path.abspath(os.path.join(HERE, '..', '..', 'output'))
TARGET = os.path.join(OUTPUT, 'netorch.toe')
BOOT   = os.path.join(OUTPUT, 'netorch_boot.toe')
LEFT   = ['netorch_boot.toe', 'netorch.log', 'netorch_td.log']

#----------------------------------------------------------------------
def main():
    for name in os.listdir(OUTPUT):
        if name.startswith('netorch.') and name.endswith('.toe'):
            os.remove(os.path.join(OUTPUT, name))
    pack(os.path.join(HERE, 'netorch_td.py'), BOOT, os.path.join(HERE, 'cover_points.txt'))
    environment = dict(os.environ, NETORCH_BUILD=TARGET)
    subprocess.run([os.path.join(TD_BIN, 'TouchDesigner.exe'), BOOT], env=environment, timeout=300)
    log = os.path.join(OUTPUT, 'netorch_td.log')
    if os.path.exists(log):
        with open(log, encoding='utf-8') as file:
            print(file.read())
    for name in os.listdir(OUTPUT):
        if name.startswith('netorch.') and name.endswith('.toe') and name != 'netorch.toe':
            os.remove(os.path.join(OUTPUT, name))
    if '--keep' not in sys.argv:
        for name in LEFT:
            path = os.path.join(OUTPUT, name)
            if os.path.exists(path):
                os.remove(path)
    print('toe ok' if os.path.exists(TARGET) else 'toe missing')

#----------------------------------------------------------------------
if __name__ == '__main__':
    main()
#----------------------------------------------------------------------