#pragma once
#include "HW.h"

// 挡板击球位置决定出射角。每次分四个子步，按轴回退，防止穿透薄砖。
struct Breakout {
  static const int cols=17,rows=7;
  uint8_t grid[rows][cols];
  float x,y,vx,vy,paddle,dropX,dropY;
  int level,score,lives,left,wide,hits;
  bool over,won,served,drop;
  int half(){return wide?38:24;}
  void park(){paddle=x=160;y=203;vx=2;vy=-3.4f;served=drop=false;wide=0;}
  void stage(){
    hits=left=0;
    for(int j=0;j<rows;j++)for(int i=0;i<cols;i++){
      int hp=(i+j+level)%4==0?2:1;
      if(j==3&&i%5==level)hp=3;
      if((level==2&&(i+j)%5==0)||(level==3&&j<3&&i%3==0))hp=0;
      grid[j][i]=hp;if(hp&&hp!=3)left++;
    }
    park();
  }
  void reset(){score=0;level=1;lives=3;over=won=false;stage();}
  bool hitBrick(float a,float b){
    if(b<25||b>104)return false;
    for(int j=0;j<rows;j++)for(int i=0;i<cols;i++){
      uint8_t &hp=grid[j][i];
      if(!hp)continue;
      int u=8+18*i,v=30+10*j;
      if(a+4<=u||a-4>=u+16||b+4<=v||b-4>=v+8)continue;
      if(hp<3){
        score+=10;if(--hp==0){
          left--;score+=15;
          if(++hits%6==0&&!drop){drop=true;dropX=u+8;dropY=v+4;}
        }
        beep(1020,15);
      }else beep(420,12);
      return true;
    }
    return false;
  }
  void update(int e,int h){
    if(wide)wide--;
    int w=half();
    paddle=clampF(paddle+horiz(h)*((h&K_B)?3:7),w+4,316-w);
    if(!served){x=paddle;if(e&K_A){served=true;beepUp();}return;}
    if(drop){
      dropY+=2.6f;
      if(dropY>=203&&dropY<220&&fabsf(dropX-paddle)<=w+7){
        wide=360;paddle=clampF(paddle,42,278);drop=false;score+=50;beep(1450,40);
      }
      if(dropY>235)drop=false;
    }
    for(int s=0;s<4;s++){
      float k=(h&K_B)?.17f:.25f;
      float nx=x+vx*k;
      if(nx<8||nx>312||hitBrick(nx,y))vx=-vx;else x=nx;
      float ny=y+vy*k;
      if(ny<24||hitBrick(x,ny))vy=-vy;
      else if(vy>0&&y<=204&&ny>=204&&fabsf(x-paddle)<=w+4){
        float u=clampF((x-paddle)/w,-1,1);
        vx=u*3.8f;if(fabsf(vx)<.85f)vx=vx<0?-.85f:.85f;
        vy=-(4.5f+.35f*level-fabsf(u)*1.6f);y=203;beep(610);
      }else y=ny;
      if(!left){
        score+=250;
        if(level==3)won=over=true;else{level++;stage();}
        beepUp();return;
      }
      if(y>231){if(!--lives)over=true;else park();beepDown();return;}
    }
  }
  void draw(){
    tft.background(INK_DEEP);
    label(8,6,"RACK",C_CYAN,1);numberAt(40,6,level);
    label(77,6,"SCORE",C_LIGHTGREY,1);numberAt(115,6,score);
    label(184,6,"LEFT",C_LIGHTGREY,1);numberAt(216,6,left);
    label(265,6,"HP",C_RED,1);numberAt(285,6,lives);
    tft.drawRect(3,19,314,204,INK_DIM);
    const uint8_t shade[]={C_RED,C_CYAN,C_GREEN,C_YELLOW};
    for(int j=0;j<rows;j++)for(int i=0;i<cols;i++){
      int hp=grid[j][i];if(!hp)continue;
      int u=8+18*i,v=30+10*j,q=(j+level)%4;
      int pic=hp==3?SP_BRICK_STEEL:hp==2?SP_BRICK_BASE:SP_BRICK_RED+q;
      if(!tft.sprite(pic,u,v)){
        tft.fillRect(u,v,16,8,hp==3?INK_DIM:hp==2?C_ORANGE:shade[q]);
        tft.fillRect(u+1,v,14,1,C_WHITE);
      }
      if(hp==2)tft.fillRect(u+4,v+3,8,2,C_ORANGE);
      if(hp==3)tft.fillRect(u+2,v+3,12,2,C_DARKGREY);
    }
    if(drop&&!tft.sprite(SP_ITEM_EXPAND,dropX-8,dropY-8)){
      tft.cut(dropX-8,dropY-6,16,12,C_GREEN);label(dropX-3,dropY-3,"+",C_BLACK,1);
    }
    int w=half();
    if(!tft.sprite(SP_PADDLE,paddle-w,208,2*w,8))tft.cut(paddle-w,208,w*2,8,wide?C_GREEN:C_CYAN);
    if(!tft.sprite(SP_BALL_SMALL,x-4,y-4))tft.fillCircle(x,y,4,C_WHITE);
    if(!served)centerCN(165,"按 A 发球",C_YELLOW);
    label(8,228,"B SLOW   C/X PAUSE   HOLD D/Y",C_LIGHTGREY,1);
    if(wide)numberAt(278,228,1+wide/30,C_GREEN);
  }
};
