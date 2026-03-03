# SenseCore 固件 API 参考

> SenseCore 固件基于 ESP-IDF 框架开发，提供以下核心 API 模块。

---

## 目录

1. [ICM-42688 驱动 API](#icm-42688-驱动-api)
2. [WS2812B 驱动 API](#ws2812b-驱动-api)
3. [Edge Impulse 集成 API](#edge-impulse-集成-api)
4. [应用模式 API](#应用模式-api)
5. [配置定义和构建选项](#配置定义和构建选项)

---

## ICM-42688 驱动 API

头文件：`#include "icm42688.h"`

### 数据结构

```c
/**
 * @brief IMU 原始数据结构
 */
typedef struct {
    int16_t accel_x;    /**< 加速度计 X 轴原始值 */
    int16_t accel_y;    /**< 加速度计 Y 轴原始值 */
    int16_t accel_z;    /**< 加速度计 Z 轴原始值 */
    int16_t gyro_x;     /**< 陀螺仪 X 轴原始值 */
    int16_t gyro_y;     /**< 陀螺仪 Y 轴原始值 */
    int16_t gyro_z;     /**< 陀螺仪 Z 轴原始值 */
    int16_t temperature;/**< 温度原始值 */
} icm42688_raw_data_t;

/**
 * @brief IMU 浮点数据结构 (物理单位)
 */
typedef struct {
    float accel_x;      /**< 加速度计 X 轴 (g) */
    float accel_y;      /**< 加速度计 Y 轴 (g) */
    float accel_z;      /**< 加速度计 Z 轴 (g) */
    float gyro_x;       /**< 陀螺仪 X 轴 (dps) */
    float gyro_y;       /**< 陀螺仪 Y 轴 (dps) */
    float gyro_z;       /**< 陀螺仪 Z 轴 (dps) */
    float temperature;  /**< 温度 (°C) */
} icm42688_data_t;

/**
 * @brief ICM-42688 配置结构
 */
typedef struct {
    icm42688_accel_range_t  accel_range;  /**< 加速度计量程 */
    icm42688_gyro_range_t   gyro_range;   /**< 陀螺仪量程 */
    icm42688_odr_t          accel_odr;    /**< 加速度计输出速率 */
    icm42688_odr_t          gyro_odr;     /**< 陀螺仪输出速率 */
    bool                    fifo_enable;  /**< 是否启用 FIFO */
    uint16_t                fifo_watermark; /**< FIFO 水印值 */
} icm42688_config_t;
```

### 枚举类型

```c
/**
 * @brief 加速度计量程
 */
typedef enum {
    ICM42688_ACCEL_RANGE_2G  = 0x03,  /**< ±2g  (灵敏度: 16384 LSB/g) */
    ICM42688_ACCEL_RANGE_4G  = 0x02,  /**< ±4g  (灵敏度: 8192 LSB/g) */
    ICM42688_ACCEL_RANGE_8G  = 0x01,  /**< ±8g  (灵敏度: 4096 LSB/g) */
    ICM42688_ACCEL_RANGE_16G = 0x00,  /**< ±16g (灵敏度: 2048 LSB/g) */
} icm42688_accel_range_t;

/**
 * @brief 陀螺仪量程
 */
typedef enum {
    ICM42688_GYRO_RANGE_15_625DPS = 0x07,  /**< ±15.625 dps */
    ICM42688_GYRO_RANGE_31_25DPS  = 0x06,  /**< ±31.25 dps */
    ICM42688_GYRO_RANGE_62_5DPS   = 0x05,  /**< ±62.5 dps */
    ICM42688_GYRO_RANGE_125DPS    = 0x04,  /**< ±125 dps */
    ICM42688_GYRO_RANGE_250DPS    = 0x03,  /**< ±250 dps */
    ICM42688_GYRO_RANGE_500DPS    = 0x02,  /**< ±500 dps */
    ICM42688_GYRO_RANGE_1000DPS   = 0x01,  /**< ±1000 dps */
    ICM42688_GYRO_RANGE_2000DPS   = 0x00,  /**< ±2000 dps */
} icm42688_gyro_range_t;

/**
 * @brief 输出数据速率 (ODR)
 */
typedef enum {
    ICM42688_ODR_32KHZ  = 0x01,  /**< 32 kHz */
    ICM42688_ODR_16KHZ  = 0x02,  /**< 16 kHz */
    ICM42688_ODR_8KHZ   = 0x03,  /**< 8 kHz */
    ICM42688_ODR_4KHZ   = 0x04,  /**< 4 kHz */
    ICM42688_ODR_2KHZ   = 0x05,  /**< 2 kHz */
    ICM42688_ODR_1KHZ   = 0x06,  /**< 1 kHz (推荐: 振动分析) */
    ICM42688_ODR_200HZ  = 0x07,  /**< 200 Hz (推荐: 手势识别) */
    ICM42688_ODR_100HZ  = 0x08,  /**< 100 Hz */
    ICM42688_ODR_50HZ   = 0x09,  /**< 50 Hz */
    ICM42688_ODR_25HZ   = 0x0A,  /**< 25 Hz */
    ICM42688_ODR_12_5HZ = 0x0B,  /**< 12.5 Hz (低功耗) */
} icm42688_odr_t;

/**
 * @brief FIFO 模式
 */
typedef enum {
    ICM42688_FIFO_BYPASS     = 0x00,  /**< 旁路模式 (FIFO 禁用) */
    ICM42688_FIFO_STREAM     = 0x01,  /**< 流模式 (满后覆盖旧数据) */
    ICM42688_FIFO_STOP_FULL  = 0x02,  /**< 停止模式 (满后停止写入) */
} icm42688_fifo_mode_t;
```

### 初始化和配置函数

```c
/**
 * @brief 初始化 ICM-42688 传感器
 *
 * 执行软复位，验证 WHO_AM_I 寄存器，配置 SPI 总线。
 *
 * @param config  指向配置结构的指针，NULL 使用默认配置
 * @return
 *   - ESP_OK: 成功
 *   - ESP_ERR_NOT_FOUND: 未检测到传感器 (WHO_AM_I 不匹配)
 *   - ESP_ERR_INVALID_STATE: SPI 总线初始化失败
 */
esp_err_t icm42688_init(const icm42688_config_t *config);

/**
 * @brief 设置加速度计量程
 *
 * @param range  加速度计量程枚举值
 * @return ESP_OK 成功, 或错误码
 */
esp_err_t icm42688_set_accel_range(icm42688_accel_range_t range);

/**
 * @brief 设置陀螺仪量程
 *
 * @param range  陀螺仪量程枚举值
 * @return ESP_OK 成功, 或错误码
 */
esp_err_t icm42688_set_gyro_range(icm42688_gyro_range_t range);

/**
 * @brief 设置加速度计输出数据速率
 *
 * @param odr  输出数据速率枚举值
 * @return ESP_OK 成功, 或错误码
 */
esp_err_t icm42688_set_accel_odr(icm42688_odr_t odr);

/**
 * @brief 设置陀螺仪输出数据速率
 *
 * @param odr  输出数据速率枚举值
 * @return ESP_OK 成功, 或错误码
 */
esp_err_t icm42688_set_gyro_odr(icm42688_odr_t odr);
```

### 数据读取函数

```c
/**
 * @brief 读取原始 IMU 数据 (6 轴 + 温度)
 *
 * 直接从寄存器读取，适合低延迟场景。
 *
 * @param[out] raw  指向原始数据结构的指针
 * @return ESP_OK 成功, 或错误码
 */
esp_err_t icm42688_read_raw(icm42688_raw_data_t *raw);

/**
 * @brief 读取转换后的 IMU 数据 (物理单位)
 *
 * 自动将原始值转换为 g (加速度) 和 dps (角速度)。
 *
 * @param[out] data  指向浮点数据结构的指针
 * @return ESP_OK 成功, 或错误码
 */
esp_err_t icm42688_read_data(icm42688_data_t *data);

/**
 * @brief 读取温度 (°C)
 *
 * @param[out] temp_c  温度值指针
 * @return ESP_OK 成功, 或错误码
 */
esp_err_t icm42688_read_temperature(float *temp_c);
```

### FIFO 操作函数

```c
/**
 * @brief 启用 FIFO
 *
 * @param mode      FIFO 模式
 * @param watermark FIFO 水印值 (字节, 最大 2048)
 * @return ESP_OK 成功, 或错误码
 */
esp_err_t icm42688_fifo_enable(icm42688_fifo_mode_t mode,
                                uint16_t watermark);

/**
 * @brief 读取 FIFO 中的数据
 *
 * @param[out] buffer     输出缓冲区 (float 数组, 交错排列: aX,aY,aZ,gX,gY,gZ,...)
 * @param      max_samples 最大读取样本数
 * @return 实际读取的样本数, 或负数表示错误
 */
int icm42688_fifo_read(float *buffer, int max_samples);

/**
 * @brief 获取 FIFO 中当前的样本数
 *
 * @return FIFO 中的样本数
 */
uint16_t icm42688_fifo_count(void);

/**
 * @brief 清空 FIFO
 *
 * @return ESP_OK 成功, 或错误码
 */
esp_err_t icm42688_fifo_reset(void);
```

### 中断配置函数

```c
/**
 * @brief 中断回调函数类型
 */
typedef void (*icm42688_int_callback_t)(void *arg);

/**
 * @brief 配置 INT1 中断
 *
 * @param callback  中断回调函数
 * @param arg       回调函数参数
 * @param source    中断源 (数据就绪、FIFO 水印等)
 * @return ESP_OK 成功, 或错误码
 */
esp_err_t icm42688_config_interrupt(icm42688_int_callback_t callback,
                                     void *arg,
                                     uint8_t source);

/** 中断源定义 */
#define ICM42688_INT_DATA_READY    (1 << 0)  /**< 新数据就绪 */
#define ICM42688_INT_FIFO_WM       (1 << 2)  /**< FIFO 达到水印 */
#define ICM42688_INT_FIFO_FULL     (1 << 1)  /**< FIFO 满 */
```

### 电源管理函数

```c
/**
 * @brief 设置电源模式
 *
 * @param accel_mode  加速度计模式 (0=关闭, 1=低功耗, 2=低噪声)
 * @param gyro_mode   陀螺仪模式 (0=关闭, 1=待机, 2=低噪声)
 * @return ESP_OK 成功, 或错误码
 */
esp_err_t icm42688_set_power_mode(uint8_t accel_mode, uint8_t gyro_mode);

/**
 * @brief 软复位传感器
 *
 * 所有寄存器恢复默认值，需要等待 1ms 后重新配置。
 *
 * @return ESP_OK 成功, 或错误码
 */
esp_err_t icm42688_soft_reset(void);
```

### 使用示例

```c
#include "icm42688.h"

void imu_example(void) {
    // 使用默认配置初始化
    icm42688_config_t cfg = {
        .accel_range = ICM42688_ACCEL_RANGE_4G,
        .gyro_range  = ICM42688_GYRO_RANGE_500DPS,
        .accel_odr   = ICM42688_ODR_200HZ,
        .gyro_odr    = ICM42688_ODR_200HZ,
        .fifo_enable = false,
    };

    esp_err_t ret = icm42688_init(&cfg);
    if (ret != ESP_OK) {
        printf("IMU init failed: %s\n", esp_err_to_name(ret));
        return;
    }

    // 连续读取数据
    while (1) {
        icm42688_data_t data;
        icm42688_read_data(&data);

        printf("aX=%.3f aY=%.3f aZ=%.3f gX=%.1f gY=%.1f gZ=%.1f T=%.1f\n",
               data.accel_x, data.accel_y, data.accel_z,
               data.gyro_x, data.gyro_y, data.gyro_z,
               data.temperature);

        vTaskDelay(pdMS_TO_TICKS(5));  // 200Hz
    }
}
```

---

## WS2812B 驱动 API

头文件：`#include "ws2812b.h"`

### 数据结构

```c
/**
 * @brief RGB 颜色结构
 */
typedef struct {
    uint8_t r;  /**< 红色分量 (0-255) */
    uint8_t g;  /**< 绿色分量 (0-255) */
    uint8_t b;  /**< 蓝色分量 (0-255) */
} ws2812b_color_t;

/**
 * @brief 呼吸灯配置
 */
typedef struct {
    ws2812b_color_t color;    /**< 呼吸灯颜色 */
    uint16_t period_ms;       /**< 呼吸周期 (毫秒) */
    uint8_t min_brightness;   /**< 最低亮度 (0-255) */
    uint8_t max_brightness;   /**< 最高亮度 (0-255) */
} ws2812b_breathe_config_t;
```

### 初始化和基本操作

```c
/**
 * @brief 初始化 WS2812B LED 驱动
 *
 * 使用 RMT 外设驱动 WS2812B 协议。
 *
 * @return ESP_OK 成功, 或错误码
 */
esp_err_t ws2812b_init(void);

/**
 * @brief 设置 LED 颜色 (立即生效)
 *
 * @param r  红色分量 (0-255)
 * @param g  绿色分量 (0-255)
 * @param b  蓝色分量 (0-255)
 * @return ESP_OK 成功, 或错误码
 */
esp_err_t ws2812b_set_color(uint8_t r, uint8_t g, uint8_t b);

/**
 * @brief 设置 LED 颜色 (使用颜色结构)
 *
 * @param color  颜色结构指针
 * @return ESP_OK 成功, 或错误码
 */
esp_err_t ws2812b_set_color_struct(const ws2812b_color_t *color);

/**
 * @brief 关闭 LED
 *
 * @return ESP_OK 成功, 或错误码
 */
esp_err_t ws2812b_off(void);

/**
 * @brief 设置 LED 亮度 (全局缩放)
 *
 * @param brightness  亮度 (0-255, 255=最亮)
 * @return ESP_OK 成功, 或错误码
 */
esp_err_t ws2812b_set_brightness(uint8_t brightness);
```

### 动画效果函数

```c
/**
 * @brief 启动呼吸灯效果 (异步, 后台 FreeRTOS 任务)
 *
 * @param config  呼吸灯配置指针
 * @return ESP_OK 成功, 或错误码
 */
esp_err_t ws2812b_breathe_start(const ws2812b_breathe_config_t *config);

/**
 * @brief 停止呼吸灯效果
 *
 * @return ESP_OK 成功, 或错误码
 */
esp_err_t ws2812b_breathe_stop(void);

/**
 * @brief 闪烁 LED
 *
 * 阻塞函数, 闪烁指定次数后返回。
 *
 * @param color    闪烁颜色
 * @param count    闪烁次数
 * @param on_ms    点亮时长 (毫秒)
 * @param off_ms   熄灭时长 (毫秒)
 * @return ESP_OK 成功, 或错误码
 */
esp_err_t ws2812b_blink(ws2812b_color_t color, int count,
                         uint16_t on_ms, uint16_t off_ms);

/**
 * @brief 颜色渐变过渡
 *
 * 从当前颜色平滑过渡到目标颜色。
 *
 * @param target_color  目标颜色
 * @param duration_ms   过渡时长 (毫秒)
 * @return ESP_OK 成功, 或错误码
 */
esp_err_t ws2812b_fade_to(ws2812b_color_t target_color,
                           uint16_t duration_ms);
```

### 预定义颜色

```c
/** 预定义颜色常量 */
#define WS2812B_COLOR_RED       ((ws2812b_color_t){255, 0,   0})
#define WS2812B_COLOR_GREEN     ((ws2812b_color_t){0,   255, 0})
#define WS2812B_COLOR_BLUE      ((ws2812b_color_t){0,   0,   255})
#define WS2812B_COLOR_YELLOW    ((ws2812b_color_t){255, 255, 0})
#define WS2812B_COLOR_PURPLE    ((ws2812b_color_t){128, 0,   255})
#define WS2812B_COLOR_CYAN      ((ws2812b_color_t){0,   255, 255})
#define WS2812B_COLOR_WHITE     ((ws2812b_color_t){255, 255, 255})
#define WS2812B_COLOR_ORANGE    ((ws2812b_color_t){255, 128, 0})
#define WS2812B_COLOR_OFF       ((ws2812b_color_t){0,   0,   0})
```

### 使用示例

```c
#include "ws2812b.h"

void led_example(void) {
    ws2812b_init();

    // 设置为红色
    ws2812b_set_color(255, 0, 0);
    vTaskDelay(pdMS_TO_TICKS(1000));

    // 蓝色呼吸灯
    ws2812b_breathe_config_t breathe = {
        .color = WS2812B_COLOR_BLUE,
        .period_ms = 2000,
        .min_brightness = 10,
        .max_brightness = 200,
    };
    ws2812b_breathe_start(&breathe);
    vTaskDelay(pdMS_TO_TICKS(5000));
    ws2812b_breathe_stop();

    // 绿色闪烁 3 次
    ws2812b_blink(WS2812B_COLOR_GREEN, 3, 200, 200);
}
```

---

## Edge Impulse 集成 API

头文件：`#include "ei_inference.h"`

### 数据结构

```c
/**
 * @brief 推理结果结构
 */
typedef struct {
    const char *label;    /**< 分类标签名称 */
    float confidence;     /**< 置信度 (0.0 ~ 1.0) */
} ei_classification_t;

/**
 * @brief 推理完整结果
 */
typedef struct {
    ei_classification_t *classifications;  /**< 分类结果数组 */
    int num_classes;                       /**< 类别数量 */
    float anomaly_score;                   /**< 异常分数 (仅异常检测模型) */
    int dsp_time_ms;                       /**< DSP 特征提取耗时 (ms) */
    int classification_time_ms;            /**< 分类推理耗时 (ms) */
} ei_result_t;

/**
 * @brief 推理回调函数类型
 *
 * 当推理完成时调用此回调。
 *
 * @param result  推理结果指针 (在回调返回后失效, 如需保留请拷贝)
 * @param arg     用户参数
 */
typedef void (*ei_inference_callback_t)(const ei_result_t *result, void *arg);
```

### 初始化和配置

```c
/**
 * @brief 初始化 Edge Impulse 推理引擎
 *
 * 加载模型, 分配推理所需内存 (Arena)。
 *
 * @return ESP_OK 成功, 或错误码
 */
esp_err_t ei_inference_init(void);

/**
 * @brief 注册推理结果回调
 *
 * @param callback  回调函数
 * @param arg       用户参数
 * @return ESP_OK 成功, 或错误码
 */
esp_err_t ei_inference_set_callback(ei_inference_callback_t callback,
                                     void *arg);

/**
 * @brief 设置最低置信度阈值
 *
 * 低于此阈值的结果不会触发回调中的动作。
 *
 * @param threshold  置信度阈值 (0.0 ~ 1.0, 默认 0.8)
 * @return ESP_OK 成功, 或错误码
 */
esp_err_t ei_inference_set_threshold(float threshold);
```

### 推理控制

```c
/**
 * @brief 启动连续推理 (创建后台任务)
 *
 * 自动从 IMU 采集数据并执行推理, 结果通过回调返回。
 *
 * @return ESP_OK 成功, 或错误码
 */
esp_err_t ei_inference_start(void);

/**
 * @brief 停止连续推理
 *
 * @return ESP_OK 成功, 或错误码
 */
esp_err_t ei_inference_stop(void);

/**
 * @brief 执行单次推理
 *
 * 使用提供的数据缓冲区执行一次推理。
 *
 * @param data        输入数据缓冲区 (float 数组)
 * @param data_len    数据长度 (应等于 EI_CLASSIFIER_DSP_INPUT_FRAME_SIZE)
 * @param[out] result 推理结果指针
 * @return ESP_OK 成功, 或错误码
 */
esp_err_t ei_inference_classify(const float *data, size_t data_len,
                                 ei_result_t *result);

/**
 * @brief 获取模型信息
 *
 * @param[out] num_classes      类别数量
 * @param[out] input_size       输入特征数量
 * @param[out] arena_size_bytes Arena 内存大小
 */
void ei_inference_get_model_info(int *num_classes,
                                  int *input_size,
                                  int *arena_size_bytes);
```

### 使用示例

```c
#include "ei_inference.h"
#include "icm42688.h"
#include "ws2812b.h"

// 推理回调
void on_inference_result(const ei_result_t *result, void *arg) {
    // 查找最高置信度
    float max_val = 0;
    const char *max_label = NULL;
    for (int i = 0; i < result->num_classes; i++) {
        if (result->classifications[i].confidence > max_val) {
            max_val = result->classifications[i].confidence;
            max_label = result->classifications[i].label;
        }
    }

    if (max_val > 0.8f) {
        printf("[Gesture] %s (%.0f%%)\n", max_label, max_val * 100);
    }
}

void app_main(void) {
    icm42688_init(NULL);
    ws2812b_init();
    ei_inference_init();

    ei_inference_set_callback(on_inference_result, NULL);
    ei_inference_set_threshold(0.8f);
    ei_inference_start();  // 启动后台连续推理
}
```

---

## 应用模式 API

头文件：`#include "app_mode.h"`

SenseCore 支持多种应用模式，通过用户按键切换。

### 枚举类型

```c
/**
 * @brief 应用模式
 */
typedef enum {
    APP_MODE_INFERENCE      = 0,  /**< 推理模式 (默认, LED 蓝色呼吸) */
    APP_MODE_DATA_COLLECT   = 1,  /**< 数据采集模式 (LED 黄色常亮) */
    APP_MODE_RAW_STREAM     = 2,  /**< 原始数据流模式 (LED 白色) */
    APP_MODE_BLE_HID        = 3,  /**< BLE HID 模式 (LED 青色) */
    APP_MODE_WIFI_STREAM    = 4,  /**< WiFi 流模式 (LED 品红) */
    APP_MODE_DEEP_SLEEP     = 5,  /**< 深度睡眠模式 (LED 熄灭) */
} app_mode_t;
```

### 模式管理函数

```c
/**
 * @brief 初始化应用模式管理器
 *
 * 注册按键回调, 从 NVS 恢复上次模式。
 *
 * @return ESP_OK 成功, 或错误码
 */
esp_err_t app_mode_init(void);

/**
 * @brief 获取当前模式
 *
 * @return 当前应用模式
 */
app_mode_t app_mode_get(void);

/**
 * @brief 设置应用模式
 *
 * 切换模式并执行相应的初始化/清理操作。
 *
 * @param mode  目标模式
 * @return ESP_OK 成功, 或错误码
 */
esp_err_t app_mode_set(app_mode_t mode);

/**
 * @brief 注册模式切换回调
 *
 * 模式切换时调用此回调。
 *
 * @param callback  回调函数 (参数: 旧模式, 新模式, 用户参数)
 * @param arg       用户参数
 * @return ESP_OK 成功, 或错误码
 */
typedef void (*app_mode_change_cb_t)(app_mode_t old_mode,
                                      app_mode_t new_mode,
                                      void *arg);
esp_err_t app_mode_register_callback(app_mode_change_cb_t callback,
                                      void *arg);
```

### 按键操作定义

```
按键操作:
  短按 USER (< 500ms)     → 在当前模式下触发用户动作
  长按 USER (3 秒)         → 切换到下一个模式
  双击 USER (间隔 < 300ms) → 切换到上一个模式
  长按 USER (10 秒)        → 恢复出厂设置
```

---

## 配置定义和构建选项

头文件：`#include "sensecore_config.h"`

### 引脚定义

```c
/** SPI 引脚 (IMU) */
#define SENSECORE_PIN_IMU_SCK     35
#define SENSECORE_PIN_IMU_MOSI    36
#define SENSECORE_PIN_IMU_MISO    37
#define SENSECORE_PIN_IMU_CS      38
#define SENSECORE_PIN_IMU_INT1    39
#define SENSECORE_PIN_IMU_INT2    40

/** I2C 引脚 (Qwiic) */
#define SENSECORE_PIN_I2C_SDA     6
#define SENSECORE_PIN_I2C_SCL     7

/** LED 引脚 */
#define SENSECORE_PIN_LED         48

/** 用户按键引脚 */
#define SENSECORE_PIN_USER_BTN    0

/** Feather SPI 引脚 */
#define SENSECORE_PIN_SPI_MISO    41
#define SENSECORE_PIN_SPI_MOSI    42
```

### 默认配置

```c
/** IMU 默认配置 */
#define SENSECORE_DEFAULT_ACCEL_RANGE    ICM42688_ACCEL_RANGE_4G
#define SENSECORE_DEFAULT_GYRO_RANGE     ICM42688_GYRO_RANGE_500DPS
#define SENSECORE_DEFAULT_ODR            ICM42688_ODR_200HZ

/** 推理默认配置 */
#define SENSECORE_DEFAULT_CONFIDENCE_THRESHOLD  0.8f
#define SENSECORE_DEFAULT_INFERENCE_INTERVAL_MS 200

/** LED 默认配置 */
#define SENSECORE_DEFAULT_LED_BRIGHTNESS  128
#define SENSECORE_DEFAULT_BREATHE_PERIOD  2000

/** 串口配置 */
#define SENSECORE_UART_BAUD_RATE  115200
```

### Kconfig 构建选项 (sdkconfig)

在 `menuconfig` 中可配置以下选项：

```
SenseCore Configuration
├── IMU Settings
│   ├── (200) Default ODR (Hz)
│   ├── (4) Default Accel Range (g)
│   └── (500) Default Gyro Range (dps)
├── Edge Impulse
│   ├── [*] Enable Edge Impulse inference
│   ├── (0.8) Default confidence threshold
│   └── [*] Enable ESP-NN optimization
├── Connectivity
│   ├── [*] Enable WiFi
│   ├── [*] Enable BLE
│   └── [ ] Enable BLE HID
├── Power Management
│   ├── [*] Enable deep sleep
│   └── (300) Sleep timeout (seconds)
└── Debug
    ├── [*] Enable verbose logging
    └── [*] Enable performance profiling
```

### 构建命令参考

```bash
# 标准构建
idf.py build

# 打开配置菜单
idf.py menuconfig

# 清理并重新构建
idf.py fullclean && idf.py build

# 烧录
idf.py -p COM3 flash

# 烧录并监视
idf.py -p COM3 flash monitor

# 仅监视
idf.py -p COM3 monitor

# 擦除 Flash
idf.py -p COM3 erase-flash
```

---

*SenseCore 固件 API 参考 | 版本 1.0 | 最后更新：2026-03*
