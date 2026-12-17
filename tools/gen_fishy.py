#!/usr/bin/env python3
"""生成大肥鱼表情包位图 fishy.h（每张表情取 1 帧，92x92 1bit）
素材目录: ~/qq-workspace/大肥鱼表情包/*.gif（按文件名排序轮换，一张一个表情）
用法: python3 gen_fishy.py [输出文件]
默认取 GIF 中间帧，PICK 里可按文件名指定帧号。
"""
import os, sys
from PIL import Image

SO = os.path.expanduser('~/qq-workspace/大肥鱼表情包')
OUT = sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(__file__), '..', 'firmware', 'epd_dashboard', 'fishy.h')
W = H = 92
PCT = 0.30
PICK = {
    '10_灵光一闪.gif': 6,
    '37_鬼点子生成.gif': 0,
    '46_禁止XX.gif': 4,
}


def to_bits(im):
    w, h = im.size
    if w != h:
        s = max(w, h)
        sq = Image.new('RGB', (s, s), 'white')
        sq.paste(im, ((s - w) // 2, (s - h) // 2))
        im = sq
    fr = im.resize((W, H), Image.LANCZOS).convert('L')
    px = fr.load()
    vals = sorted(px[x, y] for y in range(H) for x in range(W))
    T = vals[int(len(vals) * PCT)]
    data = bytearray()
    for y in range(H):
        for bx in range((W + 7) // 8):
            b = 0
            for bit in range(8):
                x = bx * 8 + bit
                if x < W and px[x, y] <= T:
                    b |= 0x80 >> bit
            data.append(b)
    return bytes(data)


files = sorted(f for f in os.listdir(SO) if f.lower().endswith('.gif'))
seq = []
for f in files:
    im = Image.open(os.path.join(SO, f))
    n = getattr(im, 'n_frames', 1)
    fi = min(PICK.get(f, n // 2), n - 1)
    im.seek(fi)
    fr = im.convert('RGBA')
    bg = Image.new('RGB', fr.size, 'white')
    bg.paste(fr, mask=fr.getchannel('A'))
    seq.append((f, fi, to_bits(bg)))

N = len(seq)
out = ['#ifndef FISHY_H', '#define FISHY_H', f'#define FISHY_N {N}', f'#define FISHY_W {W}', f'#define FISHY_H {H}']
for k, (_, _, data) in enumerate(seq):
    out.append(f'const unsigned char fishy_{k}[{len(data)}] = {{')
    for i in range(0, len(data), 20):
        out.append('  ' + ','.join('0x%02x' % v for v in data[i:i + 20]) + ',')
    out.append('};')
out.append('const unsigned char* const fishy_imgs[] = {' + ','.join(f'fishy_{k}' for k in range(N)) + '};')
out.append('#endif')
open(OUT, 'w').write('\n'.join(out) + '\n')
print('wrote', OUT, 'frames:', N)
for k, (f, fi, _) in enumerate(seq):
    print(f'{k}: {f} @ {fi}')
