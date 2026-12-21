#pragma once
#include "Tilt.h"

// SOLO_GAME 取值 0~8。独立工程只暴露所选游戏和三个工具。
#ifndef SOLO_GAME
#define SOLO_GAME -1
#endif
static_assert(SOLO_GAME>=-1&&SOLO_GAME<9,"SOLO_GAME out of range");
static constexpr int slots=SOLO_GAME<0?12:4;
static const uint8_t *const names[]={zh_maze,zh_jump,zh_bricks,zh_tank,zh_block,zh_snake,zh_num,zh_runner,zh_plane,zh_test,zh_zero,zh_settings};
static const uint8_t inks[]={C_CYAN,C_GREEN,C_ORANGE,C_RED,C_MAGENTA,C_GREEN,C_YELLOW,C_ORANGE,C_CYAN,C_LIGHTGREY,C_LIGHTGREY,C_LIGHTGREY};
static const char *const hints[]={
  "TILT / KEYS    B RESET","A BOOST    B BRAKE","A SERVE    B SLOW","A FIRE    B EMP",
  "A DROP    B HOLD","A BOOST","B UNDO","A FIRE    B JUMP","A FIRE    B SLOW","INPUT CHECK","LEVEL ZERO","OPTIONS"};
static ArcadeInput pad;
static int cursor=0,selection=SOLO_GAME<0?0:SOLO_GAME,setting=0;
static uint16_t tested=0;
static int slotId(int i){return SOLO_GAME<0?i:(i==0?SOLO_GAME:i+8);}
static const uint8_t *padName(){
  if(pad.forceBoard)return zh_board;
#ifdef MODE_JOYSTICK
  return zh_stick;
#else
  return zh_nine;
#endif
}
namespace UI {
inline void header(const uint8_t *name){
  tft.background(C_BLACK);
  tft.fillRect(0,0,320,35,C_NAVY);
  if(!tft.sprite(SP_MENU_LOGO,-37,2,104,31)){
    tft.cut(8,9,18,17,C_CYAN);tft.fillRect(11,16,12,3,C_NAVY);tft.fillRect(15,12,3,11,C_NAVY);
  }
  tft.zh(36,9,name);
  label(130,14,slots==4?"WIO / 01":"WIO / 09",INK_AQUA,1);
  tft.zh(193,10,padName(),C_LIGHTGREY);
  label(255,14,soundOn?"SND ON":"MUTED",soundOn?C_GREEN:INK_DIM,1);
}
inline void menu(){
  header(zh_brand);
  for(int i=0;i<slots;i++){
    int k=slotId(i),x=7+(i%2)*155,y=41+(i/2)*27;
    bool on=i==cursor;
    tft.cut(x,y,150,24,on?inks[k]:k<9?C_NAVY:INK_DEEP);
    char s[4];snprintf(s,sizeof(s),"%02d",k+1);
    label(x+8,y+9,s,on?C_BLACK:inks[k],1);
    tft.fillRect(x+26,y+5,1,14,on?C_BLACK:INK_DIM);
    tft.zh(x+36,y+5,names[k],on?C_BLACK:C_WHITE);
    if(on)label(x+132,y+5,">",C_BLACK,2);
  }
  if(slots==4){
    label(10,114,"SINGLE GAME",C_CYAN,2);
    label(10,145,"X PAUSE     HOLD Y EXIT",C_LIGHTGREY,1);
    label(10,164,"SD SPRITES",C_LIGHTGREY,1);numberAt(85,164,art.count,C_GREEN);
  }
  label(10,210,hints[selection],C_LIGHTGREY,1);
  if(selection<9){tft.zh(183,206,zh_best,C_YELLOW);numberAt(236,210,highScore[selection]);}
  label(10,227,"A OK      X TEST      Y SOUND",C_CYAN,1);
  label(241,227,"BMP",INK_DIM,1);numberAt(265,227,art.count,INK_AQUA);
}
inline void test(){
  header(zh_test);
  tft.zh(12,46,zh_checker,C_LIGHTGREY);
  for(int i=0;i<13;i++){
    static const int8_t right[]={2,1,1,0},down[]={1,2,0,1};
    int x=i<9?13+i%3*45:178+right[i-9]*43;
    int y=i<9?74+i/3*41:74+down[i-9]*41;
    bool active=pad.physical&(1<<i);
    tft.cut(x,y,39,35,active?C_YELLOW:tested&(1<<i)?INK_TEAL:C_DARKGREY);
    char str[4];snprintf(str,sizeof(str),"%d",Pins::hole[i]);
    label(x+(i?8:14),y+5,str,active?C_BLACK:C_WHITE,2);
    static const char *const keys[]={"UL","UP","UR","L","OK","R","DL","DN","DR","A","B","X","Y"};
    label(x+14,y+24,keys[i],active?C_BLACK:C_CYAN,1);
  }
  label(13,203,"ACTIVE",C_LIGHTGREY,1);numberAt(60,203,pad.held|(pad.center?K_A:0));
  label(130,203,"TESTED",C_LIGHTGREY,1);
  int count=0;for(int i=0;i<13;i++)if(tested&(1<<i))count++;
  numberAt(177,203,count,C_GREEN);label(195,203,"/13",C_LIGHTGREY,1);
  label(12,225,"HOLD B BACK     HOLD Y MENU",C_CYAN,1);
}
inline void settings(){
  header(zh_settings);
  const uint8_t *opts[]={zh_sound,zh_swap,zh_revx,zh_revy,zh_eight};
  bool values[]={soundOn,tilt.swapXY,tilt.invertX,tilt.invertY,snakeEight};
  for(int i=0;i<5;i++){
    int y=47+32*i;tft.cut(14,y,292,27,setting==i?INK_TEAL:C_NAVY);
    tft.zh(24,y+6,opts[i]);label(257,y+7,values[i]?"ON":"OFF",values[i]?C_GREEN:C_LIGHTGREY,2);
  }
  label(18,221,"UP/DOWN    A TOGGLE    B BACK",C_CYAN,1);
}
inline void zero(){
  header(zh_zero);
  tft.zh(15,54,tilt.busy?zh_flat:!tilt.online?zh_offline:tilt.failed?zh_fail:zh_done,tilt.busy?C_CYAN:tilt.failed?C_ORANGE:C_GREEN);
  tft.fillRect(15,83,280,5,C_NAVY);tft.fillRect(15,83,tilt.samples*14,5,INK_AQUA);
  const float a[]={tilt.x,tilt.y,tilt.z};
  for(int i=0;i<3;i++){
    label(21,106+i*28,i==0?"X":i==1?"Y":"Z",C_LIGHTGREY);
    numberAt(45,106+i*28,int(a[i]*1000),C_WHITE,2);label(116,110+i*28,"MG",C_LIGHTGREY,1);
  }
  tft.drawRect(193,101,90,90,INK_DIM);
  tft.fillRect(194,145,88,1,INK_SLATE);tft.fillRect(237,102,1,88,INK_SLATE);
  tft.fillCircle(238+int(40*tilt.dx(0)),146+int(40*tilt.dy(0)),4,C_CYAN);
  label(17,219,"A ZERO    B BACK    HOLD Y MENU",C_CYAN,1);
}
inline void modal(const uint8_t *title,const char *text,int bar=-1){
  tft.cut(43,87,234,69,INK_TEAL);tft.cut(45,89,230,65,C_NAVY);
  tft.zh(160-title[0]/2,99,title,C_YELLOW);
  label(160-int(strlen(text))*3,128,text,C_WHITE,1);
  if(bar>=0)tft.fillRect(54,144,smaller(212,bar),3,C_GREEN);
}
}
