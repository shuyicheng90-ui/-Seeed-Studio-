#pragma once
#include "Response.h"
#include "TaskPanel.h"
#include "src/TitleFont.h"

// 标题和正文各有自己的滚动位置，共用同一块行缓冲。按顺序推送到 LCD，节约约 10 KiB SRAM。
static uint16_t rowPixels[288*28];
template<int W, int X, int Y>
struct TitleTicker {
  static const int H=28;
  static_assert(W<=288, "Ticker wider than the shared line buffer");
  const TitleGlyph *glyphs[sizeof(Response::body)];
  uint16_t count=0, total=0;
  uint32_t epoch=0;
  int previous=-1;
  bool missing=false;

  // 点阵表按 Unicode 码点升序排列。二分查找每次排除一半范围，比逐个扫描更省时。
  static const TitleGlyph *find(uint32_t cp) {
    int lo=0, hi=sizeof(titleGlyphs)/sizeof(titleGlyphs[0]);
    while (lo<hi) {
      int mid=(lo+hi)/2;
      if (titleGlyphs[mid].code==cp) return titleGlyphs+mid;
      if (titleGlyphs[mid].code<cp) lo=mid+1;
      else hi=mid;
    }
    return nullptr;
  }

  // 收到新标题时只解码一次，存好每个字形的地址和整行像素宽度。滚动时可直接绘制。
  // 字库未包含的字符用问号代替，串口仍输出原始标题，便于以后补字。
  void begin(const char *s) {
    count=total=0;
    missing=false;
    while (*s && count < sizeof(glyphs)/sizeof(glyphs[0])) {
      const TitleGlyph *g=find(nextCodepoint(s));
      if (!g) { missing=true; g=find('?'); }
      glyphs[count++]=g;
      total+=g->advance;
    }
    epoch=millis();
    previous=-1;
  }

  // 根据经过的毫秒数计算横向偏移，取余后循环。短标题居中，长标题无需等待网络即可滚动。
  void render(TaskPanel &panel) {
    // 首屏停留约 1.2 秒。之后每 32 ms 左移一像素，尾部留 40 像素再接回开头。
    uint32_t dt=millis()-epoch;
    int period=total+40;
    int offset=total<=W || dt<1200 ? 0 : int(((dt-1200)/32)%period);
    // 位置没有变化时跳过整次绘制，减少 LCD 总线流量。
    if (previous==offset) return;
    previous=offset;
    // 每个像素用 2 位记录覆盖率，取值 0～3 映射到背景、两级过渡色和白色，减轻文字锯齿。
    const uint16_t colors[]={panel.card,0x53B1,0x9DDB,panel.white};
    for (int y=0; y<H; ++y) for (int x=0; x<W; ++x) rowPixels[y*W+x]=panel.card;
    int x=total<=W ? (W-total)/2 : -offset;
    do {
      for (int i=0; i<count && x<W; ++i) {
        const TitleGlyph &g=*glyphs[i];
        if (x+24>0) {
          // 裁剪左右两端超出显示区的列。即使某个汉字只剩半边可见，也不会写出像素数组。
          int start=x<0 ? -x : 0, end=W-x<24 ? W-x : 24;
          for (int y=0; y<H; ++y) for (int xx=start; xx<end; ++xx) {
            // 一字节打包 4 个像素，每行 24 个像素占 6 字节。移位后取最低两位即可得到颜色索引。
            int shade=(g.bits[y*6+xx/4]>>(6-2*(xx%4)))&3;
            if (shade) rowPixels[y*W+x+xx]=colors[shade];
          }
        }
        x+=g.advance;
      }
      // 在尾部空出间隔。如果右边还有可用区域，立即接上下一轮标题，避免整条空白。
      x+=40;
    } while (total>W && x<W);
    // 一次发送合成后的横条。IP、状态和菜单保持不动，避免逐帧清屏产生闪烁。
    panel.lcd.pushImage(X,Y,W,H,rowPixels);
  }
};
