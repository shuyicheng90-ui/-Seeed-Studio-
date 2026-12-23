/*
 * ============================================================================
 * 任务 4：IMU 运动感知 —— 三轴加速度、倾斜角、峰值与水平零点校准
 * ============================================================================
 * 完成什么：
 *   1. 只通过板载 Wire1 访问 LIS3DHTR，先核对 WHO_AM_I（0x33）再配置 ±2 g、
 *      50 Hz、12 位高分辨率；兼容 0x19/0x18 两个地址。
 *   2. 每 100 ms 读取 X/Y/Z 原始寄存器并换算成 g，串口以 115200 输出三轴、
 *      合加速度 MAG_g，校准后还输出相对水平面的 TILT_deg；LCD 同步显示数字和条形图。
 *   3. 自定义三个板载按键和屏幕菜单：确定、上移/下移选项；可暂停只冻结界面（采样和
 *      串口仍更新）、清峰值、重新探测 I2C、执行水平零点校准。校准采 16 个稳定样本，
 *      保留 1 g 重力只扣零偏，因此平放时 Z 约为 ±1.000 g、倾角接近 0°。
 *   4. 线缆松脱、无新样本或读取不完整不会死机：显示原因并约每 1.2 s 自动重试。
 *
 * 实物操作：屏幕朝上平放，B 上移到 ZERO，按 C 确定，然后松开按键等待约 2 秒；
 * 采集中按任意键可取消。结果提示 ZERO OK 只代表本次上电的水平基准，不是磁力计/
 * 姿态融合；只有合量在 0.85~1.15 g 时才显示静态倾角，剧烈运动时显示 --。
 * ============================================================================
 */
#include <Wire.h>
#include <TFT_eSPI.h>
#include "TaskPanel.h" // 同目录自定义的 320×240 菜单/三键消抖界面；不是第三方库

struct MotionSensor {
  uint8_t address = 0; // 探测成功后记住实际 7 位 I2C 地址，后续寄存器访问都用它

  // 从 LIS3DHTR 寄存器 reg 连续读 count 字节到 buf。返回 false 时 buf 不保证完整，
  // 调用者据此走故障重试而不使用半包数据。使用 Wire1 的 Seeed SAMD 标准实现。
  bool readBytes(uint8_t reg, uint8_t *buf, uint8_t count) {
    Wire1.beginTransmission(address);
    // 多字节读取时将子地址最高位置 1，芯片会自动递增寄存器地址。
    Wire1.write(count > 1 ? (reg | 0x80) : reg);
    if (Wire1.endTransmission(false) != 0) return false;
    if (Wire1.requestFrom(address, count) != count) return false;
    for (uint8_t i = 0; i < count; ++i) {
      int value = Wire1.read();
      if (value < 0) return false;
      buf[i] = (uint8_t)value;
    }
    return true;
  }

  // 向单个控制寄存器写一字节；endTransmission()==0 才表示从机应答成功。
  bool writeReg(uint8_t reg, uint8_t value) {
    Wire1.beginTransmission(address);
    Wire1.write(reg);
    Wire1.write(value);
    return Wire1.endTransmission() == 0;
  }

  // 试选一个地址并读 WHO_AM_I；只有返回固定值 0x33 才承认芯片在线，防总线挂死/错地址。
  bool probe(uint8_t addr) {
    address = addr;
    uint8_t id;
    return readBytes(0x0F, &id, 1) && id == 0x33;  // WHO_AM_I
  }

  // 配置量程/ODR/分辨率；所有写操作成功后再回读两个控制寄存器核对，失败返回 false。
  // 想换量程时需同时修改 ±2 g 设置、axisG 的 1 mg/计数系数和显示条范围，不能只改一处。
  bool configure() {
    // 先停采，关闭高通和 FIFO，确保静止时保留重力分量。
    if (!writeReg(0x20, 0x00) || !writeReg(0x21, 0x00) ||
        !writeReg(0x24, 0x00)) return false;
    // CTRL_REG4：锁定每轴高低字节，量程 ±2 g，12 位高分辨率。
    // CTRL_REG1：50 Hz，启用 X、Y、Z 三轴。
    if (!writeReg(0x23, 0x88) || !writeReg(0x20, 0x47)) return false;
    delay(160);  // 留出 7 个以上的采样周期供高分辨率模式稳定
    uint8_t ctrl1, ctrl4;
    return readBytes(0x20, &ctrl1, 1) && ctrl1 == 0x47 &&
           readBytes(0x23, &ctrl4, 1) && ctrl4 == 0x88;
  }

  // 把高分辨率模式的一组 16 位原始值（低字节在前、左对齐）解码成 g。
  // 取 data[1] 的 8 位和 data[0] 的高 4 位组成 12 位二补码，最高位为 1 时减 4096 得负数。
  // ±2 g 模式下每计数 1 mg；换量程需按数据手册改变该系数。
  static float axisG(const uint8_t *data) {
    int value = ((int)data[1] << 4) | (data[0] >> 4);
    if (value >= 2048) value -= 4096;
    return value * 0.001f;
  }

  // 从 0x28 起一次读 6 字节（OUT_X_L…OUT_Z_H），成功才写三个输出指针；SPI/I2C 失败保持原值。
  bool getAcceleration(float *x, float *y, float *z) {
    uint8_t data[6];
    if (!readBytes(0x28, data, sizeof(data))) return false;
    *x = axisG(data);
    *y = axisG(data + 2);
    *z = axisG(data + 4);
    return true;
  }
};

// 单位置零偏校准。始终用原始读数计算新基准，采集或校验失败时旧 bias 保持不变。
// 这样一次误按或摆放不稳不会悄悄把正确基准覆盖掉。
struct LevelZero {
  static const int samples = 16;       // 采样数越多噪声越小但等待更久；可改 16~32
  bool busy = false, valid = false;    // busy=正在采集；valid=本次上电已有可用零偏
  uint32_t releasedAt = 0;             // 最近一次松手时刻，等待 450 ms 再开始，排除按键盘的抖动
  int count = 0, vertical = 1;         // vertical 记住平放时 Z 重力方向（+1 或 -1）
  int low[3], high[3], sum[3], bias[3] = {};  // 内部统一用 mg 整数，避免浮点累计误差

  void start() {
    count = 0;
    busy = true;
    releasedAt = millis(); // 注意：不把 valid 置 false；新基准到 finish 之前仍使用旧基准
  }

  // 返回 nullptr 表示还在采集；返回非空字符串表示结束（成功或失败原因）。
  // 每来一个原始样本调用一次：先判定姿态，再累计统计；失败立即结束而不替换旧 bias。
  const char *collect(float x, float y, float z) {
    const int a[3] = {(int)lroundf(x*1000), (int)lroundf(y*1000), (int)lroundf(z*1000)};
    // 平放条件：水平分量不超过 0.20 g 且 |Z| 在 0.85~1.15 g。可调宽但更易把倾斜当水平；
    // 若板卡垂直安装，需要改写固定 Z 的条件并同步调整保留的重力轴。
    if (x*x + y*y > 0.20f*0.20f || fabsf(z) < 0.85f || fabsf(z) > 1.15f)
      return "LAY FLAT";
    for (int i=0; i<3; ++i) {
      if (!count) { low[i] = high[i] = a[i]; sum[i] = 0; }
      if (a[i] < low[i]) low[i] = a[i];
      if (a[i] > high[i]) high[i] = a[i];
      // 峰峰值超过 35 mg 认为桌面振动/手仍碰着板子，宁可重来不用被污染的样本。
      if (high[i] - low[i] > 35) return "UNSTABLE";
      sum[i] += a[i];
    }
    if (++count < samples) return nullptr;
    // 重力方向取 Z 均值的符号；bias = 静置均值 - 该方向上的 1 g 重力。
    // apply 时扣掉 bias，重力分量仍留下，所以不是把三轴强行归零（那会丢失倾角基准）。
    vertical = sum[2] < 0 ? -1 : 1;
    for (int i=0; i<3; ++i) bias[i] = (int)lroundf((float)sum[i] / samples);
    bias[2] -= vertical * 1000;
    valid = true;
    return "ZERO OK";
  }

  void apply(float &x, float &y, float &z) const {
    // 引用传入：直接在调用者变量上扣除零偏。bias 单位 mg，乘 0.001 转回 g。
    x -= bias[0] * 0.001f;
    y -= bias[1] * 0.001f;
    z -= bias[2] * 0.001f;
  }
};

// 全局对象：imu 驱动、panel 按键/LCD 界面、level 校准器；不创建动态分配或第三方 IMU 库。
MotionSensor imu;
TaskPanel panel;
LevelZero level;
bool ready = false, held = false;       // ready=IMU 已探测且配置成功；held=只冻结 LCD 刷新
uint32_t lastRead = 0, lastAttempt = 0; // 上次成功采样/上次失败探测，毫秒时间戳
bool tryNow = true;                     // 首次或用户选择 RE-SCAN 后立即尝试，不等 1.2 s
int peakMg = 0;                         // 本次统计窗口内合加速度出现的最大 mg
bool showingResult = false;             // 是否正在显示约 2 秒的临时结果提示
uint32_t resultAt = 0;                  // 临时提示开始时刻

// 绘制右上角倾角，tenths 是“度×10”的整数，-1 表示当前不显示。仅在校准有效时绘制。
void drawTilt(int tenths) {
  panel.lcd.fillRect(208, 50, 100, 17, panel.bg);
  if (!level.valid) {
    panel.text("ACTIONS", 215, 50, panel.muted);
    return;
  }
  char label[22] = "TILT  --";
  if (tenths >= 0)
    snprintf(label, sizeof(label), "TILT %d.%d deg", tenths/10, tenths%10);
  panel.text(label, 209, 50, panel.mint);
}

// 结束一次校准尝试：恢复菜单可响应、显示结果两秒并打印。只有成功采满 16 点时清峰值。
void finishZero(const char *message) {
  level.busy = false;
  showingResult = true;
  resultAt = millis();
  bool ok = level.count == LevelZero::samples;
  if (ok) peakMg = 0;  // 新、旧基准下的峰值分开统计
  panel.status(message, ok ? panel.mint : panel.gold);
  Serial.print("ZERO: "); Serial.println(message);
}

// 处理一次未扣零偏的样本：仍需等待松手/采集、忙时忽略；每次有效样本显示进度。
void updateZero(float x, float y, float z) {
  if (!level.busy || panel.stable[0] || millis() - level.releasedAt < 450) return;
  const char *result = level.collect(x, y, z);
  if (result) {
    finishZero(result);
    return;
  }
  char progress[20];
  snprintf(progress, sizeof(progress), "ZERO %d/%d", level.count, LevelZero::samples);
  panel.status(progress, panel.gold);
}

// 初始/重扫后画不常变的轴标签与单位 g；动态数字区域随后由 drawAxis 覆盖。
void drawBase() {
  panel.lcd.fillRect(10, 50, 192, 150, panel.bg);
  panel.text("X", 12, 51, panel.mint, 4);
  panel.text("Y", 12, 94, panel.ice, 4);
  panel.text("Z", 12, 137, panel.gold, 4);
  for (int i=0; i<3; ++i) panel.text("g", 177, 56+43*i, panel.muted);
}

// 画一行轴读数（保留三位小数）和中心向左右延伸的小条：范围 ±2.000 g，±2g 占 88 px。
// 这里是显示缩放而非量程限制；实际量程在 MotionSensor::configure 的 ±2 g 设置。
void drawAxis(uint8_t row, float g, uint16_t color) {
  int mg = (int)lroundf(g * 1000);
  int positive = mg < 0 ? -mg : mg;
  char digits[16];
  snprintf(digits, sizeof(digits), "%c%d.%03d", mg < 0 ? '-' : '+',
           positive / 1000, positive % 1000);
  int top = 51+43*row;
  panel.lcd.fillRect(49, top, 120, 26, panel.bg);
  panel.text(digits, 52, top, panel.white, 4);
  panel.lcd.fillRect(13, top+30, 178, 4, panel.rail);
  int width = (positive > 2000 ? 2000 : positive)*88/2000;
  if (width) panel.lcd.fillRect(mg<0 ? 102-width : 102, top+30, width, 4, color);
  panel.lcd.fillRect(101, top+28, 2, 8, panel.white);
}

// 出错统一入口：释放 ready/校准态，LCD+串口报原因，安排约 1.2 s 后从头探测。
void signalFault(const char *reason) {
  Serial.println(reason);
  ready = false;
  held = false;
  level.busy = showingResult = false;
  lastAttempt = millis();
  panel.status("RETRYING", panel.gold);
  panel.lcd.fillRect(10, 50, 192, 150, panel.bg);
  panel.text("LIS3DHTR", 13, 68, panel.white, 4);
  panel.text(reason, 13, 114, panel.gold);
  panel.text("Check Wire1 / I2C", 13, 143, panel.muted);
  drawTilt(-1);
  panel.menu(held);
}

void setup() {
  Serial.begin(115200);
  Wire1.begin(); // Wio Terminal 的 LIS3DHTR 在专用 I2C 总线 Wire1，不占用外部排针的 Wire
  panel.begin("04   MOTION");
  panel.status("STARTING", panel.gold);
  drawTilt(-1);
  panel.menu(held);
}

// 每轮处理三键菜单事件：1=确定，2=选项改变，0=无事件；非阻塞 25 ms 消抖在 poll 内。
// 校准中按键只用于取消；其他时候按当前高亮项执行，菜单绘制由 panel 负责。
void handleKeys() {
  uint8_t event = panel.poll();
  if (level.busy) {
    // 按键松手后留出缓冲时间，避免把按压造成的晃动计入零点。
    if (panel.stable[0]) level.releasedAt = millis();
    if (event) finishZero("CANCELLED");
  } else if (event == 1) {
    showingResult = false;
    if (panel.selected == TaskPanel::HOLD_VIEW && ready) {
      held = !held;  // 暂停屏幕，串口和采样继续实时更新
      panel.status(held ? "HOLD" : "LIVE", held ? panel.gold : panel.mint);
    } else if (panel.selected == TaskPanel::RESET_PEAK) {
      peakMg = 0;
      if (ready) panel.status(held ? "HOLD" : "LIVE", held ? panel.gold : panel.mint);
      if (ready && held) {
        panel.lcd.fillRect(10, 180, 190, 20, panel.bg);
        panel.text("MAX RESET", 13, 181, panel.gold);
      }
    } else if (panel.selected == TaskPanel::SCAN_SENSOR) {
      ready = held = false;
      tryNow = true;
    } else if (panel.selected == TaskPanel::ZERO_LEVEL && ready) {
      held = false;
      level.start();
      panel.status("KEEP STILL", panel.gold);
    }
  }
  if (event) panel.menu(held);
  if (showingResult && millis() - resultAt >= 2000) {
    showingResult = false;
    panel.status("LIVE", panel.mint);
  }
}

void loop() {
  handleKeys();
  delay(2); // 每轮留 2 ms 给面板响应；同时让主循环不会空转占满 CPU

  // ready=false 时的自动重试路径：用户明确 RE-SCAN 时 tryNow=true 立即重试，
  // 否则上次失败后等 1200 ms；探测先试 0x19 再试 0x18，二者均不符才判无设备。
  if (!ready) {
    if (!tryNow && millis() - lastAttempt < 1200) return;
    tryNow = false;
    if (!imu.probe(0x19) && !imu.probe(0x18)) {
      signalFault("No LIS3DHTR");
      return;
    }
    if (!imu.configure()) {
      signalFault("Config failed");
      return;
    }
    ready = true;
    drawBase();
    panel.status("LIVE", panel.mint);
    lastRead = millis() - 100;
  }
  // 正常路径约 100 ms 读取一次：先读 STATUS，再读 6 字节 XYZ，避免高频刷 I2C。
  if (millis() - lastRead < 100) return;
  uint8_t status;
  if (!imu.readBytes(0x27, &status, 1)) {
    signalFault("I2C read failed");
    return;
  }
  if ((status & 0x08) == 0) {
    if (millis() - lastRead > 1500) signalFault("No new sample");
    delay(5);
    return;
  }

  float x, y, z;
  if (!imu.getAcceleration(&x, &y, &z)) {
    signalFault("Incomplete XYZ read");
    return;
  }
  lastRead = millis();
  updateZero(x, y, z);
  level.apply(x, y, z);
  float magnitude = sqrtf(x*x + y*y + z*z);
  // 倾角仅供静置比较：atan2(sqrt(x²+y²), vertical*z) 以校准时的重力方向作参考。
  // 乘 1800/π 得“度×10”供一位小数显示；合量明显偏离 1 g 时暂不显示角度。
  int tilt = -1;
  if (level.valid && magnitude >= 0.85f && magnitude <= 1.15f)
    tilt = (int)lroundf(atan2f(sqrtf(x*x + y*y), level.vertical*z) * (1800.0f/PI));
  int mg = (int)lroundf(magnitude*1000);
  if (mg > peakMg) peakMg = mg;
  // 仅冻结 LCD 刷新；读取、零偏应用、峰值累计和串口输出都在画面上方照常运行。
  if (!held) {
    if (level.valid) drawTilt(tilt);
    drawAxis(0, x, panel.mint);
    drawAxis(1, y, panel.ice);
    drawAxis(2, z, panel.gold);
    char values[36];
    snprintf(values, sizeof(values), "MAG %d.%03d  MAX %d.%03d",
             mg/1000, mg%1000, peakMg/1000, peakMg%1000);
    panel.lcd.fillRect(10, 180, 190, 20, panel.bg);
    panel.text(values, 13, 181, panel.muted);
  }
  Serial.print("I2C=0x"); Serial.print(imu.address, HEX);
  Serial.print("  X_g="); Serial.print(x, 3);
  Serial.print("  Y_g="); Serial.print(y, 3);
  Serial.print("  Z_g="); Serial.print(z, 3);
  Serial.print("  MAG_g="); Serial.print(magnitude, 3);
  if (level.valid) {
    Serial.print("  TILT_deg=");
    if (tilt >= 0) Serial.print(tilt / 10.0f, 1);
    else Serial.print("--");
  }
  Serial.println();
}
