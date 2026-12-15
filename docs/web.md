# 网页配网与 OTA

固件内置 WebServer（端口 80），只在热点开启或 Wi-Fi 已连接时响应。

## 热点

- SSID：`EPD-Screen`
- 密码：`12345678`
- 地址：`http://192.168.4.1`
- 开机自动打开，**5 分钟后自动关闭**。
- 断电重启即可重新打开热点（**15 分钟**窗口）。

## 页面

| 路径 | 作用 |
| --- | --- |
| `/` | 固件上传（OTA） |
| `/wifi` | Wi-Fi 扫描 + 手动添加 |
| `/wifisave` | POST：保存 SSID/密码并重启 |

页面做了移动端适配（viewport + 简单 CSS），手机和电脑都能正常用。

## 配网流程

1. 连上 `EPD-Screen` 热点。
2. 浏览器打开 `http://192.168.4.1/wifi`。
3. 等它扫描几秒，下拉列表里选你的 Wi-Fi；或者直接在“手动输入 SSID”里填名字。
4. 填密码，点“保存并重启”。
5. 设备重启后自动连接新 Wi-Fi。

> 源码里默认不内置任何 Wi-Fi 凭据，请在 `/wifi` 页面配网（保存到 NVS 后重启会自动连接）。

## 固件上传

1. 打开 `http://192.168.4.1/`。
2. 选编译好的 `epd_dashboard.ino.bin` 或 `release/epd_dashboard.bin`。
3. 点上传，设备自动重启。

## 断电保存

固件用 ESP32 的 NVS（`Preferences`，命名空间 `epd`）保存：

- `ssid` / `pass`：网页配的 Wi-Fi
- `epoch`：上次时间戳（开机先恢复时间，再等 NTP 校准）
- `tNow` / `tFeel` / `tMax` / `tMin` / `hum` / `wind` / `pm25`
- `desc` / `sunrise` / `sunset`

所以断电重启后会先显示上次的天气数据，不会再是一屏 `00` 和 `--`。
