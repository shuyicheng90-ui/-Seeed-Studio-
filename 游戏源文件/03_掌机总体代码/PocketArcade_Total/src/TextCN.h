#pragma once
#include "Glyphs.h"
// 固定中文字形及界面所用半角字符。所有文本都来自固件常量。
inline int cn(int x,int y,const char *s,uint8_t ink=C_WHITE,bool measure=false){
  const uint8_t *p=(const uint8_t*)s;
  while(*p){
    unsigned code=*p++;
    if(code>=224&&code<240&&p[0]&&p[1]){
      code=((code&15)<<12)|((p[0]&63)<<6)|(p[1]&63);p+=2;
    }
    unsigned lo=0,hi=sizeof(codesCN)/sizeof(*codesCN);
    while(lo<hi){unsigned m=(lo+hi)/2;if(codesCN[m]<code)lo=m+1;else hi=m;}
    if(lo>=sizeof(codesCN)/sizeof(*codesCN)||codesCN[lo]!=code){
#ifndef ARDUINO
      assert(false&&"Missing Chinese glyph");
#endif
      continue;
    }
    if(!measure&&code!=32)tft.zh(x,y,bitsCN[lo],ink);
    x+=bitsCN[lo][0];
  }
#ifndef ARDUINO
  assert(x<=320&&y>=0&&y<=224);
#endif
  return x;
}
inline void centerCN(int y,const char *s,uint8_t ink=C_WHITE){
  int w=cn(0,0,s,ink,true);
  cn((320-w)/2,y,s,ink);
}
