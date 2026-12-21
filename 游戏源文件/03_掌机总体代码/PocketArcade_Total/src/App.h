#pragma once
#include "Library.h"
#include "MarbleMaze.h"
#include "TiltJump.h"
#include "Breakout.h"
#include "BattleCity.h"
#include "Blocks.h"
#include "Snake.h"
#include "Game2048.h"
#include "Runner.h"
#include "Shooter.h"

enum View { LIBRARY, TESTER, ZERO_PAGE, SETTINGS, PLAY, PAUSED };
static View view=LIBRARY;
static MarbleMaze maze;
static TiltJump jumpGame;
static Breakout bricks;
static BattleCity tanks;
static Blocks blocks;
static Snake snake;
static Game2048 numbers;
static Runner runner;
static Shooter plane;

struct Repeat {
  uint32_t at=0;
  uint8_t key=0;
  bool fast=false;
  int read(uint8_t h,uint8_t e,uint32_t now,int first,int pace){
    if(!h){key=0;return e;}
    if(h!=key||(e&h)){key=h;at=now;fast=false;return h;}
    if(now-at>=uint32_t(fast?pace:first)){at=now;fast=true;return h;}
    return 0;
  }
};
static Repeat repeatKey;
static bool leaving=false,backHeld=false,dirty=true,menuIgnoreY=false;
static uint32_t exitSince=0,backAt=0,frameAt=0,frameFrac=0,lastDebug=0;
static uint8_t pending=0,dirPending=0;
static uint16_t ignoreUntilReleased=0;
static bool playing(){return view==PLAY||view==PAUSED;}
static bool usesTilt(){return playing()&&selection<2;}

static void changeView(View v){
  view=v;dirty=true;leaving=backHeld=false;pending=dirPending=0;
  pad.resetDirection();repeatKey=Repeat();frameAt=millis();frameFrac=0;
  if(v==LIBRARY)menuIgnoreY=pad.held&K_Y;
  if(v==TESTER){tested=0;ignoreUntilReleased=pad.physical;}
  trace("View",int(v));
}
static bool isOver(){
  switch(selection){
    case 0:return maze.over;
    case 1:return jumpGame.over;
    case 2:return bricks.over;
    case 3:return tanks.over;
    case 4:return blocks.over;
    case 5:return snake.over;
    case 6:return numbers.over;
    case 7:return runner.over;
    case 8:return plane.over;
    default:return false;
  }
}
static void startGame(){
  trace("Game",selection+1);gameTime=0;
  switch(selection){
    case 0:maze.reset();break;
    case 1:jumpGame.reset();break;
    case 2:bricks.reset();break;
    case 3:tanks.reset();break;
    case 4:blocks.reset();break;
    case 5:snake.reset();break;
    case 6:numbers.reset();break;
    case 7:runner.reset();break;
    case 8:plane.reset();break;
    default:return;
  }
  if(selection<2)tilt.start();
  changeView(PLAY);beepUp();
}
static void recordScore(){
  const int scores[]={maze.score,jumpGame.score,bricks.score,tanks.score,blocks.score,snake.score,numbers.score,runner.score,plane.score};
  if(selection>=0&&selection<9&&scores[selection]>highScore[selection])highScore[selection]=scores[selection];
}
static void advanceGame(int e,int h,int d){
  if(selection==6&&(e&K_B)){numbers.undo();return;}
  if(isOver()){
    if(e&(K_A|K_X))startGame();
    return;
  }
  if(selection==6&&numbers.won==1){if(e&K_A)numbers.won=2;return;}
  switch(selection){
    case 0:maze.update(e,h);break;
    case 1:jumpGame.update(e,h);break;
    case 2:bricks.update(e,h);break;
    case 3:tanks.update(e,h);break;
    case 4:{
      int slide=repeatKey.read(h&12,e&12,gameTime,185,65);
      if(slide)blocks.move(horiz(slide));
      if(e&K_UP)blocks.rotate();
      if(e&K_B)blocks.hold();
      else if(e&K_A){blocks.hardDrop();blocks.lastDrop=gameTime;}
      else if(gameTime-blocks.lastDrop>=((h&K_DOWN)?50u:blocks.interval())){
        blocks.step();blocks.lastDrop=gameTime;
      }
      break;
    }
    case 5:
      if(d)snake.pushDir(d);
      if(gameTime-snake.last>=uint32_t(h&K_A?60:snake.speed)){snake.step();snake.last=gameTime;}
      break;
    case 6:if(d)numbers.move(d);break;
    case 7:runner.update(e,h);break;
    case 8:plane.update(e,h);break;
  }
  recordScore();
  if(isOver())trace("End, best",highScore[selection]);
}
static void drawGame(){
  switch(selection){
    case 0:maze.draw();break;
    case 1:jumpGame.draw();break;
    case 2:bricks.draw();break;
    case 3:tanks.draw();break;
    case 4:blocks.draw();break;
    case 5:snake.draw();break;
    case 6:numbers.draw();break;
    case 7:runner.draw();break;
    case 8:plane.draw();break;
  }
  if(selection<4&&isOver()){
    bool win=selection==0?maze.won:selection==2?bricks.won:selection==3&&tanks.won;
    UI::modal(win?zh_win:zh_over,"A RESTART    HOLD Y EXIT");
  }
  if(selection==6&&numbers.won==1&&!numbers.over)UI::modal(zh_finish,"A CONTINUE    B UNDO");
  if(usesTilt()){
    if(tilt.busy)UI::modal(zh_flat,"ZERO",tilt.samples*10);
    else if(tilt.failed){tft.cut(100,23,120,13,INK_RED);label(111,26,"ZERO FAIL / KEYS",C_WHITE,1);}
  }
  if(view==PAUSED)UI::modal(zh_pause,"X RESUME    B RESTART    Y EXIT");
}
static void drawScene(uint32_t now){
  if(view==LIBRARY)UI::menu();
  else if(view==TESTER)UI::test();
  else if(view==ZERO_PAGE)UI::zero();
  else if(view==SETTINGS)UI::settings();
  else drawGame();
  if(leaving&&(view!=TESTER||now-exitSince>300))UI::modal(zh_home,"HOLD Y",int((now-exitSince)*212/800));
  tft.push();dirty=false;
}
static void menuLoop(uint32_t now){
  int nav=repeatKey.read(pad.held&DIRS,pad.edge&DIRS,now,370,145);
  if(nav){
    if(vert(nav))cursor=(cursor+slots+2*vert(nav))%slots;
    else cursor^=1;
    selection=slotId(cursor);dirty=true;beep(760,9);
  }
  if(!(pad.held&K_Y))menuIgnoreY=false;
  if(!menuIgnoreY&&(pad.edge&K_Y)){soundOn=!soundOn;dirty=true;beepUp();}
  if(pad.zero){tilt.start();changeView(ZERO_PAGE);return;}
  if(pad.edge&K_X){changeView(TESTER);return;}
  if(pad.edge&K_A){
    if(selection<9)startGame();
    else if(selection==9)changeView(TESTER);
    else if(selection==10){tilt.start();changeView(ZERO_PAGE);}
    else changeView(SETTINGS);
  }
}
static void toolsLoop(uint32_t now){
  if(view==TESTER){
    if(pad.held&K_B){
      if(!backHeld){backHeld=true;backAt=now;}
      if(now-backAt>=600)changeView(LIBRARY);
    }else backHeld=false;
    return;
  }
  if(pad.edge&K_B){changeView(LIBRARY);return;}
  if(view==ZERO_PAGE){
    if((pad.edge&K_A)||pad.zero)tilt.start();
    return;
  }
  if(pad.edge&3){setting=(setting+5+vert(pad.edge))%5;dirty=true;}
  if(pad.edge&(K_A|K_LEFT|K_RIGHT)){
    bool *p[]={&soundOn,&tilt.swapXY,&tilt.invertX,&tilt.invertY,&snakeEight};
    *p[setting]=!*p[setting];dirty=true;beepUp();
  }
}
static void handleInput(uint32_t now){
  if(view==LIBRARY){menuLoop(now);return;}
  if(view==TESTER){
    ignoreUntilReleased&=pad.physical;
    tested|=pad.physical&~ignoreUntilReleased;
  }
  if(pad.held&K_Y){
    if(!leaving){leaving=true;exitSince=now;pending=dirPending=0;dirty=true;}
    if(now-exitSince>=800)changeView(LIBRARY);
    return;
  }
  if(leaving){leaving=false;dirty=true;}
  if(!playing()){toolsLoop(now);return;}
  if(pad.zero&&usesTilt()){tilt.start();dirty=true;pending=dirPending=0;return;}
  if(pad.edge&K_X){
    if(isOver())startGame();
    else changeView(view==PLAY?PAUSED:PLAY);
    return;
  }
  if(view==PAUSED){if(pad.edge&K_B)startGame();return;}
  if(usesTilt()&&tilt.busy)return;
  pending|=pad.edge;
  if(pad.edge&DIRS)dirPending=pad.held&DIRS;
}
inline void arcadeSetup(){
#ifdef ARDUINO
  Serial.begin(115200);
#endif
  tft.begin();pad.begin();
  tft.background(C_BLACK);label(64,104,"POCKET ARCADE",C_CYAN,2);label(104,136,"CHECKING SD",C_LIGHTGREY,1);tft.push();
  art.begin();randomSeed(micros());changeView(LIBRARY);
  trace("Pocket Arcade ready",slots);
}
inline void arcadeLoop(){
  pad.poll(view==TESTER||(view==PLAY&&selection!=6&&(selection!=5||snakeEight)));
  uint32_t now=millis();
  handleInput(now);
  if(usesTilt()||view==ZERO_PAGE){
    bool calibrating=tilt.busy;
    tilt.update(now);
    if(calibrating!=tilt.busy)dirty=true;
  }
  // 30 Hz 固定步长。延迟过长时丢弃积压帧，保持退出键响应。
  uint32_t dt=now-frameAt;
  if(dt>130){frameAt=now;dt=0;frameFrac=0;}
  if(dt*30+frameFrac>=1000){
    uint32_t step=(1029-frameFrac)/30;
    frameAt+=step;frameFrac=frameFrac+step*30-1000;
    if(view==PLAY&&!leaving&&!(usesTilt()&&tilt.busy)){
      if(!isOver())gameTime+=step;
      int h=pad.held;
      if(!usesTilt()&&pad.center)h|=K_A;
      if(!(h&DIRS))h|=dirPending;
      advanceGame(pending,h,dirPending);pending=dirPending=0;
    }
    if(view==PLAY||leaving||view==TESTER||view==ZERO_PAGE)dirty=true;
  }
  if(dirty)drawScene(now);
  if(playing()&&now-lastDebug>=3000){lastDebug=now;trace("Dirty tiles",tft.tiles);}
  delay(2);
}
