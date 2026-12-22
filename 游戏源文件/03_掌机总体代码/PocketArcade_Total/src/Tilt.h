#pragma once
#include "HW.h"
#include "LIS3.h"

// 零点保存的是静止时 X、Y 轴上的重力投影，单位 g。换轴和反向在扣除零点之后执行。
struct Tilt {
  MotionSensor sensor;
  bool online=false,busy=false,valid=false,failed=false,waiting=false;
  bool swapXY=false,invertX=false,invertY=false;
  int samples=0,errors=0;
  uint32_t started=0,last=0,lastLog=0;
  float sx=0,sy=0,sz=0,zx=0,zy=0,x=0,y=0,z=0,fx=0,fy=0;
  void clearWindow(){samples=0;sx=sy=sz=0;}
  void cancel(){busy=waiting=false;fx=fy=0;clearWindow();}
  void connect(){
    cancel();failed=false;errors=0;last=millis();
#ifdef ARDUINO
    static bool wireStarted=false;
    if(!wireStarted){Wire1.begin();wireStarted=true;}
    online=(sensor.probe(0x19)||sensor.probe(0x18))&&sensor.configure();
#else
    online=sensor.available;
#endif
    if(!online){x=y=z=0;trace("IMU offline: keys available");}
  }
  // 只在明确请求时采样，开局、换游戏、重试均不改零点。
  void start(bool hold=false){
    connect();started=last=millis();busy=online;waiting=hold&&busy;
    trace(online?"IMU zero: release and hold still":"IMU zero unavailable");
  }
  static float shape(float v){
    const float dead=.04f;
    if(fabsf(v)<=dead)return 0;
    return clampF((v+(v>0?-dead:dead))*3.5f,-1,1);
  }
  // 只有一次新的稳定窗口结束时才返回 true，调用者据此保存一次。
  bool update(uint32_t now,bool pressed=false){
    if(!online)return false;
    if(busy&&waiting){
      if(pressed)return false;
      waiting=false;last=started=now;
    }
    if(busy&&now-started>=3800){
      busy=false;failed=true;clearWindow();trace("IMU unstable: kept previous zero");beepDown();
      return false;
    }
    if(now-last<20)return false;
    last=now;
    if(busy&&now-started<260)return false;
    if(!sensor.getAcceleration(&x,&y,&z)){
      clearWindow();
      if(++errors>=4){online=false;failed=true;cancel();trace("IMU lost");}
      return false;
    }
    errors=0;
    if(now-lastLog>=1000){
      lastLog=now;char line[66];
      snprintf(line,sizeof(line),"LIS3DHTR mg X=%d Y=%d Z=%d",int(x*1000),int(y*1000),int(z*1000));trace(line);
    }
    if(busy){
      float mag=x*x+y*y+z*z;
      if(!(mag>.85f&&mag<1.17f&&x*x+y*y<.67f&&fabsf(z)>.55f)||
        (samples&&(fabsf(x-sx/samples)>.033f||fabsf(y-sy/samples)>.033f||fabsf(z-sz/samples)>.035f))){
        clearWindow();return false;
      }
      sx+=x;sy+=y;sz+=z;
      if(++samples==25){
        zx=sx/samples;zy=sy/samples;busy=false;valid=true;failed=false;
        fx=fy=0;trace("Zero X mg",int(zx*1000));trace("Zero Y mg",int(zy*1000));beepUp();
        return true;
      }
      return false;
    }
    float a=x-zx,b=y-zy;
    fx+=.23f*((swapXY?b:a)*(invertX?-1:1)-fx);
    fy+=.23f*((swapXY?a:b)*(invertY?-1:1)-fy);
    return false;
  }
  // 任一方向键按下时，两个轴均交给按键，避免水平操作被竖直倾斜带偏。
  float dx(int h)const{return h&DIRS?float(horiz(h)):online?shape(fx):0;}
  float dy(int h)const{return h&DIRS?float(vert(h)):online?shape(fy):0;}
};
static Tilt tilt;
