# make.py: writes data.h, the intro's texture (ARQPSX and "Open BIOS", 4-bit, 16 greys) and its
# waveforms (SPU ADPCM loops).
# Needs Pillow and the arqulators submodule's Chakra Petch Bold.
import math, os
from PIL import Image, ImageDraw, ImageFont

here = os.path.dirname(os.path.abspath(__file__))
text, gap, cap, least = 'ARQPSX', 6, 7, 4
nudge = (-1, -1, -1, -1, 0)  # each pair's pixels more or less than that, by eye

# Spaced by eye: the white between each letter and the one before, row by row over the letters' height
# (rows as wide as cap or wider counted as cap, so an open side like A's doesn't count for all of its
# width), comes to the same on average for every pair: what R-M and M-P have gap pixels apart at their
# closest. No two letters come closer than least pixels.
def glyph(font, ch):
    m = Image.new('L', (200, 200), 0)
    ImageDraw.Draw(m).text((50, 50), ch, font=font, fill=255)
    box = m.getbbox()
    return m.crop((box[0], 0, box[2], 200))

def edges(g):
    rows = {y: [x for x in range(g.width) if g.getpixel((x, y)) >= 17] for y in range(g.height)}
    return {y: xs[0] for y, xs in rows.items() if xs}, {y: xs[-1] for y, xs in rows.items() if xs}

def white(prev, nxt, pos, band):
    (px, pright), nleft = prev, nxt
    total = 0
    for y in band:
        if y in pright and y in nleft:
            total += min(cap, pos + nleft[y] - (px + pright[y]) - 1)
        else:
            total += cap
    return total / len(band)

def closest(prev, nleft, pos):
    px, pright = prev
    return min(pos + nleft[y] - (px + max(pright.get(z, -10 ** 6) for z in (y - 1, y, y + 1))) - 1 for y in nleft)

def layout(font):
    glyphs = [glyph(font, ch) for ch in text]
    sides = [edges(g) for g in glyphs]
    band = sorted(set(y for left, _ in sides for y in left))
    # (the white R-M and M-P have at the closest gap: the one every pair gets)
    def atGap(i):
        prev = (0, sides[i - 1][1])
        pos = 0
        while closest(prev, sides[i][0], pos) < gap:
            pos += 1
        return white(prev, sides[i][0], pos, band)
    target = (atGap(2) + atGap(3)) / 2
    placed, prev = [], None
    for i, g in enumerate(glyphs):
        pos = 0
        if prev:
            pos = prev[0] - 200
            while white(prev, sides[i][0], pos, band) < target or closest(prev, sides[i][0], pos) < least:
                pos += 1
            pos += nudge[i - 1]
        placed.append((g, pos))
        prev = (pos, sides[i][1])
    return placed, max(pos + g.width for g, pos in placed)

size = 70
while True:
    font = ImageFont.truetype(os.path.join(here, '../../arqulators/app/fonts/ChakraPetch-Bold.ttf'), size)
    placed, width = layout(font)
    if width <= 252:
        break
    size -= 1
canvas = Image.new('L', (width, 200), 0)
for g, pos in placed:
    canvas.paste(Image.composite(g, canvas.crop((pos, 0, pos + g.width, 200)), g), (pos, 0))
logo = canvas.crop(canvas.getbbox())
# (ARM and PSX meet between M and P)
(m, mpos), (_, ppos) = placed[2], placed[3]
split = (mpos + m.width + ppos) // 2 - canvas.getbbox()[0]
w, h = logo.size
w4 = (w + 7) & ~7
texels = [[(logo.getpixel((x, y)) * 15 + 127) // 255 if x < w else 0 for x in range(w4)] for y in range(h)]

# "Open BIOS", drawn on the pixel grid (as arqGBA's splash has it), below the logo.
SUBTITLE = """
..#######..............................................########.....###....#######......#######..
.#########.............................................#########....###...#########....#########.
###########............................................##########...###..###########..###########
###.....###............................................###....###...###..###.....###..###.....###
###.....###..###.####......######....###.####..........###....###...###..###.....###..###.....###
###.....###..#########....########...#########.........###....###...###..###.....###..###........
###.....###..##########..##########..##########........#########....###..###.....###..#########..
###.....###..###....###..###....###..###....###........##########...###..###.....###...#########.
###.....###..###....###..##########..###....###........###########..###..###.....###....#########
###.....###..###....###..##########..###....###........###.....###..###..###.....###..........###
###.....###..###....###..##########..###....###........###.....###..###..###.....###..###.....###
###.....###..###....###..###.........###....###........###.....###..###..###.....###..###.....###
###########..##########..##########..###....###........###########..###..###########..###########
.#########...#########....#########..###....###........##########...###...#########....#########.
..#######....###.####......########..###....###........#########....###....#######......#######..
.............###.................................................................................
.............###.................................................................................
.............###.................................................................................
.............###.................................................................................
.............###.................................................................................
"""
# At 1.5 times: 3 times, every pixel a 3x3 block, then halved by averaging each 2x2.
grid = SUBTITLE.strip('\n').split('\n')
big = Image.new('L', (len(grid[0]) * 3, len(grid) * 3), 0)
for y, row in enumerate(grid):
    for x, c in enumerate(row):
        if c == '#':
            big.paste(255, (x * 3, y * 3, x * 3 + 3, y * 3 + 3))
small = big.reduce(2)
sub_y, sub_w, sub_h = (h + 7) & ~7, small.size[0], small.size[1]
texels += [[0] * w4 for _ in range(sub_y - h)]
texels += [[(small.getpixel((x, y)) * 15 + 127) // 255 if x < sub_w else 0 for x in range(w4)] for y in range(sub_h)]

# One cycle of each wave, 224 samples (8 ADPCM blocks): 196.875 Hz at pitch 1000h.
N = 224
def wave(harmonics):
    s = [sum(a * math.sin(2 * math.pi * k * i / N) for k, a in harmonics) for i in range(N)]
    peak = max(abs(v) for v in s)
    return [round(v / peak * 30000) for v in s]
waves = [wave([(1, 1)]), wave([(1, 1), (2, 0.35), (3, 0.15), (4, 0.05)]),
         wave([(1, 1), (2, 0.5), (3, 0.33), (4, 0.25), (5, 0.2), (6, 0.12)]),
         wave([(k, 1 / k) for k in range(1, 13)])]

FILTERS = [(0, 0), (60, 0), (115, -52), (98, -55), (122, -60)]
def adpcm(samples):
    out, h1, h2 = [], samples[-1], samples[-2]  # (a loop: the cycle's end comes before its start)
    blocks = len(samples) // 28
    for b in range(blocks):
        block = samples[b * 28:(b + 1) * 28]
        best = None
        for f, (k1, k2) in enumerate(FILTERS):
            for shift in range(13):
                p1, p2, err, nib = h1, h2, 0, []
                for s in block:
                    pred = (p1 * k1 + p2 * k2 + 32) >> 6
                    n = max(-8, min(7, round((s - pred) / (1 << (12 - shift)) if shift <= 12 else 0)))
                    v = max(-32768, min(32767, ((n << 12) >> shift) + pred))
                    err += (v - s) ** 2
                    nib.append(n & 15)
                    p2, p1 = p1, v
                if best is None or err < best[0]:
                    best = (err, f, shift, nib, p1, p2)
        _, f, shift, nib, h1, h2 = best
        flags = 4 if b == 0 else 3 if b == blocks - 1 else 0
        out += [f << 4 | shift, flags] + [nib[i] | nib[i + 1] << 4 for i in range(0, 28, 2)]
    return out

lines = ['// Generated by intro/make.py. Don\'t edit.', '',
         '#define LOGO_W %d' % w4, '#define LOGO_H %d' % h, '#define LOGO_INK %d' % w, '#define LOGO_SPLIT %d' % split,
         '#define SUB_Y %d' % sub_y, '#define SUB_W %d' % sub_w, '#define SUB_H %d' % sub_h,
         '#define TEXTURE_H %d' % len(texels), '',
         'static const uint16_t logoTexture[LOGO_W * TEXTURE_H / 4] = {']
words = []
for row in texels:
    for x in range(0, w4, 4):
        words.append(row[x] | row[x + 1] << 4 | row[x + 2] << 8 | row[x + 3] << 12)
for i in range(0, len(words), 12):
    lines.append('\t' + ', '.join('0x%04x' % v for v in words[i:i + 12]) + ',')
lines += ['};', '', 'static const uint8_t introWaves[%d][128] = {' % len(waves)]
for wv in waves:
    data = adpcm(wv)
    lines.append('\t{')
    for i in range(0, 128, 16):
        lines.append('\t\t' + ', '.join('0x%02x' % v for v in data[i:i + 16]) + ',')
    lines.append('\t},')
lines.append('};')

# Pitches and levels go as base-2 logarithms in 1/256ths (pitch 1000h = 3072): 2^(x/256) for x 0-255, x 4096.
lines += ['', 'static const uint16_t exp2Table[256] = {']
e = [round(4096 * 2 ** (i / 256)) for i in range(256)]
for i in range(0, 256, 16):
    lines.append('\t' + ', '.join('%d' % v for v in e[i:i + 16]) + ',')
lines.append('};')
# Notes (Hz) as such pitches: the cycle of 224 samples is 196.875 Hz at pitch 1000h.
def note(hz): return round(256 * math.log2(hz * 4096 / 196.875))
notes = {'C1': 32.703, 'C2': 65.406, 'C2_UP': 65.80, 'G2': 97.999, 'C3': 130.81, 'E3': 164.81, 'G3': 196.0,
         'C4': 261.63, 'C4_UP': 262.94, 'E4': 329.63, 'G4': 392.0, 'C5': 523.25, 'F4S': 369.99, 'B4': 493.88}
lines.append('')
lines += ['#define NOTE_%s %d' % (k, note(v)) for k, v in notes.items()]
# The cluster the chord comes out of: 12 pitches spread over 140-260 Hz, in an order that isn't the chord's.
cluster = [140 * (260 / 140) ** (((i * 7) % 12) / 11) for i in range(12)]
lines.append('#define CLUSTER { %s }' % ', '.join(str(note(hz)) for hz in cluster))

# The two triangles behind the letters, as they end up: 3-4-5 ones, one the other turned half way round
# the middle of the letters, tilted so that their short sides run along the diagonals (3 and 4 times
# `unit` each way) and their long side rises 1 in 7, every corner on a pixel. A's corner between its
# 3 and 5 sides is at `corner`, inside B, and B's inside A, so they overlap in a parallelogram (the
# band) about as high as the letters. In 1/16ths of a pixel from the middle.
unit, corner, swing = 28, (79, 11), 22
shapeA = [corner, (corner[0] - 3 * unit, corner[1] - 3 * unit), (corner[0] - 7 * unit, corner[1] + unit)]
shapeB = [(-x, -y) for x, y in shapeA]
along = (corner[0] - corner[1]) // 4  # (the band's long side is 7, -1 times this)
assert (corner[0] - corner[1]) % 4 == 0
band = [shapeB[0], (shapeB[0][0] + 7 * along, shapeB[0][1] - along), (corner[0] - 7 * along, corner[1] + along), corner]
for name, points in (('shapeA', shapeA), ('shapeB', shapeB), ('shapeBand', band)):
    lines += ['', 'static const int16_t %s[%d][2] = { %s };' % (name, len(points), ', '.join(
        '{ %d, %d }' % (x * 16, y * 16) for x, y in points))]
# A turn of SHAPE_SWING degrees in 128 steps: each step's cosine and sine, x 16384.
lines += ['', '#define SHAPE_SWING %d' % swing, 'static const int16_t shapeTurn[129][2] = {']
for i in range(0, 129, 6):
    lines.append('\t' + ', '.join('{ %d, %d }' % (round(16384 * math.cos(math.radians(swing * j / 128))),
                 round(16384 * math.sin(math.radians(swing * j / 128)))) for j in range(i, min(i + 6, 129))) + ',')
lines.append('};')
open(os.path.join(here, 'data.h'), 'w').write('\n'.join(lines) + '\n')
print('logo %dx%d, size %d' % (w, h, size))
