// Seeeduino Wio Terminal，320×240。保持 src 与主文件在一起。
// 外接 A 确认，B 辅助，上 C/X 暂停，左 D/Y 长按退出。顶键只控制蜂鸣器。
// 开机默认平放。进入 11 体感归零，按 A 松开后保持自然握姿，可跨重启使用。
// 保留 src/storage 以编译设置存储驱动。重新烧录后请检查是否需要重新校准。
// 默认九键。若使用双轴模拟摇杆，取消下一行注释，勿同时连接九键。
// #define MODE_JOYSTICK
// 若未安装 Seeed_Arduino_FS，可取消下一行注释以完全禁用 SD。
// #define ARCADE_NO_SD
#include "src/App.h"

void setup(){arcadeSetup();}
void loop(){arcadeLoop();}
