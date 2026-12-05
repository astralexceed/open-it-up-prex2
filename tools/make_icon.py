# The icon of Open It UP PREX 2 (chosen by the author): "PRX2" in cream yellow block letters
# with an orange outline, on a gradient from a bright alien green at the top to a softer green at
# 30 % and black from 60 % down. The softer green is also the launchers' "It UP". Own artwork. Run from assets/icons: python3 ../../tools/make_icon.py
import struct, io
from PIL import Image, ImageDraw
ALIEN = (57, 255, 20)
GREEN = (96, 184, 76)
MID, END = 0.3, 0.6  # Where the gradient reaches GREEN and BLACK.
BLACK = (0, 0, 0)
CREAM = (250, 226, 150)
ORANGE = (236, 128, 34)
OUT = 22          # Width of the orange outline, in units of the 1000 x 1000 icon.
# Letters drawn on a 230 x 480 grid with strokes of 70, scaled by 0.72 and 72 apart.
SCALE = 0.72
TOP = (1000 - 480 * SCALE) / 2
LEFT = (1000 - (4 * 230 + 3 * 100) * SCALE) / 2
def at(n, pts): return [(LEFT + (n * 330 + x) * SCALE, TOP + y * SCALE) for x, y in pts]
# Each letter: its outer contour and its holes.
LETTERS = [
    (at(0, [(0,0),(230,0),(230,240),(70,240),(70,480),(0,480)]),
     [at(0, [(70,70),(160,70),(160,170),(70,170)])]),
    (at(1, [(0,0),(230,0),(230,230),(195,265),(230,300),(230,480),(160,480),(160,300),(70,300),(70,480),(0,480)]),
     [at(1, [(70,70),(160,70),(160,170),(70,170)])]),
    (at(2, [(0,0),(78,0),(115,165),(152,0),(230,0),(156,240),(230,480),(152,480),(115,315),(78,480),(0,480),(74,240)]),
     []),
    (at(3, [(0,0),(230,0),(230,270),(70,270),(70,410),(230,410),(230,480),(0,480),(0,200),(160,200),(160,70),(0,70)]),
     []),
]
def hexc(c): return '#%02x%02x%02x' % c
def path(poly): return 'M' + ' L'.join('%g,%g' % (round(x, 1), round(y, 1)) for x, y in poly) + ' Z'
def svg():
    # The outline first, then the letter over it (no paint-order, which some viewers ignore).
    letters = ''.join('<path d="%s" fill="%s" fill-rule="evenodd" stroke="%s" stroke-width="%d" stroke-linejoin="miter"/>'
                      '<path d="%s" fill="%s" fill-rule="evenodd"/>'
                      % (d, hexc(ORANGE), hexc(ORANGE), 2 * OUT, d, hexc(CREAM))
                      for d in (' '.join(path(p) for p in [outer] + holes) for outer, holes in LETTERS))
    return ('<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 1000 1000">'
            '<defs><linearGradient id="g" x1="0" y1="0" x2="0" y2="1">'
            '<stop offset="0" stop-color="%s"/><stop offset="%g" stop-color="%s"/><stop offset="%g" stop-color="%s"/></linearGradient></defs>' % (hexc(ALIEN), MID, hexc(GREEN), END, hexc(BLACK)) +
            '<rect width="1000" height="1000" rx="140" fill="url(#g)"/>' + letters + '</svg>')
def letter_mask(big, k, dx=0, dy=0):
    m = Image.new('L', (big, big), 0); d = ImageDraw.Draw(m)
    for outer, holes in LETTERS:
        d.polygon([(x * k + dx, y * k + dy) for x, y in outer], fill=255)
        for h in holes: d.polygon([(x * k + dx, y * k + dy) for x, y in h], fill=0)
    return m
def render(size):
    s = 4; big = size * s; k = big / 1000
    mask = Image.new('L', (big, big), 0)
    ImageDraw.Draw(mask).rounded_rectangle((0,0,big-1,big-1), radius=int(140*k), fill=255)
    bg = Image.new('RGBA', (big, big), BLACK + (255,)); dg = ImageDraw.Draw(bg)
    for y in range(big):
        t = y / big
        if t < MID:
            f = t / MID; a, b = ALIEN, GREEN
        elif t < END:
            f = (t - MID) / (END - MID); a, b = GREEN, BLACK
        else:
            f = 0; a, b = BLACK, BLACK
        dg.line((0, y, big, y), fill=tuple(round(p + (q - p) * f) for p, q in zip(a, b)) + (255,))
    im = Image.new('RGBA', (big, big), (0,0,0,0)); im.paste(bg, (0,0), mask)
    # The outline: the letters grown by OUT (a square's worth, for square corners).
    grown = Image.new('L', (big, big), 0); r = OUT * k; steps = 8
    for i in range(-steps, steps + 1):
        for j in range(-steps, steps + 1):
            grown.paste(255, (0, 0), letter_mask(big, k, r * i / steps, r * j / steps))
    im.paste(Image.new('RGBA', (big, big), ORANGE + (255,)), (0, 0), grown)
    im.paste(Image.new('RGBA', (big, big), CREAM + (255,)), (0, 0), letter_mask(big, k))
    return im.resize((size,size), Image.LANCZOS)
cache = {}
def png(size):
    if size not in cache:
        b = io.BytesIO(); render(size).save(b, 'PNG'); cache[size] = b.getvalue()
    return cache[size]
open('icon.svg','w').write(svg())
open('icon.png','wb').write(png(1024))
# .ico with PNGs inside, 6 sizes
sizes = [16,32,48,64,128,256]; data = [png(z) for z in sizes]
out = struct.pack('<HHH',0,1,len(sizes)); off = 6 + 16*len(sizes)
for z,b in zip(sizes,data):
    out += struct.pack('<BBBBHHII', z%256, z%256, 0, 0, 1, 32, len(b), off); off += len(b)
open('icon.ico','wb').write(out + b''.join(data))
# .icns with PNGs inside
ents = [(b'icp4',16),(b'icp5',32),(b'icp6',64),(b'ic07',128),(b'ic08',256),(b'ic09',512),(b'ic10',1024),
        (b'ic11',32),(b'ic12',64),(b'ic13',256),(b'ic14',512)]
body = b''.join(t + struct.pack('>I', 8+len(p)) + p for t,p in ((t,png(z)) for t,z in ents))
open('icon.icns','wb').write(b'icns' + struct.pack('>I', 8+len(body)) + body)
print(svg())
