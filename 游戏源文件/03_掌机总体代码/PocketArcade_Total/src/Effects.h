#pragma once
// 板上 BUZ1 仅用于短提示音。PD11 的外设 F 对应 TCC0/WO[4]。
// 顶部静音独立于响度档位，恢复时回到原档。无需软件延时或逐采样中断。
#ifdef ARDUINO
#include <wiring_private.h>
#endif
static bool soundOn=true;
struct Effects {
  uint8_t level=4;
  uint16_t playingHz=0;
  uint32_t began=0, duration=0;
  bool ready=false;
  uint16_t duty() const {
    static const uint16_t permille[]={0,8,15,25,42,70,115,190,300};
    return soundOn?permille[level]:0;
  }
#ifdef ARDUINO
  static bool synced(){
    for(unsigned n=0;n<30000;n++)if(!TCC0->SYNCBUSY.reg)return true;
    return false;
  }
  static void disconnect(){
    pinMode(WIO_BUZZER,OUTPUT);
    digitalWrite(WIO_BUZZER,LOW);
  }
#endif
  void begin(){
#ifdef ARDUINO
    disconnect();
    MCLK->APBBMASK.reg|=MCLK_APBBMASK_TCC0;
    GCLK->PCHCTRL[TCC0_GCLK_ID].reg=GCLK_PCHCTRL_GEN_GCLK0|GCLK_PCHCTRL_CHEN;
    unsigned n=0;
    while(!GCLK->PCHCTRL[TCC0_GCLK_ID].bit.CHEN)if(++n>30000)return;
    if(TCC0->CTRLA.bit.ENABLE)return;
    TCC0->CTRLA.reg=TCC_CTRLA_SWRST;
    if(!synced())return;
    TCC0->CTRLA.reg=TCC_CTRLA_PRESCALER_DIV8;
    TCC0->WAVE.reg=TCC_WAVE_WAVEGEN_NPWM;
    if(!synced())return;
#endif
    ready=true;
  }
  void stop(){
#ifdef ARDUINO
    if(playingHz){
      disconnect();
      TCC0->CTRLA.bit.ENABLE=0;
      if(!synced())ready=false;
    }
#endif
    playingHz=0;
  }
  void tick(uint32_t now){
    if(playingHz&&(!duty()||now-began>=duration))stop();
  }
  void play(uint16_t hz,uint16_t ms){
    stop();
    if(!ready||!duty()||!hz||!ms)return;
#ifdef ARDUINO
    const uint32_t period=(F_CPU/8u)/hz;
    TCC0->COUNT.reg=0;
    TCC0->PER.reg=period-1;
    TCC0->CC[4].reg=(period*duty())/1000u;
    if(!synced()){ready=false;return;}
    TCC0->CTRLA.bit.ENABLE=1;
    if(!synced()){ready=false;return;}
    pinPeripheral(WIO_BUZZER,PIO_TIMER_ALT);
#endif
    playingHz=hz;began=millis();duration=ms>70?70:ms;
  }
  void adjust(int action){
    if(action==1)soundOn=!soundOn;
    if(action==2){if(level>1)--level;else soundOn=false;}
    if(action==3){if(soundOn&&level<8)++level;soundOn=true;}
    play(920,42);
  }
};
static Effects effects;
inline void beep(uint16_t hz=800,uint16_t ms=15){effects.play(hz,ms);}
inline void beepUp(){beep(1120);}
inline void beepDown(){beep(330);}
