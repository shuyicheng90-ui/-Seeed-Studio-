# Wio Terminal 六项基础任务

本包包含六个独立的 Arduino 工程。任务五另附一个可单独烧录的双向通信扩展。每次只打开一个工程的同名 `.ino`，保留该文件夹内的头文件及子目录。各工程可以分别复制到其他位置编译。

| 任务 | Arduino 工程入口 | 主要功能 |
| --- | --- | --- |
| 01 | [T01_Hello](01_串口通信/T01_Hello/T01_Hello.ino) | 串口问候、序号和运行时间 |
| 02 | [T02_KeysLight](02_五向开关与光照/T02_KeysLight/T02_KeysLight.ino) | 五向开关及光强采样 |
| 03 | [T03_LightPanel](03_LCD光强显示/T03_LightPanel/T03_LightPanel.ino) | 光强读数、条形图和三档图案 |
| 04 | [T04_Motion](04_IMU三轴加速度/T04_Motion/T04_Motion.ino) | 三轴加速度、合量、水平校准和倾角 |
| 05 | [T05_WiFi](05_WiFi网络通信/T05_WiFi/T05_WiFi.ino) | 读取百度首页标题及文字，支持局域网资源测试 |
| 05 扩展 | [T05_Duplex](05_WiFi网络通信/T05_Duplex/T05_Duplex.ino) | 开发板和电脑网页双向收发英文消息 |
| 06 | [T06_Clock](06_RTC自动校时/T06_Clock/T06_Clock.ino) | RTC、网络或 USB 校时、倒计时和每日闹钟 |

## 编译与上传

1. 完整解压。Arduino IDE 中安装 Seeed SAMD Boards 1.8.6，选择 Seeeduino Wio Terminal，保持默认选项。开发板索引为 `https://files.seeedstudio.com/arduino/package_seeeduino_boards_index.json`。命令行板型为 `Seeeduino:samd:seeed_wio_terminal`。
2. 按下表安装对应依赖。包内只提供项目源码和配套工具。首次使用无线模块时，请先确认板载无线固件与 rpcWiFi 兼容。
3. 打开上表中的目标工程。需要联网时先填写该工程的本地配置。点“验证”完成编译，连接 USB 数据线，选对端口后再上传。上传会替换板上原程序。
4. 打开串口监视器，设为 115200，发送命令时选择换行或 NL 和 CR。逐项操作见 [TESTS.md](TESTS.md)。

| 适用范围 | 复现所用库 |
| --- | --- |
| 01、02 | 板卡包自带接口 |
| 03～06 及扩展 | 板卡包随附的 Seeed_Arduino_LCD 1.6.0 提供 `TFT_eSPI.h`。04 使用板载 Wire1 直读 LIS3DHTR |
| 05、05 扩展、06 | Seeed Arduino rpcWiFi 1.1.0、rpcUnified 2.1.4、mbedtls 3.0.2、FS 2.1.5、SFUD 2.0.2 及板卡包的相关依赖 |
| 06 | 另需 Seeed Arduino RTC 2.0.0。FreeRTOS 随板卡包提供 |

## 联网配置

三个联网工程各有一份独立的 `WiFiLocal.h`，所有联网字段均为空字符串。空模板可直接编译。实际联网前，只在自己解压后的对应工程中填写 `HOTSPOT_NAME` 和 `HOTSPOT_KEY`，使用可见的 2.4 GHz 个人热点。任务六另有可选的 `BACKUP_NAME` 和 `BACKUP_KEY`。修改后重新编译上传。分享时请使用原始空模板包，保管好已填写配置和编译产物。

- 任务五默认通过 HTTPS 读取百度首页。访问地址在 `SiteConfig.h` 中，更换域名需同步核对 `SiteCA.h` 的公开根证书。显示用的中文字库子集及许可在 `src` 中。网页需有可直接读取的静态 UTF-8 文字，脚本生成的内容不会在开发板上执行。
- 电脑端工具在 [05_WiFi网络通信/tools](05_WiFi网络通信/tools/)。同一可信局域网内可运行 `python lan_server.py`，使用 Python 3.8 或更高版本的标准库。Windows 也可双击 `启动局域网服务.bat`。与 `lan_console.html` 保持同目录。直连网页无需此服务。
- 任务六默认使用北京时间 UTC+8。时区、授时服务器和重试周期在 `NtpTime.h` 中。无网时可用 TIME 或 [06_RTC自动校时/tools](06_RTC自动校时/tools/) 中的 Windows USB 工具校准。完全断电后需再次取得准确时间。
