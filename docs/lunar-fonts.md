# 农历、节气与中文点阵字库

## 农历 / 节气数据

`firmware/epd_dashboard/lunar.h` 是 Python 预生成的查表数据，覆盖 **2026-01-01 ~ 2030-12-31**（1826 天）：

- `LUNAR_M[1826]`：农历月（1-12）
- `LUNAR_D[1826]`：农历日（1-30）
- `LUNAR_LEAP[1826]`：闰月标志
- `JQ_M[120]` / `JQ_D[120]` / `JQ_I[120]`：5 年 × 24 节气的月/日/序号

生成脚本：`tools/gen_lunar.py`

```bash
uv venv /tmp/lvenv --python 3.12
uv pip install --python /tmp/lvenv/bin/python lunardate sxtwl
/tmp/lvenv/bin/python tools/gen_lunar.py
```

节气序号（`JQ_I`）对应：
0 冬至、1 小寒、2 大寒、3 立春、4 雨水、5 惊蛰、6 春分、7 清明、8 谷雨、
9 立夏、10 小满、11 芒种、12 夏至、13 小暑、14 大暑、15 立秋、16 处暑、
17 白露、18 秋分、19 寒露、20 霜降、21 立冬、22 小雪、23 大雪。

固件里：
- `lunarIdx()`：用 `mktime()` 从 2026-01-01 12:00 算天数差，直接索引表。
- `jieqiName()`：在当年 24 个节气里找第一个 ≥ 今天的，返回名字（当天有节气就返回当天）。

## 中文点阵字库

两套字库，`drawCN()` / `cnW()` 都会先查 `CNWORDS` 再查 `CN2WORDS`：

| 文件 | 词数 | 内容 |
| --- | --- | --- |
| `cnfont.h` | 43 | 界面基础词：星期、天气、湿度、温度、农历、距离、倒计时等 |
| `cnfont2.h` | 68 | 农历月份（正月…腊月）、初一…三十、闰、节气、24 节气名 |

字模结构：

```c
typedef struct {
  const char* utf8;
  uint8_t w, h;   // 宽、高（像素）
  uint8_t rb;     // 每行字节数 (w+7)/8
  const unsigned char* bmp; // 1=黑，0=白，MSB 在前
} CNWord;
```

`tools/gen_cnfont2.py` 用 **Noto Sans CJK Bold 22px** 渲染。
粗体的密度（黑像素占比）约 0.40，和 `cnfont.h` 里已有的中文一致（约 0.41~0.49），
所以农历和节气看起来不会比别的中文字细。

```bash
python3 tools/gen_cnfont2.py /usr/share/fonts/noto-cjk/NotoSansCJK-Bold.ttc
```

## 大号数字与大肥鱼

- `bigfont.h`：52 像素级数字位图（0-9、冒号、点等），时间用居中大字绘制。
  冒号高度 27，居中在 40 像素行高里（`drawBig` 里做了 dy 补偿）。
- `fishy.h`：20 帧 92×92 1-bit 表情位图，按每 30 分钟一换（`(hour*2 + min/30) % 20`），
  来源 GIF 帧用 20% 分位阈值提取最深的线条，白底为主。
  `tools/gen_fishy.py <gif>` 可重新生成。
