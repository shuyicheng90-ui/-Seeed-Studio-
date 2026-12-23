#pragma once
#include <rpcWiFi.h>
#include <WiFiUdp.h>
#include <Seeed_Arduino_FreeRTOS.h>
#include "WiFiLocal.h"
#include "NtpTime.h"

// rpcWiFi 的扫描、入网、DNS 可能各自等待数秒。通过板包自带的 FreeRTOS 把这些调用
// 放到单独任务，所有无线 API 只在这个任务调用。主循环独占 LCD、RTC、串口、按键和蜂鸣器。
namespace ClockNet {
struct Profile { const char *name, *key; };
static const Profile networks[]={{HOTSPOT_NAME,HOTSPOT_KEY},{BACKUP_NAME,BACKUP_KEY}};
enum State : uint8_t { OFF, SCAN, JOIN, ASK, SUCCESS, NOT_FOUND, JOIN_ERROR, NTP_ERROR, BUSY_TIMEOUT };
struct Job { uint32_t id, utc; };
struct Result { uint32_t id, localTime, receivedAt; State state; };
static QueueHandle_t jobs=nullptr, results=nullptr;

inline bool configured(const Profile &p) {
  size_t n=strlen(p.name), k=strlen(p.key);
  return n>=1 && n<=31 && k>=8 && k<=63;
}
inline bool hasProfile() {
  for (const auto &p:networks) if (configured(p)) return true;
  return false;
}

// 长度为 1 的队列只保留最新进度。消息不携带热点名称、密码或附近扫描结果。
inline void post(const Job &job, State state, uint32_t local=0) {
  Result r={job.id,local,millis(),state};
  xQueueOverwrite(results,&r);
}

// 主动扫描已保存热点。扫描模块报告失败时尝试直连已登记名称，绝不尝试陌生开放网络。
inline int scanKnown(bool *seen) {
  int count=WiFi.scanNetworks(true,false,false,500);
  const uint32_t from=millis();
  while (count==WIFI_SCAN_RUNNING && millis()-from<11000UL) {
    delay(100);
    count=WiFi.scanComplete();
  }
  if (count<0) return count;
  for (int i=0;i<count && i<256;++i) {
    const String name=WiFi.SSID(uint8_t(i));
    for (size_t j=0;j<sizeof(networks)/sizeof(networks[0]);++j)
      if (configured(networks[j]) && name==networks[j].name) seen[j]=true;
  }
  WiFi.scanDelete();  // 名称匹配结束，释放列表，避免反复扫描占用内存。
  return count;
}

inline bool connectProfile(const Profile &p) {
  if (WiFi.begin(p.name,p.key)==WL_CONNECT_FAILED) return false;
  const uint32_t start=millis();
  do {
    if (WiFi.status()==WL_CONNECTED) {
      uint32_t ip=uint32_t(WiFi.localIP());
      if (ip && ip!=0xffffffffUL) return true;
    }
    delay(200);
  } while (millis()-start<12000UL);
  return false;
}

// UDP 无连接。只接受本次解析到的服务器、源端口 123 且与请求时间戳匹配的响应。
// 单台最多等 3 秒，失败后换服务器。WiFiUDP 析构会自动释放套接字和收发缓存。
inline bool query(const char *host, uint32_t guessUtc, uint32_t &local) {
  IPAddress server;
  if (!WiFi.hostByName(host,server) || !uint32_t(server)) return false;
  WiFiUDP udp;
  const uint32_t token=micros();
  uint8_t req[48], reply[48];
  makeNtpRequest(req,guessUtc,token);
  if (!udp.begin(uint16_t(49152+(token&16383))) || !udp.beginPacket(server,123)) return false;
  if (udp.write(req,sizeof(req))!=sizeof(req)) return false;
  const uint32_t start=millis();
  if (!udp.endPacket()) return false;
  while (millis()-start<3000UL) {
    if (udp.parsePacket()>0) {
      const bool same=udp.remotePort()==123 && uint32_t(udp.remoteIP())==uint32_t(server);
      int bytes=udp.read(reply,sizeof(reply));
      udp.clear();  // 丢弃扩展字段，否则库会一直认为还有旧数据未读。
      if (same && bytes==48 && decodeNtp(reply,48,req,millis()-start,local)) return true;
    }
    delay(25);
  }
  return false;
}

// 按配置顺序尝试。第一组能连 WiFi 但不能上网时，也会继续尝试已扫描到的备用热点。
inline void runOnce(const Job &job) {
  post(job,SCAN);
  WiFi.mode(WIFI_STA);
  bool seen[sizeof(networks)/sizeof(networks[0])]={};
  const int count=scanKnown(seen);
  State reason=NOT_FOUND;
  for (size_t i=0;i<sizeof(networks)/sizeof(networks[0]);++i) {
    if (!configured(networks[i]) || (count>=0 && !seen[i])) continue;
    post(job,JOIN);
    if (connectProfile(networks[i])) {
      post(job,ASK);
      reason=NTP_ERROR;
      uint32_t local=0;
      for (const char *host:TIME_SERVERS) {
        if (query(host,job.utc,local)) {
          post(job,SUCCESS,local);
          WiFi.disconnect();  // 校准后靠 RTC 走时，不需要一直保持联网。
          return;
        }
      }
    } else if (reason==NOT_FOUND) reason=JOIN_ERROR;
    WiFi.disconnect();
    delay(150);
  }
  post(job,reason);
}

inline void worker(void *) {
  Job job;
  for (;;) if (xQueueReceive(jobs,&job,portMAX_DELAY)==pdTRUE) runOnce(job);
}

inline bool begin() {
  if (!hasProfile()) return false;
  // rpcUnified 已启动调度器，不能重复调用 vTaskStartScheduler。1536 个 32 位栈字约为 6 KiB。
  if (xPortGetFreeHeapSize()<10UL*1024) return false;
  jobs=xQueueCreate(1,sizeof(Job));
  results=xQueueCreate(1,sizeof(Result));
  return jobs && results && xTaskCreate(worker,"ClockNet",1536,nullptr,
                                       configMAX_PRIORITIES-3,nullptr)==pdPASS;
}
inline void request(uint32_t id, uint32_t utc) {
  Job job={id,utc};
  xQueueOverwrite(jobs,&job);
}
inline bool poll(Result &out) { return xQueueReceive(results,&out,0)==pdTRUE; }
} // namespace ClockNet
