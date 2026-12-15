# 编译与烧录教程

## 1. 准备环境

### Arduino CLI（推荐）

```bash
# 安装 ESP32 core 4.0.0
arduino-cli core install esp32:esp32@4.0.0

# 安装依赖库
arduino-cli lib install "Adafruit GFX Library" "ArduinoJson"
```

### Arduino IDE

1. 开发板管理器安装 **esp32 by Espressif Systems 4.0.0**。
2. 库管理器安装 **Adafruit GFX Library**、**ArduinoJson**（7.x）。
3. 打开 `firmware/epd_dashboard/epd_dashboard.ino`，开发板选 `ESP32 Dev Module`。

## 2. 编译

```bash
cd firmware/epd_dashboard
arduino-cli compile --fqbn esp32:esp32:esp32 .
```

正常输出 `Sketch uses ~1227 KB`（占 1.3 MB flash 上限的 93% 左右）。

## 3. 烧录（USB）

插上 ESP32 的 USB，确认串口：

```bash
ls /dev/ttyUSB*
sudo chmod 666 /dev/ttyUSB0
arduino-cli upload -p /dev/ttyUSB0 --fqbn esp32:esp32:esp32 .
```

### 直接用预编译 bin（esptool）

仓库里的 `release/epd_dashboard_v1.0.1.bin` 是 app 分区镜像，刷到 `0x10000`：

```bash
esptool.py --chip esp32 --port /dev/ttyUSB0 --baud 460800 \
  write_flash 0x10000 release/epd_dashboard_v1.0.1.bin
```

## 4. 网页 OTA

1. 给设备上电，热点 `EPD-Screen` 会出现 **5 分钟**。
2. 手机/电脑连热点（密码 `12345678`）。
3. 打开 `http://192.168.4.1/`，选择 `*.bin` 上传，设备自动重启。
4. 上传的必须是 Arduino 编译出的 app bin（`epd_dashboard.ino.bin` / `release/epd_dashboard_v1.0.1.bin`），不是 merged.bin。
5. 如果 5 分钟热点关了，断电重启会重新打开热点。

## 5. 串口日志

固件 115200 波特率输出启动日志：

```
EPD1619A init done
AP IP 192.168.4.1
wifi try Mi10
wifi try 创客空间
w http 200
air http 200
screen 4295 ms
```

`assert`/`Rebooting` 应该为 0。

## 6. 烧录失败排查

| 现象 | 解决 |
| --- | --- |
| `Permission denied` | `sudo chmod 666 /dev/ttyUSB0` |
| 找不到串口 | 检查 CP2102 驱动、换线、`dmesg | tail` |
| 上传 CPU 复位后不动 | 按住 BOOT 再点一下 EN 进下载模式 |
| 烧完黑屏/白屏 | 确认接的 3.3V 和 GND，确认 CS/DC/RST/BUSY 接线 |
