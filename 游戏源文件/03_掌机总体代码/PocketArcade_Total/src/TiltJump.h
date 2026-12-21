#pragma once
#include "Tilt.h"

struct TiltJump {
  struct Platform {float x,y;int kind,dir;bool broken;};
  Platform pl[11];
  float x,y,vx,vy,top,lastX;
  int score,seq;
  bool boost,over;
  void make(Platform &p){
    // 纵向间距 26~38，普通跳跃约 59 像素。相邻起跳点横向错位限制在 45 像素内。
    top-=26+random(13);lastX=clampF(lastX+random(91)-45,16,272);
    int type=++seq%4==0?1:seq%5==0?2:0;
    p={lastX,top,type,random(2)?1:-1,false};
  }
  void reset(){
    x=160;y=202;vx=0;vy=-6.6f;climbed=0;score=seq=0;top=202;lastX=144;over=false;boost=true;
    pl[0]={144,202,0,1,false};
    for(int i=1;i<11;i++)make(pl[i]);
  }
  float climbed=0;
  void update(int e,int h){
    if((e&K_A)&&boost){boost=false;vy=-7.3f;beep(1170,30);}
    vx=.66f*vx+tilt.dx(h)*1.48f;
    if(h&K_B)vx*=.65f;
    x=clampF(x+vx,10,310);
    float old=y;vy=clampF(vy+.35f,-8,8);y+=vy;
    for(auto &p:pl){
      if(p.kind==1){
        p.x+=p.dir;
        if(p.x>=282||p.x<=6)p.dir=-p.dir;
      }
      if(!p.broken&&vy>=0&&old<=p.y&&y>=p.y&&x+6>p.x&&x-6<p.x+32){
        y=p.y;vy=-6.6f;boost=true;p.broken=p.kind==2;
        beep(p.broken?370:800,18);
      }
    }
    if(y<108){
      float rise=(108-y)*.38f;
      y+=rise;top+=rise;climbed+=rise;score=int(climbed/4);
      for(auto &p:pl){p.y+=rise;if(p.y>241)make(p);}
    }
    if(y>256){over=true;beep(160,65);}
  }
  void draw(){
    tft.background(INK_DEEP);
    for(int i=0;i<13;i++)tft.fillRect(i*97%316,30+i*53%202,2,2,INK_DIM);
    for(auto &p:pl)if(!p.broken&&p.y>12&&p.y<240){
      if(tft.sprite(SP_PLATFORM_NORMAL+p.kind,p.x,p.y))continue;
      tft.cut(p.x,p.y,32,8,p.kind==1?C_CYAN:p.kind==2?C_ORANGE:C_GREEN);
      tft.fillRect(p.x+3,p.y+1,26,1,C_WHITE);
      if(p.kind==2)tft.fillRect(p.x+14,p.y,3,8,INK_DEEP);
      if(p.kind==1)label(p.x+12,p.y+1,">",C_BLACK,1);
    }
    if(!tft.sprite(SP_PLAYER_JUMP,x-8,y-16,16,16,vx<0?4:0)){
      tft.cut(x-7,y-16,14,14,C_BLUE);tft.fillRect(x-5,y-13,10,5,C_WHITE);
      tft.fillRect(x-4,y-12,2,2,C_BLACK);tft.fillRect(x+2,y-12,2,2,C_BLACK);
      tft.fillRect(x-6,y-3,4,3,C_CYAN);tft.fillRect(x+2,y-3,4,3,C_CYAN);
    }
    tft.fillRect(0,0,320,20,C_BLACK);
    label(7,6,"HEIGHT",C_CYAN,1);numberAt(50,6,score);
    label(105,6,"BEST",C_YELLOW,1);numberAt(136,6,highScore[1]);
    label(199,6,"A BOOST",boost?C_GREEN:INK_DIM,1);label(259,6,"B BRAKE",C_LIGHTGREY,1);
  }
};
