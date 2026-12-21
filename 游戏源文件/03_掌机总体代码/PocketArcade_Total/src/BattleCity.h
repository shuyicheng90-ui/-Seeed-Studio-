#pragma once
#include "HW.h"

// 装甲防线。13x13 的原创防区，坐标存逻辑格，移动时按像素插值。
// 追踪用固定长度队列。可破坏的墙参与寻路，接近时必须先开火。
struct BattleCity {
  static const int N=13;
  struct Unit {
    int x,y,dx,dy,move,fire;
    bool live;
    int px()const{return x*16+8-dx*move;}
    int py()const{return y*16+8-dy*move;}
  } hero,foe[4];
  struct Shot {int x,y,dx,dy;bool enemy,live;} shots[20];
  uint8_t map[N][N];
  int score,level,lives,tick,remaining,spawnTimer,shield,stun,energy,blast,bx,by;
  bool won,over;
  bool inside(int x,int y){return x>=0&&y>=0&&x<N&&y<N;}
  bool taken(int x,int y){
    if(hero.x==x&&hero.y==y)return true;
    for(auto &e:foe)if(e.live&&e.x==x&&e.y==y)return true;
    return false;
  }
  void stage(){
    memset(map,0,sizeof(map));memset(foe,0,sizeof(foe));memset(shots,0,sizeof(shots));
    for(int y=2;y<=9;y++)for(int x=1;x<=11;x++){
      bool brick=level==1?(y%3==2&&x%4!=2):level==2?((x+y)%5<2):(x%3==1&&y%4!=1);
      if(brick)map[y][x]=1;
      if((x==3||x==9)&&y==3+level)map[y][x]=2;
      if(y==8&&x>=5&&x<=7&&level>1)map[y][x]=2;
    }
    map[12][6]=3;map[12][5]=map[12][7]=1;
    for(int i=5;i<=7;i++)map[11][i]=1;
    hero={4,12,0,-1,0,0,true};
    remaining=4+level*2;tick=spawnTimer=blast=stun=0;shield=65;energy=2;
  }
  void reset(){lives=3;level=1;score=bx=by=0;over=won=false;stage();}
  void fire(Unit &u,bool enemy){
    if(u.fire)return;
    for(auto &s:shots)if(!s.live){
      s={u.px(),u.py(),u.dx,u.dy,enemy,true};
      u.fire=enemy?34+int(random(22)):9;
      if(!enemy)beep(890,12);
      break;
    }
  }
  void walk(Unit &u,int dx,int dy){
    if(u.move||(!dx&&!dy))return;
    u.dx=dx;u.dy=dy;
    int x=u.x+dx,y=u.y+dy;
    if(!inside(x,y)||map[y][x]||taken(x,y))return;
    if(dx&&dy&&(map[u.y][x]||map[y][u.x]))return;
    u.x=x;u.y=y;u.move=16;
  }
  void decide(Unit &u,int index){
    static const int ax[]={0,-1,1,0},ay[]={1,0,0,-1};
    bool base=((tick/140+index)%3)!=0;
    int tx=base?6:hero.x,ty=base?12:hero.y;
    bool patrol=(tick/60+index)%5==0;
    int8_t path[169];memset(path,-1,sizeof(path));
    uint8_t q[169];int head=0,end=1;
    int start=u.y*N+u.x,goal=ty*N+tx;
    q[0]=start;path[start]=4;
    int off=random(4);
    while(head<end&&path[goal]<0){
      int p=q[head++];
      for(int i=0;i<4;i++){
        int j=(i+off)&3,x=p%N+ax[j],y=p/N+ay[j],c=y*N+x;
        if(!inside(x,y)||map[y][x]==2||path[c]>=0)continue;
        if(c!=goal&&(taken(x,y)||map[y][x]==3))continue;
        path[c]=p==start?j:path[p];q[end++]=c;
      }
    }
    int dir=path[goal];
    if(patrol||dir<0||dir>3){
      for(int k=0;k<4;k++){
        int j=(k+off)&3,x=u.x+ax[j],y=u.y+ay[j];
        if(inside(x,y)&&map[y][x]!=2&&!taken(x,y)){dir=j;break;}
      }
    }
    if(dir<0||dir>3)return;
    walk(u,ax[dir],ay[dir]);
    if(!u.move||(!patrol&&(u.x==tx||u.y==ty))||random(4)==0)fire(u,true);
  }
  void explode(int x,int y){bx=x;by=y;blast=7;beep(200,35);}
  bool hits(const Shot &s,const Unit &u){return u.live&&abs(s.x-u.px())<=7&&abs(s.y-u.py())<=7;}
  void advance(Shot &s){
    for(int n=0;n<(s.enemy?3:6)&&s.live;n++){
      s.x+=s.dx;s.y+=s.dy;
      if(s.x<0||s.x>=208||s.y<0||s.y>=208){s.live=false;return;}
      uint8_t &cell=map[s.y/16][s.x/16];
      if(cell){
        s.live=false;
        if(cell==1){cell=0;explode(s.x,s.y);}
        else if(cell==3&&s.enemy){cell=0;explode(s.x,s.y);over=true;}
        return;
      }
      if(s.enemy&&hits(s,hero)){
        s.live=false;
        if(!shield){
          explode(hero.px(),hero.py());shield=70;
          if(--lives<=0)over=true;
          else if(!taken(4,12))hero={4,12,0,-1,0,0,true};
        }
        return;
      }
      if(!s.enemy)for(auto &e:foe)if(hits(s,e)){
        s.live=e.live=false;score+=100;explode(e.px(),e.py());return;
      }
    }
  }
  int alive(){int n=remaining;for(auto &v:foe)if(v.live)n++;return n;}
  void update(int e,int h){
    tick++;if(shield)shield--;if(stun)stun--;if(blast)blast--;
    if(hero.fire)hero.fire--;
    if(hero.move)hero.move=larger(0,hero.move-4);
    if((e&K_B)&&energy&&!stun){energy--;stun=90;beepUp();}
    walk(hero,horiz(h),vert(h));
    if((e|h)&K_A)fire(hero,false);
    if(spawnTimer)spawnTimer--;
    if(remaining&&!spawnTimer){
      for(auto &v:foe)if(!v.live){
        int x=random(3)*6;
        if(!taken(x,0)){v={x,0,0,1,0,18,true};remaining--;spawnTimer=42;}
        break;
      }
    }
    for(int i=0;i<4;i++){
      auto &v=foe[i];
      if(!v.live||stun)continue;
      if(v.fire)v.fire--;
      if(v.move)v.move=larger(0,v.move-2);
      else if((tick+i)%10==0)decide(v,i);
    }
    for(auto &s:shots)if(s.live){advance(s);if(over)return;}
    if(!alive()){
      score+=250;beepUp();
      if(level==3)over=won=true;
      else{level++;stage();}
    }
  }
  void drawUnit(Unit &v,bool enemy){
    int x=8+v.px(),y=16+v.py(),d=v.dy<0?0:v.dy>0?2:v.dx>0?1:3;
    uint8_t ink=enemy?(stun?C_CYAN:C_RED):C_GREEN;
    if(!tft.sprite(enemy?SP_TANK_ENEMY_UP:SP_TANK_PLAYER_UP,x-8,y-8,16,16,d)){
      tft.fillRect(x-7,y-6,14,12,ink);
      tft.fillRect(x-5,y-7,10,14,INK_SLATE);
      tft.fillCircle(x,y,4,ink);
    }
    for(int a=3;a<9;a++)tft.fillRect(x-1+v.dx*a,y-1+v.dy*a,3,3,C_WHITE);
  }
  void draw(){
    tft.background(C_BLACK);panel(7,15,210,210,INK_DEEP);
    for(int j=0;j<N;j++)for(int i=0;i<N;i++){
      int c=map[j][i],x=8+i*16,y=16+j*16;
      if(!c||tft.sprite(SP_BRICK_WALL+c-1,x,y))continue;
      if(c==1){
        tft.fillRect(x,y,15,15,C_BROWN);tft.fillRect(x,y+7,15,1,INK_DEEP);
        tft.fillRect(x+4,y,1,7,INK_DEEP);tft.fillRect(x+10,y+8,1,7,INK_DEEP);
      }else if(c==2){
        tft.fillRect(x,y,15,15,C_LIGHTGREY);tft.fillRect(x+3,y+3,10,10,INK_DIM);
      }else{
        tft.cut(x,y,16,16,INK_GOLD);tft.fillRect(x+2,y+4,12,4,C_YELLOW);
        tft.fillRect(x+6,y+6,4,7,C_YELLOW);tft.fillRect(x+7,y+2,3,4,C_WHITE);
      }
    }
    for(auto &v:foe)if(v.live)drawUnit(v,true);
    drawUnit(hero,false);
    if(shield&&(tick/3)%2)tft.drawRect(hero.px(),hero.py()+8,16,16,C_CYAN);
    for(auto &s:shots)if(s.live)tft.fillRect(s.x+7,s.y+15,3,3,s.enemy?C_RED:C_YELLOW);
    burst(bx+8,by+16,blast);
    label(228,19,"GUARD",C_GREEN);
    label(228,51,"ZONE",C_LIGHTGREY,1);numberAt(282,51,level);
    label(228,70,"LIFE",C_RED,1);numberAt(282,70,lives);
    label(228,89,"ENEMY",C_ORANGE,1);numberAt(282,89,alive());
    label(228,112,"SCORE",C_LIGHTGREY,1);numberAt(228,126,score,C_WHITE,2);
    label(228,157,"A FIRE",C_LIGHTGREY,1);
    label(228,174,"B EMP",C_CYAN,1);numberAt(282,174,energy);
    if(stun)tft.fillRect(228,185,stun*4/5,3,C_CYAN);
    label(228,195,"X PAUSE",C_LIGHTGREY,1);label(228,214,"HOLD Y EXIT",C_LIGHTGREY,1);
  }
};
