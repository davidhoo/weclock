# WeClock

基于 WeWeather 板子的离线墨水屏时钟。ESP8266 + BM8563 + SHT40 + GDEY029T94。B3 定稿：左侧大时钟，左下年月日、中文星期和电池档位图标，右侧是 C5 纯数值温湿度，仅显示一位小数和单位。电池不显示百分比。

## 构建与校时

```sh
pio run -e nodemcu
c++ -std=c++11 -Wall -Wextra -Werror tests/core.cpp -o /tmp/weclock-core && /tmp/weclock-core
```

确认 USB 连接的是准备烧录的 WeClock 测试板，再运行 `pio run -e nodemcu -t upload --upload-port <测试板串口>`。这会替换该板当前固件。串口 74880，发送 `show` 或 `set 2026-12-09 17:00:00`（换成实际当地时间），行尾用换行。无网、无 NTP，无需配置 Wi-Fi。

## 硬件与显示

- 引脚沿用 WeWeather 的 `config.h.example`：I²C SDA/SCL GPIO2/GPIO12，屏幕 CS/DC/RST/BUSY 为 D8/D2/D0/D1，旋转 1；A0 按原工程已有的 4.167 mV/ADC 估算，档位需实测校准。
- 默认关闭 Wi-Fi，按 RTC 分钟更新；面板更新后关闭墨水屏高压驱动。默认固件在分钟边界附近读取 RTC，保留常醒 USB 维护。
- 常醒时首次全刷，随后最多 29 次局刷再全刷一次。每次局刷只覆盖变化字段需要的矩形，内容完全不变则不写屏。串口输出 EPD 窗口坐标和耗时，同时记录驱动使用的刷新波形。实屏无闪局刷尚未解决；整机平均电流应在电池供电下单独实测。
- RTC 无效显示横杠并可通过 USB 设时；温湿度读失败显示横杠，电池读数异常用斜杠图标。断电后墨水屏会保留最后一帧，画面不代表设备仍在运行。
- 中文仅 9 个星期用字模板，字模放 Flash，版权与许可见 `licenses/`。原 WeWeather 仓库不修改。

### RTC 唤醒与走时补偿

- 首版固定补偿为 +191 ppm，使用本机 2026-12-10 的只读测量作为时间基准；不回写原始 RTC。
- RTC 深睡唤醒仅供测试：可编译启用 WECLOCK_RTC_DEEP_SLEEP=1。当前板两轮测试都没观察到自动复位，因此默认关闭；改用靠近下一分钟才读取 RTC。
- 默认仍用原来的变化窗口逻辑，首次完整绘制不再先清屏；物理全屏闪的问题未解决。
- 串口 74880：show 读原始 RTC（每次命令使设备暂留唤醒 15 秒）；time 读校准时间；awake 持续唤醒；sleep 恢复默认自动调度。未启用深睡的版本串口持续可用。
- set YYYY-MM-DD HH:MM:SS 是显式写时间，成功时才重设补偿基准并写入 Flash。正常每分钟运行不写 Flash。
