#pragma once
#include <Arduino.h>

// 任务 6 的实体输入层：三个侧键 + 五向开关（上下左右和按压）。
// 三个侧键从屏幕正面看由左至右是 C、B、A，按下接地、低电平有效。
//   C = 确定       B = 上翻 / +1       A = 下翻 / -1
// 五向开关复用相同语义，并在编辑时增加左右换栏、长按上下连续调整。
// 两类输入都先做 25 ms 去抖，且一次按下只上报一个事件，避免误触连跳。
struct InputPad {
  enum Event : uint8_t { NONE, UP, DOWN, LEFT, RIGHT, OK };

  // 数组顺序就是扫描顺序；0~2 是侧键，3~7 是五向开关。
  static constexpr uint8_t COUNT = 8;
  const uint8_t pins[COUNT] = {
    WIO_KEY_C, WIO_KEY_B, WIO_KEY_A,
    WIO_5S_UP, WIO_5S_DOWN, WIO_5S_LEFT, WIO_5S_RIGHT, WIO_5S_PRESS
  };
  static constexpr uint32_t DEBOUNCE_MS = 25;
  static constexpr uint32_t REPEAT_DELAY_MS = 450;
  static constexpr uint32_t REPEAT_PERIOD_MS = 110;

  bool raw[COUNT] = {};      // 最近一次读到的原始电平
  bool stable[COUNT] = {};   // 去抖后承认的稳定按下状态
  uint32_t changedAt[COUNT] = {};
  uint32_t repeatAt[COUNT] = {};

  // 初始化所有输入为内部上拉：按键未按时读为高，按下才为低。
  // 若换用外部上拉或不同极性的按键，需要同时改 begin() 和 poll() 的电平判断。
  void begin() {
    for (uint8_t i = 0; i < COUNT; ++i) pinMode(pins[i], INPUT_PULLUP);
  }

  // 五向开关的上下按住才自动连发；侧键 B/A 每按一次只走一步，方便精细设定。
  static bool repeatable(uint8_t i) { return i == 3 || i == 4; }

  static Event mapOnly(uint8_t i) {
    if (i == 0 || i == 7) return OK;       // 侧键 C 或五向按压
    if (i == 1 || i == 3) return UP;       // 侧键 B 或五向向上
    if (i == 2 || i == 4) return DOWN;     // 侧键 A 或五向向下
    if (i == 5) return LEFT;
    if (i == 6) return RIGHT;
    return NONE;
  }

  // 非阻塞扫描，每轮只返回一个事件。按住五向上下超过 450 ms 后每 110 ms
  // 追加一次 UP/DOWN，用于快速调整年份、小时等；四个方向不会重复连发。
  // 返回 NONE 表示没有新动作；调用者只需在事件到来时重画，不必等待按键。
  Event poll() {
    const uint32_t now = millis();
    Event event = NONE;
    for (uint8_t i = 0; i < COUNT; ++i) {
      const bool down = digitalRead(pins[i]) == LOW;
      if (down != raw[i]) {
        raw[i] = down;
        changedAt[i] = now;
      }
      if (down != stable[i]) {
        if (now - changedAt[i] < DEBOUNCE_MS) continue;
        stable[i] = down;
        if (down) {
          repeatAt[i] = now + REPEAT_DELAY_MS;
          if (event == NONE) event = mapOnly(i);
        } else {
          repeatAt[i] = 0;
        }
      // 用有符号差值比较截止时刻：millis() 约 49.7 天回绕后仍能正确连发。
      } else if (down && stable[i] && repeatable(i) &&
                 (int32_t)(now - repeatAt[i]) >= 0) {
        repeatAt[i] = now + REPEAT_PERIOD_MS;
        if (event == NONE) event = mapOnly(i);
      }
    }
    return event;
  }
};
