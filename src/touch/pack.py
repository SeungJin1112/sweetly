import os
import shutil
import struct
import subprocess
import sys

#----------------------------------------------------------------------
TD_ROOT   = os.environ.get('TD_ROOT', r'C:\Program Files\Derivative\TouchDesigner')
TD_BIN    = os.path.join(TD_ROOT, 'bin')
TEMPLATE  = os.path.join(TD_ROOT, 'Samples', 'Setup', 'Base', 'NewProject.toe')
BOOT_TEXT = '''def onStart():
    op('builder').module.Start()
    return

def onExit():
    op('builder').module.Exit()
    return

def onFrameStart(frame):
    op('builder').module.Frame(frame)
    return
'''
#----------------------------------------------------------------------
def text_blob(text):
    data = text.replace('\r\n', '\n').encode('utf-8')
    return b'2\n*' + struct.pack('>6I', 0x01, 0x01, 0x01, 0x01, 0x02, len(data)) + data

def write(path, data, binary=False):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, 'wb') as file:
        file.write(data if binary else data.encode('utf-8'))

def add_dat(root, toc, name, kind, text, tile, parms):
    base = os.path.join(root, 'project1', name)
    write(base + '.n',    'DAT:%s\ntile %d %d 130 90\nflags =  viewer 1 parlanguage 0\nend\n' % (kind, tile[0x00], tile[0x01]))
    write(base + '.parm', '?\n' + ''.join('%s 0 %s\n' % pair for pair in parms) + '?\n')
    write(base + '.text', text_blob(text), True)
    toc.extend(['project1/%s.n' % name, 'project1/%s.parm' % name, 'project1/%s.text' % name])

#----------------------------------------------------------------------
def pack(builder, target, points=None):
    work = target + '.work'
    shutil.rmtree(work, ignore_errors=True)
    os.makedirs(work)
    shutil.copy(TEMPLATE, os.path.join(work, 'base.toe'))
    subprocess.run([os.path.join(TD_BIN, 'toeexpand.exe'), 'base.toe'], cwd=work, stdout=subprocess.DEVNULL)

    root = os.path.join(work, 'base.toe.dir')
    with open(os.path.join(work, 'base.toe.toc')) as file:
        toc = [line.strip() for line in file if line.strip()]

    with open(builder, encoding='utf-8') as file:
        source = file.read()

    extra = []
    add_dat(root, extra, 'builder', 'text',    source,    (-0x190, 0x00), [('language', 'python')])
    add_dat(root, extra, 'boot',    'execute', BOOT_TEXT, (-0x190, -0x96), [('language', 'python'), ('start', 'on'), ('exit', 'on'), ('framestart', 'on')])
    if points is not None:
        with open(points, encoding='utf-8') as file:
            add_dat(root, extra, 'cover_points', 'text', file.read(), (-0x190, -0x12C), [])

    index = toc.index('project1.panel') + 0x01
    toc   = toc[:index] + extra + toc[index:]
    with open(os.path.join(work, 'base.toe.toc'), 'w', newline='\n') as file:
        file.write('\n'.join(toc) + '\n')

    os.remove(os.path.join(work, 'base.toe'))
    subprocess.run([os.path.join(TD_BIN, 'toecollapse.exe'), 'base.toe'], cwd=work, stdout=subprocess.DEVNULL)
    shutil.move(os.path.join(work, 'base.toe'), target)
    shutil.rmtree(work, ignore_errors=True)

#----------------------------------------------------------------------
if __name__ == '__main__':
    pack(os.path.abspath(sys.argv[0x01]), os.path.abspath(sys.argv[0x02]), os.path.abspath(sys.argv[0x03]) if len(sys.argv) > 0x03 else None)
#----------------------------------------------------------------------