/*
 * ============================================================================
 * 任务 2：五向开关与光线传感器 —— 分别计时的输入采集
 * ============================================================================
 * 完成什么：
 *   1. 扫描板载五向开关的 UP/DOWN/LEFT/RIGHT/CENTER（按压）五个触点，每个触点
 *      独立做 25 ms 消抖，只在稳定状态改变时打印 “名称 PRESS/RELEASE”。
 *   2. 每 250 ms 采样一次 WIO_LIGHT 的 12 位 ADC 原始值（0~4095），同时列出此刻
 *      仍按住的全部方向，如 HELD=UP+LEFT；无按键则 HELD=NONE。
 *   3. 不依赖外部上拉电阻、LCD 或 IMU；可直接从串口日志核对按键边沿与采样时刻。
 * ============================================================================
 */
const uint8_t pins[] = {WIO_5S_UP, WIO_5S_DOWN, WIO_5S_LEFT, WIO_5S_RIGHT, WIO_5S_PRESS};
const char *const names[] = {"UP", "DOWN", "LEFT", "RIGHT", "CENTER"};
// candidate函数保存最近读到的候选电平（true=按下）；pressed 保存消抖后承认的状态。
// 两个状态分离是关键：机械触点抖动时 candidate 会来回跳，但 pressed 不会跟着发日志。
bool candidate[5] = {}, pressed[5] = {};
uint32_t changedAt[5] = {}, lastSample = 0; // 使用无符号毫秒差，millis 回绕后仍能正确计时
// changedAt函数记候选电平最后一次变化的时间，用来计算持续 25 ms 的稳定窗口。
// setup：一次性完成配置输入方向、上拉和 ADC 精度，我用于放置串口通信等四类硬件参数。
void setup() {
  Serial.begin(115200);
  for (uint8_t i = 0; i < 5; ++i) {
    // INPUT_PULLUP：打开芯片内部上拉：松开约 3.3 V 读 HIGH，按下接地读 LOW。
    pinMode(pins[i], INPUT_PULLUP);
  }
  pinMode(WIO_LIGHT, INPUT);     // 光敏电路输出模拟电压，作为模拟输入
  // 默认 Arduino analogRead 是 10 位（0~1023）；我下面改成 12 位后好和SAMD51 ADC 匹配，这样做可以达到提高4倍的精度。
  analogReadResolution(12);
}

// loop：按键每轮扫描（非阻塞消抖），光强和 HELD 汇总每 250 ms 输出一次。
void loop() {
  const uint32_t now = millis(); // 同一轮所有触点共用同一时间戳，避免循环内时间漂移
  for (uint8_t i = 0; i < 5; ++i) {
    const bool down = digitalRead(pins[i]) == LOW; // 低有效：反相按键模块需在此调整
    if (candidate[i] != down) {
      candidate[i] = down;
      changedAt[i] = now;        // 电平刚变，重新开始计稳定窗口
    }
    // 只有候选值持续至少 25 ms 且与已承认状态不同，才上报并更新 pressed。
    // 此处之前AI给我写过一个可优化地方就是把 25 ms 放宽到 40~50 ms 可抑制更长抖动，但快速双击响应会稍慢。此处暂时没必要我就没改
    if (pressed[i] != candidate[i] && now - changedAt[i] >= 25) {
      pressed[i] = candidate[i];
      Serial.print(names[i]);
      Serial.println(pressed[i] ? " PRESS" : " RELEASE");
    }
  }
  if (now - lastSample >= 250) {
    lastSample = now;
    const int raw = analogRead(WIO_LIGHT); 
    Serial.print("LIGHT_RAW=");
    Serial.print(raw);
    Serial.print("  HELD=");
    bool any = false;
    for (uint8_t i = 0; i < 5; ++i) {
      if (!pressed[i]) continue;
      if (any) Serial.print('+'); // 多键同时通过时用加号分隔
      Serial.print(names[i]);
      any = true;
    }
    if (!any) Serial.print("NONE");
    Serial.println();
  }
  delay(2); // 给主循环极短让出时间，仍保持足够高的扫描频率；delay 不用于 25 ms 消抖
}
