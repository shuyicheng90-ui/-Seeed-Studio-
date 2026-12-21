#pragma once
#include "HW.h"

// 飞机大战。A 连射，B 精细移动，X 暂停，长按 Y 退出。
class Shooter {
 public:
  static const int PW = 14, PH = 16;
  float px, py;
  int nextBoss,shield,flash,boomX,boomY;
  int hp, score, fireCd, power, bossHp, tick;
  bool bossOn, over;
  struct Bullet { float x, y, v; bool live; } b[16];
  struct Foe { float x, y, v; int type, hp; bool live; } f[10];
  struct Pick { float x, y; int type; bool live; } pk[5];
  uint32_t lastSpawn;

  void reset() {
    px = 153; py = 205; hp = 3; score = 0; flash=0;boomX=boomY=0;nextBoss=600; shield=0; fireCd = 0; power = 1;
    bossHp = 0; bossOn = false; over = false; tick = 0;
    memset(b, 0, sizeof(b)); memset(f, 0, sizeof(f)); memset(pk, 0, sizeof(pk));
    lastSpawn = gameTime;
  }
  void fire() {
    if (fireCd) return;
    if (power == 1) {
      for (int i = 0; i < 16; i++) if (!b[i].live) {
        b[i] = {px + 5, py, -260, true}; break;
      }
    } else {
      for (int k = 0; k < 2; k++) for (int i = 0; i < 16; i++) if (!b[i].live) {
        b[i] = {px + 2 + k * 10, py, -280, true}; break;
      }
    }
    fireCd = power == 1 ? 8 : 5;
    beep(1500, 15);
  }
  void spawn() {
    for (int i = 0; i < 10; i++) if (!f[i].live) {
      f[i].live = true; f[i].x = 20 + random(280); f[i].y = -18;
      f[i].type = random(3); f[i].hp = f[i].type + 1;
      f[i].v = 45 + f[i].type * 25; return;
    }
  }
  bool hit(float ax, float ay, int aw, int ah, float bx, float by, int bw, int bh) {
    return ax < bx + bw && ax + aw > bx && ay < by + bh && ay + ah > by;
  }
  void update(uint8_t edge, uint8_t held) {
    if (over) return;
    tick++;if(flash)flash--; if(shield>0)--shield;
    const float speed = (held&K_B)?1.3f:3.2f;
    if (held & K_LEFT) px -= speed;
    if (held & K_RIGHT) px += speed;
    if (held & K_UP) py -= speed;
    if (held & K_DOWN) py += speed;
    if (px < 4) px = 4;
    if (px > 302) px = 302;
    if (py < 10) py = 10;
    if (py > 214) py = 214;
    if ((edge|held) & K_A) fire();
    if (fireCd) fireCd--;
    for (int i = 0; i < 16; i++) if (b[i].live) {
      b[i].y += b[i].v / 30.0f;
      if (b[i].y < -5) b[i].live = false;
    }
    if (gameTime - lastSpawn > 700 && !bossOn) { spawn(); lastSpawn = gameTime; }
    if (score >= nextBoss && !bossOn && bossHp == 0) {
      bossOn = true; bossHp = 40;
      for (int i = 0; i < 10; i++) f[i].live = false;
    }
    for (int i = 0; i < 10; i++) if (f[i].live) {
      f[i].y += f[i].v / 30.0f;
      if (f[i].y > 250) f[i].live = false;
      if (hit(px, py, PW, PH, f[i].x, f[i].y, 14, 14)) {
        f[i].live = false; if(shield)continue;
        hp--; shield=45; beepDown();
        if (hp <= 0) {over=true;return;}
        continue;
      }
      for (int j = 0; j < 16; j++) if (b[j].live && hit(b[j].x - 1, b[j].y, 3, 6, f[i].x, f[i].y, 14, 14)) {
        b[j].live = false; f[i].hp--; score += 10;
        if (f[i].hp <= 0) {
          f[i].live = false; score += 30;flash=7;boomX=f[i].x+7;boomY=f[i].y+7;
          for (int k = 0; k < 5; k++) if (!pk[k].live) { pk[k] = {f[i].x, f[i].y, (int)random(2), true}; break; }
          break;
        }
      }
    }
    if (bossOn && bossHp > 0) {
      float bx = 131 + 70 * sinf(tick / 45.0f), by = 22;
      for (int j = 0; j < 16; j++) if (b[j].live && hit(b[j].x - 1, b[j].y, 3, 6, bx, by, 58, 32)) {
        b[j].live = false; bossHp--; score += 20;
        if (!bossHp) { flash=7;boomX=bx+29;boomY=35;score += 500; nextBoss=score+600; bossOn = false; beepUp(); break; }
      }
      if (bossOn && !shield && hit(px, py, PW, PH, bx, by, 58, 32)) { shield=45; hp--; if (hp <= 0){over=true;return;} }
    }
    for (int i = 0; i < 5; i++) if (pk[i].live) {
      pk[i].y += 1.5f;
      if (pk[i].y > 250) pk[i].live = false;
      if (hit(px, py, PW, PH, pk[i].x, pk[i].y, 10, 10)) {
        pk[i].live = false;
        if (pk[i].type) { hp = hp < 5 ? hp + 1 : hp; beepUp(); }
        else { power = 2; beep(1200, 70); }
      }
    }
  }
  void draw() {
    tft.background(INK_DEEP);
    for (int i = 0; i < 46; i++) {
      int y = ((tick/2)*(i%3+1) + i*137) % 240;
      tft.fillRect((i*47)%320,y,1,1+i%3,(i%5)?C_DARKGREY:INK_DIM);
    }
    for(int i=0;i<10;i++){
      int y=(i*26+tick*2)%260-20;
      tft.fillRect(0,y,3,16,C_DARKGREY);tft.fillRect(317,y,3,16,C_DARKGREY);
    }
    if (bossOn && bossHp > 0) {
      float bx = 131 + 70 * sinf(tick / 45.0f);
      if(art.ptr[SP_PLANE_BOSS]){
        tft.fillRect(bx,36,58,5,INK_PURPLE);
        tft.fillRect(bx,33,6,12,C_MAGENTA);tft.fillRect(bx+52,33,6,12,C_MAGENTA);
        tft.sprite(SP_PLANE_BOSS,bx+13,22);
      }else{
      tft.fillRect(bx, 22, 58, 26, C_RED);
      tft.fillRect(bx + 10, 30, 38, 8, C_ORANGE);
      for (int i = 0; i < 58; i += 6) tft.fillRect(bx + i, 48, 4, 5, C_YELLOW);
      }
      label(96, 4, "BOSS", C_RED, 1);
      tft.fillRect(128,6,80,4,INK_RED);tft.fillRect(128,6,bossHp*2,4,C_RED);
    }
    for (int i = 0; i < 10; i++) if (f[i].live) {
      if(tft.sprite(SP_PLANE_ENEMY,f[i].x-1,f[i].y))continue;
      uint16_t c = f[i].type == 2 ? C_RED : (f[i].type == 1 ? C_ORANGE : C_MAGENTA);
      tft.fillRect(f[i].x, f[i].y + 4, 14, 8, c);
      tft.fillRect(f[i].x + 4, f[i].y, 6, 6, c);
    }
    for (int i = 0; i < 16; i++) if (b[i].live) tft.fillRect(b[i].x, b[i].y, 3, 7, C_CYAN);
    for (int i = 0; i < 5; i++) if (pk[i].live) {
      tft.fillRect(pk[i].x, pk[i].y, 10, 10, pk[i].type ? C_GREEN : C_YELLOW);
      label(pk[i].x + 2, pk[i].y, pk[i].type ? "H" : "P", C_BLACK, 1);
    }
    burst(boomX,boomY,flash);
    if(!(shield&4)&&!tft.sprite(SP_PLANE_PLAYER,px-1,py)){
    tft.fillRect(px + 5, py, 4, PH, C_WHITE);
    tft.fillRect(px, py + 8, PW, 8, C_CYAN);
    tft.fillRect(px + 3, py + PH - 3, 8, 4, C_YELLOW);
    tft.fillRect(px+6,py+4,2,5,C_BLUE);
    tft.fillRect(px+5,py+17,4,tick%4+2,C_ORANGE);
    }
    label(6, 6, "THUNDER", C_YELLOW, 1);
    tft.setTextSize(1); tft.setTextColor(C_WHITE); tft.setCursor(250, 6); tft.print(score);
    for (int i = 0; i < hp; i++) tft.fillRect(6 + i * 10, 18, 7, 6, C_RED);
    if (over) {
      panel(88, 100, 150, 50, C_BLACK);
      label(100, 108, "GAME OVER", C_RED, 1);
      label(104, 128, "A: RESTART", C_WHITE, 1);
    }
  }
};
