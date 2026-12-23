/*
 * 任务 5 主程序。WiFi → 获得 IP → HTTPS 访问百度首页 → 显示标题及正文摘录。
 * 板载 C 确定、B 上移、A 下移。串口 115200，可用 WEB / LAN <电脑IPv4> / PC <电脑IPv4> / TEST。
 * 【修改位置 1】WiFiLocal.h：修改 HOTSPOT_NAME（名称）和 HOTSPOT_KEY（密码）。
 * 【修改位置 2】SiteConfig.h：修改 SITE_HOST（域名）、SITE_PATH（路径）、SITE_LABEL（菜单）。
 * 【修改位置 3】SiteCA.h：换域名后如证书链不同，需要替换对应的公开根证书。
 * 私有配置只放在本机 WiFiLocal.h。T05_Duplex 是另一个独立的双向通信工程。
 */
#include <rpcWiFi.h>
#include <WiFiClientSecure.h>
#include <TFT_eSPI.h>
#include "WiFiLocal.h"
#include "SiteConfig.h"
#include "SiteCA.h"
#include "Response.h"
#include "TitleTicker.h"

static const char testHost[] = "www.msftconnecttest.com";
TaskPanel panel;
TitleTicker<188,12,122> titleLine;
TitleTicker<288,16,162> bodyLine;
Response response;
// rpcWiFi 1.1.0 的 available() 会先向无线模块请求 1024 字节，读取失败也可能只看到 0。
// 沿用同一库的 TLS 握手和证书验证，收包时使用其底层接口，按 256 字节读取并保留返回码。
// 此 HTTPS 连接只用 readBlock 收包，不混用库的另一套预读缓存。普通 LAN 仍使用 WiFiClient。
class PageClient : public WiFiClientSecure {
public:
  int readBlock(uint8_t *data,int size) {
    return sslclient ? get_ssl_receive(sslclient,data,size) : -1;
  }
};

// active 只指向正在使用的一个，后续收包和关闭操作可共用一套代码。
PageClient https;
WiFiClient http;
Client *active = nullptr;
IPAddress serverIP;
Resource target = WEB_PAGE;
// 主循环每次只推进当前阶段。BACKOFF 是 WiFi 本身掉线，RETRY_GET 是仍有 IP 但网页访问失败。
// 这样 DNS 或网站临时异常时，只重发请求，不需要反复断开热点。
enum Stage { EMPTY_KEYS, BACKOFF, JOINING, IDLE, READING, RETRY_GET };
Stage stage = IDLE;
char boardIP[16]="--", message[48]="";
bool verified=false, hasServer=false;
uint32_t started=0, lastCheck=0, lastPrint=0;
uint8_t failures=0;
uint32_t retryMs=0;
uint32_t bytesRead=0, lastData=0;
int lastTlsRead=0;
bool smallRequest=false;

// 把四段 IP 写成十进制字符串。四组最多 3 位数字，加三个点和结尾字符，共需 16 字节。
void ipText(IPAddress ip, char *dest) {
  snprintf(dest,16,"%u.%u.%u.%u",(unsigned)ip[0],(unsigned)ip[1],
           (unsigned)ip[2],(unsigned)ip[3]);
}

// 只负责刷新右侧菜单。移动高亮不会打断当前标题，按 C 才真正切换资源。
void drawActions() {
  panel.menu(SITE_LABEL,"LAN GET","REJOIN");
}

// 向串口报告本次结果，便于核对实拍。verified 为真才打印标题或正文，防止重试期间显示旧结果。
void report() {
  if (boardIP[0]!='-') {
    Serial.print("BOARD_IP="); Serial.println(boardIP);
  }
  Serial.print(target==WEB_PAGE ? "HTTPS: " : target==PC_PAGE ? "PC/LAN: " : target==LAN_TEXT ? "LAN: " : "TEST: ");
  Serial.println(message);
  if (verified) {
    Serial.print("HTTP "); Serial.println(response.code);
    if (response.page()) {
      Serial.print("TITLE="); Serial.println(response.title);
      if (response.description[0]) {
        Serial.print("DESCRIPTION="); Serial.println(response.description);
      }
      if (titleLine.missing || bodyLine.missing) Serial.println("LCD: missing glyph(s)");
    }
    if (!response.summaryOnly) { Serial.print("BODY="); Serial.println(response.body); }
    Serial.println("HTTP OK");
  }
  lastPrint=millis();
}

// 进度、出错原因或返回正文使用同一个区域。只有成功解析的网页可启动滚动。
void display(const char *label,const char *note,uint16_t color) {
  snprintf(message,sizeof(message),"%s",note);
  panel.status(label,color);
  panel.lcd.fillRect(10,48,193,105,panel.bg);
  panel.text("BOARD IP",13,50,panel.muted);
  panel.text(boardIP,13,70,panel.white,4);
  panel.lcd.drawFastHLine(13,101,180,panel.rail);
  char remote[16];
  ipText(serverIP,remote);
  panel.lcd.fillRect(12,157,296,38,panel.card);
  if (verified && response.page()) {
    panel.text(target==PC_PAGE ? "PC / LAN" : "HTTPS",13,104,panel.muted);
    panel.text(response.summaryOnly ? "DESCRIPTION" : "BODY",93,104,panel.mint);
    titleLine.begin(response.title);
    bodyLine.begin(response.content());
    titleLine.render(panel);
    bodyLine.render(panel);
  } else {
    panel.text(target==WEB_PAGE ? "HTTPS  /  443" : target==WEB_TEST ? "HTTP  /  80" : "LAN  /  8080",
               13,107,panel.muted);
    panel.text(target==WEB_PAGE ? SITE_HOST : target==WEB_TEST ? testHost :
               (hasServer ? remote : "PC IP required"),13,128,panel.white);
    panel.lcd.setTextColor(color,panel.card);
    panel.lcd.drawString(verified ? response.body : message,20,168,2);
  }
  report();
}

// 取得标题和文字后就释放套接字，避免下载网页剩余内容，也避免后续请求占用旧连接。
void closeRequest() {
  if (active) active->stop();
  active=nullptr;
}

// WiFi 未连上或掉线时清除旧 IP 和成功标记。记录时间交给 loop 计时，不用 delay 等 15 秒。
void offline(const char *why) {
  closeRequest();
  verified=false;
  strcpy(boardIP,"--");
  stage=BACKOFF;
  started=millis();
  display("OFFLINE",why,panel.gold);
}

// 先检查本机配置，再以 STA（无线终端）模式接入热点。DHCP 负责向路由器申请本机 IP。
// WiFi.begin 返回后还需检查网络状态和 IP，不能据此直接认定网页可访问。
void joinNetwork() {
  closeRequest();
  verified=false;
  failures=0;
  strcpy(boardIP,"--");
  size_t n=strlen(HOTSPOT_NAME), k=strlen(HOTSPOT_KEY);
  if (!n || n>31 || k<8 || k>63) {
    stage=EMPTY_KEYS;
    display("SETUP","Edit WiFiLocal.h",panel.gold);
    return;
  }
  // rpcWiFi 的 begin 自身会调用协处理器。先显示本步，返回后才开始 DHCP 计时。
  display("JOINING","Connecting to WiFi...",panel.gold);
  WiFi.mode(WIFI_STA);
  if (WiFi.begin(HOTSPOT_NAME,HOTSPOT_KEY)==WL_CONNECT_FAILED) {
    offline("WiFi failed / retry in 15s");
    return;
  }
  stage=JOINING;
  started=millis();
  lastCheck=started-300;
  display("DHCP","Getting board IP (20s)",panel.gold);
}

// 资源访问失败时保留 IP。每多失败一次，等待时间翻倍，最多 60 秒，防止频繁请求服务器。
void failed(const char *why) {
  closeRequest();
  verified=false;
  if (failures<3) ++failures;
  // 左移 0、1、2 位相当于乘以 1、2、4，依次得到 15、30、60 秒。
  retryMs=15000UL << (failures-1);
  stage=RETRY_GET;
  started=millis();
  char detail[48];
  snprintf(detail,sizeof(detail),"%s / retry %lus",why,(unsigned long)(retryMs/1000));
  display("GET FAILED",detail,panel.gold);
}

// 直连时使用最小 HTTP/1.0 请求。响应仍走 HTTPS，保留域名、SNI 和证书校验。
// 正常先读首页正文。如果没读到有效网页，再试开头 3072 字节，只需容纳标题和简介。
void startGet(bool small) {
  closeRequest();
  verified=false;
  smallRequest=small && target==WEB_PAGE;
  response.reset(target,smallRequest);
  bytesRead=0;
  lastTlsRead=0;
  char request[384];
  int size;
  if (target==WEB_PAGE) {
    display("HTTPS",smallRequest ? "Retry: first 3 KB" : "Connecting TLS / 443...",panel.ice);
    // DNS 由 connect 按域名解析。到这里已拿到 IP，TLS 失败无需重连 WiFi。
    https.setCACert(siteCA);
    if (!https.connect(SITE_HOST,443,15000)) {
      char detail[100]={};
      int err=https.lastError(detail,sizeof(detail));
      Serial.print("TLS_ERROR="); Serial.println(err);
      failed("DNS/TLS failed"); return;
    }
    active=&https;
    // identity 请求未压缩文本。末尾两个回车换行是 HTTP 请求头结束标记。
    size=snprintf(request,sizeof(request),
      "GET %s HTTP/1.0\r\nHost: %s\r\nAccept-Encoding: identity\r\n%sConnection: close\r\n\r\n",
      SITE_PATH,SITE_HOST,smallRequest ? "Range: bytes=0-3071\r\n" : "");
    Serial.print("GET https://"); Serial.print(SITE_HOST); Serial.println(SITE_PATH);
  } else if (target==LAN_TEXT || target==PC_PAGE) {
    if (!hasServer) {
      stage=IDLE;
      display("PC IP NEEDED","Serial: LAN <PC IP>",panel.gold);
      return;
    }
    display("LAN GET","Connecting to PC...",panel.ice);
    // 普通 TCP 的 rpcWiFi 1.1.0 用微秒字段做 select，保持 900 ms。
    if (!http.connect(serverIP,8080,900)) { failed("Check PC / 8080"); return; }
    active=&http;
    char remote[16];
    ipText(serverIP,remote);
    size=snprintf(request,sizeof(request),
      "GET %s HTTP/1.0\r\nHost: %s:8080\r\nConnection: close\r\n\r\n",
      target==PC_PAGE ? "/baidu" : "/wio.txt",remote);
  } else {
    display("WEB TEST","Connecting to test page...",panel.ice);
    if (!http.connect(testHost,80,900)) { failed("DNS or TCP error"); return; }
    active=&http;
    size=snprintf(request,sizeof(request),
      "GET /connecttest.txt HTTP/1.0\r\nHost: %s\r\nConnection: close\r\n\r\n",testHost);
  }
  if (size<=0 || (size_t)size>=sizeof(request)) { failed("Check URL length"); return; }
  if (active->write((const uint8_t *)request,size)!=(size_t)size) { failed("Send failed"); return; }
  stage=READING;
  started=lastData=millis();
  display("READING",response.page() ? "Reading title + text..." : "Reading text...",panel.ice);
}

// 首次读不到字节或连接提前结束，只额外发一次小段请求，之后按间隔重试。
// 若请求终止前已经读到了完整标题和简介，则直接使用真实简介并明确标注。
void readFailed(const char *why) {
  Serial.print("RX_BYTES="); Serial.println(bytesRead);
  Serial.print("HTTP_CODE="); Serial.println(response.code);
  if (target==WEB_PAGE) { Serial.print("TLS_READ="); Serial.println(lastTlsRead); }
  if (target==WEB_PAGE && !smallRequest && (response.code==0 || response.code==200)) {
    Serial.println(why);
    startGet(true);
  } else failed(why);
}

// 每轮读取一个小块。超时分为等待首字节、收包停滞和总时长三种，收到数据后重置停滞计时。
void readResponse() {
  uint32_t now=millis();
  // 电脑中转还需等待它访问百度，给这一模式留出更长的首字节等待时间。
  uint32_t firstByteMs=target==PC_PAGE ? 24000UL : 12000UL;
  bool timeout=now-started>=30000UL || now-lastData>=(bytesRead ? 6000UL : firstByteMs);
  if (timeout) {
    if (response.hasSummary()) {
      response.summaryOnly=true;
      response.state=Response::DONE;
    } else {
      readFailed(bytesRead ? "Read stalled" : "No response"); return;
    }
  } else {
    uint8_t chunk[256];
    int n=0;
    if (target==WEB_PAGE) {
      n=lastTlsRead=https.readBlock(chunk,sizeof(chunk));
      // 非阻塞读可能暂时返回负值。交给超时计时处理，不把“暂时无数据”当成读完。
    } else {
      int ready=active->available();
      if (ready>0) n=active->read(chunk,ready>256 ? 256 : ready);
      else if (!active->connected()) response.finish();
    }
    if (n>0) {
      lastData=millis();
      bytesRead+=n;
      for (int i=0; i<n; ++i) {
        response.feed(chunk[i]);
        if (response.state==Response::ERROR || response.state==Response::DONE) break;
      }
    }
  }
  if (response.state==Response::ERROR) { readFailed(response.error); return; }
  if (response.state==Response::DONE) {
    closeRequest();
    verified=true;
    failures=0;
    stage=IDLE;
    Serial.print("RX_BYTES="); Serial.println(bytesRead);
    display(response.code==206 ? "HTTP 206" : "HTTP 200 OK",
            response.summaryOnly ? "Title + description" : response.page() ? "Title + body" : "Text verified",panel.mint);
  }
}

// 按键和串口共用此入口。正在获取 IP 时仅记录选择，拿到地址后再请求。
void selectResource(Resource kind) {
  target=kind;
  failures=0;
  panel.selected=target==LAN_TEXT ? 1 : 0;
  drawActions();
  if (stage==JOINING) return;
  if (stage==BACKOFF || stage==EMPTY_KEYS) joinNetwork();
  else startGet(false);
}

// 逐字接收串口命令，回车或换行结束。遇到超长输入丢弃整行，避免把截断的 IP 当成有效地址。
// LAN 地址只存入当前会话的内存，不改 WiFiLocal.h，不会写入 Flash。
void serialControl() {
  static char command[24];
  static size_t n=0;
  static bool overflow=false;
  while (Serial.available()) {
    int c=Serial.read();
    if (c!='\r' && c!='\n') {
      if (c<32 || c>126 || n>=sizeof(command)-1) overflow=true;
      else command[n++]=c;
      continue;
    }
    if (!n && !overflow) continue;
    command[n]=0;
    IPAddress pc;
    // PC 是手动备用方式，让同一局域网的电脑代取百度首页。未发送 PC 时始终由开发板直连。
    bool viaPC=!strncmp(command,"PC ",3);
    const char *addr=command+(viaPC ? 3 : 4);
    if (!overflow && !strcmp(command,"WEB")) selectResource(WEB_PAGE);
    else if (!overflow && !strcmp(command,"TEST")) selectResource(WEB_TEST);
    else if (!overflow && (viaPC || !strncmp(command,"LAN ",4)) && strlen(addr)>=7 &&
             addr[0]!='.' && command[n-1]!='.' && !strstr(addr,"..") &&
             strspn(addr,"01234" "56789.")==strlen(addr) && pc.fromString(addr) &&
             (pc[0]==10 || (pc[0]==192 && pc[1]==168) || (pc[0]==172 && pc[1]>=16 && pc[1]<=31))) {
      serverIP=pc;
      hasServer=true;
      selectResource(viaPC ? PC_PAGE : LAN_TEXT);
    } else Serial.println("Use WEB, TEST, LAN <PC IPv4> or PC <PC IPv4>");
    n=0;
    overflow=false;
  }
}

// 初始化串口、屏幕和三个实体键，随后自动连接 WiFi。移动电源供电时也可独立启动。
void setup() {
  Serial.begin(115200);
  panel.begin("05   WI-FI");
  drawActions();
  joinNetwork();  // 无须电脑或串口监视器
}

// 先处理输入，再按阶段检查连接或读取网络数据，空闲时更新滚动条。
// 用无符号时间差做计时，millis() 到达上限回到 0 后仍能正确计算这些短时间间隔。
void loop() {
  serialControl();
  uint8_t event=panel.poll();
  if (event==2) drawActions();
  if (event==1) {
    if (panel.selected==2) {
      closeRequest();
      if (stage!=EMPTY_KEYS) WiFi.disconnect();
      joinNetwork();
    } else selectResource(panel.selected==1 ? LAN_TEXT : WEB_PAGE);
  }
  uint32_t now=millis();
  if (stage==BACKOFF && now-started>=15000) {
    joinNetwork();
  } else if (stage==JOINING && now-lastCheck>=300) {
    lastCheck=now;
    // 每 300 毫秒检查一次。排除尚未分配的 0.0.0.0 和无效的全 1 地址，拿到 IP 才能发请求。
    IPAddress ip=WiFi.localIP();
    if (WiFi.status()==WL_CONNECTED && (uint32_t)ip!=0 && (uint32_t)ip!=0xffffffffUL) {
      ipText(ip,boardIP);
      startGet(false);
    } else if (now-started>=20000) {
      WiFi.disconnect();
      offline("No IP / retry in 15s");
    }
  } else if (stage==READING) {
    readResponse();
  } else if (stage==IDLE || stage==RETRY_GET) {
    // 每两秒检查一次掉线情况，避免每帧滚动都通过 RPC 查询无线模块。
    if (now-lastCheck>=2000) {
      lastCheck=now;
      if (WiFi.status()!=WL_CONNECTED || (uint32_t)WiFi.localIP()==0)
        offline("WiFi lost / retry in 15s");
    }
    if (stage==RETRY_GET && now-started>=retryMs) startGet(false);
    if (verified && response.page()) {
      titleLine.render(panel);
      bodyLine.render(panel);
    }
  }
  // 每 5 秒只重报串口，不会访问网站或重置滚动位置。
  if (millis()-lastPrint>=5000) report();
  delay(3);
}
