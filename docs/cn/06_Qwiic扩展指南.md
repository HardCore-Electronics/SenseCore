# Qwiic 扩展指南

> 通过 Qwiic / STEMMA QT 接口快速扩展 SenseCore 的传感器能力

---

## 什么是 Qwiic / STEMMA QT？

Qwiic (SparkFun) 和 STEMMA QT (Adafruit) 是两个兼容的 I2C 快速连接标准。它们使用相同的 JST-SH 4 引脚 1.0mm 间距连接器，支持即插即用，无需焊接。

```
Qwiic / STEMMA QT 连接器定义:

  ┌───────────────────┐
  │  1: GND   (黑色)  │
  │  2: VCC   (红色)  │  ← 3.3V
  │  3: SDA   (蓝色)  │  ← I2C 数据线
  │  4: SCL   (黄色)  │  ← I2C 时钟线
  └───────────────────┘

  连接器: JST-SH, 4 引脚, 1.0mm 间距
  电压: 3.3V (SenseCore 供电)
  通信: I2C (默认 400kHz Fast Mode)
```

### 主要优点

| 优点 | 说明 |
|------|------|
| 无需焊接 | 即插即用，适合快速原型开发 |
| 防反插 | 连接器有方向键，无法反接 |
| 菊花链 | 多个模块可串联连接 |
| 跨品牌兼容 | SparkFun Qwiic = Adafruit STEMMA QT |
| 统一电压 | 全部 3.3V，无需电平转换 |

---

## 如何连接 Qwiic 模块

### 基本连接

将 Qwiic 线缆的一端插入 SenseCore 的 Qwiic 接口，另一端插入传感器模块。

```
单个模块连接:

  ┌──────────┐  Qwiic 线缆  ┌──────────────┐
  │SenseCore │ ──────────── │ 传感器模块    │
  │ [Qwiic]  │              │ (例: BME280) │
  └──────────┘              └──────────────┘
```

### 菊花链连接 (多模块)

大多数 Qwiic 模块有两个 Qwiic 接口，支持菊花链串联：

```
多模块菊花链:

  ┌──────────┐    ┌──────────┐    ┌──────────┐    ┌──────────┐
  │SenseCore │───→│ BME280   │───→│ VL53L1X  │───→│ OLED     │
  │          │    │ 0x76     │    │ 0x29     │    │ 0x3C     │
  └──────────┘    └──────────┘    └──────────┘    └──────────┘

  注意: 每个模块的 I2C 地址必须不同!
```

### 注意事项

- **总线长度**：Qwiic 线缆总长度建议不超过 50cm（过长会导致信号质量下降）
- **供电能力**：SenseCore 的 3.3V 最大输出 600mA，连接多模块时注意总电流
- **地址冲突**：同一 I2C 总线上不能有两个相同地址的设备
- **上拉电阻**：SenseCore 板上已有 4.7kΩ 上拉，通常无需额外添加

---

## 常用兼容传感器

### 环境传感器

| 模块 | I2C 地址 | 功能 | 推荐品牌 |
|------|----------|------|----------|
| BME280 | 0x76 / 0x77 | 温度 + 湿度 + 气压 | SparkFun / Adafruit |
| BME688 | 0x76 / 0x77 | 温湿度 + 气压 + VOC | SparkFun |
| BMP390 | 0x77 | 高精度气压计 | Adafruit |
| SHT40 | 0x44 | 高精度温湿度 | Adafruit |
| SGP40 | 0x59 | VOC 空气质量 | SparkFun |
| SCD40 | 0x62 | CO2 浓度 | SparkFun |

### 距离和光传感器

| 模块 | I2C 地址 | 功能 | 推荐品牌 |
|------|----------|------|----------|
| VL53L1X | 0x29 | ToF 激光测距 (4m) | SparkFun / Adafruit |
| VL6180X | 0x29 | 近距离测距 (10cm) | Adafruit |
| APDS-9960 | 0x39 | 手势 + 颜色 + 距离 | SparkFun |
| VEML7700 | 0x10 | 环境光照度 | Adafruit |
| TSL2591 | 0x29 | 高动态光照度 | Adafruit |

### 生物传感器

| 模块 | I2C 地址 | 功能 | 推荐品牌 |
|------|----------|------|----------|
| MAX30102 | 0x57 | 心率 + 血氧 | SparkFun |
| MAX30101 | 0x57 | 心率 + 血氧 (增强) | Adafruit |

### 显示器

| 模块 | I2C 地址 | 功能 | 推荐品牌 |
|------|----------|------|----------|
| SSD1306 OLED | 0x3C / 0x3D | 128x64 OLED 显示屏 | Adafruit |
| SSD1306 Mini | 0x3C | 128x32 Mini OLED | Adafruit |

### 运动传感器 (附加)

| 模块 | I2C 地址 | 功能 | 推荐品牌 |
|------|----------|------|----------|
| LIS3DH | 0x18 / 0x19 | 3 轴加速度计 | Adafruit |
| BNO055 | 0x28 / 0x29 | 9 轴绝对方向 | Adafruit |
| LIS3MDL | 0x1C / 0x1E | 3 轴磁力计 | Adafruit |

### 其他

| 模块 | I2C 地址 | 功能 | 推荐品牌 |
|------|----------|------|----------|
| NAU7802 | 0x2A | 24 位称重传感器 ADC | SparkFun |
| ADS1115 | 0x48~0x4B | 16 位 4 通道 ADC | Adafruit |
| MCP4725 | 0x60 / 0x61 | 12 位 DAC | Adafruit |
| PCA9685 | 0x40~0x7F | 16 路 PWM/舵机驱动 | Adafruit |

---

## I2C 地址扫描示例

在连接 Qwiic 模块之前或之后，可以使用 I2C 扫描器来检测总线上的设备。

### Arduino 版本

```cpp
#include <Wire.h>

// SenseCore I2C 引脚
#define I2C_SDA 6
#define I2C_SCL 7

void setup() {
    Serial.begin(115200);
    while (!Serial) delay(10);

    Wire.begin(I2C_SDA, I2C_SCL);

    Serial.println("SenseCore I2C Scanner");
    Serial.println("Scanning...\n");

    int devices_found = 0;

    for (uint8_t addr = 1; addr < 127; addr++) {
        Wire.beginTransmission(addr);
        uint8_t error = Wire.endTransmission();

        if (error == 0) {
            Serial.printf("  Device found at 0x%02X", addr);

            // 已知设备识别
            switch (addr) {
                case 0x29: Serial.print(" (VL53L1X / TSL2591)"); break;
                case 0x39: Serial.print(" (APDS-9960)"); break;
                case 0x3C: Serial.print(" (SSD1306 OLED)"); break;
                case 0x44: Serial.print(" (SHT40)"); break;
                case 0x57: Serial.print(" (MAX30102)"); break;
                case 0x62: Serial.print(" (SCD40)"); break;
                case 0x76: Serial.print(" (BME280 / BMP390)"); break;
                case 0x77: Serial.print(" (BME280 alt / BMP390)"); break;
            }
            Serial.println();
            devices_found++;
        }
    }

    Serial.printf("\nScan complete. %d device(s) found.\n",
                  devices_found);
}

void loop() {
    delay(5000);
}
```

### ESP-IDF 版本

```c
#include "driver/i2c.h"

#define I2C_SDA_PIN  6
#define I2C_SCL_PIN  7
#define I2C_PORT     I2C_NUM_0
#define I2C_FREQ_HZ  400000

void i2c_scanner(void) {
    i2c_config_t conf = {
        .mode = I2C_MODE_MASTER,
        .sda_io_num = I2C_SDA_PIN,
        .scl_io_num = I2C_SCL_PIN,
        .sda_pullup_en = GPIO_PULLUP_ENABLE,
        .scl_pullup_en = GPIO_PULLUP_ENABLE,
        .master.clk_speed = I2C_FREQ_HZ,
    };
    i2c_param_config(I2C_PORT, &conf);
    i2c_driver_install(I2C_PORT, I2C_MODE_MASTER, 0, 0, 0);

    printf("SenseCore I2C Scanner\n");
    printf("Scanning I2C bus...\n\n");
    printf("     0  1  2  3  4  5  6  7  8  9  A  B  C  D  E  F\n");

    int devices = 0;
    for (int i = 0; i < 128; i += 16) {
        printf("%02X: ", i);
        for (int j = 0; j < 16; j++) {
            uint8_t addr = i + j;
            if (addr < 0x03 || addr > 0x77) {
                printf("   ");
                continue;
            }

            i2c_cmd_handle_t cmd = i2c_cmd_link_create();
            i2c_master_start(cmd);
            i2c_master_write_byte(cmd, (addr << 1) | I2C_MASTER_WRITE,
                                  true);
            i2c_master_stop(cmd);
            esp_err_t ret = i2c_master_cmd_begin(I2C_PORT, cmd,
                                                  pdMS_TO_TICKS(50));
            i2c_cmd_link_delete(cmd);

            if (ret == ESP_OK) {
                printf("%02X ", addr);
                devices++;
            } else {
                printf("-- ");
            }
        }
        printf("\n");
    }

    printf("\n%d device(s) found.\n", devices);
    i2c_driver_delete(I2C_PORT);
}
```

### 扫描输出示例

```
SenseCore I2C Scanner
Scanning I2C bus...

     0  1  2  3  4  5  6  7  8  9  A  B  C  D  E  F
00:          -- -- -- -- -- -- -- -- -- -- -- -- -- --
10: -- -- -- -- -- -- -- -- -- -- -- -- -- -- -- --
20: -- -- -- -- -- -- -- -- -- 29 -- -- -- -- -- --
30: -- -- -- -- -- -- -- -- -- -- -- -- 3C -- -- --
40: -- -- -- -- -- -- -- -- -- -- -- -- -- -- -- --
50: -- -- -- -- -- -- -- 57 -- -- -- -- -- -- -- --
60: -- -- -- -- -- -- -- -- -- -- -- -- -- -- -- --
70: -- -- -- -- -- -- 76 -- -- -- -- -- -- -- -- --

4 device(s) found.

检测到设备:
  0x29 → VL53L1X (ToF 测距传感器)
  0x3C → SSD1306 (OLED 显示屏)
  0x57 → MAX30102 (心率传感器)
  0x76 → BME280 (温湿度气压传感器)
```

---

## 常见组合方案

### 方案 1：环境监测站

```
SenseCore + BME280 + SSD1306 OLED

功能: 显示温度、湿度、气压 + IMU 运动数据
应用: 气象站、室内环境监测
```

### 方案 2：运动健康监测

```
SenseCore + MAX30102 + SSD1306 OLED

功能: 运动分类 + 心率监测 + 数据显示
应用: 健身追踪器、健康手环原型
```

### 方案 3：智能导航

```
SenseCore + BMP390 + LIS3MDL

功能: IMU 运动追踪 + 气压高度 + 磁力方向
应用: 室内导航、无人机姿态
```

---

*SenseCore Qwiic 扩展指南 | 最后更新：2026-03*
