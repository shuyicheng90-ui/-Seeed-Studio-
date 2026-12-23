/*
 * ============================================================================
 * 任务 4 配套界面：TaskPanel —— 三个板载实体键 + 320×240 横屏菜单
 * ============================================================================
 * 完成什么：
 *   1. 把面向屏幕顶部左→右的 C、B、A 三键设为低有效上拉输入，分别表示
 *      确定、上移（前一项）、下移（后一项）；不使用摇杆、不依赖外部按键。
 *   2. 每轮非阻塞扫描，25 ms 消抖，单次按下只发一个事件：返回 1=确定、2=选项改变、
 *      0=无事件。菜单绘制由调用方（T04/T06）决定；这里只提供选中索引和绘制工具。
 *   3. 绘制页眉标题、右上状态、底部分隔线及三键提示；text/status/menu 可重复调用。
 *      修改配色、标题或菜单项时保持坐标在 320×240 内，避免覆盖状态区/按键提示。
 * ============================================================================
 */
#ifndef WIO_MOTION_PANEL_H
#define WIO_MOTION_PANEL_H

#include <TFT_eSPI.h>

// 320 × 240 横屏。面向屏幕，顶部从左至右为 C、B、A，低电平按下。
struct TaskPanel {
  TFT_eSPI lcd;
  // RGB565 主题色，可整体换色；文字与所在底色必须成对指定，否则旧字会留残影。
  enum : uint16_t {
    bg=0x08E5, card=0x1148, rail=0x21EA, muted=0x9D37,
    mint=0x46D6, ice=0x64DF, gold=0xFE29, red=0xFC50, white=0xFFFF
  };
  uint8_t selected = 0; // 当前高亮菜单项索引，0 是首项；调用方用 selected 分派动作
  // 顺序 [0]=C确定 [1]=B上移 [2]=A下移；如需改成“确认/加/减”只改 poll 的事件和界面文案。
  const uint8_t keys[3] = {WIO_KEY_C, WIO_KEY_B, WIO_KEY_A};
  bool raw[3] = {}, stable[3] = {}; // raw=最近原始电平，stable=消抖后承认状态
  uint32_t changed[3] = {};         // 每键原始状态变化时刻，非阻塞计时用

  // 在 (x,y) 用指定颜色和字体（默认 2）画文本；背景固定为 bg，所以旧文字会被覆盖。
  void text(const char *s, int x, int y, uint16_t color, uint8_t font = 2) {
    lcd.setTextColor(color, bg);
    lcd.drawString(s, x, y, font);
  }

  // 一次性初始化三键、TFT、背光和固定页框。title 由任务传入；调用前不要自行 lcd.begin。
  void begin(const char *title) {
    for (uint8_t i=0; i<3; ++i) pinMode(keys[i], INPUT_PULLUP); // 板载按键接地，低有效
    lcd.begin();
    lcd.setRotation(3);
    pinMode(LCD_BACKLIGHT, OUTPUT);
    digitalWrite(LCD_BACKLIGHT, HIGH);
    lcd.fillScreen(bg);
    lcd.fillRect(12, 12, 4, 22, mint);
    text(title, 24, 10, white, 4);
    lcd.drawFastHLine(12, 44, 296, rail);
    lcd.drawFastHLine(12, 202, 296, rail);
    text("C   OK", 19, 212, mint);
    text("B   +  UP", 117, 212, white);
    text("A   -  DOWN", 222, 212, white);
    lcd.fillRect(96, 211, 1, 19, rail);
    lcd.fillRect(204, 211, 1, 19, rail);
  }

  // 只更新右上角状态标签（如 LIVE/HOLD/ZERO OK），避免重画整屏；文字应短于约 10 字符。
  void status(const char *s, uint16_t color) {
    lcd.fillRect(198, 6, 122, 33, bg);
    lcd.setTextColor(color, bg);
    lcd.drawRightString(s, 307, 15, 2);
  }

  // 菜单从上到下的动作枚举，ACTION_COUNT 同时用于数组长度和索引循环取模，增项自动扩展。
  enum Action : uint8_t { HOLD_VIEW, RESET_PEAK, SCAN_SENSOR, ZERO_LEVEL, ACTION_COUNT };

  // 画四项菜单：当前 selected 用 mint 底/深色字高亮，其余 card 底/白字；
  // items[0] 文案随 held 在 HOLD/RESUME 间切换，held 只是显示状态，动作由调用方执行。
  void menu(bool held) {
    const char *items[ACTION_COUNT] = {held ? "RESUME" : "HOLD", "RESET MAX", "RE-SCAN", "ZERO"};
    for (uint8_t i=0; i<ACTION_COUNT; ++i) {
      const int y=71+33*i;
      uint16_t fill=i==selected ? mint : card;
      lcd.fillRect(208, y, 100, 28, fill);
      lcd.setTextColor(i==selected ? bg : white, fill);
      lcd.drawString(items[i], 220, y+6, 2);
    }
  }

  // 三键非阻塞消抖扫描。返回 1=确定，2=上/下选项改变，0=无事件。
  // 只有 released→pressed 的稳定边沿才动作；长按不自动连发，避免误多次切换。
  // 可优化：若菜单很长需要长按连发，可在这里增加按住计时，不要用 delay 阻塞采样。
  uint8_t poll() {
    uint8_t event = 0;
    uint32_t now = millis();
    for (uint8_t i=0; i<3; ++i) {
      bool down = digitalRead(keys[i]) == LOW;
      if (down != raw[i]) {
        raw[i] = down;
        changed[i] = now;
      }
      if (down == stable[i] || now - changed[i] < 25) continue; // 未稳定 25 ms 不信
      stable[i] = down;
      if (!down || event) continue; // 只处理按下沿，且同一轮最多接受一个按键事件
      if (i == 0) event = 1;
      else {
        // B 索引 1 反向回绕（上一项），A 索引 2 正向回绕（下一项）；+COUNT 避免无符号下溢。
        selected = (selected + (i == 1 ? ACTION_COUNT-1 : 1)) % ACTION_COUNT;
        event = 2;
      }
    }
    return event;
  }
};
#endif
