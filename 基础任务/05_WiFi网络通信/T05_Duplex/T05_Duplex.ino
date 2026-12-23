/*
 * ============================================================================
 * 可选扩展：任务 5 的局域网双向消息演示（需先启动任务五 tools 目录下的 lan_server.py）
 * ============================================================================
 * 它不替代验收主程序 T05_WiFi；主程序仍负责显示 IP、校验外网正文和 LAN 随机码。
 * 本程序回答“电脑与开发板能否互传消息”：
 *   电脑 → 开发板：浏览器打开 http://<电脑IP>:8080/ 输入 1~32 个可见 ASCII，
 *                  板子每 2 秒 HTTP GET 取一条，屏幕显示后 POST 回传确认编号。
 *   开发板 → 电脑：串口监视器输入 “SEND HELLO PC”（不带引号），板子用
 *                  HTTP POST 回传，浏览器事件记录立即出现这条消息。
 *   首次还要告诉板子电脑的 IPv4：串口输入 “SERVER <PC IPv4>” （按实际填）。
 * 说明：
 *   - 本目录的 WiFiLocal.h 只供双向通信扩展使用。请在自己的副本中填写网络信息。
 *     T05_WiFi 和 T06_Clock 各自配置。公开分享前请将三份 WiFiLocal.h 全部恢复为空模板。
 *   - 服务器只接受 ASCII 短消息；中文需要字库、UTF-8 解码和滚动布局，超出本演示。
 *   - 请求是阻塞式短连接，一次请求最多占用约 2.4 秒（连接 0.9 秒 + 响应 1.5 秒）；
 *     收到消息后还要发送确认，最坏约 5 秒。此时串口输入由硬件缓冲，网络恢复后
 *     继续处理。它是演示固件，不是实时聊天室。
 * ============================================================================
 */
#include <rpcWiFi.h>
#include <TFT_eSPI.h>
#include "WiFiLocal.h"

WiFiClient client;          // rpcWiFi 的轻量 TCP 客户端：一次请求后由服务器关闭
TFT_eSPI lcd;
IPAddress pcIP;            // 全 0 表示尚未通过 SERVER 命令配置电脑地址
const uint16_t SERVER_PORT = 8080;
const uint32_t POLL_INTERVAL_MS = 2000;

const uint16_t BG = 0x08E5, CARD = 0x1148, RAIL = 0x21EA, MUTED = 0x9D37;
const uint16_t MINT = 0x46D6, ICE = 0x64DF, GOLD = 0xFE29, RED = 0xFC50, WHITE = 0xFFFF;

char boardIP[16] = "--";
char lastRecv[33] = "";       // 最近一条电脑→开发板正文，保留到下一次覆盖
char lastSend[33] = "";       // 最近一条电脑已确认收到的正文；发送失败时保留上一条成功记录
char note[18] = "BOOT";       // 顶栏状态字，不是日志；完整记录在电脑服务中
char commandLine[48];         // SERVER 最长为 7+15=22 字符，SEND 最长为 5+32=37 字符
size_t commandUsed = 0;
bool commandTooLong = false;
uint32_t lastPollAt = 0;

// ---------------------------- 显示与地址工具 ---------------------------------
// 把 IPAddress 写成点分十进制。WiFi.localIP() 与 pcIP 均复用，避免显示不一致。
void ipToText(IPAddress ip, char *out, size_t size) {
  snprintf(out, size, "%u.%u.%u.%u", (unsigned)ip[0], (unsigned)ip[1],
           (unsigned)ip[2], (unsigned)ip[3]);
}

// 只重画文字状态。消息正文用可见 ASCII，因此固定点阵字体不会出现缺字。
void drawScreen() {
  char pcText[24] = "SERIAL: SERVER <PC IP>";
  if (pcIP != IPAddress(0, 0, 0, 0)) {
    char addr[16]; ipToText(pcIP, addr, sizeof(addr));
    snprintf(pcText, sizeof(pcText), "PC  %s:%u", addr, (unsigned)SERVER_PORT);
  }
  lcd.fillScreen(BG);
  lcd.fillRect(12, 10, 4, 20, MINT);
  lcd.setTextColor(WHITE, BG); lcd.drawString("05  LAN DUPLEX", 24, 12, 2);
  lcd.setTextColor(!strcmp(note, "READY") || !strcmp(note, "ACK") || !strcmp(note, "SENT") ? MINT : GOLD, BG);
  lcd.drawRightString(note, 308, 12, 2);
  lcd.drawFastHLine(12, 36, 296, RAIL);
  lcd.setTextColor(MINT, BG); lcd.drawString("WIO", 14, 45, 2);
  lcd.setTextColor(WHITE, BG); lcd.drawString(boardIP, 58, 45, 2);
  lcd.setTextColor(pcIP == IPAddress(0, 0, 0, 0) ? GOLD : ICE, BG);
  lcd.drawString(pcText, 14, 64, 2);
  lcd.drawFastHLine(12, 86, 296, RAIL);

  lcd.setTextColor(ICE, BG); lcd.drawString("FROM PC  /  RECEIVED", 14, 95, 2);
  if (lastRecv[0] == 0) {
    lcd.setTextColor(MUTED, BG); lcd.drawCentreString("(waiting...)", 160, 131, 4);
  } else {
    char l1[17], l2[17];
    strncpy(l1, lastRecv, 16); l1[16] = 0;
    if (strlen(lastRecv) > 16) { strncpy(l2, lastRecv + 16, 16); l2[16] = 0; }
    else l2[0] = 0;
    lcd.setTextColor(GOLD, BG); lcd.drawCentreString(l1, 160, 116, 4);
    lcd.drawCentreString(l2, 160, 144, 4);
  }
  lcd.drawFastHLine(12, 176, 296, RAIL);
  lcd.setTextColor(MUTED, BG); lcd.drawString("TO PC  /  LAST SENT", 14, 184, 2);
  lcd.setTextColor(lastSend[0] ? MINT : MUTED, BG);
  lcd.drawString(lastSend[0] ? lastSend : "SERIAL: SEND TEXT", 14, 203, 2);
}

// 顶栏状态只在文字变化时重画，避免每次空轮询整屏闪一下。
// 需要强制刷新刚变化的消息时，可先把 note 改掉再调用 drawScreen()。
void setNote(const char *next) {
  if (strcmp(note, next) == 0) return;
  snprintf(note, sizeof(note), "%s", next);
  drawScreen();
}

void drawBoot(const char *line, uint16_t color) {
  lcd.fillScreen(BG);
  lcd.fillRect(12, 10, 4, 20, MINT);
  lcd.setTextColor(WHITE, BG); lcd.drawString("05  LAN DUPLEX", 24, 12, 2);
  lcd.drawFastHLine(12, 36, 296, RAIL);
  lcd.setTextColor(color, BG); lcd.drawCentreString(line, 160, 112, 4);
}

// --------------------------- 最小 HTTP/1.0 客户端 -----------------------------
// 逐字节读到换行，不构造 Arduino String，固定缓冲区适合内存紧张的 SAMD51。
// 超时以毫秒计；返回 false 时调用者停止连接即可，不让坏网络拖住无限久。
bool readLine(uint32_t deadline, char *out, size_t cap) {
  size_t n = 0;
  while ((int32_t)(millis() - deadline) < 0) {
    while (client.available()) {
      const char ch = (char)client.read();
      if (ch == '\n') { out[n] = 0; return true; }
      if (ch != '\r' && n + 1 < cap) out[n++] = ch;
    }
    if (!client.connected() && !client.available()) break;
    delay(1);
  }
  out[n] = 0;
  return false;
}

// 发起一次请求并返回 HTTP 状态码；-1 连接失败，-2 未配置电脑，-3 读响应失败。
// body 为 nullptr 时不发 Content-Length（GET）；有 body 时附上 application/x-www-form-urlencoded。
// 可优化：把轮询改成异步 TCP，但会显著增加状态机代码，演示保持短请求更易讲清。
int httpCall(const char *method, const char *path, const char *body, char *out, size_t cap) {
  if (pcIP == IPAddress(0, 0, 0, 0)) return -2;
  if (out && cap) out[0] = 0;
  client.stop();                       // 清掉上一次可能未读完的套接字
  // rpcWiFi 的 connect 超时单位是毫秒；给 TCP 握手设上限，避免电脑不在线时卡死主循环。
  if (!client.connect(pcIP, SERVER_PORT, 900)) return -1;
  client.print(method); client.print(' '); client.print(path); client.print(" HTTP/1.0\r\n");
  client.print("Host: "); char addr[16]; ipToText(pcIP, addr, sizeof(addr));
  client.print(addr); client.print(':'); client.print(SERVER_PORT); client.print("\r\n");
  client.print("Cache-Control: no-store\r\n");
  if (body) {
    client.print("Content-Type: application/x-www-form-urlencoded\r\n");
    client.print("Content-Length: "); client.print(strlen(body)); client.print("\r\n");
  }
  client.print("Connection: close\r\n\r\n");
  if (body) client.print(body);

  char line[160];
  uint32_t deadline = millis() + 1500;
  if (!readLine(deadline, line, sizeof(line))) { client.stop(); return -3; }
  const char *space = strchr(line, ' ');
  if (!space) { client.stop(); return -3; }
  const int status = atoi(space + 1);
  int contentLength = -1;
  while (readLine(deadline, line, sizeof(line)) && line[0]) {
    if (strncasecmp(line, "Content-Length:", 15) == 0) contentLength = atoi(line + 15);
  }
  if (out && cap) {
    size_t want = contentLength < 0 ? cap - 1 : (size_t)contentLength;
    if (want > cap - 1) want = cap - 1;
    size_t n = 0;
    while (n < want && (int32_t)(millis() - deadline) < 0) {
      while (n < want && client.available()) out[n++] = (char)client.read();
      if (!client.connected() && !client.available()) break;
      delay(1);
    }
    out[n] = 0;
  }
  client.stop();
  return status;
}

// 表单 URL 编码：字母数字与 -_.~ 原样，其余字节写 %HH。
// 服务器严格解码；空格用 %20 而不是加号，串口文本中的 + 也不会被误当空格。
void urlEncode(const char *text, char *out, size_t cap) {
  static const char HEX_DIGITS[] = "01234" "56789ABCDEF"; // 避开 Arduino Print.h 的 HEX 数值宏
  size_t n = 0;
  for (const unsigned char *p = (const unsigned char *)text; *p; ++p) {
    const bool plain = (*p >= 'A' && *p <= 'Z') || (*p >= 'a' && *p <= 'z') ||
                       (*p >= '0' && *p <= '9') || *p == '-' || *p == '_' || *p == '.' || *p == '~';
    if (plain && n + 1 < cap) out[n++] = (char)*p;
    else if (n + 3 < cap) { out[n++] = '%'; out[n++] = HEX_DIGITS[*p >> 4]; out[n++] = HEX_DIGITS[*p & 15]; }
  }
  out[n] = 0;
}

// 把 text 编码为表单并 POST 到指定接口；用来发送消息和确认编号。
bool postText(const char *path, const char *text) {
  char encoded[104]; urlEncode(text, encoded, sizeof(encoded));
  char body[112]; snprintf(body, sizeof(body), "text=%s", encoded);
  char reply[24];
  return httpCall("POST", path, body, reply, sizeof(reply)) == 200;
}

// ---------------------------- 双向传输业务逻辑 -------------------------------
// 轮询服务器队列：NONE 表示暂无消息；MSG <id> <text> 表示拿到一条。
// 先更新屏幕，再发送 ACK，让网页状态变成“已显示并确认”，比仅“服务器已收下”更有说服力。
void pollIncoming() {
  if (pcIP == IPAddress(0, 0, 0, 0)) { setNote("SET SERVER"); return; }
  char reply[96];
  const int status = httpCall("GET", "/api/board/incoming", nullptr, reply, sizeof(reply));
  if (status != 200) { setNote(status == -1 ? "NO SERVER" : "RETRY"); return; }
  if (strncmp(reply, "NONE", 4) == 0) {
    if (!strcmp(note, "READY")) return;
    setNote("READY");
    return;
  }
  if (strncmp(reply, "MSG ", 4) != 0) { setNote("BAD REPLY"); return; }
  char *end = nullptr;
  const unsigned long id = strtoul(reply + 4, &end, 10);
  if (end == reply + 4 || *end != ' ' || id == 0) { setNote("BAD REPLY"); return; }
  // 服务器限制正文最多 32 个可见 ASCII；这里再次限定拷贝长度以保护固定缓冲区。
  char text[33]; strncpy(text, end + 1, 32); text[32] = 0;
  for (int i = 0; text[i]; ++i) if (text[i] == '\r' || text[i] == '\n') text[i] = 0;
  strncpy(lastRecv, text, sizeof(lastRecv) - 1); lastRecv[sizeof(lastRecv) - 1] = 0;
  snprintf(note, sizeof(note), "GOT #%lu", id);
  drawScreen();
  Serial.print("LAN_RX id="); Serial.print(id); Serial.print(" text="); Serial.println(lastRecv);
  char idText[12]; snprintf(idText, sizeof(idText), "%lu", id);
  const bool acked = postText("/api/board/ack", idText);
  snprintf(note, sizeof(note), "%s", acked ? "ACK" : "GOT");
  drawScreen();
  Serial.println(acked ? "LAN_ACK OK" : "LAN_ACK FAILED");
}

// 把串口里刚输入的 SEND 正文回传电脑；只有 HTTP 200 才记为 SENT，
// 失败时保留上一条成功发送的内容，不能把“尝试发送”显示成“已送达”。
void sendToPC(const char *text) {
  const size_t len = strlen(text);
  if (len == 0 || len > 32) { Serial.println("SEND needs 1~32 ASCII chars"); return; }
  for (size_t i = 0; i < len; ++i) {
    if (text[i] < 32 || text[i] > 126) { Serial.println("Only visible ASCII is supported"); return; }
  }
  char attempt[33];
  strncpy(attempt, text, sizeof(attempt) - 1); attempt[sizeof(attempt) - 1] = 0;
  const bool ok = postText("/api/board/outgoing", attempt);
  if (ok) snprintf(lastSend, sizeof(lastSend), "%s", attempt);
  snprintf(note, sizeof(note), "%s", ok ? "SENT" : "SEND FAIL");
  drawScreen();
  Serial.print(ok ? "SEND OK text=" : "SEND FAILED text="); Serial.println(attempt);
}

// ------------------------------ 串口命令解析 --------------------------------
void handleCommand() {
  commandLine[commandUsed] = 0;
  if (!commandTooLong && strncmp(commandLine, "SERVER ", 7) == 0) {
    unsigned a, b, c, d; char extra;
    if (sscanf(commandLine + 7, "%u.%u.%u.%u%c", &a, &b, &c, &d, &extra) == 4 &&
        a <= 255 && b <= 255 && c <= 255 && d <= 255) {
      pcIP = IPAddress(a, b, c, d);
      Serial.print("PC_SERVER="); Serial.print(a); Serial.print('.'); Serial.print(b);
      Serial.print('.'); Serial.print(c); Serial.print('.'); Serial.println(d);
      snprintf(note, sizeof(note), "READY"); drawScreen();
    } else {
      Serial.println("Usage: SERVER 192.168.1.20");
    }
  } else if (!commandTooLong && strncmp(commandLine, "SEND ", 5) == 0) {
    char *text = commandLine + 5;
    while (*text == ' ') ++text;
    char *end = text + strlen(text);
    while (end > text && end[-1] == ' ') *--end = 0;
    sendToPC(text);
  } else {
    Serial.println("Commands: SERVER <PC IPv4> | SEND <1~32 ASCII>. Also web console at / on PC:8080.");
  }
  commandUsed = 0;
  commandTooLong = false;
}

void serialControl() {
  while (Serial.available()) {
    const int c = Serial.read();
    if (c == '\r' || c == '\n') {
      if (commandUsed || commandTooLong) handleCommand();
    } else if (c < 32 || c > 126 || commandUsed >= sizeof(commandLine) - 1) {
      commandTooLong = true;
    } else {
      commandLine[commandUsed++] = (char)c;
    }
  }
}

// ------------------------------- WiFi 与入口 ---------------------------------
// 复用主程序的凭据；与热点建立关联并阻塞等待 DHCP 给出非零地址（最长约 20 s）。
// 本可选程序优先保证演示易读，所以这里直接等待；失败由 loop 重试，屏幕给原因。
// 可优化：像 T05_WiFi 那样把 JOINING 做成非阻塞状态机，断网时也能随时重画界面。
bool joinNetwork() {
  drawBoot("JOINING HOTSPOT", GOLD);
  const size_t n = strlen(HOTSPOT_NAME), k = strlen(HOTSPOT_KEY);
  if (n == 0 || n > 31 || k < 8 || k > 63) {
    drawBoot("EDIT WiFiLocal.h", RED); Serial.println("WiFiLocal.h not configured");
    return false;
  }
  WiFi.mode(WIFI_STA);
  WiFi.disconnect();
  WiFi.begin(HOTSPOT_NAME, HOTSPOT_KEY);
  const uint32_t start = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - start < 20000) delay(100);
  if (WiFi.status() != WL_CONNECTED) {
    WiFi.disconnect(); drawBoot("WIFI RETRY IN 3s", RED);
    Serial.println("WiFi join failed"); return false;
  }
  const IPAddress ip = WiFi.localIP();
  if (ip == IPAddress(0, 0, 0, 0)) { drawBoot("NO DHCP ADDRESS", RED); return false; }
  ipToText(ip, boardIP, sizeof(boardIP));
  Serial.print("BOARD_IP="); Serial.println(boardIP);
  Serial.println("Send SERVER <PC IPv4>, then SEND <text> to push a message.");
  return true;
}

// setup：初始化串口、横屏和背光；先试连热点，成功才画带 IP 的主界面。
void setup() {
  Serial.begin(115200);
  lcd.begin(); lcd.setRotation(3);
  pinMode(LCD_BACKLIGHT, OUTPUT); digitalWrite(LCD_BACKLIGHT, HIGH);
  drawBoot("STARTING", MINT);
  if (joinNetwork()) { strcpy(note, "READY"); drawScreen(); }
}

// loop：每轮先收串口命令（SERVER 设电脑地址、SEND 发消息）；WiFi 掉线会重连；
// WiFi 正常时每 2 s 轮询一次收件箱，收到后显示并回 ACK。delay(2) 让轮询之外能响应串口。
void loop() {
  serialControl();
  if (WiFi.status() != WL_CONNECTED) {
    strcpy(boardIP, "--");
    if (!joinNetwork()) delay(3000); // 失败后短暂退避，避免高频重复连接；成功则重画主界面
    strcpy(note, "READY"); drawScreen();
    lastPollAt = millis();
    return;
  }
  if (millis() - lastPollAt >= POLL_INTERVAL_MS) {
    lastPollAt = millis();
    pollIncoming();
  }
  delay(2);
}
