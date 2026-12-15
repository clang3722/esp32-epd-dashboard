#!/usr/bin/env python3
# 用法: python3 gif_to_header.py <gif路径> [输出header]
# 输出 400x300 1bit 帧数据（白=1 黑=0，与 canvas 一致），最多 60 帧
import sys, os
from PIL import Image, ImageOps

W, H = 400, 300
src = sys.argv[1]
dst = sys.argv[2] if len(sys.argv) > 2 else os.path.join(os.path.dirname(__file__), 'gif_frames.h')

im = Image.open(src)
nframes = getattr(im, 'n_frames', 1)
frames = []
durs = []
for i in range(nframes):
    im.seek(i)
    try:
        fr = im.convert('L')
    except Exception:
        break
    # 居中裁切到 4:3
    w, h = fr.size
    r = W / H
    if w / h > r:
        nw = int(h * r); fr = fr.crop(((w - nw)//2, 0, (w - nw)//2 + nw, h))
    else:
        nh = int(w / r); fr = fr.crop((0, (h - nh)//2, w, (h - nh)//2 + nh))
    fr = fr.resize((W, H), Image.LANCZOS)
    # 白=1 黑=0
    bw = fr.point(lambda p: 1 if p >= 128 else 0)
    out = bytearray()
    px = bw.load()
    for y in range(H):
        for bx in range((W + 7)//8):
            b = 0
            for bit in range(8):
                x = bx*8 + bit
                if x < W and px[x, y]:
                    b |= 0x80 >> bit
            out.append(b)
    frames.append(bytes(out))
    durs.append(im.info.get('duration', 100))
    if len(frames) >= 60:
        break

with open(dst, 'w') as f:
    f.write('#ifndef GIF_FRAMES_H\n#define GIF_FRAMES_H\n')
    f.write('#define GIF_W 400\n#define GIF_H 300\n')
    f.write('#define GIF_FRAME_BYTES 15000\n')
    f.write('#define GIF_NFRAMES %d\n' % len(frames))
    for i, fr in enumerate(frames):
        f.write('const unsigned char gif_frame_%d[%d] = {\n' % (i, len(fr)))
        for j in range(0, len(fr), 20):
            f.write('  ' + ','.join('0x%02x' % x for x in fr[j:j+20]) + ',\n')
        f.write('};\n')
    f.write('const unsigned char* const gif_frames[] = {%s};\n' % ','.join('gif_frame_%d' % i for i in range(len(frames))))
    f.write('const uint16_t gif_durations[] = {%s};\n' % ','.join(str(d) for d in durs))
    f.write('#endif\n')
print('frames:', len(frames), 'durations:', durs[:10], '...' if len(durs) > 10 else '')
