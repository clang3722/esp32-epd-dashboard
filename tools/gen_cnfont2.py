#!/usr/bin/env python3
"""生成农历/节气扩展中文字模 cnfont2.h
用法: python3 gen_cnfont2.py <NotoSansCJK-Bold.ttc> [输出文件]
字体: Noto Sans CJK Bold 22px（与主字库笔画粗细一致）
"""
import sys, os
from PIL import Image, ImageDraw, ImageFont

FONT = sys.argv[1] if len(sys.argv) > 1 else '/usr/share/fonts/noto-cjk/NotoSansCJK-Bold.ttc'
OUT = sys.argv[2] if len(sys.argv) > 2 else os.path.join(os.path.dirname(__file__), '..', 'firmware', 'epd_dashboard', 'cnfont2.h')
font = ImageFont.truetype(FONT, 22)

days = ["初一","初二","初三","初四","初五","初六","初七","初八","初九","初十"]
for d in range(11, 20): days.append("十" + "一二三四五六七八九"[d-11])
days.append("二十")
for d in range(21, 30): days.append("廿" + "一二三四五六七八九"[d-21])
days.append("三十")
months = ["正月","二月","三月","四月","五月","六月","七月","八月","九月","十月","冬月","腊月"]
jq = ["立春","雨水","惊蛰","春分","清明","谷雨","立夏","小满","芒种","夏至","小暑","大暑",
      "立秋","处暑","白露","秋分","寒露","霜降","立冬","小雪","大雪","冬至","小寒","大寒"]
words = months + days + ["闰", "节气"] + jq

def render(text):
    W = len(text) * 26 + 16
    img = Image.new('1', (W, 40), 0)
    d = ImageDraw.Draw(img)
    d.text((0, 0), text, font=font, fill=1)
    bbox = img.getbbox() or (0, 0, 1, 1)
    img = img.crop(bbox)
    w, h = img.size
    rb = (w + 7) // 8
    data = bytearray()
    px = img.load()
    for y in range(h):
        for bx in range(rb):
            b = 0
            for bit in range(8):
                x = bx * 8 + bit
                if x < w and px[x, y]:
                    b |= 0x80 >> bit
            data.append(b)
    return w, h, rb, bytes(data)

out = ['#ifndef CNFONT2_H', '#define CNFONT2_H']
rows = []
for i, t in enumerate(words):
    w, h, rb, data = render(t)
    out.append(f'const unsigned char cn2_{i}[] = {{')
    for j in range(0, len(data), 20):
        out.append('  ' + ','.join('0x%02x' % b for b in data[j:j+20]) + ',')
    out.append('};')
    rows.append((t, w, h, rb, i))
out.append('static const CNWord CN2WORDS[] = {')
for t, w, h, rb, i in rows:
    out.append(f'  {{"{t}", {w}, {h}, {rb}, cn2_{i}}},')
out.append('};')
out.append(f'#define CN2WORD_N {len(rows)}')
out.append('#endif')
open(OUT, 'w').write('\n'.join(out) + '\n')
print('wrote', OUT, 'words:', len(rows))
