/*
 * ============================================================================
 * 任务 6：RTC 实时时钟 —— 带三侧键和五向开关的电子钟、倒计时与每日闹钟
 * ============================================================================
 * 上电自动扫描已配置 WiFi → 连接热点 → NTP 联网校时 → 断开 WiFi，交给片内 RTC 走时。
 * 【修改位置 1】WiFiLocal.h 填常用 WiFi 和备用手机热点。空配置仍可用 TIME、USB 和串口。
 * 【修改位置 2、3】NtpTime.h 设置时区、授时服务器、校时间隔。默认北京时间 UTC+8。
 * 主界面 SYNC 可手动重试。串口 SYNC 立即校准，TIME? 查询板子和时区。
 * 完成什么：
 *   1. 用 SAMD51 内置 RTC 走时，在板载 320×240 LCD 上显示日期和时分秒。
 *   2. 三个侧键 C/B/A 分别是“确定、上翻/加、下翻/减”；板载五向开关的
 *      上/下也可加减，左/右切换正在编辑的栏位，中间按压等同确定。
 *      五向开关向上或向下按住可连发，适合快速调年份或小时。
 *   3. TIME：在面板上逐项设置年月日时分秒，最后写入 rtc.adjust()。
 *   4. TIMER：设置 00:00:01~23:59:59 的相对倒计时，换算为 RTC 绝对时刻，
 *      由硬件 Alarm0 单次匹配触发；到点后进入响铃画面并驱动板载蜂鸣器。
 *   5. ALARM：设置每天 HH:MM:00 的闹钟，由硬件 Alarm1 的 MATCH_HHMMSS
 *      每日匹配；到点同样响铃，C 键或五向中间按压可停响。
 *   6. CLEAR：停止并清除处于活动状态的倒计时和每日闹钟。
 *   7. 保留 115200 串口控制，便于复制日志和脱离面板复测：
 *        SET YYYY-MM-DD HH:MM:SS   写入 RTC 并读回
 *        TIMER HH:MM:SS            启动/替换倒计时
 *        TIMER OFF / ALARM OFF     分别取消
 *        ALARM HH:MM               保存并启用每日闹钟
 *      没有收到合法设置前只读 RTC，并用 “UNVERIFIED RTC=” 标明未经本次校准。
 *
 * 硬件与边界：
 *   - 板载 32.768 kHz 晶振接 RTC；无网可离线走时，完全失电后需外部时间源或手动设置。
 *   - WIO_BUZZER 是板载蜂鸣器，本程序用内置 tone()/noTone() 输出 2 kHz 方波，
 *     不是用直流高电平代替声音；实际音量与音色以板卡硬件为准。RTC 中断回调只记标志，屏幕和蜂鸣器均由
 *     主循环处理，避免在中断中阻塞。
 *   - 校准标记只代表本次启动已取得时间，不是 RTC 电池续航结论。
 *     Wio Terminal 本体没有纽扣电池，本文不宣称拔掉 USB 后仍能走时。
 *
 * 注释约定：首次出现的外设/库调用解释作用和可调整处，重复调用不重复注释。
 * ============================================================================
 */
#include <RTC_SAMD51.h>
#include <DateTime.h>
#include <TFT_eSPI.h>
#include "ClockInput.h"
#include "InputPad.h"
#include "ClockNetwork.h"

// ------------------------------- 固定资源 -----------------------------------
RTC_SAMD51 rtc;       // Seeed RTC 库对象：begin/now/adjust 访问 SAMD51 硬件 RTC
TFT_eSPI lcd;         // 板载 LCD；引脚和驱动参数由 Seeed SAMD 板卡包提供
InputPad pad;         // 本任务的去抖输入层

const uint16_t BG = 0x08E5, CARD = 0x1148, RAIL = 0x21EA, MUTED = 0x9D37;
const uint16_t MINT = 0x46D6, ICE = 0x64DF, GOLD = 0xFE29, RED = 0xFC50, WHITE = 0xFFFF;
const uint16_t RING_HZ = 2000;         // 必须用 16 位保存；uint8_t 会把 2000 截断为 208 Hz

// ------------------------------- 运行状态 -----------------------------------
enum Screen : uint8_t { SCR_HOME, SCR_TIME, SCR_TIMER, SCR_ALARM, SCR_RINGING };
enum RingSource : uint8_t { RING_NONE, RING_TIMER, RING_ALARM };

bool clockOK = false;       // rtc.begin() 是否成功
bool setThisBoot = false;   // 本次是否已通过网络、按键或串口完成校时
Screen screen = SCR_HOME;
uint8_t menuIndex = 0;      // 0=TIME 1=TIMER 2=ALARM 3=CLEAR 4=SYNC

ClockFields editClock;      // TIME 编辑器的工作副本，保存前不碰 RTC
uint8_t editField = 0;       // 当前选中的栏位：年/月/日/时/分/秒的下标
uint8_t editTimer[3] = {0, 1, 0}; // 时、分、秒
uint8_t editAlarm[2] = {7, 30};   // 时、分
uint32_t lastTimerSeconds = 60;   // 下次打开 TIMER 时沿用上次时长
char editNote[28] = "";     // 编辑区的错误提示；空串表示显示普通操作提示

bool timerArmed = false;    // 倒计时已交给 Alarm0，尚未到期/取消
DateTime timerTarget;       // 倒计时到期的绝对本地时间
bool alarmEnabled = false;  // 每日闹钟已使能
uint8_t alarmHour = 7, alarmMinute = 30;

// RTC 中断与主循环之间唯一的共享标志：bit0=Alarm0（倒计时），bit1=Alarm1（每日闹钟）。
volatile uint8_t rtcEvent = 0;
bool timerPending = false, alarmPending = false;
bool ringing = false;
RingSource ringSource = RING_NONE;
uint8_t ringStep = 0;
uint32_t ringPhaseAt = 0;
const uint16_t RING_PHASE_MS[] = {140, 100, 140, 100, 320, 500}; // 响-停-响-停-长响-停顿

int lastHomeSecond = -1;
uint32_t lastHomeDraw = 0, lastSerialPrint = 0;
char line[32];              // 串口一行命令的缓冲区，最长足以容纳 SET 日期时间
size_t used = 0;
bool tooLong = false;       // 超长或含控制字符时整行拒绝，避免半截命令误写入

// 联网任务只通过队列交回时间。编号用于挡住手动校时之前发起、之后才返回的旧请求。
bool netReady=false, syncing=false, networkSet=false, retainedRtc=false;
uint32_t generation=0, syncStarted=0, nextSync=0;
ClockNet::State netState=ClockNet::OFF;
ClockNet::Result pendingTime={};
bool timeWaiting=false;
const char *netStatus() {
  switch (netState) {
    case ClockNet::SCAN:return "WIFI SCAN";
    case ClockNet::JOIN:return "WIFI JOIN";
    case ClockNet::ASK:return "NTP WAIT";
    case ClockNet::SUCCESS:return "NTP OK";
    case ClockNet::NOT_FOUND:return "NO HOTSPOT";
    case ClockNet::JOIN_ERROR:return "WIFI FAILED";
    case ClockNet::NTP_ERROR:return "NTP FAILED";
    case ClockNet::BUSY_TIMEOUT:return "NET TIMEOUT";
    default:return networkSet ? "NTP OK" : setThisBoot ? "MANUAL OK" :
                   !ClockNet::hasProfile() ? "SET WIFI" : "NET OFF";
  }
}

// ---------------------------- 基础格式化工具 --------------------------------
// 整数回绕：delta 为 +1/-1，结果始终保持在 [lo,hi]。
int wrapValue(int value, int delta, int lo, int hi) {
  const int span = hi - lo + 1;
  return lo + (value - lo + delta + span) % span;
}

// 将 0~86399 秒转换为 HH:MM:SS 文本，供倒计时显示和串口诊断复用。
void formatDuration(uint32_t seconds, char *out, size_t size) {
  snprintf(out, size, "%02u:%02u:%02u", (unsigned)(seconds / 3600),
           (unsigned)((seconds / 60) % 60), (unsigned)(seconds % 60));
}

// 统一的日期时间文本，避免各处手写格式造成 0 补位不一致。
void formatStamp(const DateTime &t, char *out, size_t size) {
  snprintf(out, size, "%04u-%02u-%02u %02u:%02u:%02u",
           (unsigned)t.year(), (unsigned)t.month(), (unsigned)t.day(),
           (unsigned)t.hour(), (unsigned)t.minute(), (unsigned)t.second());
}

// ------------------------------- RTC 事件 ----------------------------------
// attachInterrupt 注册的回调运行在 RTC 中断上下文。只保存标志立即返回；
// 可优化处：若以后需要记录多个事件的精确时间，可在这里读硬件计数器，
// 但仍不应调用 Serial、TFT 或 tone 等可能阻塞/依赖主循环的接口。
void onRtcAlarm(uint32_t flag) {
  rtcEvent |= (uint8_t)flag;
}

// 读取并清空共享标志。短暂关中断保证“读-清”不会被新的 RTC 中断插入。
// 之后根据当前仍使能的功能把事件变成待处理提醒，停用后迟到的标志会被忽略。
void handleRtcEvents() {
  noInterrupts();
  const uint8_t flags = rtcEvent;
  rtcEvent = 0;
  interrupts();
  if ((flags & 1) && timerArmed) {
    rtc.disableAlarm(0);       // 倒计时只响一次；每日闹钟 Alarm1 不受影响
    timerArmed = false;
    timerPending = true;
    Serial.println("RTC_EVENT=TIMER");
  }
  if ((flags & 2) && alarmEnabled) {
    alarmPending = true;       // MATCH_HHMMSS 保持使能，明天同一时刻还会触发
    Serial.println("RTC_EVENT=ALARM");
  }
  if (!ringing) {
    if (timerPending) {
      timerPending = false;
      startRinging(RING_TIMER);
    } else if (alarmPending) {
      alarmPending = false;
      startRinging(RING_ALARM);
    }
  }
}

// ------------------------------- 界面绘制 ----------------------------------
// 每次整屏重画结构简单、状态不易残留；若优化流畅度可只擦改数字区域。
void drawTop(const char *title, const char *badge, uint16_t badgeColor) {
  lcd.fillScreen(BG);
  lcd.fillRect(12, 10, 4, 20, MINT);
  lcd.setTextColor(WHITE, BG);
  lcd.drawString(title, 24, 12, 2);
  lcd.setTextColor(badgeColor, BG);
  lcd.drawRightString(badge, 308, 12, 2);
  lcd.drawFastHLine(12, 36, 296, RAIL);
}

// 编辑值的小色块：当前栏用金色底深色字，其余用卡片底白字。
void drawCell(int x, int y, int w, int h, const char *value, bool active, uint8_t font = 4) {
  const uint16_t fill = active ? GOLD : CARD;
  lcd.fillRect(x, y, w, h, fill);
  lcd.setTextColor(active ? BG : WHITE, fill);
  lcd.drawCentreString(value, x + w / 2, y + (font == 6 ? 0 : 3), font);
}

void drawLabel(const char *text, int centerX, int y) {
  lcd.setTextColor(MUTED, BG);
  lcd.drawCentreString(text, centerX, y, 2);
}

// 冷启动若 RTC 回到了 2000 年，先显示占位符，不把旧时间或编译时间当成真实时间。
// 部分带电复位会保留原 RTC。此时保留原读数并标记问号，直到校准成功。
void drawClockBadge() {
  lcd.fillRect(132,8,178,24,BG);
  const char *badge=!clockOK ? "NO RTC" : (setThisBoot && !syncing && netState!=ClockNet::SUCCESS &&
      netState!=ClockNet::OFF) ? "RTC / OFFLINE" : netStatus();
  lcd.setTextColor(!clockOK ? RED : syncing ? ICE : setThisBoot ? MINT : GOLD,BG);
  lcd.drawRightString(badge,308,12,2);
}

// 每秒只更新有关的读数，按键栏、分隔线和背景无需整屏清空。
void drawClockValues() {
  const bool haveTime=clockOK && (setThisBoot || retainedRtc);
  char timeText[12]="", dateText[24]="";
  DateTime t;
  if (clockOK) t=rtc.now();
  if (haveTime) {
    snprintf(timeText,sizeof(timeText),"%02u:%02u:%02u",(unsigned)t.hour(),(unsigned)t.minute(),(unsigned)t.second());
    snprintf(dateText,sizeof(dateText),"%04u-%02u-%02u%s",(unsigned)t.year(),(unsigned)t.month(),
             (unsigned)t.day(),setThisBoot ? "" : " ?");
  }
  lcd.fillRect(12,40,296,84,BG);
  lcd.setTextColor(haveTime ? ICE : GOLD,BG);
  lcd.drawCentreString(haveTime ? timeText : "--:--:--",160,42,6);
  lcd.setTextColor(haveTime ? WHITE : MUTED,BG);
  if (haveTime) lcd.drawCentreString(dateText,160,96,4);
  else lcd.drawCentreString(syncing ? "GETTING TIME / TIME OR USB" : "NOT SET / TIME OR USB",160,98,2);
  char timerText[12]="OFF";
  if (timerArmed) {
    int32_t left=(timerTarget-t).totalseconds();
    formatDuration(left>0 ? uint32_t(left) : 0,timerText,sizeof(timerText));
  }
  lcd.fillRect(16,150,150,29,BG);
  lcd.setTextColor(timerArmed ? GOLD : MUTED,BG);
  lcd.drawString(timerText,18,150,4);
}

void drawHome() {
  drawTop("06  RTC CLOCK","",MINT);
  drawClockBadge();
  drawClockValues();
  lcd.drawFastHLine(18,126,284,RAIL);
  lcd.setTextColor(MUTED,BG);
  lcd.drawString("TIMER",18,133,2);
  lcd.drawString("DAILY ALARM",174,133,2);
  char alarmText[16];
  snprintf(alarmText,sizeof(alarmText),"%02u:%02u %s",(unsigned)alarmHour,
           (unsigned)alarmMinute,alarmEnabled ? "ON" : "OFF");
  lcd.setTextColor(alarmEnabled ? RED : MUTED,BG);
  lcd.drawString(alarmText,174,150,4);
  const char *labels[]={"TIME","TIMER","ALARM","CLEAR","SYNC"};
  for (uint8_t i=0;i<5;++i) {
    const int x=12+60*i;
    const uint16_t fill=i==menuIndex ? MINT : CARD;
    lcd.fillRect(x,184,56,27,fill);
    lcd.setTextColor(i==menuIndex ? BG : WHITE,fill);
    lcd.drawCentreString(labels[i],x+28,190,2);
  }
  lcd.setTextColor(MUTED,BG);
  lcd.drawCentreString("C/5S OK   B/UP:PREV   A/DN:NEXT",160,220,2);
}

// 三栏/六栏编辑器的公共底部说明；有错误时第一行改成红色提示。
void drawEditorHints() {
  if (editNote[0]) {
    lcd.setTextColor(RED, BG);
    lcd.drawCentreString(editNote, 160, 178, 2);
  } else {
    lcd.setTextColor(MUTED, BG);
    lcd.drawCentreString("C/5S OK: CONFIRM + NEXT", 160, 178, 2);
  }
  lcd.setTextColor(MUTED, BG);
  lcd.drawCentreString("B/UP:+  A/DN:-  L/R:FIELD", 160, 202, 2);
}

void drawEditor() {
  if (screen == SCR_TIME) {
    drawTop("SET RTC TIME", "EDIT", ICE);
    char y[8], m[8], d[8], h[8], mi[8], s[8];
    snprintf(y, sizeof(y), "%04u", (unsigned)editClock.year);
    snprintf(m, sizeof(m), "%02u", (unsigned)editClock.month);
    snprintf(d, sizeof(d), "%02u", (unsigned)editClock.day);
    snprintf(h, sizeof(h), "%02u", (unsigned)editClock.hour);
    snprintf(mi, sizeof(mi), "%02u", (unsigned)editClock.minute);
    snprintf(s, sizeof(s), "%02u", (unsigned)editClock.second);
    drawLabel("YEAR", 64, 58); drawLabel("MONTH", 160, 58); drawLabel("DAY", 255, 58);
    drawCell(24, 77, 80, 32, y, editField == 0);
    drawCell(126, 77, 68, 32, m, editField == 1);
    drawCell(222, 77, 66, 32, d, editField == 2);
    drawLabel("HOUR", 80, 116); drawLabel("MINUTE", 160, 116); drawLabel("SECOND", 240, 116);
    drawCell(50, 135, 60, 32, h, editField == 3);
    drawCell(130, 135, 60, 32, mi, editField == 4);
    drawCell(210, 135, 60, 32, s, editField == 5);
    drawEditorHints();
  } else if (screen == SCR_TIMER) {
    drawTop("SET TIMER", "EDIT", ICE);
    drawLabel("HOUR", 64, 61); drawLabel("MINUTE", 160, 61); drawLabel("SECOND", 256, 61);
    char h[8], m[8], s[8];
    snprintf(h, sizeof(h), "%02u", (unsigned)editTimer[0]);
    snprintf(m, sizeof(m), "%02u", (unsigned)editTimer[1]);
    snprintf(s, sizeof(s), "%02u", (unsigned)editTimer[2]);
    drawCell(26, 86, 76, 50, h, editField == 0, 6);
    drawCell(122, 86, 76, 50, m, editField == 1, 6);
    drawCell(218, 86, 76, 50, s, editField == 2, 6);
    drawEditorHints();
  } else if (screen == SCR_ALARM) {
    drawTop("SET DAILY ALARM", "EDIT", ICE);
    drawLabel("HOUR", 100, 61); drawLabel("MINUTE", 220, 61);
    char h[8], m[8];
    snprintf(h, sizeof(h), "%02u", (unsigned)editAlarm[0]);
    snprintf(m, sizeof(m), "%02u", (unsigned)editAlarm[1]);
    drawCell(48, 86, 104, 50, h, editField == 0, 6);
    drawCell(168, 86, 104, 50, m, editField == 1, 6);
    drawEditorHints();
  }
}

// 到点后的告警界面。不同来源给不同大字，提示都由 C 或五向中间按压停响。
void drawRinging() {
  drawTop("06  RTC ALERT", "RINGING", RED);
  lcd.setTextColor(GOLD, BG);
  lcd.drawCentreString(ringSource == RING_TIMER ? "TIME UP!" : "WAKE UP!", 160, 64, 6);
  lcd.setTextColor(WHITE, BG);
  lcd.drawCentreString(ringSource == RING_TIMER ? "COUNTDOWN FINISHED" : "DAILY ALARM DUE",
                       160, 126, 2);
  char nowText[24] = "";
  if (clockOK) {
    const DateTime t = rtc.now();
    snprintf(nowText, sizeof(nowText), "NOW  %02u:%02u:%02u",
             (unsigned)t.hour(), (unsigned)t.minute(), (unsigned)t.second());
  }
  lcd.setTextColor(ICE, BG);
  lcd.drawCentreString(nowText, 160, 154, 4);
  lcd.setTextColor(MINT, BG);
  lcd.drawCentreString("PRESS C / 5-WAY CENTER TO STOP", 160, 220, 2);
}

void showHome() {
  lastHomeSecond = clockOK ? rtc.now().second() : -1;
  lastHomeDraw = millis();
  drawHome();
}

// --------------------------- 定时器与闹钟动作 -------------------------------
// 启动倒计时：把相对秒数加到当前 RTC，得到绝对目标；Alarm0 只匹配一次。
void startTimer(uint32_t seconds) {
  if (!clockOK || seconds == 0) return;
  if (ringing && ringSource == RING_TIMER) {
    stopRingingHardware();
    ringing = false;
    ringSource = RING_NONE;
    if (screen == SCR_RINGING) screen = SCR_HOME;
  }
  rtc.disableAlarm(0);
  timerPending = false;
  DateTime now = rtc.now(); // DateTime::operator+ 为非 const，故这里保留可修改副本
  timerTarget = now + TimeSpan(seconds);
  rtc.setAlarm(0, timerTarget);
  rtc.enableAlarm(0, RTC_SAMD51::MATCH_YYMMDDHHMMSS);
  timerArmed = true;
  lastTimerSeconds = seconds;
  Serial.print("TIMER ON seconds="); Serial.print(seconds);
  Serial.print(" target="); char stamp[24]; formatStamp(timerTarget, stamp, sizeof(stamp));
  Serial.println(stamp);
}

// 取消倒计时并移除 Alarm0；若正在由于倒计时响铃，也立刻停声。
void cancelTimer() {
  rtc.disableAlarm(0);
  timerArmed = false;
  timerPending = false;
  if (ringing && ringSource == RING_TIMER) {
    stopRingingHardware();
    ringing = false;
    ringSource = RING_NONE;
    if (!alarmPending && screen == SCR_RINGING) { screen = SCR_HOME; showHome(); }
  }
  Serial.println("TIMER OFF");
}

// 保存每日闹钟：秒固定为 0，MATCH_HHMMSS 只比较时/分/秒，所以每天重复。
void setDailyAlarm(uint8_t hour, uint8_t minute) {
  if (!clockOK) return;
  if (ringing && ringSource == RING_ALARM) {
    stopRingingHardware();
    ringing = false;
    ringSource = RING_NONE;
    if (screen == SCR_RINGING) screen = SCR_HOME;
  }
  rtc.disableAlarm(1);
  alarmPending = false;
  const DateTime now = rtc.now();
  const DateTime target(now.year(), now.month(), now.day(), hour, minute, 0);
  rtc.setAlarm(1, target);
  rtc.enableAlarm(1, RTC_SAMD51::MATCH_HHMMSS);
  alarmEnabled = true;
  alarmHour = hour;
  alarmMinute = minute;
  Serial.print("ALARM ON at="); Serial.print(hour); Serial.print(':'); Serial.println(minute);
}

// 关闭每日闹钟并移除 Alarm1；若它正在响铃也停声。
void disableDailyAlarm() {
  rtc.disableAlarm(1);
  alarmEnabled = false;
  alarmPending = false;
  if (ringing && ringSource == RING_ALARM) {
    stopRingingHardware();
    ringing = false;
    ringSource = RING_NONE;
    if (!timerPending && screen == SCR_RINGING) { screen = SCR_HOME; showHome(); }
  }
  Serial.println("ALARM OFF");
}

// 网络校时、面板确认和串口 SET 共用写入流程。主循环单独负责 RTC 寄存器。
// 若倒计时在运行，修改墙钟前先保存剩余秒数，改完按新时间重建 Alarm0，
// 避免简单 rtc.adjust() 后绝对目标还停在旧日历上而导致倒计时突然跳变。
void applyRtcTime(const DateTime &target, bool fromNetwork) {
  DateTime old=rtc.now();
  const int32_t left=timerArmed ? (timerTarget-old).totalseconds() : 0;
  // 校时前先停用匹配。已到期的倒计时仍要响，不能因写时间而被清掉。
  rtc.disableAlarm(0);
  if (alarmEnabled) rtc.disableAlarm(1);
  if (timerArmed && left<=0) { timerPending=true; timerArmed=false; }
  // 周期校时时如向前修正几秒跨过当日闹钟，补一次提醒。初次或大幅校时不补响历史闹钟。
  if (alarmEnabled && fromNetwork && setThisBoot) {
    uint32_t before=old.unixtime(), after=target.unixtime();
    if (after>before && after-before<=60) {
      uint32_t due=(before/86400UL)*86400UL+alarmHour*3600UL+alarmMinute*60UL;
      if (due<=before) due+=86400UL;
      if (due<=after) alarmPending=true;
    }
  }
  rtc.adjust(target);
  if (timerArmed) {
    DateTime rebuilt=target;
    timerTarget=rebuilt+TimeSpan(left);
    rtc.setAlarm(0,timerTarget);
    rtc.enableAlarm(0,RTC_SAMD51::MATCH_YYMMDDHHMMSS);
  }
  if (alarmEnabled) rtc.enableAlarm(1,RTC_SAMD51::MATCH_HHMMSS);
  setThisBoot=true;
  networkSet=fromNetwork;
  retainedRtc=false;
  // 手动设置优先。丢弃上一次仍在路上的结果，等到下一轮周期再自动校时。
  ++generation;
  syncing=timeWaiting=false;
  netState=fromNetwork ? ClockNet::SUCCESS : ClockNet::OFF;
  nextSync=millis()+RESYNC_MS;
}

// 校时只向后台发任务。即使热点不存在，菜单、倒计时和闹钟仍由主循环独立处理。
void requestSync() {
  if (!netReady) {
    Serial.println(ClockNet::hasProfile() ? "SYNC unavailable: network task" : "SYNC unavailable: edit WiFiLocal.h");
    return;
  }
  if (syncing || timeWaiting) return;
  syncStarted=millis();
  syncing=true;
  netState=ClockNet::SCAN;
  DateTime estimate=rtc.now();
  if (!setThisBoot && !retainedRtc) estimate=DateTime(__DATE__,__TIME__);
  uint32_t guess=uint32_t(int64_t(estimate.unixtime())-int64_t(UTC_OFFSET_MIN)*60);
  ClockNet::request(++generation,guess);
  Serial.println("SYNC=WIFI SCAN");
  if (screen==SCR_HOME) { drawClockBadge(); if (!setThisBoot) drawClockValues(); }
}

// 编辑、响铃时暂存结果，不切走用户的界面。恢复主界面后补上这段耗时再写 RTC。
void serviceSync() {
  if (!netReady) return;
  ClockNet::Result r;
  if (ClockNet::poll(r) && r.id==generation && syncing) {
    netState=r.state;
    Serial.print("SYNC="); Serial.println(netStatus());
    if (r.state==ClockNet::SUCCESS) {
      pendingTime=r; timeWaiting=true; syncing=false;
    } else if (r.state==ClockNet::NOT_FOUND || r.state==ClockNet::JOIN_ERROR || r.state==ClockNet::NTP_ERROR) {
      syncing=false;
      nextSync=millis()+RETRY_MS;
    }
    if (screen==SCR_HOME && !timeWaiting) {
      drawClockBadge();
      if (!syncing && !setThisBoot) drawClockValues();
    }
  }
  const uint32_t now=millis();
  if (syncing && now-syncStarted>=90000UL) {
    ++generation; syncing=false; netState=ClockNet::BUSY_TIMEOUT;
    nextSync=now+RETRY_MS;
    Serial.println("SYNC=NET TIMEOUT");
    if (screen==SCR_HOME) { drawClockBadge(); drawClockValues(); }
  }
  if (timeWaiting && now-pendingTime.receivedAt>120000UL) {
    timeWaiting=false;
    nextSync=now;
  }
  if (screen!=SCR_HOME || ringing || timerPending || alarmPending) return;
  if (timeWaiting) {
    uint32_t local=pendingTime.localTime+(now-pendingTime.receivedAt+500)/1000;
    if (local>=2966371200UL) { timeWaiting=false; nextSync=now+RETRY_MS; return; }
    applyRtcTime(DateTime(local),true);
    showHome();
    Serial.println("NTP adjusted; RTC read back:");
    showTime();
    lastSerialPrint=millis();
  } else if (!syncing && int32_t(now-nextSync)>=0) requestSync();
}

// 面板调整时间栏位。修改年月后把日限制到该月真实天数，闰年二月自动适配。
void adjustClockField(int delta) {
  switch (editField) {
    case 0: editClock.year = (uint16_t)wrapValue(editClock.year, delta, 2000, 2063); break;
    case 1: editClock.month = (uint8_t)wrapValue(editClock.month, delta, 1, 12); break;
    case 2: editClock.day = (uint8_t)wrapValue(editClock.day, delta, 1, daysInMonth(editClock.year, editClock.month)); break;
    case 3: editClock.hour = (uint8_t)wrapValue(editClock.hour, delta, 0, 23); break;
    case 4: editClock.minute = (uint8_t)wrapValue(editClock.minute, delta, 0, 59); break;
    default: editClock.second = (uint8_t)wrapValue(editClock.second, delta, 0, 59); break;
  }
  const uint8_t limit = daysInMonth(editClock.year, editClock.month);
  if (editClock.day > limit) editClock.day = limit;
}

void adjustTimerField(int delta) {
  const uint8_t limits[] = {23, 59, 59};
  editTimer[editField] = (uint8_t)wrapValue(editTimer[editField], delta, 0, limits[editField]);
}

void adjustAlarmField(int delta) {
  editAlarm[editField] = (uint8_t)wrapValue(editAlarm[editField], delta, 0, editField == 0 ? 23 : 59);
}

void openTimeEditor() {
  // 没有任何有效时间时只把编译日期用作编辑起点，未经确认绝不把它当成当前时间。
  const DateTime now = (setThisBoot || retainedRtc) ? rtc.now() : DateTime(__DATE__,__TIME__);
  editClock.year = now.year(); editClock.month = now.month(); editClock.day = now.day();
  editClock.hour = now.hour(); editClock.minute = now.minute(); editClock.second = now.second();
  editField = 0; editNote[0] = 0; screen = SCR_TIME; drawEditor();
}

void openTimerEditor() {
  editTimer[0] = (uint8_t)(lastTimerSeconds / 3600);
  editTimer[1] = (uint8_t)((lastTimerSeconds / 60) % 60);
  editTimer[2] = (uint8_t)(lastTimerSeconds % 60);
  editField = 0; editNote[0] = 0; screen = SCR_TIMER; drawEditor();
}

void openAlarmEditor() {
  editAlarm[0] = alarmHour; editAlarm[1] = alarmMinute;
  editField = 0; editNote[0] = 0; screen = SCR_ALARM; drawEditor();
}

// 在最后一个栏位再次确认时执行真正写入。屏幕确认值成功后才回到主界面。
void commitEditor() {
  if (screen == SCR_TIME) {
    const DateTime target(editClock.year, editClock.month, editClock.day,
                          editClock.hour, editClock.minute, editClock.second);
    applyRtcTime(target,false);
    screen = SCR_HOME;
    showHome();
    Serial.println("PANEL TIME SET accepted; read back:");
    lastSerialPrint = millis();
    showTime();
  } else if (screen == SCR_TIMER) {
    const uint32_t seconds = (uint32_t)editTimer[0] * 3600UL +
                             (uint32_t)editTimer[1] * 60UL + editTimer[2];
    if (seconds == 0) {
      strcpy(editNote, "TIMER NEEDS > 0 SECONDS");
      drawEditor();
      return;
    }
    startTimer(seconds);
    screen = SCR_HOME;
    showHome();
  } else if (screen == SCR_ALARM) {
    setDailyAlarm(editAlarm[0], editAlarm[1]);
    screen = SCR_HOME;
    showHome();
  }
}

// ------------------------------ 事件分派 ------------------------------------
// 主界面的 A/B（以及五向上下）翻菜单；五向左右也给同样的上一项/下一项。
void handleHomeEvent(InputPad::Event event) {
  if (event == InputPad::OK) {
    if (menuIndex == 0) openTimeEditor();
    else if (menuIndex == 1) openTimerEditor();
    else if (menuIndex == 2) openAlarmEditor();
    else if (menuIndex == 4) requestSync();
    else {
      cancelTimer();
      disableDailyAlarm();
      screen = SCR_HOME;
      showHome();
    }
  } else {
    const int delta = (event == InputPad::UP || event == InputPad::LEFT) ? -1 :
                      (event == InputPad::DOWN || event == InputPad::RIGHT) ? 1 : 0;
    if (delta) {
      menuIndex = (uint8_t)wrapValue(menuIndex, delta, 0, 4);
      drawHome();
    }
  }
}

// 编辑界面的加减和换栏。B/A 走一步；五向上下长按会由 InputPad 自动重复。
void handleEditEvent(InputPad::Event event) {
  const uint8_t fieldCount = screen == SCR_TIME ? 6 : (screen == SCR_TIMER ? 3 : 2);
  if (event == InputPad::UP || event == InputPad::DOWN) {
    const int delta = event == InputPad::UP ? 1 : -1;
    if (screen == SCR_TIME) adjustClockField(delta);
    else if (screen == SCR_TIMER) adjustTimerField(delta);
    else adjustAlarmField(delta);
    editNote[0] = 0;
    drawEditor();
  } else if (event == InputPad::LEFT || event == InputPad::RIGHT) {
    const int delta = event == InputPad::RIGHT ? 1 : -1;
    editField = (uint8_t)wrapValue(editField, delta, 0, fieldCount - 1);
    editNote[0] = 0;
    drawEditor();
  } else if (event == InputPad::OK) {
    editNote[0] = 0;
    if (editField + 1 < fieldCount) {
      ++editField;
      drawEditor();
    } else {
      commitEditor();
    }
  }
}

// --------------------------- 蜂鸣器节奏状态机 --------------------------------
// 这里的 noTone 只关闭方波；名称保留为硬件停声入口，供取消/确认统一调用。
void stopRingingHardware() {
  noTone(WIO_BUZZER);
  pinMode(WIO_BUZZER, OUTPUT);
  digitalWrite(WIO_BUZZER, LOW); // 停声后保持低电平，不让换能器长时间通过直流
}

void startRinging(RingSource source) {
  ringing = true;
  ringSource = source;
  ringStep = 0;
  ringPhaseAt = millis();
  screen = SCR_RINGING;
  tone(WIO_BUZZER, RING_HZ); // 内置 tone() 用定时器产生连续方波，不阻塞主循环
  drawRinging();
  Serial.println(source == RING_TIMER ? "RING=TIMER" : "RING=ALARM");
}

// 非阻塞节奏：140ms 响、100ms 停、两次，然后 320ms 长响、500ms 停，循环。
// 主循环始终可以扫描按键，因此响铃期间按 C 能立即停止，不需要等整个循环结束。
void updateRinging(uint32_t now) {
  if (!ringing) return;
  if (now - ringPhaseAt < RING_PHASE_MS[ringStep]) return;
  ringPhaseAt = now;
  ringStep = (ringStep + 1) % (sizeof(RING_PHASE_MS) / sizeof(RING_PHASE_MS[0]));
  if ((ringStep & 1) == 0) tone(WIO_BUZZER, RING_HZ);
  else noTone(WIO_BUZZER);
}

// 用户按 C 或五向中间确认：停声并返回主界面；若另一类提醒在响铃期间到期，
// 它会在下一轮事件处理中接着响，不会因这一次确认被悄悄丢掉。
void acknowledgeRinging() {
  const RingSource done = ringSource;
  stopRingingHardware();
  ringing = false;
  ringSource = RING_NONE;
  Serial.println(done == RING_TIMER ? "ALARM ACK=TIMER" : "ALARM ACK=DAILY");
  if (!timerPending && !alarmPending) {
    screen = SCR_HOME;
    showHome();
  }
}

// ------------------------------ 串口控制 ------------------------------------
// 保留上一版的严格校验格式，另加 TIMER/ALARM；所有写入都调用面板共用的动作函数。
void handleCommand() {
  line[used] = '\0';
  ClockFields v;
  uint32_t seconds = 0;
  uint8_t hour = 0, minute = 0;
  // USB 工具先只读查询，确认是这个时钟固件后才发送 SET，避免向其他串口设备写时间。
  if (!tooLong && !strcmp(line,"TIME?")) {
    Serial.print("WIO_T06 UTC_MIN="); Serial.println(UTC_OFFSET_MIN);
    showTime();
  } else if (!tooLong && !strcmp(line,"SYNC")) {
    requestSync();
  } else if (!tooLong && parseClock(line, v)) {
    const DateTime target(v.year, v.month, v.day, v.hour, v.minute, v.second);
    applyRtcTime(target,false);
    if (screen != SCR_RINGING) { screen = SCR_HOME; showHome(); }
    Serial.println("SET accepted; read back:");
    lastSerialPrint = millis();
    showTime();
  } else if (!tooLong && strcmp(line, "TIMER OFF") == 0) {
    cancelTimer();
    if (screen != SCR_RINGING) { screen = SCR_HOME; showHome(); }
  } else if (!tooLong && parseTimer(line, seconds)) {
    startTimer(seconds);
    if (screen != SCR_RINGING) { screen = SCR_HOME; showHome(); }
  } else if (!tooLong && strcmp(line, "ALARM OFF") == 0) {
    disableDailyAlarm();
    if (screen != SCR_RINGING) { screen = SCR_HOME; showHome(); }
  } else if (!tooLong && parseAlarm(line, hour, minute)) {
    setDailyAlarm(hour, minute);
    if (screen != SCR_RINGING) { screen = SCR_HOME; showHome(); }
  } else {
    Serial.println("Invalid command. SYNC | TIME? | SET YYYY-MM-DD HH:MM:SS | TIMER HH:MM:SS | TIMER OFF | ALARM HH:MM | ALARM OFF");
  }
  used = 0;
  tooLong = false;
}

void serialControl() {
  while (Serial.available()) {
    const int c = Serial.read();
    if (c == '\r' || c == '\n') {
      if (used || tooLong) handleCommand();
    } else if (c < 32 || c > 126 || used >= sizeof(line) - 1) {
      tooLong = true;
    } else {
      line[used++] = (char)c;
    }
  }
}

// 每秒状态用于串口留证：日期时间来自 RTC，TIMER_LEFT 是当前 RTC 与目标之差，
// ALARM 只在 MATCH_HHMMSS 使能时显示 ON。未校准时保留上一版关键前缀。
void showTime() {
  const DateTime t = rtc.now();
  char stamp[24];
  formatStamp(t, stamp, sizeof(stamp));
  Serial.print(setThisBoot ? "RTC=" : "UNVERIFIED RTC=");
  Serial.print(stamp);
  Serial.print("  SOURCE="); Serial.print(networkSet ? "NTP" : setThisBoot ? "MANUAL" : "UNVERIFIED");
  Serial.print("  TIMER_LEFT=");
  if (timerArmed) {
    int32_t left = (timerTarget - t).totalseconds();
    Serial.print(left > 0 ? left : 0);
  } else {
    Serial.print("OFF");
  }
  Serial.print("  DAILY=");
  if (alarmEnabled) {
    Serial.print(alarmHour); Serial.print(':'); Serial.print(alarmMinute); Serial.print(" ON");
  } else {
    Serial.print("OFF");
  }
  Serial.println();
  if (!setThisBoot) Serial.println("Unverified. Use SYNC, TIME or serial SET.");
}

// ------------------------------- Arduino 入口 --------------------------------
void setup() {
  Serial.begin(115200);          // 115200 便于直接复制 ASCII 日志；打开监视器不会重置板子
  pad.begin();
  pinMode(WIO_BUZZER, OUTPUT);
  digitalWrite(WIO_BUZZER, LOW);
  lcd.begin();
  lcd.setRotation(3);            // 横屏旋转，使面向屏幕时顶部左侧为 C 键
  pinMode(LCD_BACKLIGHT, OUTPUT);
  digitalWrite(LCD_BACKLIGHT, HIGH);
  clockOK = rtc.begin();         // 配置 32 kHz 晶振/RTC；默认从 2000-01-01 00:00:00 起
  if (clockOK) {
    rtc.disableAlarm(0);         // 清除上一次运行可能遗留的匹配使能
    rtc.disableAlarm(1);
    rtc.attachInterrupt(onRtcAlarm); // 注册中断回调，后续由硬件比较闹铃寄存器
    DateTime boot=rtc.now();
    ClockFields fields={boot.year(),boot.month(),boot.day(),boot.hour(),boot.minute(),boot.second()};
    retainedRtc=validClockFields(fields) && boot.year()>=2024;
    netReady=ClockNet::begin();
    nextSync=millis()+300;
  }
  screen = SCR_HOME;
  showHome();
}

void loop() {
  if (!clockOK) {
    if (millis() - lastSerialPrint >= 2000) {
      lastSerialPrint = millis();
      Serial.println("RTC init failed");
    }
    delay(2);
    return;
  }
  serialControl();
  const InputPad::Event event = pad.poll();

  // 先检查硬件事件，让到点提醒优先于正在编辑的界面；中断只写标志，这里在主循环响应。
  handleRtcEvents();
  if (screen == SCR_RINGING) {
    if (event == InputPad::OK) acknowledgeRinging();
  } else if (event == InputPad::OK && screen == SCR_HOME) {
    handleHomeEvent(event);
  } else if (event != InputPad::NONE) {
    if (screen == SCR_HOME) handleHomeEvent(event);
    else handleEditEvent(event);
  }
  updateRinging(millis());
  serviceSync();

  // 主界面只在 RTC 秒数变化时重画，不占用全屏高频刷新；编辑和响铃由事件重画。
  const uint32_t now = millis();
  if (screen == SCR_HOME && now - lastHomeDraw >= 120) {
    const int second = rtc.now().second();
    if (second != lastHomeSecond) {
      lastHomeSecond = second;
      lastHomeDraw = now;
      drawClockValues();
    } else {
      lastHomeDraw = now;
    }
  }
  if (now - lastSerialPrint >= 1000) {
    lastSerialPrint = now;
    showTime();
  }
  delay(2);
}
