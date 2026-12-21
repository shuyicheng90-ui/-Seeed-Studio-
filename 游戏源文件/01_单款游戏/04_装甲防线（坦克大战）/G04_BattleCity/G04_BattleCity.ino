// G04_BattleCity
#define SOLO_GAME 3
// Seeeduino Wio Terminal，320×240。保持 src 与主文件在一起。
// 默认九键。若使用双轴模拟摇杆，取消下一行注释，勿同时连接九键。
// #define MODE_JOYSTICK
// 若未安装 Seeed_Arduino_FS，可取消下一行注释以完全禁用 SD。
// #define ARCADE_NO_SD
#include "src/App.h"

void setup(){arcadeSetup();}
void loop(){arcadeLoop();}
