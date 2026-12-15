# SSD1619A 驱动笔记

## 芯片识别

4.2 寸 400×300 FPC-194 / GDEY042T81 兼容屏的控制器是 **SSD1619A**，不是 SSD1683。
验证方法：

| 特征 | SSD1619A（本屏） | SSD1683 |
| --- | --- | --- |
| LUT 长度 | **70 字节** | 227 字节 |
| 自定义 LUT 模式位 | **0xC5** | 0xDC |
| OTP 全刷 | 0xF7 | 0xF7 |

用 SSD1683 的 227 字节 LUT 或 0xDC 模式位，屏幕不会更新。
用 70 字节 LUT + 0xC5 正常工作，就是 SSD1619A。

## 0x24 / 0x26 两个 RAM

- **0x24**：当前帧数据（Write RAM）。
- **0x26**：官方手册叫 **Write RED RAM**（三色屏的红通道）。
  在本项目这种黑白屏上，0x26 被当作 **上一帧 / 差分基准** 使用。
  这不是手册里的“Previous RAM”命名（手册里 0x26 是 RED RAM），
  但在 70 字节 LUT 的差分机制里它的实际作用就是提供对比参考：

  - 全刷前把 0x26 清成全白（0xFF），制造“旧=全白”的基准。
  - 写入 0x24 新内容后刷新，控制器按 (旧, 新) 状态查 LUT：
    - WW 白→白：0x80 (VSL 驱动白)
    - BW 黑→白：0x80
    - WB 白→黑：0x40 (VSH1 驱动黑)
    - BB 黑→黑：0x00 (不驱动)

## 70 字节 LUT

```
bytes  0..34 : 5 planes × 7 bytes (VCOM, WW, BW, WB, BB)
bytes 35..69 : 7 phases × 5 bytes (T1, T2, T3, T4, Repeat)
```

每个 plane 的首字节是电压：0x00=VSS，0x40=VSH1(黑)，0x80=VSL(白)。
推荐值：VCOM=0x40, WW=0x80, BW=0x80, WB=0x40, BB=0x00。

- 快速刷新 LUT：T1 = 0x0A（10 帧），实测约 237~350 ms
- 清残影 LUT：T1 = 0x1F（31 帧），实测约 806 ms
- OTP 标准全刷 0xF7：约 3.2–4.2 s

## 初始化命令（本固件 `epd1619a.h`）

```
0x12 SWRESET
0x01 0x2B 0x01 0x00   Driver Output（300 行）
0x3C 0x01             Border
0x18 0x80             内部温度传感器
0x11 0x03             RAM Entry Mode（X+ Y+）
```

刷新流程（0xC5 快速）：

```
0x32 写 70 字节 LUT
0x3A 0x1A   0x3B 0x0B
0x44 0x00 0x31 / 0x45 0x00 0x00 0x2B 0x01 / 0x4E 0x00 / 0x4F 0x00 0x00
0x24 写当前帧 15000 字节
0x26 写全白基准 15000 字节
0x22 0xC5
0x20
等 BUSY 变低
0x02 Power Off
```

## Power Off 必须保留

每次刷新后发 `0x02` 关闭驱动电压源，约 81 ms。
跳过会导致断电花屏（竖线、噪点）。

## 实测耗时

| 操作 | 时间 |
| --- | --- |
| 开机 OTP 全刷（0xF7） | 4261 ms |
| 快速刷新（0xC5, T1=10） | busy 337 ms / 总 350 ms |
| 清残影（T1=31） | busy 806 ms / 总 819 ms |
| 16 灰阶一帧（15 pass） | 约 3.4 s |
| 4 灰阶一帧（3 pass） | 约 1.5 s |

验证程序见 `examples/epd_verify`、`examples/epd_gray`、`examples/epd_gif`。

## 灰阶

SSD1619A 支持 16 级“模拟灰阶”，做法是 15 次累计驱动（pass）：
每次把 `darkness >= threshold` 的像素写进 0x24 并刷新一次，15 次后形成 16 级灰度。
4 灰阶只用 3 个 pass。参考 `epd1619a_gray.h`（来自 createskyblue/ssd1619a-epd 的序列）。

## 帧缓冲极性（实测）

本面板实测 RAM 位与颜色的关系是：**1 = 黑，0 = 白**（与常见预期相反）。
因此固件在写 0x24 前对整个 canvas 取反（`epdWriteInv`），0x26 基准保持 0xFF，
最终显示为白底黑字。
