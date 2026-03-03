# Part 2：采集训练数据

> TinyML 流水线系列教程 — 第 2 部分
> 高质量的训练数据是模型成功的基础。

---

## 什么是训练数据？

训练数据是用于「教会」机器学习模型识别模式的样本集合。对于手势识别任务：

- **输入**：一段时间窗口内的 IMU 数据（加速度计 + 陀螺仪，6 轴）
- **标签**：这段数据对应的手势名称（如「挥手」「画圈」「出拳」「静止」）

```
训练数据的结构:

  样本 1:  [aX, aY, aZ, gX, gY, gZ] × 200个时间步  →  标签: "wave"
  样本 2:  [aX, aY, aZ, gX, gY, gZ] × 200个时间步  →  标签: "circle"
  样本 3:  [aX, aY, aZ, gX, gY, gZ] × 200个时间步  →  标签: "punch"
  样本 4:  [aX, aY, aZ, gX, gY, gZ] × 200个时间步  →  标签: "idle"
  ...
  样本 N:  ...
```

### 为什么数据质量很重要？

机器学习领域有一句经典名言：**"Garbage In, Garbage Out"（垃圾进，垃圾出）**。

常见的数据质量问题：

| 问题 | 后果 | 预防措施 |
|------|------|----------|
| 样本太少 | 模型欠拟合，准确率低 | 每个类别至少 2 分钟数据 |
| 标签错误 | 模型学到错误模式 | 采集时保持专注，事后审核 |
| 动作不一致 | 模型泛化能力差 | 保持稳定的动作幅度和速度 |
| 握持方向不一致 | 坐标系混乱 | 始终以相同方向握持 |
| 类别不平衡 | 模型偏向多数类 | 确保各类别数据量相当 |
| 缺少「静止」类 | 误触发频繁 | 采集足够的静止/闲置数据 |

---

## 将 SenseCore 切换到数据采集模式

SenseCore 固件内置了数据采集模式，专为 Edge Impulse 数据采集设计。

### 进入数据采集模式

**长按用户按键 (USER) 3 秒**，LED 变为 **黄色常亮**，表示已进入数据采集模式。

```
模式切换流程:

  ┌──────────┐  长按 3 秒  ┌──────────┐
  │ 推理模式 │ ──────────→ │ 采集模式 │
  │ (蓝色LED)│             │ (黄色LED)│
  └──────────┘  长按 3 秒  └──────────┘
                ←──────────
```

### 数据采集模式下的行为

- LED 显示 **黄色常亮**
- 串口以 **CSV 格式** 持续输出 6 轴原始 IMU 数据
- 输出格式兼容 Edge Impulse Data Forwarder
- IMU 采样率固定为 **200Hz**

串口输出格式：

```
200.00,0.12,-0.03,0.98,-1.20,0.54,3.21
200.00,0.15,-0.01,0.97,-1.18,0.60,3.15
200.00,0.13,-0.04,0.99,-1.22,0.51,3.18
```

> 第一列为采样率 (Hz)，后续 6 列为 aX, aY, aZ, gX, gY, gZ。

---

## 安装 Edge Impulse CLI

Edge Impulse 是一个用于构建和部署嵌入式 ML 模型的在线平台。我们使用它的 CLI 工具来采集数据。

### 前提条件

- 已安装 [Node.js](https://nodejs.org/) v14 或更高版本
- 已注册 [Edge Impulse](https://edgeimpulse.com/) 账号（免费）

### 安装步骤

```bash
# 安装 Edge Impulse CLI
npm install -g edge-impulse-cli

# 验证安装
edge-impulse-data-forwarder --version
```

**Windows 用户注意事项：**

```bash
# 如果遇到权限问题，尝试以管理员身份运行 PowerShell
# 或使用 npx 替代全局安装
npx edge-impulse-data-forwarder
```

**macOS / Linux 用户：**

```bash
# 可能需要 sudo
sudo npm install -g edge-impulse-cli
```

---

## 使用 Data Forwarder 连接

Edge Impulse Data Forwarder 是一个命令行工具，能够读取 SenseCore 串口数据并上传到 Edge Impulse Studio。

### 步骤 1：确保 SenseCore 处于数据采集模式

长按用户按键 3 秒，LED 变为黄色。

### 步骤 2：启动 Data Forwarder

```bash
edge-impulse-data-forwarder
```

首次运行时会要求登录 Edge Impulse 账号：

```
Edge Impulse data forwarder v1.x.x
? What is your user name or e-mail address? your-email@example.com
? What is your password? [hidden]

? Which project do you want to connect to? My Gesture Project
? Which device do you want to connect to? /dev/ttyACM0 (SenseCore)
? What name do you want to give this device? SenseCore-01

[SER] Connecting to /dev/ttyACM0
[SER] Serial is connected, trying to read config...
[SER] Retrieved configuration
[SER] Device "SenseCore-01" is now connected to "My Gesture Project"
[SER] Sampling frequency: 200Hz
[SER] Sensors: aX, aY, aZ, gX, gY, gZ
```

### 步骤 3：配置传感器轴名称

Data Forwarder 会自动检测数据列数。当提示输入轴名称时，输入：

```
? 6 sensor axes detected. What do you want to call them?
> aX, aY, aZ, gX, gY, gZ
```

---

## Edge Impulse Studio：创建项目

### 创建新项目

1. 登录 [Edge Impulse Studio](https://studio.edgeimpulse.com/)。
2. 点击 **Create new project**。
3. 项目名称输入：`SenseCore Gesture Recognition`。
4. 选择 **Accelerometer data** 作为项目类型。

### 配置设备

设备连接成功后，在 Studio 的 **Devices** 页面可以看到：

```
设备列表:
┌────────────────────────────────────────────┐
│ 设备名称        │ 状态     │ 传感器       │
├────────────────────────────────────────────┤
│ SenseCore-01    │ ● 在线   │ 6 轴 IMU    │
└────────────────────────────────────────────┘
```

---

## 录制手势样本

### 录制流程

1. 在 Edge Impulse Studio 中，进入 **Data acquisition** 页面。
2. 选择设备 `SenseCore-01`。
3. 设置参数：
   - **Label（标签）**：当前要录制的手势名称
   - **Sample length（采样时长）**：建议 **10000ms**（10 秒）
   - **Sensor（传感器）**：选择所有 6 轴
   - **Frequency（频率）**：200Hz

4. 点击 **Start sampling**。
5. 在 10 秒采样期间，**持续重复**对应的手势动作。
6. 采样结束后，样本会自动上传到 Studio。

### 保持一致性的技巧

```
录制最佳实践:

  ✓ 始终以相同方向握持 SenseCore (USB-C 朝上)
  ✓ 保持动作幅度和速度一致
  ✓ 每个手势动作之间短暂停顿 (约 0.5 秒)
  ✓ 在一次 10 秒录制中重复 8-10 次手势
  ✓ 多次录制，增加数据多样性
  ✓ 不同手臂状态下录制 (坐着、站着)

  ✗ 不要在录制过程中改变握持方式
  ✗ 不要混合不同手势在同一段录制中
  ✗ 不要在动作间停留太长时间
  ✗ 不要录制过程中接听电话或分心
```

### 录制 4 个类别

我们需要录制以下 4 个手势类别：

#### 1. 挥手 (wave)

```
动作描述: 手持 SenseCore，左右摆动手腕
录制目标: 约 2 分钟 (12 段 × 10 秒)
操作步骤:
  1. Label 设为 "wave"
  2. 点击 Start sampling
  3. 匀速左右摆动手腕，频率约 2-3Hz
  4. 重复 12 次录制
```

#### 2. 画圈 (circle)

```
动作描述: 手持 SenseCore，在空中画圆圈
录制目标: 约 2 分钟 (12 段 × 10 秒)
操作步骤:
  1. Label 设为 "circle"
  2. 点击 Start sampling
  3. 匀速画圆，直径约 20-30cm
  4. 重复 12 次录制
```

#### 3. 出拳 (punch)

```
动作描述: 手持 SenseCore，向前做出拳动作后收回
录制目标: 约 2 分钟 (12 段 × 10 秒)
操作步骤:
  1. Label 设为 "punch"
  2. 点击 Start sampling
  3. 每次出拳后收回，间隔约 1 秒
  4. 重复 12 次录制
```

#### 4. 静止 (idle)

```
动作描述: 手持 SenseCore，保持不动或自然握持
录制目标: 约 2 分钟 (12 段 × 10 秒)
操作步骤:
  1. Label 设为 "idle"
  2. 点击 Start sampling
  3. 自然握持，包含：
     - 完全静止
     - 自然手部微动
     - 走路时握持 (不做手势)
  4. 重复 12 次录制
```

> **提示：** 「静止」类的数据非常重要！它帮助模型学会区分「有意的手势」和「无意的日常动作」。
> 务必包含各种非手势场景（坐着、站着、走路等）。

### 数据量汇总

| 类别 | 段数 | 每段时长 | 总时长 |
|------|------|----------|--------|
| wave | 12 | 10s | ~120s |
| circle | 12 | 10s | ~120s |
| punch | 12 | 10s | ~120s |
| idle | 12 | 10s | ~120s |
| **合计** | **48** | - | **~480s (8分钟)** |

---

## 数据审查

采集完成后，在 Edge Impulse Studio 中审查数据质量。

### 检查标签错误

1. 进入 **Data acquisition** 页面。
2. 逐一点击样本，查看波形。
3. 检查是否有明显的标签错误（例如「wave」标签下出现了出拳波形）。

```
数据审查检查清单:

  □ 各类别数据量是否均衡？
  □ 波形是否符合预期模式？
  □ 是否有标签错误的样本？
  □ 是否有异常数据（如传感器故障）？
  □ idle 类是否包含多种非手势场景？
```

### 删除不良样本

在 Studio 中，点击样本右侧的 **「...」** 按钮，选择 **Delete** 删除质量差的样本。

常见的不良样本：

- 采集开始时的准备动作混入了数据
- 数据中出现突变或异常值
- 动作明显与标签不符
- 数据平坦无特征（可能是传感器未正确连接）

---

## 训练集 / 测试集划分

### 什么是训练集和测试集？

```
全部数据
├── 训练集 (Training Set) — 80%
│   └── 用于训练模型，让模型学习模式
│
└── 测试集 (Test Set) — 20%
    └── 用于评估模型，测试模型在未见过的数据上的表现
```

### 为什么需要划分？

如果用所有数据训练，再用同样的数据测试，模型可能只是「记住」了数据（过拟合），
而不是真正「理解」了模式。测试集的作用是检验模型的**泛化能力**。

### Edge Impulse 中的划分

Edge Impulse Studio 会 **自动** 将上传的数据按 80/20 比例划分。

你也可以手动调整：

1. 进入 **Data acquisition** 页面。
2. 在 **Training data** 和 **Test data** 标签页之间切换。
3. 点击样本旁的 **「...」** → **Move to test set** 或 **Move to training set**。

```
理想的数据划分:

  训练集 (80%):                    测试集 (20%):
  ┌───────────────────────────┐    ┌───────────┐
  │ wave: ~96s (约 10 段)     │    │ wave: ~24s │
  │ circle: ~96s (约 10 段)   │    │ circle:~24s│
  │ punch: ~96s (约 10 段)    │    │ punch: ~24s│
  │ idle: ~96s (约 10 段)     │    │ idle:  ~24s│
  └───────────────────────────┘    └───────────┘

  注意: 各类别比例应在两个集合中保持一致
```

> **重要原则：** 测试集中的数据不应与训练集中的数据来自同一次录制。
> 这意味着如果一段 10 秒的录制被切分，所有切片应在同一个集合中。

---

## 小结

在本节中，你学到了：

1. 训练数据的结构和质量的重要性
2. 如何将 SenseCore 切换到数据采集模式
3. Edge Impulse CLI 的安装和 Data Forwarder 的使用
4. 如何在 Edge Impulse Studio 中系统地录制 4 种手势数据
5. 数据审查的方法和不良样本的处理
6. 训练集/测试集划分的原理和操作

**下一步：** 在 [Part 3：在 Edge Impulse 上训练](Part3_在Edge_Impulse上训练.md) 中，我们将使用采集到的数据训练一个手势识别模型。

---

*SenseCore TinyML 教程 | Part 2/5 | 最后更新：2026-03*
