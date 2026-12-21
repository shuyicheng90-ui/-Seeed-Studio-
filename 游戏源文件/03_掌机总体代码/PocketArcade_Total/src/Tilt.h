#pragma once
#include "HW.h"
#include "LIS3.h"

struct Tilt {
  MotionSensor sensor;
  bool online=false,busy=false,valid=false,failed=false;
  bool swapXY=false,invertX=false,invertY=false;
  int samples=0,errors=0;
  uint32_t started=0,last=0,lastLog=0;
  float sx=0,sy=0,zx=0,zy=0,x=0,y=0,z=0,fx=0,fy=0;
  void start(){
    if(!online){
#ifdef ARDUINO
      static bool wireStarted=false;
      if(!wireStarted){Wire1.begin();wireStarted=true;}
      online=(sensor.probe(0x19)||sensor.probe(0x18))&&sensor.configure();
#else
      online=sensor.available;
#endif
    }
    started=last=millis();busy=online;failed=!online;
    samples=errors=0;sx=sy=fx=fy=0;
    trace(online?"IMU ZERO: keep flat":"IMU offline: use keys");
  }
  static float shape(float val){
    if(fabsf(val)<0.035f)return 0;
    return clampF((val+(val>0?-0.035f:0.035f))*3.4f,-1,1);
  }
  void update(uint32_t now){
    if(!online||now-last<20)return;
    last=now;
    if(busy&&now-started<160)return;
    if(!sensor.getAcceleration(&x,&y,&z)){
      if(++errors>=4){online=busy=false;failed=true;fx=fy=0;trace("IMU lost");}
      return;
    }
    errors=0;
    if(now-lastLog>=1000){
      lastLog=now;
      char logLine[64];
      snprintf(logLine,sizeof(logLine),"LIS3DHTR mG: X=%d Y=%d Z=%d",int(x*1000),int(y*1000),int(z*1000));
      trace(logLine);
    }
    if(busy){
      // 每次归零独立采样，倾斜过大或中途晃动时丢弃本次窗口。
      if(fabsf(x)>.23f||fabsf(y)>.23f||fabsf(fabsf(z)-1)>.12f||
        (samples&&(fabsf(x-sx/samples)>.04f||fabsf(y-sy/samples)>.04f))){
        samples=0;sx=sy=0;
      }else{
        sx+=x;sy+=y;
        if(++samples==20){
          zx=sx/20;zy=sy/20;busy=false;valid=true;failed=false;
          trace("IMU zero mG X",int(zx*1000));trace("IMU zero mG Y",int(zy*1000));beepUp();
        }
      }
      if(busy&&now-started>3000){busy=false;failed=true;trace("IMU unstable, previous zero retained");}
      return;
    }
    if(!valid)return;
    float a=x-zx,b=y-zy;
    fx+=.23f*((swapXY?b:a)*(invertX?-1:1)-fx);
    fy+=.23f*((swapXY?a:b)*(invertY?-1:1)-fy);
  }
  float dx(int h){return horiz(h)?float(horiz(h)):shape(fx);}
  float dy(int h){return vert(h)?float(vert(h)):shape(fy);}
};
static Tilt tilt;
