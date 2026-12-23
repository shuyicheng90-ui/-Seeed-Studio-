#pragma once
#include <stdint.h>
#include <string.h>
#include <strings.h>
#include <stdio.h>
#include <stdlib.h>

// 网页和短文本共用 HTTP 解帧。WEB_PAGE 直连网站，PC_PAGE 仅由串口 PC 命令选择。
enum Resource { WEB_PAGE, LAN_TEXT, WEB_TEST, PC_PAGE };
static const char testText[] = "Microsoft Connect Test";

// 电脑端每次生成不同的随机码，因此只校验固定前缀和六位数字，实拍时再与电脑日志对照。
inline bool isProof(const char *s) {
  if (strlen(s)!=13 || strncmp(s,"WIO-OK ",7)) return false;
  for (int i=7; i<13; ++i) if (s[i]<'0' || s[i]>'9') return false;
  return true;
}

// 返回 0 表示非法或截断的 UTF-8。只有完整解码的标题才交给 LCD。
inline uint32_t nextCodepoint(const char *&p) {
  uint8_t lead = *p++;
  if (lead < 128) return lead;
  if (lead < 0xc2 || lead > 0xf4) return 0;
  // 首字节的前导位决定后续需要 1、2 或 3 字节。每个后续字节必须以二进制 10 开头。
  int n = lead < 0xe0 ? 1 : lead < 0xf0 ? 2 : 3;
  uint32_t cp = lead & (0x3f >> n);
  for (int i=0; i<n; ++i) {
    if ((*p & 0xc0) != 0x80) return 0;
    // 后续字节只有低 6 位属于字符编码，左移后拼回 Unicode 码点，供字库按码点查找。
    cp = (cp<<6) | (*p++ & 63);
  }
  // 排除过长编码、UTF-16 代理区和超出 Unicode 范围的值，避免错误字节破坏后续显示。
  if ((n==2 && cp<0x800) || (n==3 && cp<0x10000) ||
      cp>0x10ffff || (cp>=0xd800 && cp<=0xdfff)) return 0;
  return cp;
}

// 解析顺序为状态行、响应头、正文。chunked 响应还要交替读取十六进制块长度与数据。
// DONE 和 ERROR 是终止状态，后续字节不能把失败结果改成成功。
struct Response {
  enum State { STATUS, HEADER, DATA, SIZE_LINE, CHUNK_CR, CHUNK_LF, DONE, ERROR };
  State state = STATUS;
  Resource resource = WEB_PAGE;
  char title[256] = {};
  char body[384] = {};          // 只保留一段正文，避免把完整 HTML 放入内存
  char description[384] = {};   // 网站自己提供的 meta description，和正文分开
  bool summaryOnly = false;
  bool page() const { return resource==WEB_PAGE || resource==PC_PAGE; }
  bool hasSummary() const { return titleReady && description[0]; }
  const char *content() const { return summaryOnly ? description : body; }
  char error[32] = {};
  int code = 0;

  // 开始新请求时清零所有计数、标签和正文，避免上一轮残留内容拼入本轮。
  void reset(Resource kind, bool partial=false) {
    *this = Response();
    resource = kind;
    allowRange = partial && kind==WEB_PAGE;
  }

  // 每收到一个字节就推进一次状态机。64 KiB 是累计扫描上限，无需分配同等大小的数组。
  void feed(uint8_t c) {
    if (state == DONE || state == ERROR) return;
    if (++received > 65536) { fail("Response too long"); return; }
    if (state == DATA) {
      if (!c) { fail("Invalid body"); return; }
      if (page()) html(c);
      else plain(c);
      if (state != DATA) return;
      // 分块大小只计算数据字节。用尽本块后先吃掉 CR、LF，再读下一块长度。
      // 普通响应按 Content-Length 收尾。若已经获取完整的标题和摘录，前面的 DONE 已让本函数返回。
      if (chunked && --remaining == 0) state = CHUNK_CR;
      else if (!chunked && hasLength && --remaining == 0) finish();
    } else if (state == CHUNK_CR) {
      if (c == '\r') state = CHUNK_LF;
      else fail("Bad chunk end");
    } else if (state == CHUNK_LF) {
      if (c == '\n') state = SIZE_LINE;
      else fail("Bad chunk end");
    } else if (c == '\n') {
      line[used] = 0;
      parseLine();
      used = 0;
      overflow = false;
    } else if (c != '\r') {
      if (!c) fail("Invalid header");
      else if (used < sizeof(line)-1) line[used++] = c;
      else overflow = true;
    }
  }

  // 连接关闭或已达正文长度时检查是否收齐。缺少结束标签的网页绝不展示半个标题。
  void finish() {
    if (state==DONE || state==ERROR) return;
    if (state!=DATA || chunked || (hasLength && remaining)) { fail("Short response"); return; }
    if (page()) finishPage();
    else checkPlain();
  }

private:
  char line[192] = {};
  size_t used = 0, length = 0;
  uint32_t received = 0, remaining = 0;
  bool chunked = false, hasLength = false, overflow = false;
  bool inTag=false, inTitle=false, comment=false, inBody=false;
  bool titleReady=false, allowRange=false, rangeFromZero=false;
  size_t titleLen=0;
  char ignore[12] = {};
  uint8_t dashes = 0;


  // 记录一条适合小屏幕显示的失败原因，交由主程序关闭连接和安排重试。
  void fail(const char *why) {
    state = ERROR;
    snprintf(error,sizeof(error),"%s",why);
  }

  // 换行时处理一整行。同一行缓冲区用于状态行、响应头和块长度，无需复制所有 HTTP 头。
  void parseLine() {
    if (state==STATUS) {
      if ((strncmp(line,"HTTP/1.1 ",9) && strncmp(line,"HTTP/1.0 ",9)) ||
          used<12 || (used>12 && line[12]!=' ') || strspn(line+9,"01234" "56789")!=3) {
        fail("Bad HTTP status"); return;
      }
      code = atoi(line+9);
      if (code!=200 && !(code==206 && allowRange)) {
        state=ERROR;
        snprintf(error,sizeof(error),"HTTP %d",code);
      } else state=HEADER;
      return;
    }
    if (state==SIZE_LINE) {
      // 块长度是十六进制数，可带分号扩展。长度 0 表示正文结束，尚未取得标题就应报错。
      size_t n = strspn(line,"01234" "56789abcdefABCDEF");
      if (!n || n>8 || overflow || (line[n] && line[n]!=';')) {
        fail("Bad chunk size"); return;
      }
      remaining=strtoul(line,nullptr,16);
      if (remaining) state=DATA;
      else if (page()) finishPage();
      else checkPlain();
      return;
    }
    // 响应头后的第一个空行标志正文开始。分块响应先读长度，普通响应直接读内容。
    if (!used) {
      // 只在主动发出 Range 后接受从第 0 字节开始的 206，防止误读中间片段。
      if (code==206 && !rangeFromZero) { fail("Bad range"); return; }
      if (chunked) state=SIZE_LINE;
      else if (hasLength && !remaining) fail("Empty response");
      else state=DATA;
      return;
    }
    char *value=strchr(line,':');
    if (!value) return;  // 忽略不关心的头，包括较长的 Cookie
    *value++=0;
    value+=strspn(value," \t");
    size_t n=strlen(value);
    while (n && (value[n-1]==' ' || value[n-1]=='\t')) value[--n]=0;
    if (!strcasecmp(line,"Content-Range")) {
      rangeFromZero=!strncasecmp(value,"bytes 0-",8);
    } else if (!strcasecmp(line,"Transfer-Encoding")) {
      if (strcasecmp(value,"chunked")) fail("Transfer encoding");
      else chunked=true;
    } else if (!strcasecmp(line,"Content-Encoding") && strcasecmp(value,"identity")) {
      fail("Compressed body");
    } else if (!strcasecmp(line,"Content-Length")) {
      if (!n || n>9 || strspn(value,"01234" "56789")!=n) { fail("Bad length"); return; }
      remaining=strtoul(value,nullptr,10);
      hasLength=true;
    }
  }

  // LAN 比对随机码格式，TEST 逐字比对微软测试文本。仅有 HTTP 200 还不能算读取成功。
  void checkPlain() {
    bool ok = resource==LAN_TEXT ? isProof(body) : !strcmp(body,testText);
    if (ok) state=DONE;
    else fail("Text mismatch");
  }

  // 两种短文本都带长度上限。兼容电脑服务的行尾换行和微软测试文本没有换行的情况。
  void plain(char c) {
    if (c=='\r' || c=='\n') { checkPlain(); return; }
    if (length >= (resource==LAN_TEXT ? 13u : sizeof(testText)-1)) {
      fail("Text mismatch"); return;
    }
    body[length++]=c;
    body[length]=0;
    if (!hasLength && !chunked && length==(resource==LAN_TEXT ? 13u : sizeof(testText)-1))
      checkPlain();
  }

  // 标签必须另设缓冲区，分块长度行可能出现在任何两个 HTML 字节之间。
  char tag[512] = {};
  size_t tagUsed=0;
  char quote=0;
  bool tooLong=false;

  // 逐项读 meta 标签属性，兼容换行、单引号、双引号以及不同属性顺序。
  // 只有 name=description 才可用作简介。绝不把脚本或其他任意属性当作正文。
  void getDescription(char *p) {
    const char *contentValue=nullptr;
    bool match=false;
    while (*p) {
      p+=strspn(p," \r\n\t/");
      if (!*p) break;
      char *key=p;
      p+=strcspn(p,"= \t\r\n");
      size_t size=p-key;
      p+=strspn(p," \t\r\n");
      if (*p!='=') continue;
      ++p;
      p+=strspn(p," \t\r\n");
      char q=(*p=='"' || *p=='\'') ? *p++ : 0;
      char *value=p;
      while (*p && (q ? *p!=q : !strchr(" \t\r\n",*p))) ++p;
      if (*p) *p++=0;
      if (size==4 && !strncasecmp(key,"name",4)) match=!strcasecmp(value,"description");
      if (size==7 && !strncasecmp(key,"content",7)) contentValue=value;
    }
    if (match && contentValue && strlen(contentValue)<sizeof(description)) {
      strcpy(description,contentValue);
      if (!normalize(description)) description[0]=0;
    }
  }

  // 网页有标题并且有实际文字才算成功。简介作为后备时明确标注，避免混同正文。
  void finishPage() {
    if (!titleReady) { fail("No page title"); return; }
    body[length]=0;
    if (length && normalize(body)) { state=DONE; return; }
    if (hasSummary()) { summaryOnly=true; state=DONE; return; }
    fail("No page text");
  }

  void handleTag() {
    tag[tagUsed]=0;
    size_t nameLen=strcspn(tag," \t\r\n/");
    if (tag[0]=='/') nameLen=1+strcspn(tag+1," \t\r\n");
    char *attrs=tag+nameLen;
    if (*attrs) *attrs++=0;
    if (*ignore) {
      if (tag[0]=='/' && !strcasecmp(tag+1,ignore)) *ignore=0;
      return;
    }
    if (!strcasecmp(tag,"script") || !strcasecmp(tag,"style") ||
        !strcasecmp(tag,"template") || !strcasecmp(tag,"noscript")) {
      strcpy(ignore,tag);
    } else if (!inBody && !strcasecmp(tag,"meta") && !tooLong) {
      getDescription(attrs);
    } else if (!inBody && !strcasecmp(tag,"title") && !titleReady) {
      inTitle=true;
      titleLen=0;
    } else if (inTitle && !strcasecmp(tag,"/title")) {
      title[titleLen]=0;
      inTitle=false;
      if (!normalize(title)) { fail("Invalid title"); return; }
      titleReady=true;
    } else if (!strcasecmp(tag,"body")) {
      if (!titleReady) { fail("No page title"); return; }
      inBody=true;
    } else if (inBody) {
      // 百度首页主要是导航链接。取完整的短文字片段，到标签边界就停止，避免截断汉字。
      if (!strcasecmp(tag,"/body") || length>=60 || (length && !strcasecmp(tag,"form"))) {
        finishPage(); return;
      }
      if (length && body[length-1]!=' ') body[length++]=' ';
    }
    // 小段请求只需要 head 中已完整收到的两个字段。无需等待整个 HTML 或 TCP 关闭。
    if (code==206 && hasSummary()) { summaryOnly=true; state=DONE; }
  }

  void html(char c) {
    if (comment) {
      if (c=='>' && dashes>=2) comment=false;
      dashes=c=='-' ? dashes+1 : 0;
      return;
    }
    // 脚本里常有 a<b 条件，遇到新的 < 时仍须能识别真正的结束标签。
    if (c=='<' && !quote) { inTag=true; tagUsed=0; tooLong=false; return; }
    if (inTag) {
      if (!*ignore && (c=='"' || c=='\'')) {
        if (!quote) quote=c;
        else if (quote==c) quote=0;
      }
      if (c=='>' && !quote) { inTag=false; handleTag(); return; }
      if (tagUsed<sizeof(tag)-1) tag[tagUsed++]=c;
      else tooLong=true;
      if (!*ignore && tagUsed==3 && !memcmp(tag,"!--",3)) {
        comment=true; inTag=false; dashes=0;
      }
      return;
    }
    if (*ignore) return;
    if (inTitle) {
      if (titleLen>=sizeof(title)-1) { fail("Title too long"); return; }
      title[titleLen++]=c;
    } else if (inBody) {
      // 制表符、回车、换行和标签之间的空白合成一个空格。
      if ((uint8_t)c<=32) {
        if (!length || body[length-1]==' ') return;
        c=' ';
      }
      if (length>=sizeof(body)-5) {
        // 对没有标签分隔的长段落，退回到上一完整 UTF-8 字符的起点。
        while (length && ((uint8_t)body[length-1]&0xc0)==0x80) --length;
        if (length) --length;
        finishPage(); return;
      }
      body[length++]=c;
    }
  }

  // 常见 HTML 实体与数字字符引用，解码后只会变短，可原地处理。
  // 例如 &amp; 显示为 &，&#33; 显示为 !。无法识别的引用保留原文，避免吞掉后续字符。
  static uint32_t entity(const char *&p) {
    const char *end=strchr(p,';');
    if (!end || end-p>10) return '&';
    uint32_t cp=0;
    if (*p=='#') {
      const char *digits=p+1;
      bool hex=*digits=='x' || *digits=='X';
      if (hex) ++digits;
      char *tail;
      cp=strtoul(digits,&tail,hex ? 16 : 10);
      if (tail!=end || !cp || cp>0x10ffff || (cp>=0xd800 && cp<=0xdfff)) return '&';
    } else {
      if (!strncmp(p,"amp;",4)) cp='&';
      else if (!strncmp(p,"lt;",3)) cp='<';
      else if (!strncmp(p,"gt;",3)) cp='>';
      else if (!strncmp(p,"quot;",5)) cp='"';
      else if (!strncmp(p,"apos;",5)) cp='\'';
      else if (!strncmp(p,"nbsp;",5)) cp=' ';
      else return '&';
    }
    p=end+1;
    return cp;
  }

  // 在原数组里把连续空白合成一个空格，去除两端空白，解码实体后重新写成 UTF-8。
  // p 读取原字节，out 写入整理后的内容，两个指针各自前进，无需第二份标题缓冲区。
  static bool normalize(char *text) {
    const char *p=text;
    char *out=text;
    bool pendingSpace=false;
    while (*p) {
      uint32_t cp=nextCodepoint(p);
      if (!cp) return false;
      if (cp=='&') cp=entity(p);
      if (cp<=32 || cp==127 || cp==160 || cp==0x3000) { pendingSpace=out!=text; continue; }
      if (pendingSpace) { *out++=' '; pendingSpace=false; }
      if (cp<128) *out++=cp;
      else {
        if (cp<2048) *out++=0xc0|(cp>>6);
        else {
          if (cp<65536) *out++=0xe0|(cp>>12);
          else { *out++=0xf0|(cp>>18); *out++=0x80|((cp>>12)&63); }
          *out++=0x80|((cp>>6)&63);
        }
        *out++=0x80|(cp&63);
      }
    }
    *out=0;
    return out!=text;
  }
};
