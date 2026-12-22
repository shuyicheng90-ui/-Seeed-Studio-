#pragma once
#include "Tilt.h"
#ifdef ARDUINO
#include "storage/FlashStorage.h"
#endif

// 两个独立的 8 KiB 擦除块由链接器分配。每次只写非活动块，写完回读。
// 不使用固定物理地址，不占 SD 卡或板载 QSPI 文件系统。
namespace Prefs {
struct Record {
  uint32_t tag, serial;
  int16_t x,y;
  uint8_t flags,level;
  uint16_t sum;
};
static_assert(sizeof(Record)==16,"Preference record must remain aligned");
static const uint32_t TAG=0x57494F32u;
static uint16_t checksum(const Record &r){
  uint16_t v=127;
  auto p=reinterpret_cast<const uint8_t*>(&r);
  for(unsigned i=0;i<sizeof(r)-2;i++)v=uint16_t(v*31u+p[i]);
  return v;
}
static bool good(const Record &r){
  return r.tag==TAG&&r.sum==checksum(r)&&r.level>=1&&r.level<=8&&
         !(r.flags&0xc0)&&int32_t(r.x)*r.x+int32_t(r.y)*r.y<680000;
}
#ifdef ARDUINO
#if !defined(__SAMD51__) || !defined(WIO_TERMINAL)
#error Select Seeeduino Wio Terminal
#endif
alignas(8192) static const uint8_t arcadeSlots[2][8192] __attribute__((used))={};
static Record read(uint8_t i){return FlashStorageClass<Record>(arcadeSlots[i]).read();}
static void write(uint8_t i,const Record &r){
  if(i>1||(uintptr_t(arcadeSlots[i])&8191u))return;
  FlashStorageClass<Record> slot(arcadeSlots[i]);
  slot.write(r);
}
#else
static Record slots[2]={};
static unsigned writes=0;
static Record read(uint8_t i){return slots[i];}
static void write(uint8_t i,const Record &r){slots[i]=r;++writes;}
#endif
static int active=-1;
static Record current={};
static bool changed=false,saveError=false;
static uint32_t edited=0;
static void mark(){changed=true;edited=millis();}
static void load(){
  Record a=read(0),b=read(1);
  active=good(b)&&(!good(a)||int32_t(b.serial-a.serial)>0)?1:good(a)?0:-1;
  changed=saveError=false;
  if(active<0){
    current=Record{};soundOn=true;effects.level=4;snakeEight=false;
    tilt.swapXY=tilt.invertX=tilt.invertY=tilt.valid=false;tilt.zx=tilt.zy=0;
    trace("Defaults: level screen is neutral");return;
  }
  current=active?b:a;
  soundOn=current.flags&1;effects.level=current.level;
  tilt.swapXY=current.flags&2;tilt.invertX=current.flags&4;tilt.invertY=current.flags&8;
  snakeEight=current.flags&16;tilt.valid=current.flags&32;
  tilt.zx=tilt.valid?current.x*.001f:0;tilt.zy=tilt.valid?current.y*.001f:0;
  trace("Preferences restored, calibrated",tilt.valid);
}
static bool save(){
  Record r={TAG,current.serial+1,int16_t(roundf(tilt.zx*1000)),int16_t(roundf(tilt.zy*1000)),
    uint8_t(soundOn|tilt.swapXY<<1|tilt.invertX<<2|tilt.invertY<<3|snakeEight<<4|tilt.valid<<5),effects.level,0};
  changed=false;
  if(active>=0&&r.x==current.x&&r.y==current.y&&r.flags==current.flags&&r.level==current.level){
    saveError=false;return true;
  }
  r.sum=checksum(r);
  int target=active==0?1:0;
  write(target,r);
  Record check=read(target);
  saveError=!good(check)||memcmp(&check,&r,sizeof(r))!=0;
  if(saveError){trace("Preferences write failed");return false;}
  active=target;current=r;trace("Preferences saved");return true;
}
}
