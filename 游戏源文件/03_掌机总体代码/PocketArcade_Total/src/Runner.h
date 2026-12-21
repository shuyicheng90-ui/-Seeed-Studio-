#pragma once
#include "HW.h"

// 改自用户提供的横版跑枪模块。A 连射，B 跳跃，上下瞄准。
class Runner {
 public:
  static const int GROUND = 202, PW = 10, PH = 18;
  float px, py, vy;
  bool onGround, faceRight, over;
  int lives, score, scroll, shootCd, invuln;
  struct Bullet { float x, y, vx, vy; bool live; } b[10];
  struct Enemy { float x, y; uint8_t type, hp; bool live; } e[8];
  struct Plat { int x, y, w; } pl[8];
  uint32_t lastSpawn;

  void reset() {
    px = 40; py = GROUND - PH; vy = 0; onGround = true; faceRight = true;
    over = false; lives = 3; score = 0; scroll = 0; shootCd = 0; invuln = 0;
    memset(b, 0, sizeof(b)); memset(e, 0, sizeof(e));
    for (int i = 0; i < 8; i++) { pl[i].x = 90 + i * 110; pl[i].y = GROUND - 48 - (i % 3) * 26; pl[i].w = 42; }
    lastSpawn = gameTime;
  }
  void fire(int d) {
    if (shootCd) return;
    for (int i = 0; i < 10; i++) if (!b[i].live) {
      b[i].live = true; b[i].x = px + (faceRight ? PW : -2);
      b[i].y = py + 6; b[i].vx = vert(d)?horiz(d)*140:(faceRight?190:-190);
      b[i].vy = vert(d)*(horiz(d)?140:190);
      if(!b[i].vx)b[i].x=px+PW/2;
      shootCd = 6; beep(1400, 18); return;
    }
  }
  void spawnEnemy() {
    for (int i = 0; i < 8; i++) if (!e[i].live) {
      e[i].live = true; e[i].type = random(3); e[i].hp = e[i].type + 1;
      e[i].x = 340; e[i].y = GROUND - (e[i].type == 2 ? 26 : 16);
      return;
    }
  }
  bool hit(float ax, float ay, int aw, int ah, float bx, float by, int bw, int bh) {
    return ax < bx + bw && ax + aw > bx && ay < by + bh && ay + ah > by;
  }
  void update(uint8_t edge, uint8_t held) {
    float dx = 0;
    if (held & K_LEFT) { dx = -2.6f; faceRight = false; }
    if (held & K_RIGHT) { dx = 2.6f; faceRight = true; }
    if ((edge & K_B) && onGround) { vy = -6.0f; onGround = false; beep(500, 45); }
    if ((edge|held) & K_A) fire(held);
    px += dx; if (px < 4) px = 4; if (px > 300) px = 300;
    if(px>160 && dx>0){px=160;scroll+=2;}
    for(int i=0;i<8;i++)if(pl[i].x+pl[i].w<scroll)pl[i].x+=880;
    vy += 0.32f; py += vy;
    onGround = false;
    if (py >= GROUND - PH) { py = GROUND - PH; vy = 0; onGround = true; }
    for (int i = 0; i < 8; i++) if (hit(px, py, PW, PH, pl[i].x - scroll, pl[i].y, pl[i].w, 6)) {
      if (vy >= 0 && py + PH - vy <= pl[i].y + 6) { py = pl[i].y - PH; vy = 0; onGround = true; }
    }
    if (shootCd) shootCd--;
    if (invuln) invuln--;
    for (int i = 0; i < 10; i++) if (b[i].live) {
      b[i].x += b[i].vx / 30.0f; b[i].y+=b[i].vy/30.0f;
      if (b[i].x < 0 || b[i].x > 320 || b[i].y<0 || b[i].y>239) b[i].live = false;
    }
    for (int i = 0; i < 8; i++) if (e[i].live) {
      e[i].x -= (e[i].type == 1 ? 2.4f : 1.4f);
      if (e[i].x < -20) e[i].live = false;
      if (!invuln && hit(px, py, PW, PH, e[i].x, e[i].y, 12, 16)) {
        lives--; invuln = 60; beepDown();
        if (lives <= 0) { over=true; return; }
      }
      for (int j = 0; j < 10; j++) if (b[j].live && hit(b[j].x - 1, b[j].y - 1, 3, 3, e[i].x, e[i].y, 12, 16)) {
        b[j].live = false; e[i].hp--; score += 10; beep(900, 20);
        if (!e[i].hp) { e[i].live = false; score += 50; break; }
      }
    }
    if (gameTime - lastSpawn > (uint32_t)(score > 17000 ? 350 : 1200 - score / 20)) {
      if (gameTime - lastSpawn > 300) { spawnEnemy(); lastSpawn = gameTime; }
    }
  }
  void draw() {
    tft.background(C_BLACK);
    // 远近两层建筑用不同速度滚动，地面标线标记前进方向。
    tft.fillRect(0,31,320,171,INK_DEEP);
    tft.fillCircle(248,87,31,C_ORANGE);
    for(int j=0;j<5;j++)tft.fillRect(216,88+j*6,65,1+j,INK_DEEP);
    for(int i=0;i<50;i++)tft.drawPixel((i*97)%320,32+i*67%91,INK_DIM);
    for(int layer=0;layer<2;layer++){
      int parallax=scroll/(layer?2:5);
      for(int i=0;i<16;i++){
        int x=24*i-parallax%24,k=(i+parallax/24)%29;
        int y=102+layer*44+(k*41+layer*19)%42;
        tft.fillRect(x,y,23,GROUND-y,layer?C_NAVY:INK_PURPLE);
        for(int j=0;j<3;j++)
          tft.fillRect(x+3+(k+j)%4*4,y+5+j*7,3,3,layer?C_DARKGREY:INK_DIM);
      }
    }
    tft.fillRect(0,GROUND,320,12,C_DARKGREY);
    tft.drawFastHLine(0, GROUND, 320, C_GREEN);
    for(int i=0;i<20;i++)tft.fillRect(i*18-scroll%18,207,9,3,INK_DIM);
    for(int i=0;i<8;i++){
      tft.fillRect(pl[i].x-scroll,pl[i].y,pl[i].w,6,INK_GOLD);
      tft.fillRect(pl[i].x-scroll,pl[i].y,pl[i].w,2,C_YELLOW);
    }
    for (int i = 0; i < 8; i++) if (e[i].live) {
      if(tft.sprite(SP_ENEMY_SOLDIER,e[i].x-2,e[i].y))continue;
      uint16_t c = e[i].type == 2 ? C_RED : (e[i].type == 1 ? C_ORANGE : C_MAGENTA);
      tft.fillRect(e[i].x, e[i].y + 4, 12, 12, c);
      tft.fillRect(e[i].x + 2, e[i].y, 8, 5, c);
      tft.fillRect(e[i].x + 2, e[i].y + 16, 3, 4, c);
      tft.fillRect(e[i].x + 7, e[i].y + 16, 3, 4, c);
    }
    for (int i = 0; i < 10; i++) if (b[i].live) tft.fillRect(b[i].x, b[i].y, 4, 2, C_YELLOW);
    if (!(invuln & 4) && !tft.sprite(SP_SOLDIER,px-3,py+2,16,16,faceRight?0:4)) {
      tft.fillRect(px, py + 4, PW, PH - 4, C_CYAN);
      tft.fillRect(px + 1, py, 8, 5, C_WHITE);
      tft.fillRect(px + (faceRight?5:0),py+2,5,2,C_BLUE);
      tft.fillRect(px + (faceRight?6:-4),py+6,8,3,C_WHITE);
      tft.fillRect(px, py + PH - 3, 3, 3, C_BLUE);
      tft.fillRect(px + PW - 3, py + PH - 3, 3, 3, C_BLUE);
    }
    label(6, 6, "OUTPOST", C_RED, 1);
    tft.setTextSize(1); tft.setTextColor(C_WHITE); tft.setCursor(240, 6); tft.print(score);
    label(6, 18, "LIFE", C_YELLOW, 1);
    for (int i = 0; i < lives; i++) tft.fillRect(36 + i * 10, 19, 7, 7, C_RED);
    if(over){panel(80,94,160,52,C_NAVY);label(104,105,"GAME OVER",C_RED,2);label(127,127,"A RESTART",C_WHITE,1);}
    label(6, 224, "B JUMP   A FIRE    X PAUSE   HOLD Y EXIT", C_LIGHTGREY, 1);
  }
};
