#pragma once
#include "HW.h"

// 俄罗斯方块：10x20 棋盘，7 种方块，4 方向旋转，消行计分
class Blocks {
 public:
  static const int W = 10, H = 20, CELL = 8, OX = 118, OY = 32;
  uint8_t board[H][W];
  int cur, rot, cx, cy, score, lines, level, next;
  uint32_t lastDrop;
  bool over,swapped;
  int stash;
  void hold(){
    if(swapped)return;
    int old=cur;
    if(stash<0)spawn();
    else {cur=stash;rot=0;cx=3;cy=0;over=collision(cur,0,cx,cy);}
    stash=old;swapped=true;lastDrop=gameTime;beep(670);
  }

  // 每种方块的基础 4 个格子坐标 (x,y)，旋转用 (x,y)->(3-y,x)
  static const int8_t SH[7][8];
  static const uint8_t COL[7];

  void reset() {
    memset(board, 0, sizeof(board));
    stash=-1;score = lines = 0; level = 1; over = false;
    next = random(7); spawn(); lastDrop = gameTime;
  }
  void spawn() {
    swapped=false;cur = next; next = random(7); rot = 0;
    cx = 3; cy = 0;
    if (collision(cur, rot, cx, cy)) over = true;
  }
  bool collision(int s, int r, int px, int py) {
    for (int i = 0; i < 4; i++) {
      int gxx, gyy;
      int x = SH[s][i * 2], y = SH[s][i * 2 + 1];
      for (int k = 0; k < r; k++) { int nx = 3 - y; y = x; x = nx; }
      gxx = px + x; gyy = py + y;
      if (gxx < 0 || gxx >= W || gyy >= H) return true;
      if (gyy >= 0 && board[gyy][gxx]) return true;
    }
    return false;
  }
  void move(int dx) { if (!collision(cur, rot, cx + dx, cy)) cx += dx; }
  void rotate() {
    if (cur == 1) return;
    int r = (rot + 1) & 3;
    if (!collision(cur, r, cx, cy)) rot = r;
    else if (!collision(cur, r, cx - 1, cy)) { rot = r; cx--; }
    else if (!collision(cur, r, cx + 1, cy)) { rot = r; cx++; }
  }
  void step() {
    if (!collision(cur, rot, cx, cy + 1)) cy++;
    else { lock(); clear(); spawn(); }
  }
  void hardDrop() {
    while (!collision(cur, rot, cx, cy + 1)) { cy++; score += 1; }
    lock(); clear(); spawn();
  }
  void lock() {
    for (int i = 0; i < 4; i++) {
      int x = SH[cur][i * 2], y = SH[cur][i * 2 + 1];
      for (int k = 0; k < rot; k++) { int nx = 3 - y; y = x; x = nx; }
      int gx = cx + x, gy = cy + y;
      if (gy >= 0 && gy < H && gx >= 0 && gx < W) board[gy][gx] = cur + 1;
    }
  }
  int clear() {
    int n = 0;
    for (int y = H - 1; y >= 0; y--) {
      bool full = true;
      for (int x = 0; x < W; x++) if (!board[y][x]) { full = false; break; }
      if (full) {
        for (int yy = y; yy > 0; yy--) memcpy(board[yy], board[yy - 1], W);
        memset(board[0], 0, W); n++; y++;
      }
    }
    if (n) { beep(1150,45);score += n * n * 100 * level; lines += n; level = 1 + lines / 10; }
    return n;
  }
  uint32_t interval() const { int v = 600 - (level - 1) * 45; return v < 90 ? 90 : v; }

  void draw() {
    tft.background(C_BLACK);
    panel(OX - 3, OY - 3, W * CELL + 6, H * CELL + 6, C_NAVY);
    for (int y = 0; y < H; y++) for (int x = 0; x < W; x++) {
      if (board[y][x]) drawCell(x, y, COL[board[y][x] - 1]);
    }
    for (int i = 0; i < 4; i++) {
      int x = SH[cur][i * 2], y = SH[cur][i * 2 + 1];
      for (int k = 0; k < rot; k++) { int nx = 3 - y; y = x; x = nx; }
      int gx = cx + x, gy = cy + y;
      if (gy >= 0) drawCell(gx, gy, COL[cur]);
    }
    label(222, 40, "NEXT", C_LIGHTGREY, 1);
    for (int i=0; i<4; ++i)
      tft.fillRect(222+SH[next][i*2]*10,60+SH[next][i*2+1]*10,9,9,COL[next]);
    label(222,108,"HOLD",swapped?INK_DIM:C_GREEN,1);
    if(stash>=0)for(int i=0;i<4;i++)
      tft.fillRect(222+SH[stash][i*2]*10,122+SH[stash][i*2+1]*10,9,9,COL[stash]);
    label(16, 40, "BLOCKS", C_CYAN, 2);
    label(16, 70, "SCORE", C_YELLOW, 1);
    tft.setTextSize(2); tft.setTextColor(C_WHITE); tft.setCursor(16, 84); tft.print(score);
    label(16, 116, "LINES", C_YELLOW, 1);
    tft.setTextSize(2); tft.setCursor(16, 130); tft.print(lines);
    label(16, 162, "LEVEL", C_YELLOW, 1);
    tft.setTextSize(2); tft.setCursor(16, 176); tft.print(level);
    label(16, 205, "UP ROTATE   A DROP", C_LIGHTGREY, 1);
    label(220, 205, "B HOLD", C_LIGHTGREY, 1);
    label(220, 220, "HOLD Y EXIT", C_LIGHTGREY, 1);
    if (over) {
      panel(88, 110, 150, 46, C_BLACK);
      label(102, 118, "GAME OVER", C_RED, 2);
      label(102, 140, "A: RESTART", C_WHITE, 1);
    }
  }
  void drawCell(int x, int y, uint16_t c) {
    int px = OX + x * CELL, py = OY + y * CELL;
    tft.fillRect(px, py, CELL - 1, CELL - 1, c);
    tft.drawFastHLine(px, py + CELL - 2, CELL - 1, C_WHITE);
  }
};

const int8_t Blocks::SH[7][8] = {
  {0,1, 1,1, 2,1, 3,1}, {1,0, 2,0, 1,1, 2,1}, {1,0, 0,1, 1,1, 2,1},
  {1,0, 2,0, 0,1, 1,1}, {0,0, 1,0, 1,1, 2,1}, {0,0, 0,1, 1,1, 2,1},
  {2,0, 0,1, 1,1, 2,1}
};
const uint8_t Blocks::COL[7] = {
  C_CYAN, C_YELLOW, C_MAGENTA, C_GREEN, C_RED, C_BLUE, C_ORANGE
};
