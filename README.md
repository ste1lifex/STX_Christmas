# STX Christmas · 桌面彩灯圣诞树

两片透明 PETG 互相插起来，沿着枝尖绕一米彩灯，底座里装一块带 OLED 的 ESP8266。按一下 FLASH 换灯效，圣诞节过了，关掉灯还能当钟用。

![树身和底座](print-a2l/树身预览.png)

## 要买什么

| 材料 | 数量 | 说明 |
| --- | ---: | --- |
| HW-364A 开发板 | 1 | ESP8266、0.96 英寸 OLED、USB-C，实测板框 59.3 × 31.0 mm |
| 两线灯串 | 1 | 带限流的 5 V 常亮款，1 米 10 灯，灯距约 100 mm |
| 独立焊盘洞洞板 | 1 | 40 × 60 mm，孔距 2.54 mm |
| S8050、470 Ω、10 kΩ | 各 1 | TO-92 三极管和两只直插电阻 |
| PA2×6 圆头自攻螺丝 | 8 | 头径 3.5 mm，面罩和底盒各用 4 颗 |
| PETG、杜邦线、绝缘材料、5 V 电源 | 按需 | 树片用透明料，底座可用普通 PETG |

视频里开发板 21.80 元，灯串 2.20 元，洞洞板 0.45 元。三样合计 24.45 元，没算耗材、螺丝、线材和零散元件。

## 先打印，再试装

下载 [五个 STL](print-a2l/stl)，每个文件打印一件。两片树平放，0.4 mm 喷嘴，0.16 或 0.20 mm 层高，确保中间的 0.8 mm 薄面铺实。框厚 1.6 mm，插脚和卡线座局部厚 2.4 mm。建议先试装面罩，不同批次的 OLED、USB 插座和按键位置可能有偏差。

- [底座装配说明](print-a2l/底座装配说明.txt) · [螺丝方向](print-a2l/底座装配图.png)
- [树片装配与灯串走线](print-a2l/树板与灯串走线说明.txt) · [十个灯位](print-a2l/树板与灯串走线图.png)

要改尺寸，在仓库根目录运行以下命令。入口是 [build_models.py](print-a2l/build_models.py)，会进行几何和干涉检查并重新导出五个 STL。

```sh
python -m pip install -r print-a2l/requirements.txt
python print-a2l/build_models.py
```

## 接灯

D7（GPIO13）输出 1 kHz PWM，经过 470 Ω 电阻驱动 S8050。灯串负极接集电极，发射极接地。基极与地之间接 10 kΩ 下拉电阻。两线灯串整串调光，十颗灯不能单独寻址。

先看 [实物孔位和接线检查](hardware/焊接说明.md)。确认灯串限流和电压，开发板与驱动共地。不要把整串灯接到 GPIO 上。

![驱动电路](hardware/S8050原理图.png)

## 烧录与配网

固件用 PlatformIO 和 Arduino ESP8266。安装 PlatformIO Core 后，在仓库根目录运行以下命令。上传时按实际情况选择串口。

```sh
pio run -d firmware
pio run -d firmware -t upload
```

1. 首次使用连接热点 `STX-Christmas`，默认密码 `stx12345`。打开 `http://192.168.4.1/`，填写自家的 2.4 GHz Wi-Fi 信息。
2. 联网后自动对时，默认时区为中国标准时间。短按 FLASH 循环切换呼吸、烛光、星闪、脉动、常亮、关闭。长按超过 3 秒清除 Wi-Fi 配置并重新配网。
3. 默认定时点灯区间是 16:00 到次日 00:30。修改时区、亮度、时段或屏幕方向，可复制 [config.example.h](firmware/include/config.example.h) 为同目录的 `config.h`，修改后重新编译。不要提交个人配置。

设备的本地控制页没有登录验证，建议只在可信局域网使用。天气功能通过 HTTP 请求 IP-API 估算城市，并向 Open-Meteo 查询天气，可在设备的网页中设置城市。默认配网热点使用公开密码，配网前可在 [board.h](firmware/include/board.h) 中自行更改。

## 许可

本仓库原创代码、模型与图纸采用 [MIT 许可](LICENSE)。第三方依赖按各自许可证使用。
