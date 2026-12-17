# ESP32 4.2" 电子纸智能桌面 · E-Paper Dashboard

> **v1.2.1**

> 一块 4.2 寸、400×300 的黑白电子纸，接在 ESP32 上，显示时间、日期、农历、节气、天气、空气质量、日出日落、每日英文、倒计时，右上角还有 50 张不同的大肥鱼表情包会随时间轮换。

固件支持：
- 开机自动开热点 + 自动连 Wi-Fi
- 网页配网（扫描附近 Wi-Fi 或手动输入 SSID/密码）
- 网页 OTA 升级（上传 `.bin` 即刷）
- 断电保存（时间/天气/日出日落等，开机秒出上次数据）
- 冒号每分钟翻转，每 30 分钟清一次残影
- 热点 15 分钟无操作自动关闭
- 网页监控：估算电流 / 累计耗电 / 屏幕刷新 / 内存 / 复位原因
- Debug 开关：热点常开、屏幕 AP 位显示 `debug`、自动记日志（8KB 环形缓冲，可下载）
- 天气坐标网页可改（默认 23.07, 109.58，Open-Meteo）
- 20 帧大肥鱼表情，每 30 分钟换一张
- 30 条英文每日一句
- 农历 / 24 节气（数据 2026–2030 年）
- 元旦、高考倒计时

---

## 实拍

![正面](docs/images/hardware-front.jpg)

![背面](docs/images/hardware-back.jpg)

## 硬件

| 项目 | 型号 / 说明 |
| --- | --- |
| 主控 | ESP32-WROOM-32（开发板即可，带 CP2102 USB 串口） |
| 屏幕 | 4.2 寸电子纸 400×300，FPC-194 排线 / GDEY042T81 兼容屏 |
| 控制器 | **SSD1619A**（不是 SSD1683！见 `docs/display-driver.md`） |
| 采样电阻开关 | 驱动板上的 0.47Ω / 3Ω 跳线，**保持 0.47Ω** |
| 供电 | USB 5V（也支持 4000mAh 电池，Wi-Fi 常开约 1.5–2 天） |

### 接线

| 屏幕引脚 | ESP32 GPIO |
| --- | --- |
| SCK | 18 |
| MOSI (SDA) | 23 |
| CS1 | 27 |
| DC | 17 |
| RST | 16 |
| BUSY | 26 |
| VCC | 3V3 |
| GND | GND |
| CS2 | 不接 |

## 编译与烧录

需要 Arduino CLI 1.x + ESP32 Arduino Core 4.0.0：

```bash
arduino-cli core install esp32:esp32@4.0.0
arduino-cli lib install "Adafruit GFX Library" "ArduinoJson"
```

```bash
arduino-cli compile --fqbn esp32:esp32:esp32 firmware/epd_dashboard
arduino-cli upload -p /dev/ttyUSB0 --fqbn esp32:esp32:esp32 firmware/epd_dashboard
```

如果串口没有权限：`sudo chmod 666 /dev/ttyUSB0`。
也可以直接刷 `release/epd_dashboard_v1.2.1.bin`：

```bash
esptool.py --chip esp32 --port /dev/ttyUSB0 write_flash 0x10000 release/epd_dashboard_v1.2.1.bin
```

详细步骤见 `docs/flashing.md`。

## 使用

1. 上电开机：热点 `EPD-Screen`（密码 `12345678`），空闲 **15 分钟**后自动关闭（开 Debug 后常开）。
2. 手机连热点，浏览器打开 `http://192.168.4.1`：
   - `/` → 上传固件（OTA）
   - `/wifi` → 扫描附近 Wi-Fi，选一个填密码保存并重启
   - `/monitor` → 监控 / Debug / 日志 / 天气坐标
   - `/about` → 固件与运行信息
3. Wi-Fi 连上后，天气每 15 分钟自动更新。
4. 断电重启后，屏幕先显示上次保存的数据，不再全是 `00` 和 `--`。

> 监控页的电流是按模块状态软件估算的（板子没有电流采样芯片），用来看耗电趋势。

## 仓库结构

```
firmware/epd_dashboard/    主固件（Arduino sketch）+ 驱动/字库/数据头文件
release/epd_dashboard_v1.2.1.bin  预编译固件（0x10000 烧录）
docs/                      详细文档（接线/烧录/网页/驱动笔记/字库/FAQ）
tools/                     生成字库、农历表、表情位图的 Python 脚本
examples/epd_verify/       SSD1619A 刷新验证程序
examples/epd_gray/         4 灰阶条带探测
examples/epd_gif/          4 灰阶 GIF 播放测试（含转换脚本）
examples/epaper_test/      早期 GxEPD2 点亮测试
```

## 文档

- [docs/wiring.md](docs/wiring.md) — 接线与硬件注意事项
- [docs/flashing.md](docs/flashing.md) — 编译、烧录、OTA 全流程
- [docs/web.md](docs/web.md) — 网页配网与固件上传
- [docs/display-driver.md](docs/display-driver.md) — SSD1619A 驱动笔记（LUT / 刷新时序 / 0x24-0x26）
- [docs/lunar-fonts.md](docs/lunar-fonts.md) — 农历节气数据与中文点阵字库生成
- [docs/faq.md](docs/faq.md) — 常见问题

## 性能数据（实测）

| 操作 | 耗时 |
| --- | --- |
| 开机 OTP 全刷（0xF7） | ~4.2 s |
| 快速刷新（70 字节 LUT, 0xC5, T1=10） | ~350 ms |
| 清残影刷新（T1=31） | ~800 ms |
| 16 灰阶一帧（15 pass） | ~3.4 s |
| 4 灰阶一帧（3 pass） | ~1.5 s |

## 许可

MIT，见 [LICENSE](LICENSE)。

字体点阵由 Noto Sans CJK 渲染而来（OFL 许可），大肥鱼表情素材仅供参考学习，版权归原作者。
