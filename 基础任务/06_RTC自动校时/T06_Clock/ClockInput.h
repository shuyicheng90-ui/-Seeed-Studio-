#pragma once
#include <stdint.h>
#include <string.h>

// 任务 6 的纯文本输入解析与日期校验。
// 这一层不访问 RTC、串口或屏幕，因而可以在电脑上单独测试；
// 后续若增加“年月日 时分秒”的另一种输入格式，只需在这里扩展，不必改动显示代码。

struct ClockFields {
  uint16_t year;
  uint8_t month, day, hour, minute, second;
};

// 把两个 ASCII 数字转成 0~99。调用前已经逐字符确认它们是数字。
inline int readPair(const char *s) {
  return 10 * (s[0] - '0') + (s[1] - '0');
}

// RTC_SAMD51 的硬件年份字段只有 6 位，以 2000 年为起点，即 2000~2063。
// 在这个范围内能被 4 整除的年份恰好覆盖全部闰年，因此无需单独处理整百年。
inline uint8_t daysInMonth(uint16_t year, uint8_t month) {
  const uint8_t days[] = {31,28,31,30,31,30,31,31,30,31,30,31};
  if (month < 1 || month > 12) return 0;
  uint8_t limit = days[month - 1];
  if (month == 2 && year % 4 == 0) ++limit;
  return limit;
}

inline bool validClockFields(const ClockFields &v) {
  if (v.year < 2000 || v.year > 2063 || v.month < 1 || v.month > 12) return false;
  return v.day >= 1 && v.day <= daysInMonth(v.year, v.month) &&
         v.hour < 24 && v.minute < 60 && v.second < 60;
}

// 串口校时格式固定为 “SET YYYY-MM-DD HH:MM:SS”。
// 逐位检查分隔符和数字，再交给 validClockFields 检查真实日历。
inline bool parseClock(const char *s, ClockFields &v) {
  const char *pattern = "SET ####-##-## ##:##:##";
  if (strlen(s) != strlen(pattern)) return false;
  for (unsigned i = 0; pattern[i]; ++i) {
    if (pattern[i] == '#') {
      if (s[i] < '0' || s[i] > '9') return false;
    } else if (s[i] != pattern[i]) return false;
  }
  v.year = 100 * readPair(s + 4) + readPair(s + 6);
  v.month = readPair(s + 9);
  v.day = readPair(s + 12);
  v.hour = readPair(s + 15);
  v.minute = readPair(s + 18);
  v.second = readPair(s + 21);
  return validClockFields(v);
}

// 串口倒计时格式 “TIMER HH:MM:SS”，范围 00:00:01~23:59:59。
// 秒数一次算清后交给 RTC 的绝对闹铃时刻，显示层不用重复拆字段。
inline bool parseTimer(const char *s, uint32_t &seconds) {
  const char *pattern = "TIMER ##:##:##";
  if (strlen(s) != strlen(pattern)) return false;
  for (unsigned i = 0; pattern[i]; ++i) {
    if (pattern[i] == '#') {
      if (s[i] < '0' || s[i] > '9') return false;
    } else if (s[i] != pattern[i]) return false;
  }
  const uint32_t h = readPair(s + 6);
  const uint32_t m = readPair(s + 9);
  const uint32_t sec = readPair(s + 12);
  if (h > 23 || m > 59 || sec > 59) return false;
  const uint32_t total = h * 3600UL + m * 60UL + sec;
  if (total == 0) return false;
  seconds = total;
  return true;
}

// 串口每日闹钟格式 “ALARM HH:MM”，到该分钟的 00 秒触发，每天重复。
inline bool parseAlarm(const char *s, uint8_t &hour, uint8_t &minute) {
  const char *pattern = "ALARM ##:##";
  if (strlen(s) != strlen(pattern)) return false;
  for (unsigned i = 0; pattern[i]; ++i) {
    if (pattern[i] == '#') {
      if (s[i] < '0' || s[i] > '9') return false;
    } else if (s[i] != pattern[i]) return false;
  }
  const uint8_t h = readPair(s + 6);
  const uint8_t m = readPair(s + 9);
  if (h > 23 || m > 59) return false;
  hour = h;
  minute = m;
  return true;
}
