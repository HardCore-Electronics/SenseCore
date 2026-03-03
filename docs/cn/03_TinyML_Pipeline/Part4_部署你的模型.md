# Part 4：部署你的模型

> TinyML 流水线系列教程 — 第 4 部分
> 将训练好的模型部署到 SenseCore，实现设备端实时推理。

---

## 概述

在 Part 3 中，我们已经训练并验证了手势识别模型。现在要完成最后一步：将模型导出、集成到固件、烧录到 SenseCore，让它在设备上实时运行。

```
部署流程:

  Edge Impulse Studio
        │
        │  导出 C++ 库
        ▼
  ┌──────────────┐
  │ .zip 下载包   │
  │  ├── model-parameters/
  │  ├── edge-impulse-sdk/
  │  └── tflite-model/
  └──────────────┘
        │
        │  复制到固件项目
        ▼
  SenseCore 固件项目
  firmware/main/edge_impulse/models/
        │
        │  idf.py build && idf.py flash
        ▼
  SenseCore 设备 ← 实时推理运行中!
```

---

## 从 Edge Impulse 导出

### 步骤 1：进入 Deployment 页面

1. 在 Edge Impulse Studio 中，点击左侧导航栏的 **Deployment**。
2. 在搜索框中输入 "C++" 或选择 **C++ library**。

### 步骤 2：配置导出选项

| 配置项 | 推荐设置 | 说明 |
|--------|----------|------|
| Target | **ESP32 (ESP-NN optimized)** | 启用 ESP32 特定优化 |
| Compiler | **EON Compiler** | 相比 TFLite 更省 RAM 和 Flash |
| Quantization | **int8** | 8位量化，减小模型大小 |

> **什么是 EON Compiler？**
> EON 是 Edge Impulse 自研的编译器，它将 TFLite 模型编译为原生 C++ 代码，
> 而不是依赖 TFLite Micro 解释器。优势包括：
> - RAM 占用减少约 35%
> - Flash 占用减少约 25%
> - 推理速度提升约 25%

### 步骤 3：下载库

点击 **Build** 按钮。Edge Impulse 将编译并生成 C++ 库。完成后自动下载一个 `.zip` 文件。

```
下载的 .zip 文件结构:

  ei-sensecore-gesture-recognition-arduino-1.0.1.zip
  ├── src/
  │   ├── edge-impulse-sdk/        # Edge Impulse 运行时 SDK
  │   │   ├── classifier/          # 分类器接口
  │   │   ├── dsp/                 # 数字信号处理库
  │   │   ├── porting/             # 平台适配层
  │   │   └── tensorflow/          # TFLite Micro (如未用 EON)
  │   ├── model-parameters/        # 模型参数和配置
  │   │   ├── model_metadata.h     # 模型元数据
  │   │   └── model_variables.h    # 模型变量
  │   └── tflite-model/            # 模型权重
  │       └── tflite-trained.h     # 量化模型数据
  └── library.properties           # Arduino 库描述
```

---

## 集成到 SenseCore 固件 (ESP-IDF 方式)

### 步骤 1：解压库

```bash
# 解压下载的库
unzip ei-sensecore-gesture-recognition-arduino-*.zip -d ei_gesture_lib
```

### 步骤 2：复制到固件目录

将 Edge Impulse 库复制到 SenseCore 固件项目中：

```bash
# 进入 SenseCore 固件目录
cd /path/to/SenseCore/firmware

# 创建目标目录 (如果不存在)
mkdir -p main/edge_impulse/models/gesture

# 复制 Edge Impulse SDK
cp -r ei_gesture_lib/src/edge-impulse-sdk main/edge_impulse/

# 复制模型参数
cp -r ei_gesture_lib/src/model-parameters main/edge_impulse/models/gesture/

# 复制 TFLite 模型
cp -r ei_gesture_lib/src/tflite-model main/edge_impulse/models/gesture/
```

最终目录结构：

```
firmware/
├── main/
│   ├── edge_impulse/
│   │   ├── edge-impulse-sdk/      # SDK (共用)
│   │   └── models/
│   │       └── gesture/
│   │           ├── model-parameters/
│   │           └── tflite-model/
│   ├── drivers/
│   │   ├── icm42688.c
│   │   ├── icm42688.h
│   │   ├── ws2812b.c
│   │   └── ws2812b.h
│   ├── app_gesture.c              # 手势应用逻辑
│   ├── main.c
│   └── CMakeLists.txt
├── CMakeLists.txt
└── sdkconfig
```

### 步骤 3：更新 CMakeLists.txt

编辑 `firmware/main/CMakeLists.txt`，添加 Edge Impulse 源文件和头文件路径：

```cmake
# firmware/main/CMakeLists.txt

# Edge Impulse SDK 源文件
file(GLOB EI_SDK_SOURCES
    "edge_impulse/edge-impulse-sdk/classifier/*.cpp"
    "edge_impulse/edge-impulse-sdk/dsp/dct/*.cpp"
    "edge_impulse/edge-impulse-sdk/dsp/kissfft/*.cpp"
    "edge_impulse/edge-impulse-sdk/dsp/memory.cpp"
    "edge_impulse/edge-impulse-sdk/porting/espressif/ESP-NN/*.cpp"
    "edge_impulse/edge-impulse-sdk/tensorflow/lite/micro/*.cpp"
    "edge_impulse/edge-impulse-sdk/tensorflow/lite/micro/kernels/*.cpp"
)

# EON 编译模型源文件 (如果使用 EON Compiler)
file(GLOB EI_MODEL_SOURCES
    "edge_impulse/models/gesture/tflite-model/*.cpp"
)

# 应用源文件
set(MAIN_SOURCES
    "main.c"
    "app_gesture.c"
    "drivers/icm42688.c"
    "drivers/ws2812b.c"
)

idf_component_register(
    SRCS ${MAIN_SOURCES} ${EI_SDK_SOURCES} ${EI_MODEL_SOURCES}
    INCLUDE_DIRS
        "."
        "drivers"
        "edge_impulse"
        "edge_impulse/edge-impulse-sdk"
        "edge_impulse/edge-impulse-sdk/classifier"
        "edge_impulse/edge-impulse-sdk/dsp"
        "edge_impulse/edge-impulse-sdk/porting"
        "edge_impulse/edge-impulse-sdk/tensorflow"
        "edge_impulse/models/gesture"
        "edge_impulse/models/gesture/model-parameters"
        "edge_impulse/models/gesture/tflite-model"
    REQUIRES
        driver spi_master esp_timer nvs_flash
)

# C++ 标准
target_compile_options(${COMPONENT_LIB} PRIVATE -std=gnu++17)

# Edge Impulse 特定编译选项
target_compile_definitions(${COMPONENT_LIB} PRIVATE
    EI_CLASSIFIER_TFLITE_ENABLE_ESP_NN=1
    EI_PORTING_ESPRESSIF=1
)
```

### 步骤 4：推理代码集成

在 `app_gesture.c` 中集成推理逻辑：

```c
#include "edge-impulse-sdk/classifier/ei_run_classifier.h"
#include "model-parameters/model_metadata.h"
#include "icm42688.h"
#include "ws2812b.h"

// IMU 数据缓冲区
static float imu_buffer[EI_CLASSIFIER_DSP_INPUT_FRAME_SIZE];
static int buffer_index = 0;

// 推理回调 (Edge Impulse 用于获取数据)
static int get_signal_data(size_t offset, size_t length, float *out_ptr) {
    memcpy(out_ptr, imu_buffer + offset, length * sizeof(float));
    return 0;
}

void gesture_inference_task(void *arg) {
    signal_t signal;
    signal.total_length = EI_CLASSIFIER_DSP_INPUT_FRAME_SIZE;
    signal.get_data = &get_signal_data;

    ei_impulse_result_t result;

    while (1) {
        // 等待缓冲区填满
        if (buffer_index < EI_CLASSIFIER_DSP_INPUT_FRAME_SIZE) {
            vTaskDelay(pdMS_TO_TICKS(5));
            continue;
        }

        // 运行推理
        EI_IMPULSE_ERROR err = run_classifier(&signal, &result, false);
        if (err != EI_IMPULSE_OK) {
            printf("[EI] Classifier error: %d\n", err);
            continue;
        }

        // 输出结果
        printf("[Gesture] ");
        for (size_t i = 0; i < EI_CLASSIFIER_LABEL_COUNT; i++) {
            printf("%s: %.2f  ",
                   result.classification[i].label,
                   result.classification[i].value);
        }
        printf("(DSP: %d ms, Classification: %d ms)\n",
               result.timing.dsp, result.timing.classification);

        // 根据结果设置 LED 颜色
        float max_val = 0;
        int max_idx = -1;
        for (size_t i = 0; i < EI_CLASSIFIER_LABEL_COUNT; i++) {
            if (result.classification[i].value > max_val) {
                max_val = result.classification[i].value;
                max_idx = i;
            }
        }

        if (max_val > 0.8f) {
            const char *label = result.classification[max_idx].label;
            if (strcmp(label, "wave") == 0) {
                ws2812b_set_color(0, 255, 0);    // 绿色
            } else if (strcmp(label, "circle") == 0) {
                ws2812b_set_color(128, 0, 255);  // 紫色
            } else if (strcmp(label, "punch") == 0) {
                ws2812b_set_color(255, 0, 0);    // 红色
            } else {
                ws2812b_set_color(0, 0, 64);     // 蓝色 (idle)
            }
        }

        // 滑动窗口: 保留后 80% 数据, 腾出前 20% 空间
        int slide = EI_CLASSIFIER_RAW_SAMPLES_PER_FRAME *
                    EI_CLASSIFIER_RAW_SAMPLE_COUNT / 5;
        memmove(imu_buffer, imu_buffer + slide * EI_CLASSIFIER_NUM_AXES,
                (EI_CLASSIFIER_DSP_INPUT_FRAME_SIZE - slide *
                 EI_CLASSIFIER_NUM_AXES) * sizeof(float));
        buffer_index -= slide * EI_CLASSIFIER_NUM_AXES;
    }
}
```

### 步骤 5：构建固件

```bash
# 在 firmware 目录下
cd /path/to/SenseCore/firmware

# 设置 ESP-IDF 环境 (根据你的安装路径调整)
. $HOME/esp/esp-idf/export.sh

# 设置目标芯片
idf.py set-target esp32s3

# 构建
idf.py build
```

构建成功后你会看到：

```
Project build complete. To flash, run this command:
  idf.py -p (PORT) flash

Generated binary size:
  Application: 1,245,312 bytes (.bin)
```

### 步骤 6：烧录

```bash
# 烧录到 SenseCore (替换 COM3 为实际端口)
idf.py -p COM3 flash

# 烧录并打开监视器
idf.py -p COM3 flash monitor
```

---

## 在设备上测试推理

烧录完成后，SenseCore 将自动重启并运行新固件。

### 串口监视器输出

```bash
# 打开监视器 (如果之前没有用 flash monitor)
idf.py -p COM3 monitor
```

预期输出：

```
I (324) sensecore: SenseCore Firmware v1.0.0 (custom model)
I (334) icm42688: ICM-42688-P initialized, WHO_AM_I: 0x47
I (344) icm42688: Accel: ±4g, Gyro: ±500dps, ODR: 200Hz
I (354) ei_model: Model loaded: gesture_4class
I (354) ei_model: Input: 1200 features (200 samples × 6 axes)
I (364) ei_model: Output: 4 classes [wave, circle, punch, idle]
I (374) ei_model: Arena size: 12,456 bytes
I (384) sensecore: Ready for gesture inference...

[Gesture] wave: 0.02  circle: 0.01  punch: 0.00  idle: 0.97  (DSP: 1ms, Class: 1ms)
[Gesture] wave: 0.01  circle: 0.02  punch: 0.01  idle: 0.96  (DSP: 1ms, Class: 1ms)
--- 执行挥手动作 ---
[Gesture] wave: 0.85  circle: 0.08  punch: 0.04  idle: 0.03  (DSP: 1ms, Class: 1ms)
[Gesture] wave: 0.92  circle: 0.05  punch: 0.02  idle: 0.01  (DSP: 1ms, Class: 1ms)
[Gesture] wave: 0.88  circle: 0.06  punch: 0.03  idle: 0.03  (DSP: 1ms, Class: 1ms)
```

### 查看置信度分数

每次推理输出包含：

- 各类别的置信度分数（0.00 ~ 1.00）
- DSP 时间（频谱特征提取耗时）
- Classification 时间（神经网络推理耗时）

```
输出格式解析:

  [Gesture] wave: 0.92  circle: 0.05  punch: 0.02  idle: 0.01  (DSP: 1ms, Class: 1ms)
            ─────────  ──────────── ──────────── ────────────  ─────────  ──────────
            最高置信度  其他类别      其他类别      其他类别       特征提取    推理耗时
            → LED 绿色  置信度       置信度        置信度         耗时
```

---

## Arduino 方式部署（替代方案）

如果你更熟悉 Arduino 开发环境，可以使用更简单的集成方式。

### 步骤 1：安装 Arduino 库

1. 在 Edge Impulse Deployment 页面，选择 **Arduino library**。
2. 点击 **Build** 下载 `.zip` 文件。
3. 在 Arduino IDE 中：**项目 → 加载库 → 添加 .ZIP 库**，选择下载的文件。

### 步骤 2：编写 Arduino 草图

```cpp
#include <SenseCore_Gesture_inferencing.h>
#include <SPI.h>
#include "ICM42688.h"

// SenseCore 引脚定义
#define IMU_CS    38
#define IMU_SCK   35
#define IMU_MOSI  36
#define IMU_MISO  37
#define LED_PIN   48

ICM42688 imu(SPI, IMU_CS);

// 数据缓冲区
static float buffer[EI_CLASSIFIER_DSP_INPUT_FRAME_SIZE];
static int sample_count = 0;

// Edge Impulse 数据回调
static int get_data(size_t offset, size_t length, float *out) {
    memcpy(out, buffer + offset, length * sizeof(float));
    return 0;
}

void setup() {
    Serial.begin(115200);
    while (!Serial) delay(10);

    SPI.begin(IMU_SCK, IMU_MISO, IMU_MOSI, IMU_CS);

    if (imu.begin() < 0) {
        Serial.println("IMU init failed!");
        while (1);
    }

    imu.setAccelRange(ICM42688::ACCEL_RANGE_4G);
    imu.setGyroRange(ICM42688::GYRO_RANGE_500DPS);
    imu.setAccelODR(ICM42688::ODR_200HZ);
    imu.setGyroODR(ICM42688::ODR_200HZ);

    Serial.println("SenseCore ready (Arduino mode)");
}

void loop() {
    // 采集 IMU 数据
    imu.getAGT();
    buffer[sample_count++] = imu.accX();
    buffer[sample_count++] = imu.accY();
    buffer[sample_count++] = imu.accZ();
    buffer[sample_count++] = imu.gyrX();
    buffer[sample_count++] = imu.gyrY();
    buffer[sample_count++] = imu.gyrZ();

    // 缓冲区满时执行推理
    if (sample_count >= EI_CLASSIFIER_DSP_INPUT_FRAME_SIZE) {
        signal_t signal;
        signal.total_length = EI_CLASSIFIER_DSP_INPUT_FRAME_SIZE;
        signal.get_data = &get_data;

        ei_impulse_result_t result;
        EI_IMPULSE_ERROR err = run_classifier(&signal, &result, false);

        if (err == EI_IMPULSE_OK) {
            for (size_t i = 0; i < EI_CLASSIFIER_LABEL_COUNT; i++) {
                Serial.printf("%s: %.2f  ",
                    result.classification[i].label,
                    result.classification[i].value);
            }
            Serial.println();
        }

        // 滑动窗口
        int slide_samples = EI_CLASSIFIER_RAW_SAMPLES_PER_FRAME / 5;
        int slide_values = slide_samples * EI_CLASSIFIER_NUM_AXES;
        memmove(buffer, buffer + slide_values,
                (EI_CLASSIFIER_DSP_INPUT_FRAME_SIZE - slide_values)
                * sizeof(float));
        sample_count -= slide_values;
    }

    delay(5);  // 200Hz
}
```

### 步骤 3：上传到 SenseCore

1. **工具 → 开发板** → 选择 `ESP32S3 Dev Module`
2. **工具 → PSRAM** → 选择 `OPI PSRAM`
3. **工具 → Flash Size** → 选择 `16MB`
4. **工具 → 端口** → 选择 SenseCore 对应的 COM 端口
5. 点击 **上传**

---

## 故障排除

### 问题 1：模型太大，Flash 不够

```
错误信息: region `irom0_0_seg' overflowed by XXXX bytes
```

**解决方法：**

1. 使用 **EON Compiler** 替代标准 TFLite（可减少 25-35%）
2. 启用 **int8 量化**（可减少约 4 倍）
3. 减少模型复杂度（减少神经元数量或层数）
4. 在 `sdkconfig` 中增大应用分区：

```
# sdkconfig
CONFIG_PARTITION_TABLE_CUSTOM=y
CONFIG_PARTITION_TABLE_CUSTOM_FILENAME="partitions.csv"
```

### 问题 2：推理准确率比训练时低

常见原因及解决方法：

| 原因 | 解决方法 |
|------|----------|
| 握持方向不一致 | 保持与训练时相同的方向 |
| 动作幅度不同 | 调整动作更接近训练数据 |
| IMU ODR 不匹配 | 确保设备端 ODR 与训练时一致 (200Hz) |
| 量化精度损失 | 检查量化前后的准确率差异 |
| 环境干扰 (振动) | 在稳定环境中测试 |

### 问题 3：推理太慢

```
预期: DSP < 5ms, Classification < 5ms
如果超过 50ms, 说明有问题
```

**解决方法：**

1. 确认 ESP32-S3 运行在 **240MHz**
2. 启用 **ESP-NN** 优化（在 CMake 中设置 `EI_CLASSIFIER_TFLITE_ENABLE_ESP_NN=1`）
3. 使用 **EON Compiler**
4. 减少模型复杂度
5. 检查是否有其他任务在抢占 CPU

### 问题 4：编译错误

```bash
# 常见错误 1: 找不到头文件
# 检查 CMakeLists.txt 中的 INCLUDE_DIRS 是否正确

# 常见错误 2: C++ 标准不兼容
# 确保设置了 -std=gnu++17

# 常见错误 3: 链接错误
# 确保所有 .cpp 源文件都被 SRCS 包含
```

---

## 小结

在本节中，你学到了：

1. 如何从 Edge Impulse 导出优化的 C++ 模型库
2. EON Compiler 和 int8 量化的优势
3. ESP-IDF 方式的完整集成流程（目录结构、CMake 配置、推理代码）
4. Arduino 方式的简化集成流程
5. 设备端测试和置信度分数的解读
6. 常见部署问题的排查方法

**下一步：** 在 [Part 5：构建实际应用](Part5_构建实际应用.md) 中，我们将基于手势识别模型，构建 3 个完整的实际应用项目。

---

*SenseCore TinyML 教程 | Part 4/5 | 最后更新：2026-03*
