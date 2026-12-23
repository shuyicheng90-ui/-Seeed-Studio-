/*
 * ============================================================================
 * 任务 5 主程序配套的 TaskPanel（本目录独立副本，必须随 T05_WiFi 一起编译）
 * ============================================================================
 * 完成什么：初始化 C/B/A 三个低有效上拉键和横屏；提供标题、状态、三行动作菜单与
 * 非阻塞 25 ms 消抖。poll 每轮最多接受一个按下沿：返回 1=确定，2=上下移动，0=无事件。
 * 与任务 4 的 TaskPanel 区别：本副本的 menu 接受三个字符串（BAIDU/LAN GET/REJOIN），
 * 固定三项并自动回绕；不要把本文件替换成任务 4 的四项菜单版本，否则调用签名不匹配。
 * ============================================================================
 */
#ifndef WIO_TASK_PANEL_H
#define WIO_TASK_PANEL_H

#include <TFT_eSPI.h>

// 320 × 240 横屏。面向屏幕，顶部从左至右为 C、B、A，低电平按下。
struct TaskPanel {
  TFT_eSPI lcd;
  enum : uint16_t {
    bg=0x08E5, card=0x1148, rail=0x21EA, muted=0x9D37,
    mint=0x46D6, ice=0x64DF, gold=0xFE29, red=0xFC50, white=0xFFFF
  };
  uint8_t selected = 0; // 当前动作索引 0..2；任务 5 按它决定外网/局域网/重连
  const uint8_t keys[3] = {WIO_KEY_C, WIO_KEY_B, WIO_KEY_A};
  bool raw[3] = {}, stable[3] = {}; // 原始电平与消抖稳定态，分离才能可靠取按下沿
  uint32_t changed[3] = {};         // 每键最近一次原始跳变时刻

  // 用固定背景 bg 在 (x,y) 画文本，默认小字体 2；可传更大字体显示标题。
  void text(const char *s, int x, int y, uint16_t color, uint8_t font = 2) {
    lcd.setTextColor(color, bg);
    lcd.drawString(s, x, y, font);
  }

  // 一次性初始化三键、TFT、横屏和背光，画页框及底栏键位说明；只应调用一次。
  void begin(const char *title) {
    for (uint8_t i=0; i<3; ++i) pinMode(keys[i], INPUT_PULLUP); // 按下接地读 LOW
    lcd.begin();
    lcd.setRotation(3);
    // 滚动条使用 RGB565 的 16 位像素。推送像素数组时交换高低字节，保证颜色顺序正确。
    lcd.setSwapBytes(true);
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

  // 在右上角固定区域清旧标签再右对齐画新状态；改字号需同步调整清屏区域避免残影。
  void status(const char *s, uint16_t color) {
    lcd.fillRect(172, 6, 148, 33, bg);
    lcd.setTextColor(color, bg);
    lcd.drawRightString(s, 307, 15, 2);
  }

  // 画固定三项动作并高亮 selected。由调用方传入文案（可随状态改变），每次选择变化重画。
  void menu(const char *first, const char *second, const char *third) {
    const char *items[] = {first, second, third};
    for (uint8_t i=0; i<3; ++i) {
      const int y=50+35*i;
      uint16_t fill=i==selected ? mint : card;
      lcd.fillRect(208, y, 100, 29, fill);
      lcd.setTextColor(i==selected ? bg : white, fill);
      lcd.drawString(items[i], 220, y+6, 2);
    }
  }

  // 三键非阻塞消抖扫描。一次按下只触发一次，长按不连发；返回 1=确定，2=选项改变，0=无事件。
  // 同轮多键只接受最先扫描到的按下沿；松手沿只更新稳定态，不产生事件。
  uint8_t poll() {
    uint8_t event = 0;
    uint32_t now = millis();
    for (uint8_t i=0; i<3; ++i) {
      bool down = digitalRead(keys[i]) == LOW;
      if (down != raw[i]) {
        raw[i] = down;
        changed[i] = now;
      }
      if (down == stable[i] || now - changed[i] < 25) continue; // 仍需稳定 25 ms
      stable[i] = down;
      if (!down || event) continue;
      if (i == 0) event = 1;
      else {
        // B（索引1）减一即上移，A（索引2）加一下移；加 2 防无符号下溢，模 3 首尾回绕。
        selected = (selected + (i == 1 ? 2 : 1)) % 3;
        event = 2;
      }
    }
    return event;
  }
};
#endif
