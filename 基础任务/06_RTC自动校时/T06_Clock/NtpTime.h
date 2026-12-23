#pragma once
#include <stdint.h>
#include <string.h>

// 【修改位置 2】正数为东时区，以分钟为单位。默认北京时间 UTC+8，无夏令时。
static const int UTC_OFFSET_MIN = 8 * 60;
// 【修改位置 3】两台授时服务器按顺序尝试。单位毫秒，有效校准后 6 小时再同步。
static const char *const TIME_SERVERS[] = {"ntp.tencent.com", "ntp1.aliyun.com"};
static const uint32_t RESYNC_MS = 6UL * 60 * 60 * 1000;
static const uint32_t RETRY_MS = 60000UL;
static const uint32_t NTP_EPOCH = 2208988800UL;

// NTP 用网络字节序，高字节在前。按字节拼接，避免未对齐的 32 位指针访问。
inline uint32_t readBE32(const uint8_t *b) {
  return (uint32_t(b[0])<<24) | (uint32_t(b[1])<<16) | (uint32_t(b[2])<<8) | b[3];
}
inline void writeBE32(uint8_t *b, uint32_t v) {
  for (int i=3;i>=0;--i) { b[i]=uint8_t(v); v>>=8; }
}

// 发送端写入一个非零时间戳。服务器会把这 8 字节原样回填到应答的 Originate 字段，
// 据此丢弃上轮的迟到包。这里只做请求关联，普通 SNTP 不提供服务器身份认证。
inline void makeNtpRequest(uint8_t *p, uint32_t guessUtc, uint32_t token) {
  memset(p,0,48);
  p[0]=0x23;  // LI=0，版本 4，模式 3（客户端）
  p[2]=6; p[3]=0xEC;
  writeBE32(p+40,guessUtc+NTP_EPOCH);
  writeBE32(p+44,token ? token : 1);
}

// 输入 48 字节 NTP 包头，输出本地日历对应的 Unix 秒数。秒的小数部分按 2^32 分之一秒存储。
// 用服务器发包时间加上约半个往返延迟，四舍五入到板载 RTC 的整秒精度。
inline bool decodeNtp(const uint8_t *p, size_t n, const uint8_t *request,
                      uint32_t rttMs, uint32_t &localTime) {
  if (n<48 || rttMs>3000 || (p[0]>>6)==3 || (p[0]&7)!=4) return false;
  const unsigned version=(p[0]>>3)&7;
  if ((version!=3 && version!=4) || p[1]==0 || p[1]>15) return false;
  if (memcmp(p+24,request+40,8)!=0) return false;
  const uint32_t secs=readBE32(p+40), fraction=readBE32(p+44);
  if ((!secs && !fraction) || (!readBE32(p+32) && !readBE32(p+36))) return false;
  // 无符号减法按 2^32 回绕，兼容 2036 年 NTP 秒字段回零。再限定在本项目可用的年代。
  const uint32_t utc=secs-NTP_EPOCH;
  const uint32_t ms=uint32_t((uint64_t(fraction)*1000)>>32);
  int64_t local=int64_t(utc)+int64_t(UTC_OFFSET_MIN)*60+(ms+rttMs/2+500)/1000;
  // 联网接受 2024 至 2063 年。面板和串口仍然允许 RTC 的全部 2000 至 2063 年。
  if (local<1704067200LL || local>=2966371200LL) return false;
  localTime=uint32_t(local);
  return true;
}
