#!/usr/bin/env python3
"""生成大肥鱼小表情位图 fishy.h（40 帧 92x92 1bit，白底为主、黑像素约 20%）
用法: python3 gen_fishy.py <gif路径> [输出文件]
"""
import sys, os
from PIL import Image

SRC = sys.argv[1] if len(sys.argv) > 1 else '大肥鱼.gif'
OUT = sys.argv[2] if len(sys.argv) > 2 else os.path.join(os.path.dirname(__file__), '..', 'firmware', 'epd_dashboard', 'fishy.h')
im = Image.open(SRC)
n = getattr(im, 'n_frames', 1)
N = 40; W = H = 92
picks = [round(i * (n - 1) / (N - 1)) for i in range(N)]
out = ['#ifndef FISHY_H', '#define FISHY_H', f'#define FISHY_N {N}', '#define FISHY_W 92', '#define FISHY_H 92']
for k, fi in enumerate(picks):
    im.seek(fi)
    fr = im.convert('L').resize((W, H), Image.LANCZOS)
    px = fr.load()
    vals = sorted(px[x, y] for y in range(H) for x in range(W))
    T = vals[int(len(vals) * 0.20)]
    data = bytearray()
    for y in range(H):
        for bx in range((W + 7) // 8):
            b = 0
            for bit in range(8):
                x = bx * 8 + bit
                if x < W and px[x, y] <= T: b |= 0x80 >> bit
            data.append(b)
    out.append(f'const unsigned char fishy_{k}[{len(data)}] = {{')
    for i in range(0, len(data), 20):
        out.append('  ' + ','.join('0x%02x' % v for v in data[i:i+20]) + ',')
    out.append('};')
out.append('const unsigned char* const fishy_imgs[] = {' + ','.join(f'fishy_{k}' for k in range(N)) + '};')
out.append('#endif')
open(OUT, 'w').write('\n'.join(out) + '\n')
print('wrote', OUT, 'frames:', N)
