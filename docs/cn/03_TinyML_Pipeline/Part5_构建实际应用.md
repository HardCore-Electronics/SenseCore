# Part 5：构建实际应用

> TinyML 流水线系列教程 — 第 5 部分
> 从手势识别到真实世界的应用。

---

## 概述

在前 4 部分中，我们完成了从理解 IMU 数据到部署模型的完整流程。现在，让我们用学到的技能构建 3 个完整的实际应用项目：

| 项目 | 难度 | 应用场景 | 关键技术 |
|------|------|----------|----------|
| **A: BLE 手势遥控器** | 中等 | 消费电子 | BLE HID, 手势识别 |
| **B: 健身活动分类器** | 中等 | 运动健康 | 新模型训练, 数据记录 |
| **C: 工业振动监测器** | 进阶 | 工业物联网 | 高频采样, 异常检测, MQTT |

---

## 项目 A：BLE 手势遥控器

将手势映射为蓝牙键盘事件，实现无接触控制演示文稿、媒体播放器和游戏。

### 功能概述

```
手势 → 推理 → BLE HID 键盘事件

  挥手 (wave)   → 右箭头键 (→)  → PPT 下一页
  画圈 (circle) → 左箭头键 (←)  → PPT 上一页
  出拳 (punch)  → 空格键        → 媒体播放/暂停
```

### 原理说明

SenseCore 通过 BLE 5.0 模拟 HID (Human Interface Device) 键盘。电脑或手机连接后，SenseCore 发送的按键事件和真实键盘完全一样。

```
系统架构:

  ┌──────────────┐         ┌─────────────┐
  │  SenseCore   │   BLE   │  电脑/手机   │
  │              │ ◄─────► │             │
  │  IMU → 推理  │   HID   │  PPT/音乐   │
  │  → BLE HID  │  键盘   │  /游戏      │
  └──────────────┘         └─────────────┘
```

### 代码实现

```c
#include "esp_hidd_prf_api.h"
#include "esp_bt.h"
#include "esp_gap_ble_api.h"
#include "esp_gatts_api.h"
#include "esp_bt_main.h"
#include "edge-impulse-sdk/classifier/ei_run_classifier.h"
#include "icm42688.h"

// BLE HID 键码定义
#define HID_KEY_RIGHT_ARROW  0x4F
#define HID_KEY_LEFT_ARROW   0x50
#define HID_KEY_SPACEBAR     0x2C

// BLE 连接状态
static bool ble_connected = false;
static uint16_t hid_conn_id = 0;

// 手势到按键的映射
typedef struct {
    const char *gesture;
    uint8_t keycode;
    const char *description;
} gesture_key_map_t;

static const gesture_key_map_t key_map[] = {
    {"wave",   HID_KEY_RIGHT_ARROW, "Next slide"},
    {"circle", HID_KEY_LEFT_ARROW,  "Previous slide"},
    {"punch",  HID_KEY_SPACEBAR,    "Play/Pause"},
};

// 发送 HID 按键事件
static void send_key_event(uint8_t keycode) {
    if (!ble_connected) return;

    // 按下
    uint8_t key_report[8] = {0};
    key_report[2] = keycode;
    esp_hidd_send_keyboard_value(hid_conn_id, 0, key_report, 8);

    vTaskDelay(pdMS_TO_TICKS(50));

    // 释放
    memset(key_report, 0, sizeof(key_report));
    esp_hidd_send_keyboard_value(hid_conn_id, 0, key_report, 8);
}

// 推理结果处理
static void on_gesture_detected(const char *label, float confidence) {
    for (int i = 0; i < sizeof(key_map) / sizeof(key_map[0]); i++) {
        if (strcmp(label, key_map[i].gesture) == 0) {
            printf("[BLE] Gesture '%s' (%.0f%%) -> %s\n",
                   label, confidence * 100, key_map[i].description);
            send_key_event(key_map[i].keycode);

            // 防抖: 发送按键后暂停推理 500ms
            vTaskDelay(pdMS_TO_TICKS(500));
            break;
        }
    }
}

// 主推理循环
void gesture_remote_task(void *arg) {
    signal_t signal;
    ei_impulse_result_t result;

    while (1) {
        // ... (数据采集和缓冲区管理, 与 Part 4 相同) ...

        EI_IMPULSE_ERROR err = run_classifier(&signal, &result, false);
        if (err != EI_IMPULSE_OK) continue;

        // 查找最高置信度
        float max_val = 0;
        int max_idx = -1;
        for (size_t i = 0; i < EI_CLASSIFIER_LABEL_COUNT; i++) {
            if (result.classification[i].value > max_val) {
                max_val = result.classification[i].value;
                max_idx = i;
            }
        }

        // 置信度超过阈值时触发
        if (max_val > 0.85f &&
            strcmp(result.classification[max_idx].label, "idle") != 0) {
            on_gesture_detected(
                result.classification[max_idx].label, max_val);
        }

        vTaskDelay(pdMS_TO_TICKS(5));
    }
}
```

### BLE 初始化和配对

```c
void ble_hid_init(void) {
    // 初始化 BLE 控制器
    esp_bt_controller_config_t bt_cfg =
        BT_CONTROLLER_INIT_CONFIG_DEFAULT();
    esp_bt_controller_init(&bt_cfg);
    esp_bt_controller_enable(ESP_BT_MODE_BLE);

    // 初始化 Bluedroid 协议栈
    esp_bluedroid_init();
    esp_bluedroid_enable();

    // 注册 HID 设备
    esp_hidd_profile_init();

    // 设置设备名称 (配对时显示)
    esp_ble_gap_set_device_name("SenseCore Remote");

    // 开始广播
    esp_ble_gap_start_advertising(&adv_params);

    printf("[BLE] HID keyboard initialized\n");
    printf("[BLE] Device name: SenseCore Remote\n");
    printf("[BLE] Waiting for connection...\n");
}
```

### 使用方法

1. 烧录固件后，SenseCore LED 显示蓝色闪烁（等待 BLE 连接）。
2. 在电脑/手机的蓝牙设置中，搜索并连接 `SenseCore Remote`。
3. 连接成功后，LED 变为蓝色常亮。
4. 打开 PPT 或媒体播放器，做手势即可控制。

### 扩展：控制游戏

修改按键映射即可控制游戏：

```c
// 游戏模式映射
static const gesture_key_map_t game_map[] = {
    {"wave",   HID_KEY_A,         "Move left"},
    {"circle", HID_KEY_D,         "Move right"},
    {"punch",  HID_KEY_SPACEBAR,  "Jump/Attack"},
};
```

---

## 项目 B：健身活动分类器

训练一个新模型来区分坐、走、跑、骑车四种活动，并记录运动数据。

### 功能概述

```
活动分类 + 数据记录:

  ┌──────────────┐    ┌──────────────┐
  │  SenseCore   │    │   输出        │
  │              │    │              │
  │  IMU 数据    │    │  ● LED 颜色  │
  │      ↓       │ →  │  ● 串口输出  │
  │  活动分类    │    │  ● WiFi 上传  │
  │      ↓       │    │              │
  │  数据记录    │    │              │
  └──────────────┘    └──────────────┘
```

### 步骤 1：采集新数据

需要采集 4 种活动的数据：

| 活动 | 标签 | 采集方式 | 佩戴位置 |
|------|------|----------|----------|
| 坐 (sitting) | `sitting` | 正常坐姿，偶尔动作 | 手腕或口袋 |
| 走 (walking) | `walking` | 正常步速走路 | 手腕或口袋 |
| 跑 (running) | `running` | 慢跑/快跑 | 手腕或口袋 |
| 骑车 (cycling) | `cycling` | 骑自行车 | 手腕 |

> **重要：** 确保 SenseCore 的佩戴位置在所有采集中保持一致。
> 推荐使用腕带或放入口袋。

```
各活动的典型 IMU 数据特征:

  坐 (sitting):     走 (walking):      跑 (running):      骑车 (cycling):
  aZ: ────────      aZ: ╱╲╱╲╱╲        aZ: ╱╲╱╲╱╲╱╲      aZ: ～～～～
  aX: ────────      aX: ∼∼∼∼∼∼        aX: ╱╲╱╲╱╲╱╲      aX: ╱╲╱╲╱╲
  幅度: 极小         幅度: 中等          幅度: 大            幅度: 中等
  频率: 无           频率: ~2Hz         频率: ~3Hz          频率: ~1.5Hz
```

每种活动采集 3-5 分钟数据，使用与 Part 2 相同的 Edge Impulse 流程。

### 步骤 2：训练新模型

在 Edge Impulse Studio 中创建新项目 `SenseCore Fitness Tracker`，配置与 Part 3 类似：

```python
# 健身分类器模型 (可以稍大一些)
model = Sequential()
model.add(Dense(30, activation='relu',
                input_shape=(input_length,)))
model.add(Dropout(0.15))
model.add(Dense(20, activation='relu'))
model.add(Dropout(0.15))
model.add(Dense(classes, activation='softmax'))
```

### 步骤 3：LED 显示活动状态

```c
// 活动 → LED 颜色映射
typedef struct {
    const char *activity;
    uint8_t r, g, b;
} activity_color_t;

static const activity_color_t colors[] = {
    {"sitting",  0,   0,   128},  // 暗蓝色
    {"walking",  0,   255, 0},    // 绿色
    {"running",  255, 128, 0},    // 橙色
    {"cycling",  0,   255, 255},  // 青色
};

void update_activity_display(const char *activity, float confidence) {
    for (int i = 0; i < 4; i++) {
        if (strcmp(activity, colors[i].activity) == 0) {
            ws2812b_set_color(colors[i].r, colors[i].g, colors[i].b);
            break;
        }
    }

    // 串口输出
    printf("[Activity] %s (%.0f%%)\n", activity, confidence * 100);
}
```

### 步骤 4：通过 WiFi 发送数据

```c
#include "esp_http_client.h"
#include "cJSON.h"

// 活动统计
typedef struct {
    uint32_t sitting_seconds;
    uint32_t walking_seconds;
    uint32_t running_seconds;
    uint32_t cycling_seconds;
    uint32_t total_steps;      // 通过峰值检测估算
    float    calories;         // 通过 MET 值估算
} fitness_stats_t;

static fitness_stats_t stats = {0};

// 定时上传统计数据 (每 5 分钟)
void upload_stats_task(void *arg) {
    while (1) {
        vTaskDelay(pdMS_TO_TICKS(300000));  // 5 分钟

        cJSON *json = cJSON_CreateObject();
        cJSON_AddNumberToObject(json, "sitting", stats.sitting_seconds);
        cJSON_AddNumberToObject(json, "walking", stats.walking_seconds);
        cJSON_AddNumberToObject(json, "running", stats.running_seconds);
        cJSON_AddNumberToObject(json, "cycling", stats.cycling_seconds);
        cJSON_AddNumberToObject(json, "steps",   stats.total_steps);
        cJSON_AddNumberToObject(json, "calories", stats.calories);

        char *payload = cJSON_PrintUnformatted(json);

        esp_http_client_config_t config = {
            .url = "https://your-server.com/api/fitness",
            .method = HTTP_METHOD_POST,
        };
        esp_http_client_handle_t client = esp_http_client_init(&config);
        esp_http_client_set_header(client, "Content-Type",
                                   "application/json");
        esp_http_client_set_post_field(client, payload, strlen(payload));
        esp_http_client_perform(client);
        esp_http_client_cleanup(client);

        cJSON_free(payload);
        cJSON_Delete(json);

        printf("[WiFi] Stats uploaded successfully\n");
    }
}
```

### 卡路里估算

使用 MET (Metabolic Equivalent of Task) 值进行估算：

```c
// MET 值 (代谢当量)
static const float met_values[] = {
    1.3f,   // sitting
    3.5f,   // walking
    8.0f,   // running
    6.0f,   // cycling
};

// 卡路里计算: calories = MET × 体重(kg) × 时间(小时)
float calculate_calories(const char *activity, float duration_hours,
                         float weight_kg) {
    float met = 1.0f;
    if (strcmp(activity, "sitting") == 0) met = 1.3f;
    else if (strcmp(activity, "walking") == 0) met = 3.5f;
    else if (strcmp(activity, "running") == 0) met = 8.0f;
    else if (strcmp(activity, "cycling") == 0) met = 6.0f;

    return met * weight_kg * duration_hours;
}
```

---

## 项目 C：工业振动监测器

将 SenseCore 安装在机械设备上，使用高频采样和异常检测来监控设备健康状态。

### 功能概述

```
工业振动监测系统架构:

  ┌──────────────┐     WiFi/MQTT     ┌──────────────┐
  │  SenseCore   │ ─────────────────→│  MQTT Broker  │
  │  (设备端)     │                   │  (云端)       │
  │              │                   └──────┬───────┘
  │  IMU 1kHz+   │                          │
  │  异常检测     │                   ┌──────┴───────┐
  │  本地报警     │                   │  Dashboard   │
  └──────────────┘                   │  (Grafana)   │
       │                             └──────────────┘
       │
   安装在电机/泵/风扇上
```

### 步骤 1：高频采样配置

工业振动分析通常需要更高的采样率：

```c
// 工业振动监测配置
#define VIBRATION_ODR          1000    // 1kHz 采样率
#define VIBRATION_ACCEL_RANGE  16      // ±16g (工业振动可能很强)
#define VIBRATION_WINDOW_MS    2000    // 2 秒窗口
#define VIBRATION_SAMPLES      (VIBRATION_ODR * VIBRATION_WINDOW_MS / 1000)

void vibration_monitor_init(void) {
    // 配置 IMU 为高频模式
    icm42688_set_accel_range(ACCEL_RANGE_16G);
    icm42688_set_accel_odr(ODR_1KHZ);

    // 启用 FIFO 以避免数据丢失
    icm42688_enable_fifo(FIFO_ACCEL | FIFO_GYRO);
    icm42688_set_fifo_watermark(512);  // 512 字节水印

    printf("[Vibration] ODR: %dHz, Range: ±%dg\n",
           VIBRATION_ODR, VIBRATION_ACCEL_RANGE);
    printf("[Vibration] Window: %dms (%d samples)\n",
           VIBRATION_WINDOW_MS, VIBRATION_SAMPLES);
}
```

### 步骤 2：Edge Impulse 异常检测模型

与分类模型不同，异常检测模型只需要「正常」数据来训练。它学习正常状态的模式，然后标记任何偏离正常的数据为「异常」。

**在 Edge Impulse 中配置：**

1. 创建新项目 `SenseCore Vibration Monitor`
2. 仅采集 **正常运行** 时的振动数据（约 10 分钟）
3. 创建 Impulse：
   - 输入块：1000Hz, 2 秒窗口
   - 处理块：Spectral Analysis
   - 学习块：**Anomaly Detection (K-means)** 而非 Classification

```
异常检测原理:

  特征空间:
     ↑
     │      正常区域
     │    ┌──────────┐
     │    │ ● ● ● ● │
     │    │ ● ●● ● ●│  ← 正常数据点聚集
     │    │ ● ● ● ● │
     │    └──────────┘
     │               ✕  ← 异常! (偏离正常区域)
     │
     └────────────────→

  正常 = 特征空间中接近聚类中心
  异常 = 特征空间中远离所有聚类中心
```

### 步骤 3：WiFi 报警

```c
#include "mqtt_client.h"

#define MQTT_BROKER_URI  "mqtt://your-broker.com:1883"
#define MQTT_TOPIC_DATA  "sensecore/vibration/data"
#define MQTT_TOPIC_ALARM "sensecore/vibration/alarm"

static esp_mqtt_client_handle_t mqtt_client;

// 初始化 MQTT 客户端
void mqtt_init(void) {
    esp_mqtt_client_config_t mqtt_cfg = {
        .broker.uri = MQTT_BROKER_URI,
        .credentials.username = "sensecore",
        .credentials.authentication.password = "your-password",
    };
    mqtt_client = esp_mqtt_client_init(&mqtt_cfg);
    esp_mqtt_client_start(mqtt_client);
}

// 发布振动数据
void publish_vibration_data(float rms_x, float rms_y, float rms_z,
                            float peak_freq, float anomaly_score) {
    char payload[256];
    snprintf(payload, sizeof(payload),
        "{"
        "\"rms_x\":%.4f,"
        "\"rms_y\":%.4f,"
        "\"rms_z\":%.4f,"
        "\"peak_freq\":%.1f,"
        "\"anomaly_score\":%.2f,"
        "\"timestamp\":%lld"
        "}",
        rms_x, rms_y, rms_z, peak_freq, anomaly_score,
        (long long)time(NULL));

    esp_mqtt_client_publish(mqtt_client, MQTT_TOPIC_DATA,
                            payload, strlen(payload), 1, 0);
}

// 发送报警
void publish_alarm(float anomaly_score, const char *description) {
    char payload[256];
    snprintf(payload, sizeof(payload),
        "{"
        "\"level\":\"warning\","
        "\"anomaly_score\":%.2f,"
        "\"description\":\"%s\","
        "\"timestamp\":%lld"
        "}",
        anomaly_score, description, (long long)time(NULL));

    esp_mqtt_client_publish(mqtt_client, MQTT_TOPIC_ALARM,
                            payload, strlen(payload), 1, 1);

    // 本地报警: LED 红色闪烁
    for (int i = 0; i < 10; i++) {
        ws2812b_set_color(255, 0, 0);
        vTaskDelay(pdMS_TO_TICKS(200));
        ws2812b_set_color(0, 0, 0);
        vTaskDelay(pdMS_TO_TICKS(200));
    }
}
```

### 步骤 4：异常检测主循环

```c
void vibration_monitor_task(void *arg) {
    float vibration_buffer[VIBRATION_SAMPLES * 3];  // 仅加速度计 3 轴
    signal_t signal;
    ei_impulse_result_t result;

    // 连接 WiFi 和 MQTT
    wifi_init_sta();
    mqtt_init();

    // 异常计数器 (用于防止单次误报)
    int anomaly_count = 0;
    const int ALARM_THRESHOLD = 3;  // 连续 3 次异常才报警

    while (1) {
        // 从 FIFO 读取数据
        int samples_read = icm42688_read_fifo(vibration_buffer,
                                               VIBRATION_SAMPLES);
        if (samples_read < VIBRATION_SAMPLES) {
            vTaskDelay(pdMS_TO_TICKS(100));
            continue;
        }

        // 计算 RMS 振动值
        float rms_x = calculate_rms(vibration_buffer, VIBRATION_SAMPLES, 0);
        float rms_y = calculate_rms(vibration_buffer, VIBRATION_SAMPLES, 1);
        float rms_z = calculate_rms(vibration_buffer, VIBRATION_SAMPLES, 2);

        // 运行异常检测推理
        signal.total_length = VIBRATION_SAMPLES * 3;
        signal.get_data = &get_vibration_data;

        EI_IMPULSE_ERROR err = run_classifier(&signal, &result, false);
        if (err != EI_IMPULSE_OK) continue;

        float anomaly_score = result.anomaly;

        // 发布数据到 MQTT
        publish_vibration_data(rms_x, rms_y, rms_z, 0, anomaly_score);

        printf("[Vibration] RMS: X=%.4f Y=%.4f Z=%.4f | "
               "Anomaly: %.2f\n",
               rms_x, rms_y, rms_z, anomaly_score);

        // 异常检测逻辑
        if (anomaly_score > 0.5f) {
            anomaly_count++;
            printf("[Vibration] WARNING: Anomaly detected! "
                   "Count: %d/%d\n",
                   anomaly_count, ALARM_THRESHOLD);

            if (anomaly_count >= ALARM_THRESHOLD) {
                publish_alarm(anomaly_score,
                    "Continuous vibration anomaly detected");
                anomaly_count = 0;
            }
        } else {
            anomaly_count = 0;
            ws2812b_set_color(0, 255, 0);  // 正常: 绿色
        }

        vTaskDelay(pdMS_TO_TICKS(VIBRATION_WINDOW_MS / 2));
    }
}
```

### MQTT 集成示例：Grafana 仪表盘

将 MQTT 数据导入 InfluxDB，然后用 Grafana 可视化：

```
数据流:
  SenseCore → MQTT Broker → Telegraf → InfluxDB → Grafana

Telegraf 配置 (telegraf.conf):
```

```toml
# telegraf.conf
[[inputs.mqtt_consumer]]
  servers = ["tcp://your-broker.com:1883"]
  topics = ["sensecore/vibration/data"]
  data_format = "json"
  json_time_key = "timestamp"
  json_time_format = "unix"

[[outputs.influxdb_v2]]
  urls = ["http://localhost:8086"]
  token = "your-influxdb-token"
  organization = "your-org"
  bucket = "vibration"
```

---

## 更多项目灵感

完成以上三个项目后，你已经掌握了 SenseCore + TinyML 的核心技能。以下是更多项目灵感：

### 消费电子方向

| 项目 | 说明 | 关键技术 |
|------|------|----------|
| 智能戒指 | 微型手势控制器 | BLE, 微型电池, 低功耗 |
| 体感游戏手柄 | 动作控制游戏角色 | BLE HID, 实时推理 |
| 睡眠追踪器 | 监测睡眠阶段和翻身 | 低功耗采样, 时序分析 |
| 宠物活动监测 | 追踪宠物行为模式 | 防水外壳, WiFi 上传 |

### 健康医疗方向

| 项目 | 说明 | 关键技术 |
|------|------|----------|
| 帕金森震颤检测 | 监测手部震颤频率和幅度 | 高精度采样, 频谱分析 |
| 跌倒检测报警 | 检测老人跌倒并发送报警 | 异常检测, WiFi/BLE 报警 |
| 康复运动追踪 | 追踪物理治疗动作的完成度 | 动作计数, 质量评估 |

### 工业物联网方向

| 项目 | 说明 | 关键技术 |
|------|------|----------|
| 管道泄漏检测 | 通过振动异常检测泄漏 | 高频采样, 异常检测 |
| 电机寿命预测 | 基于振动趋势预测故障 | 时间序列分析, 云端分析 |
| 结构健康监测 | 桥梁/建筑物振动监测 | 长期部署, 太阳能供电 |

### 教育和研究方向

| 项目 | 说明 | 关键技术 |
|------|------|----------|
| 手写数字识别 | 空中书写数字并识别 | 轨迹重建, CNN |
| 手语翻译器 | 识别简单手语字母 | 多传感器融合 |
| 物理实验记录仪 | 记录力学实验数据 | 高精度测量, 数据导出 |

---

## 小结

在本节中，你完成了 3 个完整的实际应用项目：

1. **BLE 手势遥控器**：将手势识别与 BLE HID 结合，实现无线控制
2. **健身活动分类器**：训练新模型、实时分类、WiFi 数据上传
3. **工业振动监测器**：高频采样、异常检测、MQTT 集成

你还了解了更多项目灵感，涵盖消费电子、健康医疗、工业物联网和教育研究等方向。

**恭喜！** 你已完成 SenseCore TinyML 流水线的全部 5 部分教程。

---

*SenseCore TinyML 教程 | Part 5/5 | 最后更新：2026-03*
