#pragma once
#include "HW.h"

// 贪吃蛇：8px 网格 38x28，输入队列缓存 2 步，禁止 180 度掉头
class Snake {
 public:
  static const int CELL = 8, COLS = 38, ROWS = 26, MAX = 400;
  static const int OX = 8, OY = 24;
  int16_t sx[MAX], sy[MAX];
  int len, dir, qhead, qtail, queued[4], fx, fy, score, speed;
  bool over;
  uint32_t last;

  void reset() {
    len = 4; dir = K_RIGHT; qhead = qtail = 0; score = 0; speed = 150;
    over = false; last = gameTime;
    for (int i = 0; i < len; i++) { sx[i] = 12 - i; sy[i] = ROWS / 2; }
    placeFood();
  }
  void placeFood() {
    for (int tries = 0; tries < 100; tries++) {
      int x = random(COLS), y = random(ROWS);
      bool ok = true;
      for (int i = 0; i < len; i++) if (sx[i] == x && sy[i] == y) { ok = false; break; }
      if (ok) { fx = x; fy = y; return; }
    }
    for(int y=0;y<ROWS;y++) for(int x=0;x<COLS;x++){
      int i=0;while(i<len && (sx[i]!=x || sy[i]!=y))++i;
      if(i==len){fx=x;fy=y;return;}
    }
  }
  // 把方向按键转成队列里的方向；与队尾方向相反则忽略
  void pushDir(int d) {
    if (qtail - qhead >= 2) return;
    int ref = qtail > qhead ? queued[(qtail - 1) & 3] : dir;
    if (ref == d) return;
    if(!d || (horiz(ref)==-horiz(d)&&vert(ref)==-vert(d)))return;
    queued[qtail & 3] = d; qtail++;
  }
  void step() {
    if (qtail > qhead) dir = queued[qhead++ & 3];
    int nx = sx[0], ny = sy[0];
    nx+=horiz(dir);ny+=vert(dir);
    if (nx < 0 || nx >= COLS || ny < 0 || ny >= ROWS) { over = true; return; }
    for (int i = 0; i < len - 1; i++) if (sx[i] == nx && sy[i] == ny) { over = true; return; }
    for (int i = len; i > 0; i--) { sx[i] = sx[i - 1]; sy[i] = sy[i - 1]; }
    sx[0] = nx; sy[0] = ny;
    if (nx == fx && ny == fy) {
      if (len < MAX - 1) len++;
      score += 10;
      if (speed > 70) speed -= 2;
      beep(1200, 30); placeFood();
    }
  }
  void draw() {
    tft.background(C_BLACK);
    tft.fillRect(OX,OY,COLS*CELL,ROWS*CELL,INK_DEEP);
    for(int j=0;j<ROWS;j+=2)for(int i=0;i<COLS;i+=2)
      tft.drawPixel(OX+i*CELL+4,OY+j*CELL+4,C_DARKGREY);
    tft.drawRect(OX - 1, OY - 1, COLS * CELL + 2, ROWS * CELL + 2, C_DARKGREY);
    for (int i = len - 1; i >= 0; i--) {
      uint16_t c = (i == 0) ? C_YELLOW : ((sx[i]+sy[i])%2 ? C_GREEN : C_CYAN);
      if(!i&&tft.sprite(SP_SNAKE_HEAD,OX+sx[i]*CELL,OY+sy[i]*CELL,8,8))continue;
      tft.fillRect(OX + sx[i] * CELL + 1, OY + sy[i] * CELL + 1, CELL - 2, CELL - 2, c);
    }
    if(!tft.sprite(SP_FOOD_APPLE,OX+fx*CELL,OY+fy*CELL,8,8))tft.fillCircle(OX + fx * CELL + CELL / 2, OY + fy * CELL + CELL / 2, 3, C_RED);
    label(8, 4, "SNAKE", C_CYAN, 1);
    label(98,5,"A BOOST   X PAUSE",C_LIGHTGREY,1);
    tft.setTextSize(1); tft.setTextColor(C_WHITE); tft.setCursor(250, 4); tft.print(score);
    if (over) {
      panel(90, 100, 150, 46, C_BLACK);
      label(104, 108, "GAME OVER", C_RED, 2);
      label(104, 130, "A: RESTART", C_WHITE, 1);
    }
  }
};
