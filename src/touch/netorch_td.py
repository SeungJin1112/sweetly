import ctypes
import io
import json
import math
import os
import sys
import traceback

import numpy as np
import td

#----------------------------------------------------------------------
ROOT        = '/project1'
WIDTH       = 1280
HEIGHT      = 720
ORTHO       = 4.0
UNIT        = WIDTH / ORTHO
PETALS      = 0x200
FRAME_BYTES = 0x20000
LEFT        = 56
RIGHT       = 476
VALUE       = 428
ART_X       = 896
ART_Y       = 360
ART_SIZE    = 660
ROW_TOP     = 318
ROW_GAP     = 23
BAR_LEFT    = 214
BAR_RIGHT   = 404
SECTIONS    = ['chords', 'kick', 'bass', 'lead', 'snare', 'hats', 'air']
PROTOCOLS   = ['HTTPS', 'TCP', 'UDP', 'QUIC', 'DNS', 'ARP', 'mDNS', 'SSDP', 'NetBIOS', 'IGMP', 'ICMP', 'NTP', 'DHCP', 'WebRTC', 'HTTP', 'SSH/RDP']
MAPPING     = [3, 0, 2, 2, 1, 4, 4, 4, 4, 4, 5, 5, 5, 1, 6, 6]
REGION      = [3, 2, 0, 1, 4, 5, 6]
PROTOCOL_RGB = np.array([
    [0.95, 0.16, 0.26],
    [0.98, 0.45, 0.62],
    [0.30, 0.85, 0.45],
    [0.62, 0.95, 0.38],
    [0.22, 0.78, 0.62],
    [1.00, 1.00, 1.00],
    [0.96, 0.93, 0.84],
    [0.84, 0.88, 0.96],
    [1.00, 0.94, 0.78],
    [0.86, 0.86, 0.88],
    [0.34, 0.62, 1.00],
    [0.45, 0.85, 1.00],
    [0.62, 0.56, 1.00],
    [0.16, 0.62, 0.36],
    [0.30, 0.92, 0.96],
    [0.56, 0.76, 1.00]], dtype=np.float32)
FLOWER      = [0, 1, 0, 1, 0, 1, 0]
BACKDROP    = (0.052, 0.034, 0.040)
SETTINGS    = [('source', 'dll'), ('simulate', '0'), ('audible', '0'), ('volume', '0.8'), ('midi', ''), ('perform', '1'), ('port', '7000')]
INSTANCE    = ['tx', 'ty', 'tz', 'sx', 'sy', 'rz', 'cr', 'cg', 'cb', 'ca']
STYLES      = {
    'title': ('Light',   46, (0.98, 0.95, 0.92), 'left'),
    'chord': ('Light',   34, (0.98, 0.95, 0.92), 'left'),
    'body':  ('Regular', 13, (0.90, 0.87, 0.85), 'left'),
    'dim':   ('Regular', 11, (0.56, 0.50, 0.50), 'left'),
    'value': ('Regular', 12, (0.86, 0.82, 0.80), 'left'),
}
CALLBACK    = '''def onCook(scriptOp):
    op('/project1/builder').module.%s(scriptOp)
    return
'''
OSC_CODE    = '''def onReceiveOSC(dat, rowIndex, message, byteData, timeStamp, address, args, peer):
    op('/project1/builder').module.Receive(address, args)
    return
'''

#----------------------------------------------------------------------
def state():
    store = getattr(sys, 'netorch_state', None)
    if store is None:
        store = {'lib': None, 'buffer': None, 'frames': [], 'frame': 0, 'build': None, 'cloud': None, 'last': None, 'clock': 0.0, 'texts': {}}
        sys.netorch_state = store
    return store

def setting(name, default=''):
    table = op(ROOT + '/settings')
    if table is None:
        return default
    cell = table[name, 1]
    return default if cell is None else cell.val

def log(text):
    print('[netorch] ' + text)
    with open(os.path.join(project.folder, 'netorch_td.log'), 'a', encoding='utf-8') as file:
        file.write(text + '\n')

def safe(target, name, value):
    par = getattr(target.par, name, None)
    if par is None:
        log('missing parameter %s.%s' % (target.path, name))
        return
    try:
        par.val = value
    except Exception as error:
        log('failed %s.%s: %s' % (target.path, name, error))

def expr(target, name, text):
    par = getattr(target.par, name, None)
    if par is None:
        log('missing parameter %s.%s' % (target.path, name))
        return
    par.expr = text

def sized(target):
    safe(target, 'outputresolution', 'custom')
    safe(target, 'resolutionw',      WIDTH)
    safe(target, 'resolutionh',      HEIGHT)

def wx(px):
    return (px - WIDTH * 0.5) / UNIT

def wy(py):
    return (HEIGHT * 0.5 - py) / UNIT

#----------------------------------------------------------------------
def make(kind, name, x, y):
    parent = op(ROOT)
    old    = parent.op(name)
    if old is not None:
        old.destroy()
    node = parent.create(getattr(td, kind), name)
    node.nodeX = x
    node.nodeY = y
    return node

def wire(source, target, index=0x00):
    target.inputConnectors[index].connect(source)

def instancer(name, shape, source, material, x, y):
    geometry = make('geometryCOMP', name, x, y)
    for child in list(geometry.children):
        child.destroy()
    if shape == 'circle':
        sop = geometry.create(td.circleSOP, 'shape')
        safe(sop, 'type', 'poly')
        safe(sop, 'divs', 0x0C)
        safe(sop, 'radx', 0.5)
        safe(sop, 'rady', 0.5)
    else:
        sop = geometry.create(td.rectangleSOP, 'shape')
        safe(sop, 'sizex', 1.0)
        safe(sop, 'sizey', 1.0)
    sop.render  = True
    sop.display = True
    safe(geometry, 'material',          material.path)
    safe(geometry, 'instancing',        True)
    safe(geometry, 'instanceop',        source.path)
    safe(geometry, 'instancecolormode', 'replace')
    for par, name in zip(['instancetx', 'instancety', 'instancetz', 'instancesx', 'instancesy', 'instancerz', 'instancer', 'instanceg', 'instanceb', 'instancea'], INSTANCE):
        safe(geometry, par, name)
    return geometry

def script(name, function, x, y):
    callbacks      = make('textDAT', name + '_callbacks', x - 0xB4, y)
    callbacks.text = CALLBACK % function
    node           = make('scriptCHOP', name, x, y)
    for docked in list(node.docked):
        docked.destroy()
    safe(node, 'callbacks', callbacks.name)
    return node

def style(name, x, y):
    typeface, size, color, align = STYLES[name]
    table = make('tableDAT', 'spec_' + name, x, y + 0x96)
    table.clear()
    table.appendRow(['text', 'x', 'y'])
    node = make('textTOP', 'text_' + name, x, y)
    safe(node, 'specdat',    table.name)
    safe(node, 'font',       'Segoe UI')
    safe(node, 'typeface',   typeface)
    safe(node, 'fontsizex',  size)
    safe(node, 'alignx',     align)
    safe(node, 'aligny',     'bottom')
    safe(node, 'fontcolorr', color[0])
    safe(node, 'fontcolorg', color[1])
    safe(node, 'fontcolorb', color[2])
    safe(node, 'bgalpha',    0.0)
    sized(node)
    node.par.text = ''
    return node

def build():
    settings = make('tableDAT', 'settings', -0x190, -0x1F4)
    settings.clear()
    for key, value in SETTINGS:
        settings.appendRow([key, value])

    receiver      = make('textDAT', 'osc_callbacks', -0xB4, -0x1F4)
    receiver.text = OSC_CODE
    osc           = make('oscinDAT', 'osc', 0x00, -0x1F4)
    safe(osc, 'port',      int(setting('port', '7000')))
    safe(osc, 'callbacks', receiver.name)
    safe(osc, 'active',    setting('source', 'dll') == 'osc')

    material = make('constantMAT', 'dot_mat', 0xC8, 0x258)
    safe(material, 'applypointcolor', True)
    safe(material, 'blending',        True)
    safe(material, 'srcblend',        'sa')
    safe(material, 'destblend',       'omsa')
    safe(material, 'depthtest',       True)
    safe(material, 'depthfunc',       'lessorequal')
    safe(material, 'depthwriting',    True)

    ground = script('ground_points', 'CookGround', 0x00, 0x12C)
    points = script('points', 'Cook',       0x00, 0x32)
    panel  = script('panel',  'CookPanel',  0x00, -0xC8)
    instancer('ground', 'circle',    ground, material, 0xC8, 0x12C)
    instancer('flower', 'circle',    points, material, 0xC8, 0x32)
    instancer('bars',   'rectangle', panel,  material, 0xC8, -0xC8)

    camera = make('cameraCOMP', 'camera', 0x190, -0xC8)
    safe(camera, 'projection', 'ortho')
    safe(camera, 'orthowidth', ORTHO)
    safe(camera, 'tz',         5.0)

    render = make('renderTOP', 'render', 0x190, 0x32)
    safe(render, 'camera',    camera.name)
    safe(render, 'geometry',  'ground flower bars')
    safe(render, 'lights',    '')
    safe(render, 'antialias', 'aa8')
    safe(render, 'bgcolora',  0.0)
    sized(render)

    back = make('constantTOP', 'backdrop', 0x190, 0x1C2)
    safe(back, 'colorr', BACKDROP[0])
    safe(back, 'colorg', BACKDROP[1])
    safe(back, 'colorb', BACKDROP[2])
    safe(back, 'alpha',  1.0)
    sized(back)

    blur = make('blurTOP', 'glow_blur', 0x258, -0x32)
    wire(render, blur)
    safe(blur, 'size', 0x0A)

    glow = make('levelTOP', 'glow_level', 0x320, -0x32)
    wire(blur, glow)
    safe(glow, 'opacity', 0.55)

    scene = make('overTOP', 'scene', 0x258, 0xFA)
    wire(render, scene, 0x00)
    wire(back,   scene, 0x01)

    bloom = make('addTOP', 'bloom', 0x3E8, 0xFA)
    wire(scene, bloom, 0x00)
    wire(glow,  bloom, 0x01)

    grain = make('noiseTOP', 'grain', 0x3E8, 0x1C2)
    safe(grain, 'type',   'random')
    safe(grain, 'mono',   True)
    safe(grain, 'amp',    0.05)
    safe(grain, 'offset', 0.97)
    sized(grain)
    expr(grain, 'seed', 'absTime.frame % 997')

    film = make('multiplyTOP', 'film', 0x4B0, 0xFA)
    wire(bloom, film, 0x00)
    wire(grain, film, 0x01)

    for index, name in enumerate(STYLES):
        style(name, 0x4B0 + index * 0x96, 0x2BC)

    text = make('compositeTOP', 'text', 0x578, 0x1C2)
    safe(text, 'tops',    ' '.join('text_' + name for name in STYLES))
    safe(text, 'operand', 'add')
    sized(text)

    over = make('overTOP', 'compose', 0x640, 0xFA)
    wire(text, over, 0x00)
    wire(film, over, 0x01)

    out = make('nullTOP', 'out1', 0x708, 0xFA)
    wire(over, out)

    safe(op(ROOT), 'w', WIDTH)
    safe(op(ROOT), 'h', HEIGHT)
    log('network built')

#----------------------------------------------------------------------
def cloud():
    store = state()
    if store['cloud'] is not None:
        return store['cloud']
    source = op(ROOT + '/cover_points')
    data   = np.loadtxt(io.StringIO(source.text), dtype=np.float32) if source is not None else np.zeros((0, 6), np.float32)
    kind   = data[:, 5].astype(np.int32)
    scale  = ART_SIZE / UNIT
    rng    = np.random.default_rng(0x5EED)
    bloom  = data
    rest   = np.zeros((1, 6), np.float32)
    count  = len(bloom)
    left   = bloom[:, 0] < 0.0
    region = np.where(kind < len(SECTIONS), np.array(FLOWER)[np.minimum(kind, len(SECTIONS) - 1)],
             np.where(kind == 7, np.where(left, 2, 3),
             np.where(kind == 9, 4, np.where(left, 5, 6))))
    region = np.array(REGION)[region]
    total  = count + PETALS + len(PROTOCOLS)
    c = {
        'count':  count,
        'bx':     wx(ART_X) + bloom[:, 0] * scale,
        'by':     wy(ART_Y) + bloom[:, 1] * scale,
        'rgb':    bloom[:, 2:5],
        'kind':   region.astype(np.int32),
        'dim':    np.where(kind < len(SECTIONS), 0.55, 0.80).astype(np.float32),
        'dot':    np.where(kind == 8, 2.7, 3.0).astype(np.float32),
        'seed':   rng.random(count).astype(np.float32),
        'heat':   np.zeros(count, np.float32),
        'paint':  bloom[:, 2:5].copy(),
        'groups': [],
        'px':     np.zeros(PETALS, np.float32),
        'py':     np.zeros(PETALS, np.float32),
        'pvx':    np.zeros(PETALS, np.float32),
        'pvy':    np.zeros(PETALS, np.float32),
        'prz':    np.zeros(PETALS, np.float32),
        'spin':   np.zeros(PETALS, np.float32),
        'pcolor': np.zeros((PETALS, 3), np.float32),
        'page':   np.ones(PETALS, np.float32) * 99.0,
        'plife':  np.ones(PETALS, np.float32),
        'next':   0,
        'levels': np.zeros(len(SECTIONS), np.float32),
        'meters': np.zeros(len(SECTIONS), np.float32),
        'rates':  np.zeros(len(PROTOCOLS), np.float32),
        'out':    np.zeros((len(INSTANCE), total), np.float32),
        'panel':  np.zeros((len(INSTANCE), 2 + 2 * len(PROTOCOLS)), np.float32),
        'ground': np.zeros((len(INSTANCE), len(rest)), np.float32),
    }
    ground = c['ground']
    size   = np.where(rest[:, 5] == 8, 2.7, 3.0) / UNIT
    ground[0] = wx(ART_X) + rest[:, 0] * scale
    ground[1] = wy(ART_Y) + rest[:, 1] * scale
    ground[2] = 0.0
    ground[3] = size
    ground[4] = size
    ground[6:9] = np.clip(rest[:, 2:5] * 0.92, 0.0, 1.0).T
    ground[9] = 0.0
    for s in range(len(SECTIONS)):
        members = np.nonzero(c['kind'] == s)[0]
        order   = np.lexsort((c['bx'][members], np.round(c['by'][members] * 24.0)))
        c['groups'].append(members[order])
    store['cloud'] = c
    log('cloud %d flower points, %d ground points' % (count, len(rest)))
    return c

def ignite(c, packet):
    protocol, section, source, target, outbound, length = packet
    members = c['groups'][section] if section < len(c['groups']) else []
    if len(members) == 0:
        return
    host  = target if outbound else source
    count = len(members)
    if np.random.random() < 0.65:
        index = members[(int(host) * 0x9E3779B1 % count + np.random.randint(-6, 7)) % count]
    else:
        index = members[np.random.randint(count)]
    c['heat'][index]  = 1.0
    c['paint'][index] = PROTOCOL_RGB[protocol]
    if outbound and np.random.random() < 0.05:
        drop(c, index, PROTOCOL_RGB[protocol])

def drop(c, index, color):
    i = c['next']
    c['next']      = (i + 1) % PETALS
    c['px'][i]     = c['bx'][index]
    c['py'][i]     = c['by'][index]
    c['pvx'][i]    = np.random.normal(0.02, 0.02)
    c['pvy'][i]    = -np.random.uniform(0.04, 0.09)
    c['prz'][i]    = np.random.uniform(0.0, 360.0)
    c['spin'][i]   = np.random.normal(0.0, 90.0)
    c['pcolor'][i] = color
    c['page'][i]   = 0.0
    c['plife'][i]  = np.random.uniform(5.0, 8.0)

def animate(c, dt, clock, beat):
    n   = c['count']
    out = c['out']
    c['heat'] *= math.exp(-dt / 2.4)

    level = c['levels'][c['kind']]
    meter = np.minimum(1.0, c['meters'][c['kind']] * 3.0)
    base  = np.where(c['seed'] < level, 0.50 + 0.30 * level, 0.0)
    heat  = np.maximum(c['heat'], base)
    shade = heat ** 0.8
    wind  = np.sin(clock * 0.7 + c['by'] * 2.6 + c['seed'] * 6.0) * 0.004
    bud   = c['rgb'] * c['dim'][:, None]
    lit   = c['rgb'] * 0.40 + c['paint'] * 0.95
    rgb   = bud + (lit - bud) * shade[:, None]
    size  = c['dot'] / UNIT * (1.0 + 0.9 * c['heat'] + 0.4 * meter * shade)

    out[0, :n] = c['bx'] + wind
    out[1, :n] = c['by'] + wind * 0.3
    out[2, :n] = 0.1 + 0.1 * shade
    out[3, :n] = size
    out[4, :n] = size
    out[5, :n] = 0.0
    out[6:9, :n] = np.clip(rgb, 0.0, 1.0).T
    out[9, :n] = 0.75 + 0.25 * shade

    c['page'] += dt
    c['px']   += (c['pvx'] + np.sin(clock * 1.3 + c['prz']) * 0.03) * dt
    c['py']   += c['pvy'] * dt
    c['prz']  += c['spin'] * dt
    phase      = np.clip(c['page'] / c['plife'], 0.0, 1.0)
    living     = phase < 1.0
    a, b       = n, n + PETALS
    out[0, a:b] = c['px']
    out[1, a:b] = c['py']
    out[2, a:b] = 0.3
    out[3, a:b] = np.where(living, 7.0 / UNIT, 0.0)
    out[4, a:b] = np.where(living, 4.0 / UNIT, 0.0)
    out[5, a:b] = c['prz']
    out[6:9, a:b] = c['pcolor'].T
    out[9, a:b] = np.where(living, 0.85 * (1.0 - phase) ** 1.2, 0.0)

    a = n + PETALS
    for p in range(len(PROTOCOLS)):
        rate  = float(c['rates'][p])
        pulse = 1.0 + 0.25 * min(1.0, rate / 20.0) * max(0.0, 1.0 - beat * 3.0)
        out[0, a + p] = wx(LEFT + 6)
        out[1, a + p] = wy(ROW_TOP + p * ROW_GAP - 5)
        out[2, a + p] = 0.4
        out[3, a + p] = 8.0 / UNIT * pulse
        out[4, a + p] = 8.0 / UNIT * pulse
        out[5, a + p] = 0.0
        out[6:9, a + p] = PROTOCOL_RGB[p]
        out[9, a + p] = 0.30 + 0.70 * min(1.0, rate / 5.0)

def bar(panel, index, left, right, py, height, color, alpha):
    width = max(0.0, right - left)
    panel[0, index] = wx(left + width * 0.5)
    panel[1, index] = wy(py)
    panel[2, index] = 0.4
    panel[3, index] = width / UNIT
    panel[4, index] = height / UNIT
    panel[5, index] = 0.0
    panel[6:9, index] = color
    panel[9, index] = alpha if width > 0.0 else 0.0

def layout(c, frame):
    panel    = c['panel']
    progress = 0.0
    if frame is not None and frame['bars'] > 0:
        progress = (frame['bar'] + frame['step'] / 16.0) / frame['bars']
    bar(panel, 0, LEFT, RIGHT,                            236, 2.0, (0.45, 0.38, 0.40), 0.55)
    bar(panel, 1, LEFT, LEFT + (RIGHT - LEFT) * progress, 236, 2.0, (0.98, 0.42, 0.50), 0.95)
    for p in range(len(PROTOCOLS)):
        py   = ROW_TOP + p * ROW_GAP - 5
        fill = min(1.0, math.log1p(float(c['rates'][p])) / math.log1p(120.0))
        bar(panel, 2 + 2 * p, BAR_LEFT, BAR_RIGHT,                               py, 2.0, (0.40, 0.34, 0.36), 0.45)
        bar(panel, 3 + 2 * p, BAR_LEFT, BAR_LEFT + (BAR_RIGHT - BAR_LEFT) * fill, py, 3.0, PROTOCOL_RGB[p],   0.95)

def emit(scriptOp, data):
    scriptOp.clear()
    scriptOp.numSamples = data.shape[1]
    for index, name in enumerate(INSTANCE):
        scriptOp.appendChan(name).vals = data[index].tolist()

def Cook(scriptOp):
    emit(scriptOp, cloud()['out'])

def CookPanel(scriptOp):
    emit(scriptOp, cloud()['panel'])

def CookGround(scriptOp):
    emit(scriptOp, cloud()['ground'])
#----------------------------------------------------------------------
def library():
    store = state()
    if store['lib'] is not None:
        return store['lib']
    path = os.path.join(project.folder, 'netorch.dll')
    if os.path.exists(path) == False:
        log('netorch.dll not found next to the toe, waiting for osc frames')
        return None
    lib = ctypes.CDLL(path)
    lib.NetorchStart.argtypes      = [ctypes.c_char_p]
    lib.NetorchStart.restype       = ctypes.c_int
    lib.NetorchFrame.argtypes      = [ctypes.c_char_p, ctypes.c_int]
    lib.NetorchFrame.restype       = ctypes.c_int
    lib.NetorchExportRack.argtypes = [ctypes.c_char_p]
    lib.NetorchExportRack.restype  = ctypes.c_int
    lib.NetorchLast.restype        = ctypes.c_char_p
    store['lib']    = lib
    store['buffer'] = ctypes.create_string_buffer(FRAME_BYTES)
    return lib

def engine_start(simulate=None, audible=None):
    if setting('source', 'dll') != 'dll':
        return
    lib = library()
    if lib is None:
        return
    folder = project.folder
    rack   = os.path.join(folder, 'netorch.vcv')
    if os.path.exists(rack) == False:
        lib.NetorchExportRack(rack.encode('mbcs'))
    options = 'simulate=%s;audible=%s;volume=%s;midi=%s;score=%s;song=%s;log=%s' % (
        setting('simulate', '0') if simulate is None else simulate,
        setting('audible', '0') if audible is None else audible,
        setting('volume', '0.8'),
        setting('midi', ''),
        os.path.join(folder, 'sweetly.txt'),
        'none',
        os.path.join(folder, 'netorch.log'))
    if lib.NetorchStart(options.encode('mbcs')) == 0:
        log('engine failed: ' + lib.NetorchLast().decode('mbcs', 'replace'))
        return
    log('engine started')

def engine_stop():
    store = state()
    if store['lib'] is not None:
        store['lib'].NetorchStop()

def Receive(address, args):
    if address != '/netorch/frame' or len(args) == 0:
        return
    frames = state()['frames']
    frames.append(args[0])
    del frames[:-8]

def frames():
    store = state()
    texts = []
    if store['lib'] is not None:
        length = store['lib'].NetorchFrame(store['buffer'], FRAME_BYTES)
        if length > 0:
            texts.append(store['buffer'].raw[:length].decode('utf-8', 'replace'))
    texts.extend(store['frames'])
    store['frames'] = []
    result = []
    for item in texts:
        try:
            result.append(json.loads(item))
        except ValueError:
            log('bad frame')
    return result

#----------------------------------------------------------------------
def write(name, rows):
    store = state()
    if store['texts'].get(name) == rows:
        return
    store['texts'][name] = rows
    table = op(ROOT + '/spec_' + name)
    if table is None:
        return
    table.clear()
    table.appendRow(['text', 'x', 'y'])
    for text, px, py in rows:
        table.appendRow([text, px, HEIGHT - py])

def hud(frame):
    minutes = int(frame['position']) // 60
    seconds = int(frame['position']) % 60
    mode    = 'live capture' if frame['mode'] == 'capture' else 'simulated traffic'
    source  = 'vcv rack orchestra'
    midi    = frame['midi'] if frame['midi'] else 'vcv link off'
    total   = sum(frame['protocols'])
    write('title', [('Sweetly', LEFT - 3, 92)])
    write('chord', [(frame['chord'], LEFT - 2, 196)])
    body = [('network orchestra', LEFT, 118)]
    dim  = [('NOW PLAYING', LEFT, 150),
            ('bar %d / %d      %d:%02d      %d bpm' % (frame['bar'] + 1, frame['bars'], minutes, seconds, frame['bpm']), LEFT, 222),
            ('%s  ·  %s  ·  %s' % (mode, source, midi), LEFT, 258),
            ('PROTOCOL', LEFT, 292), ('LAYER', 150, 292), ('PPS', VALUE, 292)]
    value = [('%.0f pps' % total, VALUE, 222)]
    for p, name in enumerate(PROTOCOLS):
        py = ROW_TOP + p * ROW_GAP
        body.append((name, LEFT + 20, py))
        dim.append((SECTIONS[MAPPING[p]], 150, py))
        value.append(('%.1f' % frame['protocols'][p], VALUE, py))
    write('body',  body)
    write('dim',   dim)
    write('value', value)

def update(dt):
    store = state()
    c     = cloud()
    for frame in frames():
        c['levels'][:] = frame['levels']
        c['meters'][:] = frame['meters']
        c['rates'][:]  = frame['protocols']
        store['last']  = frame
        for packet in frame['packets']:
            ignite(c, packet)
    last = store['last']
    bpm  = last['bpm'] if last is not None else 120
    beat = (store['clock'] * bpm / 60.0) % 1.0
    store['clock'] += dt
    animate(c, dt, store['clock'], beat)
    layout(c, last)
    if last is not None and store['frame'] % 6 == 0:
        hud(last)
    names = ('points', 'panel', 'ground_points') if store['frame'] % 0x12C < 0x03 else ('points', 'panel')
    for name in names:
        node = op(ROOT + '/' + name)
        if node is not None:
            node.cook(force=True)

#----------------------------------------------------------------------
def showcase():
    for name in ('out1', 'render', 'text'):
        node = op(ROOT + '/' + name)
        if node is not None:
            node.viewer = True
    for pane in ui.panes:
        if pane.type == PaneType.NETWORKEDITOR:
            pane.owner = op(ROOT)
            pane.home()
    target = op(ROOT + '/out1')
    if target is not None:
        target.current = True

def Start():
    try:
        target = os.environ.get('NETORCH_BUILD', '')
        store  = state()
        if target:
            store['build'] = target
            build()
            engine_start(simulate='1', audible='0')
            return
        if op(ROOT + '/out1') is None:
            build()
        if os.environ.get('NETORCH_SHOWCASE', ''):
            store['showcase'] = True
            engine_start(simulate='1', audible='0')
            return
        engine_start()
    except Exception:
        log(traceback.format_exc())

def Exit():
    engine_stop()

def Frame(frame):
    store = state()
    try:
        update(1.0 / 60.0)
        store['frame'] += 1
        if store.get('showcase'):
            if store['frame'] == 30:
                ui.performMode = False
            if store['frame'] == 60:
                showcase()
            return
        if store['build'] is None:
            if store['frame'] == 3 and setting('perform', '1') == '1':
                ui.performMode = True
            return
        if store['frame'] == 120:
            showcase()
        if store['frame'] == 600:
            op(ROOT + '/out1').save(store['build'] + '.png')
        if store['frame'] == 610:
            target = store['build']
            engine_stop()
            project.save(target)
            log('saved ' + target)
            project.quit(force=True)
    except Exception:
        log(traceback.format_exc())
        if store['build'] is not None:
            project.quit(force=True)
#----------------------------------------------------------------------