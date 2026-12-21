#pragma once
#ifdef ARDUINO
#include <Arduino.h>
#include <TFT_eSPI.h>
#include <Wire.h>
#ifndef ARCADE_NO_SD
#include <Seeed_Arduino_FS.h>
#endif
#endif
#include "ArcadeInput.h"
#include "Labels.h"
#include "Ascii.h"
inline void trace(const char *s,int value=-1){
#ifdef ARDUINO
  if(Serial){Serial.print(s);if(value!=-1){Serial.print(" ");Serial.print(value);}Serial.println();}
#else
  (void)s;(void)value;
#endif
}
#include "Sprites.h"
static bool soundOn=true;
inline void beep(uint16_t hz=800,uint16_t ms=15){
#if defined(ARDUINO) && defined(WIO_BUZZER)
  if(soundOn&&hz)tone(WIO_BUZZER,hz,ms>70?70:ms);
#else
  (void)hz;(void)ms;
#endif
}
inline void beepUp(){beep(1120);}
inline void beepDown(){beep(330);}
inline int smaller(int a,int b){return a<b?a:b;}
inline int larger(int a,int b){return a>b?a:b;}
inline float clampF(float v,float lo,float hi){return v<lo?lo:v>hi?hi:v;}

// 记录本帧的几何指令，按 8x8 格累计有序指纹。仅合并、重绘、传输变化的格。
// 旧图消失的区域从背景开始重放，移动物体不会把底下的墙、文字或平台擦掉。
class Surface {
  enum Kind:uint8_t {BOX,DISC,TEXT,HAN,SPRITE};
  struct Op {int16_t x,y,w,h;const uint8_t *bits;uint8_t kind,ink,mode,id;};
  Op ops[900];
  uint16_t n=0;
  uint8_t strip[320*8],bg=C_BLACK,fg=C_WHITE,scale=1;
  int tx=0,ty=0;
  uint32_t hash[1200],prev[1200];
  bool first=true;
#ifdef ARDUINO
  TFT_eSPI screen;
  uint16_t band[320*8];
#endif
  static uint32_t mix(uint32_t a,uint32_t b){return (a^b)*16777619u;}
  void add(int x,int y,int w,int h,Kind kind,uint8_t ink,const uint8_t *bits=nullptr,uint8_t mode=0,uint8_t id=0){
    if(w<=0||h<=0||x>=320||y>=240||x+w<=0||y+h<=0)return;
    if(n>=900){if(!overflow)trace("Draw capacity");overflow=true;return;}
    ops[n++]={int16_t(x),int16_t(y),int16_t(w),int16_t(h),bits,kind,ink,mode,id};
    uint32_t v=mix(uint16_t(x)|(uint32_t(uint16_t(y))<<16),uint32_t(w)|(uint32_t(h)<<16));
    v=mix(mix(v,uintptr_t(bits)),kind|(ink<<8)|(mode<<16)|(uint32_t(id)<<24));
    v^=v>>16;v*=0x7feb352du;v^=v>>15;
    int r=smaller(319,x+w-1)/8,b=smaller(239,y+h-1)/8;
    for(int j=larger(0,y)/8;j<=b;j++)
      for(int i=larger(0,x)/8;i<=r;i++)hash[j*40+i]=mix(hash[j*40+i],v);
  }
  void render(const Op &o,int l,int r,int top){
    int x0=larger(l,o.x),x1=smaller(r,o.x+o.w);
    int y0=larger(top,o.y),y1=smaller(top+8,o.y+o.h);
    if(x0>=x1||y0>=y1)return;
    for(int y=y0;y<y1;y++){
      uint8_t *p=strip+320*(y-top);
      if(o.kind==BOX){memset(p+x0,o.ink,x1-x0);continue;}
      int j=y-o.y;
      for(int x=x0;x<x1;x++){
        int i=x-o.x;
        uint8_t c=o.ink;
        if(o.kind==DISC){
          int a=o.w/2;if((i-a)*(i-a)+(j-a)*(j-a)>a*a)continue;
        }else if(o.kind==TEXT){
          if(!(o.bits[j/o.mode]&(16>>(i/o.mode))))continue;
        }else if(o.kind==HAN){
          if(!(o.bits[((o.w+7)/8)*j+i/8]&(128>>(i%8))))continue;
        }else{
          const int w=spec[o.id].w,h=spec[o.id].h;
          int u=i*w/o.w,v=j*h/o.h;
          if(o.mode==4)u=w-1-u;
          if(w==h){
            int q=u;
            if(o.mode==1){u=v;v=h-1-q;}
            if(o.mode==2){u=w-1-u;v=h-1-v;}
            if(o.mode==3){u=w-1-v;v=q;}
          }
          c=o.bits[v*w+u];if(c==255)continue;
        }
        p[x]=c;
      }
    }
  }
public:
#ifndef ARDUINO
  uint8_t px[320*240];
#endif
  unsigned tiles=0,peak=0;
  bool overflow=false;
  void begin(){
#ifdef ARDUINO
    screen.begin();screen.setRotation(3);screen.setSwapBytes(true);
    pinMode(LCD_BACKLIGHT,OUTPUT);digitalWrite(LCD_BACKLIGHT,HIGH);
#ifdef WIO_BUZZER
    pinMode(WIO_BUZZER,OUTPUT);digitalWrite(WIO_BUZZER,LOW);
#endif
#endif
  }
  void background(uint8_t c){
    n=0;bg=c;
    for(auto &v:hash)v=2166136261u^c;
  }
  void push(){
    tiles=0;if(n>peak)peak=n;
    for(int k=0;k<1200;){
      if(!first&&prev[k]==hash[k]){k++;continue;}
      int y=(k/40)*8,l=(k%40)*8,r=l;
      do{prev[k]=hash[k];r+=8;k++;tiles++;}while(r<320&&(first||prev[k]!=hash[k]));
      for(int j=0;j<8;j++)memset(strip+320*j+l,bg,r-l);
      for(int i=0;i<n;i++)render(ops[i],l,r,y);
#ifdef ARDUINO
      int t=0;
      for(int j=0;j<8;j++)for(int i=l;i<r;i++)band[t++]=rgb[strip[320*j+i]];
      screen.pushImage(l,y,r-l,8,band);
#else
      for(int j=0;j<8;j++)memcpy(px+320*(y+j)+l,strip+320*j+l,r-l);
#endif
    }
    first=false;
  }
  bool sprite(int id,int x,int y,int w=0,int h=0,uint8_t mode=0){
    if(id<1||id>=ART_COUNT||!art.ptr[id])return false;
    add(x,y,w?w:spec[id].w,h?h:spec[id].h,SPRITE,0,art.ptr[id],mode,id);return true;
  }
  void drawPixel(int x,int y,uint8_t c){add(x,y,1,1,BOX,c);}
  void fillRect(int x,int y,int w,int h,uint8_t c){add(x,y,w,h,BOX,c);}
  void drawFastHLine(int x,int y,int w,uint8_t c){fillRect(x,y,w,1,c);}
  void drawRect(int x,int y,int w,int h,uint8_t c){
    fillRect(x,y,w,1,c);fillRect(x,y+h-1,w,1,c);
    fillRect(x,y,1,h,c);fillRect(x+w-1,y,1,h,c);
  }
  void cut(int x,int y,int w,int h,uint8_t c){
    fillRect(x+3,y,w-6,h,c);fillRect(x,y+3,w,h-6,c);fillRect(x+1,y+1,w-2,h-2,c);
  }
  void fillCircle(int x,int y,int r,uint8_t c){add(x-r,y-r,2*r+1,2*r+1,DISC,c);}
  void setCursor(int x,int y){tx=x;ty=y;}
  void setTextColor(uint8_t c){fg=c;}
  void setTextSize(int s){scale=s;}
  void print(const char *s){
    while(*s){
      const char *k=strchr(GCH,*s++);
      if(k&&k!=GCH)add(tx,ty,5*scale,7*scale,TEXT,fg,GF[k-GCH],scale);
      tx+=6*scale;
    }
  }
  void print(int n){char s[16];snprintf(s,sizeof(s),"%d",n);print(s);}
  void zh(int x,int y,const uint8_t *bm,uint8_t c=C_WHITE){add(x,y,bm[0],bm[1],HAN,c,bm+2);}
};
static Surface tft;
inline void label(int x,int y,const char *s,uint8_t c=C_WHITE,uint8_t size=2){
  tft.setTextSize(size);tft.setTextColor(c);tft.setCursor(x,y);tft.print(s);
}
inline void numberAt(int x,int y,int v,uint8_t c=C_WHITE,int sz=1){
  label(x,y,"",c,sz);tft.print(v);
}
inline void panel(int x,int y,int w,int h,uint8_t c){
  tft.fillRect(x,y,w,h,c);tft.drawRect(x,y,w,h,C_DARKGREY);
}
inline void burst(int x,int y,int tick){
  if(!tick||tft.sprite(SP_EXPLOSION,x-8,y-8))return;
  int r=9-tick;
  tft.fillCircle(x,y,r,C_ORANGE);tft.fillCircle(x,y,r/2,C_YELLOW);
  for(int a=-1;a<=1;a+=2)for(int b=-1;b<=1;b+=2)tft.fillRect(x+a*r,y+b*r,2,2,C_WHITE);
}
static uint32_t gameTime=0;
static bool snakeEight=false;
static int highScore[9]={};
