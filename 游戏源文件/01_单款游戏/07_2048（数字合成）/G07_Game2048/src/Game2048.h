#pragma once
#include "HW.h"

// 2048（Gabriele Cirulli 2014，MIT）：4x4 滑动合并，每次有效移动生成 2 或 4
class Game2048 {
 public:
  uint16_t g[4][4];
  int score, won;
  uint16_t saved[4][4]; int savedScore, savedWon; bool canUndo;
  bool over;
  uint32_t last;

  // 纯逻辑：把一行 4 格向 reverse=false(左/上) 或 true(右/下) 滑动合并
  static bool slideRow(uint16_t v[4], bool reverse, int& gained) {
    uint16_t vals[4]; int n = 0;
    for (int i = 0; i < 4; i++) { int k = reverse ? 3 - i : i; if (v[k]) vals[n++] = v[k]; }
    uint16_t out[4]; int m = 0;
    for (int i = 0; i < n; i++) {
      if (i + 1 < n && vals[i] == vals[i + 1] && vals[i]<32768) {
        out[m++] = vals[i] * 2; gained += vals[i] * 2; i++;
      } else out[m++] = vals[i];
    }
    bool changed = false;
    for (int i = 0; i < 4; i++) {
      int k = reverse ? 3 - i : i;
      uint16_t nv = (i < m) ? out[i] : 0;
      if (nv != v[k]) changed = true;
      v[k] = nv;
    }
    return changed;
  }
  void reset() {
    memset(g, 0, sizeof(g)); score = 0; won = 0; canUndo = false; over = false; last = gameTime;
    addTile(); addTile();
  }
  void addTile() {
    int empty[16], n = 0;
    for (int y = 0; y < 4; y++) for (int x = 0; x < 4; x++) if (!g[y][x]) { empty[n++] = y * 4 + x; }
    if (!n) return;
    int cell = empty[random(n)];
    g[cell / 4][cell % 4] = (random(10) < 9) ? 2 : 4;
  }
  void undo() {
    if(!canUndo)return;
    memcpy(g,saved,sizeof(g)); score=savedScore; won=savedWon;
    over=false; canUndo=false;
  }
  bool move(int dir) {
    uint16_t old[4][4];memcpy(old,g,sizeof(g));
    int gained = 0; bool changed = false;
    if (dir == K_LEFT || dir == K_RIGHT) {
      bool rev = (dir == K_RIGHT);
      for (int y = 0; y < 4; y++) changed |= slideRow(g[y], rev, gained);
    } else {
      bool rev = (dir == K_DOWN);
      for (int x = 0; x < 4; x++) {
        uint16_t col[4];
        for (int y = 0; y < 4; y++) col[y] = g[y][x];
        bool c = slideRow(col, rev, gained);
        changed |= c;
        if (c) for (int y = 0; y < 4; y++) g[y][x] = col[y];
      }
    }
    if (!changed) return false;
    memcpy(saved,old,sizeof(g));savedScore=score;savedWon=won;canUndo=true;
    score += gained;
    addTile();
    for (int y = 0; y < 4; y++) for (int x = 0; x < 4; x++) if (!won && g[y][x] == 2048) won = 1;
    if (!hasMove()) over = true;
    beep(gained ? 700 : 300, gained ? 45 : 20);
    return true;
  }
  bool hasMove() {
    for (int y = 0; y < 4; y++) for (int x = 0; x < 4; x++) {
      if (!g[y][x]) return true;
      if (x < 3 && g[y][x]<32768 && g[y][x] == g[y][x + 1]) return true;
      if (y < 3 && g[y][x]<32768 && g[y][x] == g[y + 1][x]) return true;
    }
    return false;
  }
  static uint16_t tileColor(uint16_t v) {
    switch (v) {
      case 0: return C_DARKGREY;
      case 2: return C_CYAN;
      case 4: return C_GREEN;
      case 8: return C_YELLOW;
      case 16: return C_ORANGE;
      case 32: return C_RED;
      case 64: return C_MAGENTA;
      default: return C_WHITE;
    }
  }
  void draw() {
    tft.background(C_BLACK);
    label(8, 6, "2048", C_YELLOW, 1);
    tft.setTextSize(1); tft.setTextColor(C_WHITE); tft.setCursor(250, 6); tft.print(score);
    panel(56, 26, 210, 210, C_NAVY);
    for (int y = 0; y < 4; y++) for (int x = 0; x < 4; x++) {
      int px = 60 + x * 52, py = 30 + y * 52;
      uint16_t v = g[y][x];
      tft.fillRect(px, py, 48, 48, tileColor(v));
      if (v) {
        tft.setTextSize(v >= 1000 ? 1 : 2);
        tft.setTextColor(C_BLACK);
        tft.setCursor(px + (v>=10000?9:v>=1000?12:v>=100?6:v>=10?12:18), py + 17);
        tft.print(v);
      }
    }
    if(canUndo)label(4,108,"B UNDO",C_GREEN,1);
    if (won==2) label(70, 10, "2048+", C_YELLOW, 1);
    if (over) {
      panel(88, 100, 150, 50, C_BLACK);
      label(96, 108, "NO MORE MOVES", C_RED, 1);
      label(110, 128, "A RESET B UNDO", C_WHITE, 1);
    }
  }
};
