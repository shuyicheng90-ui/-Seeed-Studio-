#pragma once
#include "Palette.h"

// 启动时一次装入。固定像素池和 256 色表，游戏过程中不读卡。
struct SpriteBank {
  uint8_t pixels[poolSize];
  const uint8_t *ptr[ART_COUNT]={};
  int used=0,count=0,colors=22;
  static uint32_t u32(const uint8_t *p){
    return uint32_t(p[0])|(uint32_t(p[1])<<8)|(uint32_t(p[2])<<16)|(uint32_t(p[3])<<24);
  }
  uint8_t color(int r,int g,int b){
    if(r==255&&g==0&&b==255)return 255;
    r>>=3; g>>=2; b>>=3;
    int best=0,dist=100000;
    for(int i=0;i<colors;i++){
      int a=r-(rgb[i]>>11),v=g-((rgb[i]>>5)&63),c=b-(rgb[i]&31);
      int d=a*a*4+v*v+c*c*4;
      if(d<dist){best=i;dist=d;if(!d)break;}
    }
    if(dist>30&&colors<255){best=colors++;rgb[best]=(r<<11)|(g<<5)|b;}
    return best;
  }
  template<class Stream> bool load(Stream &f,int id){
    if(id<=0||id>=ART_COUNT||ptr[id])return false;
    uint8_t header[54],row[480];
    if(f.read(header,54)!=54||header[0]!='B'||header[1]!='M')return false;
    uint32_t off=u32(header+10),dib=u32(header+14);
    int w=spec[id].w,h=spec[id].h,stride=(3*w+3)&~3;
    int32_t sh=int32_t(u32(header+22));
    if(dib<40||dib>124||off<14+dib||off>65536||u32(header+18)!=uint32_t(w)||
        (sh!=h&&sh!=-h)||u32(header+26)!=0x00180001||u32(header+30)!=0||
        used+w*h>poolSize||stride>480)return false;
    // Seeed FS 2.1.5 的 seek 直接返回 FatFs 状态，成功值为 0。
    // 直接顺序跳过扩展头，避免将成功当成失败，同时支持不可定位的流。
    for(uint32_t gap=off-54;gap;){
      int chunk=gap>sizeof(row)?sizeof(row):gap;
      if(int(f.read(row,chunk))!=chunk)return false;
      gap-=chunk;
    }
    int start=colors,opaque=0;
    for(int j=0;j<h;j++){
      if(int(f.read(row,stride))!=stride){colors=start;return false;}
      int pos=used+(sh>0?h-1-j:j)*w;
      for(int i=0;i<w;i++){
        uint8_t c=color(row[3*i+2],row[3*i+1],row[3*i]);
        pixels[pos+i]=c;
        if(c!=255)opaque++;
      }
    }
    if(!opaque)return false;
    ptr[id]=pixels+used;used+=w*h;count++;
    return true;
  }
  static const char* alias(int i){
    switch(i){
      case SP_PLAYER_JUMP:return "player";
      case SP_PLATFORM_NORMAL:return "platform";
      case SP_TANK_PLAYER_UP:return "tank_player";
      case SP_TANK_ENEMY_UP:return "tank_enemy";
      case SP_BRICK_WALL:return "brick";
      case SP_STEEL_WALL:return "steel";
      default:return nullptr;
    }
  }
  void begin(){
#ifndef ARCADE_NO_SD
#ifdef ARDUINO
    if(!SD.begin(SDCARD_SS_PIN,SDCARD_SPI,4000000UL)){trace("SD unavailable");return;}
#endif
    for(int i=1;i<ART_COUNT;i++){
      if(i==SP_PLATFORM_SPRING||i==SP_ITEM_MULTI||i==SP_ITEM_PIERCE)continue;
      for(int alt=0;alt<2;alt++){
        const char *name=alt?alias(i):spec[i].name;
        if(!name)break;
        char path[64];snprintf(path,sizeof(path),"/sprites/%s.bmp",name);
#ifdef ARDUINO
        File f=SD.open(path,FILE_READ);
#else
        HostFile f(path);
#endif
        if(!f)continue;
        bool ok=load(f,i);f.close();
        if(ok)break;
        trace("Invalid BMP");trace(path);
      }
    }
#endif
    trace("Sprites",count);
  }
};
static SpriteBank art;
