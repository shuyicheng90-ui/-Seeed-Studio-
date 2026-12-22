#pragma once
#include "Preferences.h"

// SOLO_GAME 取值 0~8。独立工程只暴露所选游戏和三个工具。
#ifndef SOLO_GAME
#define SOLO_GAME -1
#endif
static_assert(SOLO_GAME>=-1&&SOLO_GAME<9,"SOLO_GAME out of range");
static constexpr int slots=SOLO_GAME<0?12:4;
static const uint8_t *const names[]={zh_maze,zh_jump,zh_bricks,zh_tank,zh_block,zh_snake,zh_num,zh_runner,zh_plane,zh_test,zh_zero,zh_settings};
static const uint8_t inks[]={C_CYAN,C_GREEN,C_ORANGE,C_RED,C_MAGENTA,C_GREEN,C_YELLOW,C_ORANGE,C_CYAN,C_LIGHTGREY,C_LIGHTGREY,C_LIGHTGREY};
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
  if(soundOn){cn(252,9,"音量",C_LIGHTGREY);numberAt(287,11,effects.level,C_GREEN,2);}
  else cn(260,9,"静音",C_ORANGE);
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
    cn(10,145,"C/X 暂停   长按 D/Y 返回",C_LIGHTGREY);
    label(10,164,"SD SPRITES",C_LIGHTGREY,1);numberAt(85,164,art.count,C_GREEN);
  }
  cn(10,205,selection<9?"A 查看玩法":"A 进入工具",C_CYAN);
  if(selection<9){tft.zh(178,206,zh_best,C_YELLOW);numberAt(232,210,highScore[selection]);}
  cn(10,222,pad.forceBoard?"五向中按确认  长按返回":"C/X 测试  顶键控制音量",C_LIGHTGREY);
  label(246,227,"BMP",INK_DIM,1);numberAt(271,227,art.count,INK_AQUA);
}
inline void test(){
  header(zh_test);
  cn(12,46,pad.forceBoard?"仅板载模式，重启可测外接按键":"逐个按键核对孔号，松开保留记录",C_LIGHTGREY);
  for(int i=0;i<13;i++){
    static const int8_t right[]={2,1,1,0},down[]={1,2,0,1};
    int x=i<9?13+i%3*45:178+right[i-9]*43;
    int y=i<9?74+i/3*41:74+down[i-9]*41;
    bool active=pad.physical&(1<<i);
    tft.cut(x,y,39,35,active?C_YELLOW:tested&(1<<i)?INK_TEAL:C_DARKGREY);
    char str[4];snprintf(str,sizeof(str),"%d",Pins::hole[i]);
    label(x+(i?8:14),y+5,str,active?C_BLACK:C_WHITE,2);
    static const char *const keys[]={"UL","UP","UR","L","OK","R","DL","DN","DR","A","B","C/X","D/Y"};
    label(x+20-3*int(strlen(keys[i])),y+24,keys[i],active?C_BLACK:C_CYAN,1);
  }
  cn(12,199,"已测",C_LIGHTGREY);
  int count=0;for(int i=0;i<13;i++)if(tested&(1<<i))count++;
  numberAt(49,204,count,C_GREEN);
  label(66,204,"/13",C_LIGHTGREY,1);
  cn(112,199,"上 C/X    左 D/Y",C_CYAN);
  cn(12,221,pad.forceBoard?"长按五向中心两秒返回":"长按 B 或 D/Y 返回菜单",C_CYAN);
}
inline void meter(int x,int y){
  for(int i=0;i<8;i++)
    tft.fillRect(x+14*i,y,11,12,soundOn&&i<effects.level?C_GREEN:INK_SLATE);
}
inline void volume(){
  tft.cut(66,6,188,31,C_BLACK);tft.cut(68,8,184,27,INK_TEAL);
  cn(78,13,soundOn?"音量":"静音",C_WHITE);
  if(soundOn)numberAt(113,17,effects.level,C_YELLOW);
  meter(128,15);
}
inline void settings(){
  header(zh_settings);
  const char *opts[]={"提示音","提示音量","交换横纵轴","反转横轴","反转纵轴","贪吃蛇八向"};
  bool values[]={soundOn,false,tilt.swapXY,tilt.invertX,tilt.invertY,snakeEight};
  for(int i=0;i<6;i++){
    int y=40+26*i;tft.cut(10,y,300,23,setting==i?INK_TEAL:C_NAVY);
    cn(20,y+3,opts[i]);
    if(i==1){meter(143,y+5);numberAt(276,y+5,soundOn?effects.level:0,C_YELLOW,2);}
    else cn(274,y+3,values[i]?"开":"关",values[i]?C_GREEN:C_LIGHTGREY);
  }
  centerCN(199,"顶键从左到右  静音  音量减  音量加",C_CYAN);
  centerCN(220,Prefs::saveError?"保存失败，本次开机仍有效":"上下选择  左右调整  B 返回",C_LIGHTGREY);
}
inline const char *status(){
  if(!tilt.online)return "体感未连接，可用方向键";
  if(tilt.busy)return tilt.waiting?"松开按键，保持握姿":"正在采样，请保持静止";
  if(tilt.failed)return tilt.valid?"未能校准，保留上次零点":"未能校准，仍用平放零点";
  if(Prefs::saveError)return "保存失败，本次开机仍有效";
  return tilt.valid?"已使用保存的握持零点":"默认零点为屏幕朝上平放";
}
inline void zero(){
  header(zh_zero);
  centerCN(42,status(),tilt.failed||!tilt.online?C_ORANGE:C_CYAN);
  centerCN(62,"用习惯的姿势握稳，按 A 后松手",C_LIGHTGREY);
  tft.fillRect(15,85,290,4,C_NAVY);
  if(tilt.busy)tft.fillRect(15,85,tilt.samples*290/25,4,C_GREEN);
  const float a[]={tilt.x,tilt.y,tilt.z};
  for(int i=0;i<3;i++){
    label(21,104+i*29,i==0?"X":i==1?"Y":"Z",C_LIGHTGREY);
    if(tilt.online)numberAt(44,104+i*29,int(a[i]*1000),C_WHITE,2);
    else label(44,104+i*29,"--",INK_DIM);
    label(119,108+i*29,"MG",C_LIGHTGREY,1);
  }
  tft.drawRect(193,98,90,90,INK_DIM);
  tft.fillRect(194,142,88,1,INK_SLATE);tft.fillRect(237,99,1,88,INK_SLATE);
  tft.fillCircle(238+int(40*tilt.dx(0)),143+int(40*tilt.dy(0)),4,tilt.online?C_CYAN:C_RED);
  centerCN(195,"校准后看圆点，方向相反可在设置调整",C_LIGHTGREY);
  centerCN(218,"A 校准或重试    B 返回",C_CYAN);
}
struct Lesson {const char *goal,*move,*a,*b;};
static const Lesson lesson[]={
  {"避开黑洞，集齐三枚金币再到终点","倾斜掌机或按方向键移动","碰到黑洞会回到本关起点","B 重置本关，保留体感零点"},
  {"踩平台向上跳，掉出屏幕本局结束","左右倾斜或按左右键，落地自动跳","A 空中加跳一次，落地恢复","按住 B 减速，注意易碎平台"},
  {"击碎彩砖过关，钢砖无法击碎","左右移动挡板，接住掉落的加长道具","A 发球，落球后再按一次发球","按住 B 放慢球速并精细移动"},
  {"消灭敌方坦克，保护下方基地","八向移动和瞄准，砖墙可打碎","按住 A 连续开火","B 释放脉冲，每关两次"},
  {"填满整行消除，别让方块堆到顶","左右移动，上旋转，下加速下落","A 直接落到底部","B 暂存或交换，每块限一次"},
  {"吃食物变长，避开边界和自己的身体","方向键转向，不能直接掉头","按住 A 加速，松开恢复","可在设置里开启八向移动"},
  {"相同数字合并，挑战合成 2048","上下左右推动整盘数字","合成目标后按 A 继续挑战","B 撤销上一步，失败后也能撤销"},
  {"向右突围，躲避并击倒敌人","左右移动，上下或斜向瞄准","按住 A 连续射击","B 跳跃，可落在平台上"},
  {"击落敌机，积累分数挑战首领","八向移动，拾取 H 回血或 P 强化","按住 A 连续射击","按住 B 缓慢移动，躲避敌机"}
};
inline void guide(){
  header(names[selection]);
  const Lesson &l=lesson[selection];
  tft.fillRect(9,45,3,14,inks[selection]);cn(19,44,l.goal,inks[selection]);
  tft.cut(8,68,304,72,INK_DEEP);
  cn(17,71,l.move);cn(17,94,l.a);cn(17,117,l.b);
  if(selection<2){
    centerCN(145,status(),tilt.online?C_GREEN:C_ORANGE);
    centerCN(164,pad.forceBoard?"可在体感归零里校准":"长按中心两秒，松开握稳可重新设零",C_LIGHTGREY);
  }else{
    centerCN(145,"顶键从左到右  静音  音量减  音量加",C_LIGHTGREY);
    centerCN(164,"暂停时按 B 重开本局",C_LIGHTGREY);
  }
  centerCN(185,pad.forceBoard?"长按五向中心两秒返回":"上 C/X 暂停    长按左 D/Y 退出",C_CYAN);
  tft.cut(9,207,302,27,INK_TEAL);
  centerCN(212,pad.forceBoard?"五向中按开始":tilt.busy?"采样中    B 取消":"A 或中心开始    B 返回");
}
inline void modal(const uint8_t *title,const char *text,int bar=-1){
  tft.cut(12,82,296,76,INK_TEAL);tft.cut(14,84,292,72,C_NAVY);
  tft.zh(160-title[0]/2,95,title,C_YELLOW);
  centerCN(123,text);
  if(bar>=0)tft.fillRect(54,146,smaller(212,bar),3,C_GREEN);
}
}
