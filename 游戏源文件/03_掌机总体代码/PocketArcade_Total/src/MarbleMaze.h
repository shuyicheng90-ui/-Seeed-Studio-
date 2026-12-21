#pragma once
#include "Tilt.h"

// 左右翻转与上下翻转形成不同的穿行路线，位置按球心计算。
struct MarbleMaze {
  struct Rect { int x,y,w,h; };
  Rect walls[5];
  int coins[3][2],holes[4][2],level,mask,score,gx,gy,startX,startY,falls;
  float x,y,vx,vy;
  bool over,won;
  uint32_t since;
  int mx(int a){return level==2?320-a:a;}
  int my(int b){return level==3?244-b:b;}
  void spawn(){x=startX;y=startY;vx=vy=0;}
  void stage(){
    // 留出足够宽的绕行口，三道竖墙交替开口。
    const Rect design[]={{76,24,9,145},{155,76,10,144},{235,24,9,147},{20,100,32,8},{267,130,33,8}};
    int gems[][2]={{42,60},{120,128},{202,192}};
    int pits[][2]={{49,154},{108,64},{198,108},{267,183}};
    for(int i=0;i<5;i++){
      Rect r=design[i];walls[i]={mx(r.x)-(level==2?r.w:0),my(r.y)-(level==3?r.h:0),r.w,r.h};
    }
    for(int i=0;i<3;i++){coins[i][0]=mx(gems[i][0]);coins[i][1]=my(gems[i][1]);}
    for(int i=0;i<4;i++){holes[i][0]=mx(pits[i][0]);holes[i][1]=my(pits[i][1]);}
    gx=mx(281);gy=my(51);startX=mx(30);startY=my(40);
    mask=0;falls=0;since=gameTime;spawn();
  }
  void reset(){level=1;score=0;over=won=false;stage();}
  void restart(){score-=100*int(!!(mask&1)+!!(mask&2)+!!(mask&4));stage();tilt.start();}
  bool blocked(float a,float b){
    if(a<15||a>305||b<32||b>212)return true;
    for(auto &r:walls){
      float dx=a-clampF(a,r.x,r.x+r.w),dy=b-clampF(b,r.y,r.y+r.h);
      if(dx*dx+dy*dy<64)return true;
    }
    return false;
  }
  bool closeTo(int a,int b,int radius){return (x-a)*(x-a)+(y-b)*(y-b)<=radius*radius;}
  void update(int e,int h){
    if(e&K_B){restart();return;}
    vx=clampF(.92f*vx+.5f*tilt.dx(h),-4,4);
    vy=clampF(.92f*vy+.5f*tilt.dy(h),-4,4);
    for(int i=0;i<4;i++){
      if(!blocked(x+vx/4,y))x+=vx/4;else vx*=-.32f;
      if(!blocked(x,y+vy/4))y+=vy/4;else vy*=-.32f;
      for(auto &p:holes)if(closeTo(p[0],p[1],9)){falls++;spawn();beep(195,60);return;}
      for(int j=0;j<3;j++)if(!(mask&(1<<j))&&closeTo(coins[j][0],coins[j][1],13)){
        mask|=1<<j;score+=100;beep(1320,40);
      }
      if(mask==7&&closeTo(gx,gy,12)){
        score+=larger(0,400-int((gameTime-since)/1000)*3-falls*15);beepUp();
        if(level==3)won=over=true;else{level++;stage();}
        return;
      }
    }
  }
  void draw(){
    tft.background(C_BLACK);
    label(8,7,"LV",C_CYAN,1);numberAt(27,7,level);
    label(47,7,"GOLD",C_YELLOW,1);numberAt(79,7,!!(mask&1)+!!(mask&2)+!!(mask&4));label(86,7,"/3",C_WHITE,1);
    label(112,7,"SCORE",C_LIGHTGREY,1);numberAt(149,7,score);
    label(195,7,"SEC",C_LIGHTGREY,1);numberAt(219,7,(gameTime-since)/1000);
    panel(6,23,308,198,INK_DEEP);
    for(auto &r:walls){
      tft.fillRect(r.x,r.y,r.w,r.h,INK_SKY);
      tft.fillRect(r.x,r.y,r.w,2,C_CYAN);tft.fillRect(r.x,r.y,2,r.h,INK_AQUA);
    }
    for(auto &p:holes){
      tft.fillCircle(p[0],p[1],11,INK_RED);tft.fillCircle(p[0],p[1],9,C_BLACK);
      tft.fillRect(p[0]-2,p[1]-1,5,2,C_RED);
    }
    for(int i=0;i<3;i++)if(!(mask&(1<<i))){
      int a=coins[i][0],b=coins[i][1];
      if(!tft.sprite(SP_COIN,a-8,b-8)){tft.fillCircle(a,b,7,C_ORANGE);tft.fillCircle(a,b,5,C_YELLOW);tft.fillRect(a-1,b-3,2,7,INK_GOLD);}
    }
    tft.cut(gx-14,gy-12,28,24,mask==7?C_GREEN:INK_SLATE);
    label(gx-9,gy-3,mask==7?"GO!":"END",mask==7?C_BLACK:C_LIGHTGREY,1);
    if(!tft.sprite(SP_BALL,int(x)-8,int(y)-8)){
      tft.fillCircle(x,y,7,C_CYAN);tft.fillCircle(x-2,y-2,2,C_WHITE);
    }
    label(8,227,"B RESET   X PAUSE   HOLD CENTER 2S ZERO",C_LIGHTGREY,1);
    tft.drawRect(279,1,20,20,INK_DIM);
    tft.fillCircle(289+int(tilt.dx(0)*7),11+int(tilt.dy(0)*7),2,tilt.online&&tilt.valid?C_GREEN:C_ORANGE);
  }
};
