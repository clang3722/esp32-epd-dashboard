#!/usr/bin/env python3
"""生成多表情包轮换位图 fishy.h（92x92 1bit，白底为主、黑像素约 20%）
素材：多张不同的表情包（GIF 抽帧 + 静态表情图），轮询交错排列，屏幕每 30 分钟换一张。
用法: python3 gen_fishy.py [输出文件]
素材路径按本机 QQ 表情目录配置，换素材改 SRC 列表即可。
"""
import os, sys
from PIL import Image

HOME = os.path.expanduser('~')
SO = os.path.join(HOME, 'qq-workspace/sticker_out/')
RT = os.path.join(HOME, 'qq-workspace/media/rt/')
FISHY = os.path.join(HOME, '.dsh/nekowhale-stickers/packs/大肥鱼/EX78_猫之矢.gif')
OUT = sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(__file__), '..', 'firmware', 'epd_dashboard', 'fishy.h')
W = H = 92

# (素材路径, 取帧): int n=均匀取 n 帧（1=首帧）; list=指定帧号
SRC = [
    (FISHY, [0, 6, 11, 17, 22, 28, 33, 39]),  # 大肥鱼 GIF
    (RT + '998a9eaaa44d.gif', [0, 4]),    # 白描红眼小人
    (RT + 'power5_sticker.gif', [0, 4]),  # 蓝发小人
    (SO + 's27.gif', [0, 1, 2, 3]),       # 椅子狗（是！哥们）
    (SO + 's2.png', 1),
    (SO + 's4.png', 1),
    (SO + 's6.png', 1),
    (SO + 's8.jpg', 1),
    (SO + 's12.jpg', 1),
    (SO + 's14.png', 1),
    (SO + 's17.gif', 1),
    (SO + 's21.gif', 1),
    (SO + 's25.png', 1),
    (SO + 's26.png', 1),
    (SO + '死鱼眼.jpg', 1),
    (SO + '微笑.jpg', 1),
    (SO + '嫌弃.jpg', 1),
    (SO + '开心猫.jpg', 1),
    (SO + '哇哦.jpg', 1),
    (SO + '发懵.jpg', 1),
    (SO + '乖巧.jpg', 1),
    (SO + '别重写.jpg', 1),
    (SO + '查到了.jpg', 1),
    (SO + '行吧.jpg', 1),
    (SO + '不高兴.jpg', 1),
    (SO + '壁纸好了.jpg', 1),
    (SO + '难用.png', 1),
    (SO + '嫌弃2.jpg', 1),
    (SO + '登录过期.jpg', 1),
    (SO + '裁好了.jpg', 1),
    (SO + '无奈.jpg', 1),
]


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
    T = vals[int(len(vals) * 0.20)]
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


groups = []
for path, spec in SRC:
    im = Image.open(path)
    n = getattr(im, 'n_frames', 1)
    if isinstance(spec, int):
        if spec == 1:
            idxs = [0]
        elif n > 1:
            idxs = [round(i * (n - 1) / (spec - 1)) for i in range(spec)]
        else:
            idxs = [0] * spec
    else:
        idxs = [min(fi, n - 1) for fi in spec]
    frames = []
    for fi in idxs:
        im.seek(fi)
        fr = im.convert('RGBA')
        bg = Image.new('RGB', fr.size, 'white')
        bg.paste(fr, mask=fr.getchannel('A'))
        frames.append(to_bits(bg))
    groups.append(frames)

# 轮询交错：每连续几十个时段里尽量都是不同表情
seq = []
r = 0
while True:
    added = False
    for g in groups:
        if r < len(g):
            seq.append(g[r])
            added = True
    if not added:
        break
    r += 1

N = len(seq)
out = ['#ifndef FISHY_H', '#define FISHY_H', f'#define FISHY_N {N}', f'#define FISHY_W {W}', f'#define FISHY_H {H}']
for k, data in enumerate(seq):
    out.append(f'const unsigned char fishy_{k}[{len(data)}] = {{')
    for i in range(0, len(data), 20):
        out.append('  ' + ','.join('0x%02x' % v for v in data[i:i + 20]) + ',')
    out.append('};')
out.append('const unsigned char* const fishy_imgs[] = {' + ','.join(f'fishy_{k}' for k in range(N)) + '};')
out.append('#endif')
open(OUT, 'w').write('\n'.join(out) + '\n')
print('wrote', OUT, 'frames:', N, 'sources:', len(groups))
