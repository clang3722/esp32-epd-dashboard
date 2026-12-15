# 常见问题

## 屏幕全黑 / 全白 / 什么都没有

1. 确认控制器是 SSD1619A：用 70 字节 LUT + 0xC5。SSD1683 的 227 字节 LUT 和 0xDC 不工作。
2. 确认 BUSY 极性 HIGH=忙，CS/DC/RST 接线正确。
3. 本固件写缓冲前做了整体取反（实测面板 1=黑），0x26 基准保持 0xFF。
   如果你自己改驱动，注意这个极性。

## 为什么显示是黑底白字，反过来不行

本面板的 RAM 位是 1=黑，0=白（和常见预期相反）。
固件在写 0x24 前把 canvas 整体取反（`epdWriteInv`），0x26 基准写 0xFF，
结果就是白底黑字。只改 0x24 或只改 0x26 都会得到黑底白字。

## 右上角出现奇怪的 m

那是热点倒计时 `AP 15m` 的字被 GFX 自动换行到下一行了。
固件里 `canvas.setTextWrap(false)` 已经关掉自动换行。

## 热点打不开 / 连上热点网页打不开

- 热点 5 分钟后自动关闭，断电重启重开。
- 热点开着但网页打不开：确认固件里 `server.handleClient()` 的条件是
  `if (wifiOk || apOn)`，不能只在 `wifiOk` 时调用（STA 没连上时 AP 也会没人响应）。

## Wi-Fi 连不上

- 打开 `http://192.168.4.1/wifi` 重新选网络/填密码；
- 或者改固件里 `WIFI_LIST` 备用列表；
- NVS 里保存的 ssid 会优先尝试，然后才是 `WIFI_LIST`。

## 灰阶 GIF 很慢

16 灰阶要 15 个 pass（约 3.4 s/帧），4 灰阶 3 个 pass（约 1.5 s/帧）。
电子纸刷新物理极限就是这样，不是固件的锅。

## 农历不显示了

数据只做到 2030 年，超过这个年份就不会显示农历（节气表同样）。

## 大肥鱼变成了纯色块

`fishy.h` 是 20% 分位阈值提取的线条位图，如果换了图片可能太黑或太白。
用 `tools/gen_fishy.py` 重新生成，并调整分位数。

## 烧录失败

- `/dev/ttyUSB0` 权限：`sudo chmod 666 /dev/ttyUSB0`
- `arduino-cli upload` 失败时改用 esptool 直接写 `release/epd_dashboard_v1.0.1.bin` 到 `0x10000`
- 确保烧的是 app bin，不是 `merged.bin`
