/*
 * ============================================================================
 * 任务 3：LCD 屏幕输出 —— 光强驱动三种天气图案的横屏光照仪表
 * ============================================================================
 * 完成什么：
 *   1. 初始化 320×240 板载 TFT，用旋转方向 3 得到横屏布局并打开背光。
 *   2. 每 150 ms 读取 WIO_LIGHT 的 12 位原始 ADC 值，按光强切换三种主题：
 *        ADC      0~100  NIGHT   黑夜：深色背景、金色月牙和白云，表示光线暗
 *        ADC    101~300  CLOUDY  多云：蓝天背景、金色太阳和白云，表示光线柔和
 *        ADC    301~4095 SUNNY   晴天：保留原版深蓝背景、白字和带光芒的金色太阳
 *      阈值按整数连续分段，100 归夜晚、301 归晴天，不会出现没有图案的读数。
 *   3. 同一主题内读数变化只改大数字和条形图；跨越阈值时才整屏换天气和配色，
 *      既能看到明显的光照状态变化，又避免每帧全屏刷新导致闪烁。
 *   4. 串口输出 LCD_RAW=<原始值> WEATHER=<NIGHT/CLOUDY/SUNNY>，方便复制记录、
 *      对照实拍与核对边界；ADC 原始码不是 lux，两种单位不能混写。
 *
 * 注释约定：首次出现的屏幕/库调用说明作用和可调整处，重复调用不重复解释。
 * ============================================================================
 */
#include <TFT_eSPI.h>
TFT_eSPI lcd; // TFT_eSPI 按 Seeed SAMD 板卡包配置驱动板载 LCD；不要换成引脚配置不符的同名库

// 12 位 ADC 的分段阈值：<=100 为夜晚，101~300 为多云，>=301 为晴天。
// 如果实际外壳遮光后整体偏暗/偏亮，只改这两个边界即可；三套图案会自动跟随。
const int NIGHT_MAX_RAW = 100;
const int CLOUDY_MAX_RAW = 300;

// 用熟悉的 8 位 RGB 写颜色，编译时换算为屏幕的 RGB565，避免手算十六进制出错。
// 需要换配色时改下面 THEMES 中的 R/G/B 即可，不必改动绘图坐标。
constexpr uint16_t rgb565(uint8_t r, uint8_t g, uint8_t b) {
  return (uint16_t)(((uint16_t)(r & 0xF8) << 8) |
                    ((uint16_t)(g & 0xFC) << 3) |
                    (uint16_t)(b >> 3));
}

enum Weather : uint8_t { WEATHER_NIGHT = 0, WEATHER_CLOUDY, WEATHER_SUNNY };

// 每种天气的配色和文字。顺序与 Weather 枚举一一对应，取用时不会张冠李戴。
struct WeatherTheme {
  uint16_t background; // 整屏背景
  uint16_t header;     // 顶部小标题、分隔线下方的小字
  uint16_t headline;   // NIGHT / CLOUDY / SUNNY 大字
  uint16_t reading;    // 四位 ADC 读数和条形图刻度文字
  uint16_t accent;     // 条形图填充、月牙或太阳
  uint16_t track;      // 条形图尚未填充的轨道
  uint16_t divider;    // 标题下的细横线
  const char *name;    // 串口输出的状态名
  const char *caption; // 图案下方对光照强弱的简短说明
};

const uint16_t navy = 0x08E5; // 晴天沿用原版三种颜色：深蓝底、青绿点缀、灰蓝轨道
const uint16_t aqua = 0x3E97;
const uint16_t slate = 0x21E9;
const uint16_t gold = 0xFDE7; // 原版太阳颜色

const WeatherTheme THEMES[] = {
  // 图一“夜晚”：参考配图取近黑深蓝背景、暖金色月牙和带蓝灰阴影的白云。
  {rgb565(7, 14, 28), rgb565(125, 211, 252), rgb565(255, 212, 59),
   rgb565(248, 250, 252), rgb565(255, 212, 59), rgb565(25, 43, 73),
   rgb565(43, 68, 107), "NIGHT", "LOW LIGHT"},
  // 图二“多云”：蓝天、深蓝文字保证读数清楚，太阳和白云都用高亮颜色。
  {rgb565(76, 165, 232), rgb565(8, 35, 64), rgb565(8, 35, 64),
   rgb565(8, 35, 64), rgb565(255, 205, 60), rgb565(31, 113, 181),
   rgb565(191, 229, 255), "CLOUDY", "SOFT LIGHT"},
  // 晴天完全保留原版的 navy/aqua/slate 与金色太阳，只增加 SUNNY 状态文字。
  {navy, aqua, TFT_WHITE, TFT_WHITE, aqua, slate, slate, "SUNNY", "BRIGHT LIGHT"}
};

int weatherFor(int raw) {
  if (raw <= NIGHT_MAX_RAW) return WEATHER_NIGHT;
  if (raw <= CLOUDY_MAX_RAW) return WEATHER_CLOUDY;
  return WEATHER_SUNNY;
}

// ------------------------------ 天气图案 ------------------------------------
// 云朵由圆角底座和三个重叠圆组成，同色图形叠放后得到完整的卡通云轮廓。
// cx/cy 是云朵中心；改半径或位置时请同步检查右边界不要超过 x=319。
void drawCloudShape(int cx, int cy, uint16_t color) {
  lcd.fillRoundRect(cx - 36, cy - 2, 72, 24, 12, color); // 云底：圆角矩形
  lcd.fillCircle(cx - 18, cy - 7, 15, color);            // 左侧云团
  lcd.fillCircle(cx + 1, cy - 11, 20, color);            // 中央最高云团
  lcd.fillCircle(cx + 19, cy - 3, 15, color);            // 右侧云团
}

// 先画向右下方偏移 2/3 像素的阴影，再叠上主体白色，得到配图下方的浅蓝灰体积感。
void drawCloud(int cx, int cy, uint16_t body, uint16_t shade) {
  drawCloudShape(cx + 2, cy + 3, shade);
  drawCloudShape(cx, cy, body);
}

// 晴天原版图标：实心圆太阳加 8 条 45° 间隔的短光芒，位置和半径保持不变。
void drawSunnyIcon(uint16_t color) {
  lcd.fillCircle(275, 72, 10, color);
  for (int i = 0; i < 8; ++i) {
    const float a = i * PI / 4; // 每 45° 一条；只在切换成晴天时计算一次
    lcd.drawLine(275 + 15 * cos(a), 72 + 15 * sin(a),
                 275 + 20 * cos(a), 72 + 20 * sin(a), color);
  }
}

// 按当前天气画右上角图案。夜晚是月牙从云后露出；多云是太阳被云遮住。
void drawWeatherIcon(int weather) {
  const WeatherTheme &theme = THEMES[weather];
  if (weather == WEATHER_SUNNY) {
    drawSunnyIcon(gold);
  } else if (weather == WEATHER_NIGHT) {
    // 大圆是月亮，右上方叠一个背景色圆“咬”掉一块，剩下的亮部就是月牙。
    lcd.fillCircle(255, 68, 22, theme.accent);
    lcd.fillCircle(268, 60, 20, theme.background);
    // 白云压在月牙下方，遮住一部分月亮，与参考图的前后层次一致。
    drawCloud(270, 89, rgb565(245, 248, 255), rgb565(166, 187, 218));
  } else {
    // 太阳先画在偏右上方，再把云画在前面，让太阳从云顶和右侧露出。
    lcd.fillCircle(292, 66, 21, theme.accent);
    drawCloud(270, 89, rgb565(250, 252, 255), rgb565(199, 221, 242));
  }
}

// ------------------------------ 整屏与局部刷新 ------------------------------
int previous = -1;          // 上一次显示的原始读数；-1 保证第一次循环一定绘制
int oldWidth = 0;           // 上一次填充条宽度，用来只擦除/延长变化的区段
int shownWeather = WEATHER_SUNNY;
bool screenReady = false;   // 第一帧尚未画出时，必须走整屏绘制

// 切换天气或上电第一帧调用：先铺新主题背景，再画固定元素和天气图案。
// 整屏只在这里 fillScreen；同一主题内读数变化不会调用，所以数字和条不会整屏闪烁。
void drawBase(int weather) {
  const WeatherTheme &theme = THEMES[weather];
  lcd.fillScreen(theme.background);
  lcd.setTextColor(theme.header, theme.background);
  lcd.drawString("WIO  /  LIGHT METER", 20, 18, 2); // 字体 2 为 16 px 点阵 ASCII
  lcd.drawFastHLine(20, 44, 280, theme.divider);

  // 天气大字与原“Ambient light”位置相近；短词不会碰到右侧图标。
  lcd.setTextColor(theme.headline, theme.background);
  lcd.drawString(theme.name, 20, 57, 4);
  lcd.setTextColor(theme.header, theme.background);
  lcd.drawString(theme.caption, 20, 88, 2);
  drawWeatherIcon(weather);

  // 右侧单位标签与 0~4095 标尺沿用原版位置，12 位分辨率的含义保持不变。
  lcd.setTextColor(theme.reading, theme.background);
  lcd.drawString("ADC  /  12 BIT", 193, 130, 2);
  lcd.fillRect(20, 169, 280, 17, theme.track);
  lcd.drawString("0", 20, 195, 2);
  lcd.drawRightString("4095", 300, 195, 2);
}

// 将原始读数映射为 0~280 像素条形并写四位数字；主题固定时可以安全地增量更新。
// 本任务只展示相对亮暗；若需真实 lux，应查光敏电路/器件曲线并另做基准测量。
void drawReading(int raw, int weather) {
  const WeatherTheme &theme = THEMES[weather];
  const int width = (long)raw * 280 / 4095; // 12 位满量程 4095；改分辨率时这里和标尺一起改
  if (width > oldWidth) {
    // 变长：只填右侧新增段，避免整条重画导致闪动。
    lcd.fillRect(20 + oldWidth, 169, width - oldWidth, 17, theme.accent);
  } else if (width < oldWidth) {
    // 变短：只把多出来的旧填充段擦回当前主题的轨道色。
    lcd.fillRect(20 + width, 169, oldWidth - width, 17, theme.track);
  }
  char digits[6]; // 四位数字 + 结束符，再留一位余量
  snprintf(digits, sizeof(digits), "%04d", raw); // 补零固定宽度，位数变化不留残影
  lcd.setTextColor(theme.reading, theme.background);
  lcd.drawString(digits, 20, 112, 6); // 字体 6 为 48 px 大号数字，在主读数区一眼可辨
  previous = raw;
  oldWidth = width;
}

// 只初始化一次显示硬件；传感器配置后立刻在首轮 loop 绘制，避免 setup 里重复读光敏。
void setup() {
  Serial.begin(115200);
  pinMode(WIO_LIGHT, INPUT);
  analogReadResolution(12); // 12 位满量程 4095；若改分辨率，阈值含义和条形映射也要复核
  lcd.begin();              // 初始化 LCD 控制器、SPI 和帧缓冲，之后才能调用绘图 API
  lcd.setRotation(3);       // 旋转成横屏；可改 1/0/2 比较视角，但所有坐标需按方向复核
  pinMode(LCD_BACKLIGHT, OUTPUT);
  digitalWrite(LCD_BACKLIGHT, HIGH); // 背光高有效；白屏时先核对背光和旋转配置
  lcd.fillScreen(navy);     // 上电先铺原版深蓝底，首轮 loop 会立即换成实际天气主题
}

void loop() {
  const int raw = analogRead(WIO_LIGHT); // 原始码值，范围 0~4095；未做 lux 标定
  const int weather = weatherFor(raw);

  if (!screenReady || weather != shownWeather) {
    // 上电或跨过阈值：重画整个主题。先归零宽度和读数状态，再按当前 raw 重建条形。
    screenReady = true;
    shownWeather = weather;
    previous = -1;
    oldWidth = 0;
    drawBase(weather);
    drawReading(raw, weather);
  } else if (raw != previous) {
    // 同一图案内只更新发生变化的大数字与条形区段。
    drawReading(raw, weather);
  }

  // 状态名只用于留证和上板核对；LCD_RAW 仍保留原前缀，方便按旧习惯抓串口。
  Serial.print("LCD_RAW=");
  Serial.print(raw);
  Serial.print(" WEATHER=");
  Serial.println(THEMES[weather].name);
  delay(150); // 采样周期约 150 ms；可改成 millis 非阻塞以响应其他实时操作
}
