#pragma once
// Wio Terminal 背面 40 针。# 为物理孔号，代码使用板卡别名。
// 从正面看，方向区按行从左到右，右手区按 A、B、X、Y 排列。
// 左侧九轴的公共地接 #39，右侧四轴可共用 #20。没有电源线。
namespace Pins {
constexpr uint8_t gpio[] = {
  BCM4, BCM17, D0,     // ↖ #7    ↑ #11   ↗ #13
  D1,   BCM5,  BCM6,   // ← #15   中 #29   → #31
  D6,   BCM19, D8,     // ↙ #33   ↓ #35   ↘ #37
  D2, D3, D4, D5       // 右A #16 下B #18 上C(X) #22 左D(Y) #32
};
constexpr uint8_t hole[] = {7,11,13, 15,29,31, 33,35,37, 16,18,22,32};
constexpr uint8_t count=sizeof(gpio)/sizeof(gpio[0]);
static_assert(count==13 && sizeof(hole)==count,"Check wiring table");
static_assert(BCM4==36 && BCM17==9 && BCM5==37 && BCM6==38 && BCM19==15,
              "Check Wio Terminal rear header aliases");
static_assert(BCM27==D0 && BCM22==D1 && BCM13==D6 && BCM26==D8,
              "Select the Wio Terminal board");
static_assert(BCM23==D2 && BCM24==D3 && BCM25==D4 && BCM12==D5,
              "Check right pad mapping");
}
