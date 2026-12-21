#pragma once
#ifdef ARDUINO
struct MotionSensor {
  uint8_t address = 0;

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

  bool writeReg(uint8_t reg, uint8_t value) {
    Wire1.beginTransmission(address);
    Wire1.write(reg);
    Wire1.write(value);
    return Wire1.endTransmission() == 0;
  }

  bool probe(uint8_t addr) {
    address = addr;
    uint8_t id;
    return readBytes(0x0F, &id, 1) && id == 0x33;  // WHO_AM_I
  }

  bool configure() {
    // 先停采，关闭高通和 FIFO，确保静止时保留重力分量。
    if (!writeReg(0x20, 0x00) || !writeReg(0x21, 0x00) ||
        !writeReg(0x22, 0x00) || !writeReg(0x24, 0x00)) return false;
    // CTRL_REG4：锁定每轴高低字节，量程 ±2 g，12 位高分辨率。
    // CTRL_REG1：50 Hz，启用 X、Y、Z 三轴。
    if (!writeReg(0x23, 0x88) || !writeReg(0x20, 0x47)) return false;
    uint8_t ctrl1, ctrl4;
    return readBytes(0x20, &ctrl1, 1) && ctrl1 == 0x47 &&
           readBytes(0x23, &ctrl4, 1) && ctrl4 == 0x88;
  }

  static float axisG(const uint8_t *data) {
    // 12 位二补码左对齐，低字节在前。±2 g 模式下每计数 1 mg。
    int value = ((int)data[1] << 4) | (data[0] >> 4);
    if (value >= 2048) value -= 4096;
    return value * 0.001f;
  }

  bool getAcceleration(float *x, float *y, float *z) {
    uint8_t data[6];
    if (!readBytes(0x28, data, sizeof(data))) return false;
    *x = axisG(data);
    *y = axisG(data + 2);
    *z = axisG(data + 4);
    return true;
  }
};
#else
struct MotionSensor{bool available=true;float x=0,y=0,z=1; bool getAcceleration(float *a,float *b,float *c){*a=x;*b=y;*c=z;return available;}};
#endif
