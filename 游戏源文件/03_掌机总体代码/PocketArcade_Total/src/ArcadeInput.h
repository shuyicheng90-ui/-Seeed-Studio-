#pragma once
#include "Pins.h"
#if defined(MODE_NINEKEY) && defined(MODE_JOYSTICK)
#error Select one input layout only
#elif !defined(MODE_NINEKEY) && !defined(MODE_JOYSTICK)
#define MODE_NINEKEY
#endif
enum : uint8_t { K_UP=1,K_DOWN=2,K_LEFT=4,K_RIGHT=8,K_A=16,K_B=32,K_X=64,K_Y=128,
 K_UL=5,K_UR=9,K_DL=6,K_DR=10,DIRS=15,K_OK=K_A };
constexpr uint8_t boardKeys[]={WIO_5S_UP,WIO_5S_DOWN,WIO_5S_LEFT,WIO_5S_RIGHT,WIO_KEY_C,WIO_KEY_B,WIO_KEY_A,WIO_5S_PRESS};
constexpr uint8_t keyAction[]={K_UL,K_UP,K_UR,K_LEFT,0,K_RIGHT,K_DL,K_DOWN,K_DR,K_A,K_B,K_X,K_Y};
inline int horiz(int d){return !!(d&K_RIGHT)-!!(d&K_LEFT);}
inline int vert(int d){return !!(d&K_DOWN)-!!(d&K_UP);}

class ArcadeInput {
  struct Key {
    bool raw=false,down=false;
    uint32_t since=0;
    bool read(uint8_t pin,uint32_t now){
      bool v=digitalRead(pin)==LOW;
      if(v!=raw){raw=v;since=now;}
      if(now-since>=20)down=raw;
      return down;
    }
  } onboard[8],ext[13];
  bool waitNeutral=false,prevCenter=false,consumed=false;
  uint8_t locked=0;
  uint32_t centerAt=0,volumeAt=0;
  uint8_t topHeld=0;
  bool volumeRepeat=false;
#ifdef MODE_JOYSTICK
  int midX=2048,midY=2048,ax=0,ay=0;
  int axis(int delta,int prev){
    if(delta>710)return 1;
    if(delta< -710)return -1;
    return delta*prev>425?prev:0;
  }
#endif
public:
  uint8_t held=0,edge=0,volumeAction=0;
  uint16_t physical=0;
  bool zero=false,center=false,forceBoard=false;
  uint32_t centerMillis(uint32_t now)const{return center&&!consumed?now-centerAt:0;}
  void begin(){
    for(uint8_t pin:boardKeys)pinMode(pin,INPUT_PULLUP);
    delay(25);
    forceBoard=digitalRead(WIO_5S_PRESS)==LOW;
    consumed=forceBoard;
    if(forceBoard)return;
#ifdef MODE_NINEKEY
    for(uint8_t pin:Pins::gpio)pinMode(pin,INPUT_PULLUP);
#else
    for(int i=9;i<13;i++)pinMode(Pins::gpio[i],INPUT_PULLUP);
    pinMode(D6,INPUT_PULLUP);
    analogReadResolution(12);
    int x=0,y=0;
    for(int i=0;i<16;i++){x+=analogRead(RPI_A0);y+=analogRead(RPI_A1);}
    midX=x/16;midY=y/16;
#endif
  }
  void resetDirection(){waitNeutral=true;locked=edge=0;if(center)consumed=true;}
  void poll(bool eightWay){
    const uint32_t now=millis();
    uint8_t h=0;
    for(int i=0;i<8;i++)if(onboard[i].read(boardKeys[i],now) && i<4)h|=1<<i;
    // 顶部 C / B / A 只产生音量事件。外接 C / D 是图纸上的 X / Y。
    uint8_t top=onboard[4].down?1:onboard[5].down==onboard[6].down?0:onboard[5].down?2:3;
    volumeAction=0;
    if(top!=topHeld){
      if(topHeld!=1)volumeAction=top;
      volumeAt=now;topHeld=top;volumeRepeat=false;
    }else if(top>=2&&now-volumeAt>=(volumeRepeat?145u:460u)){
      volumeAction=top;volumeRepeat=true;volumeAt=now;
    }
    physical=0;
    if(!forceBoard){
#ifdef MODE_JOYSTICK
      ax=axis(analogRead(RPI_A0)-midX,ax);
      ay=axis(analogRead(RPI_A1)-midY,ay);
      if(ax||ay)physical|=1<<(4+ax+3*ay);
      if(ext[4].read(D6,now))physical|=16;
      const int first=9;
#else
      const int first=0;
#endif
      for(int i=first;i<13;i++)if(ext[i].read(Pins::gpio[i],now))physical|=1<<i;
      for(int i=0;i<13;i++)if(physical&(1<<i))h|=keyAction[i];
    }
    // 外接中心与板载五向中按。短按松手确认，长按不会再补发一次确认。
    center=(physical&16)||onboard[7].down;
    zero=false;
    if(center&&!prevCenter)centerAt=now;
    if(center&&!consumed&&now-centerAt>=2000){zero=true;consumed=true;}
    bool tap=prevCenter&&!center&&!consumed;
    if(!center&&!onboard[7].raw)consumed=false;
    prevCenter=center;
    uint8_t d=h&DIRS;
    if(waitNeutral){if(!d)waitNeutral=false;d=0;}
    if((d&3)==3)d&=~3;
    if((d&12)==12)d&=~12;
    if(!eightWay){
      if(!(d&locked))locked=(d&3)?d&3:d&12;
      d=locked;
    }else locked=0;
    h=(h&~DIRS)|d;
    edge=(h&~held)|(tap?K_A:0);held=h;
  }
};
