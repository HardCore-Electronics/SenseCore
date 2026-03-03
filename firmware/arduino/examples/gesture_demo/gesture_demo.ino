/*
 * SenseCore — Gesture Recognition Demo
 *
 * Demonstrates simple threshold-based gesture detection using the on-board
 * ICM-42688-P IMU and WS2812B LED.
 *
 * Detected gestures:
 *   - Shake:          high overall acceleration magnitude
 *   - Tilt left:      negative accel X exceeds threshold
 *   - Tilt right:     positive accel X exceeds threshold
 *   - Tilt forward:   negative accel Y exceeds threshold
 *   - Tilt backward:  positive accel Y exceeds threshold
 *   - Tap:            sharp accel Z spike above baseline
 *
 * Each gesture lights the WS2812B LED in a different colour:
 *   - Shake:         White
 *   - Tilt left:     Cyan
 *   - Tilt right:    Magenta
 *   - Tilt forward:  Yellow
 *   - Tilt backward: Blue
 *   - Tap:           Red
 *   - Idle:          dim Green
 *
 * NOTE: This sketch uses very simple thresholds for demonstration purposes.
 *       For robust, real-world gesture recognition consider using machine
 *       learning — for example, Edge Impulse (https://edgeimpulse.com).
 *
 * Hardware:
 *   - SenseCore board (ESP32-S3 + ICM-42688-P)
 *   - SPI:  MOSI=11, MISO=10, SCK=9, CS=6
 *   - WS2812B LED on GPIO 48
 *   - User button on GPIO 5 (active low)
 *
 * Board setup:
 *   - Board:  ESP32-S3 Dev Module
 *   - USB CDC On Boot: Enabled
 *   - Flash Size: 16MB, PSRAM: OPI PSRAM
 */

#include <SPI.h>

// We use the ESP32 RMT-based NeoPixel driver that ships with arduino-esp32.
// If you prefer Adafruit_NeoPixel, install it via Library Manager and change
// the include + API calls below.
#include <Adafruit_NeoPixel.h>

// ── Pin assignments ─────────────────────────────────────────────────────────
#define IMU_MOSI   11
#define IMU_MISO   10
#define IMU_SCK     9
#define IMU_CS      6
#define LED_PIN    48
#define BUTTON_PIN  5

// ── ICM-42688-P registers (User Bank 0 only) ───────────────────────────────
#define REG_DEVICE_CONFIG      0x11
#define REG_ACCEL_DATA_X1      0x1F
#define REG_PWR_MGMT0          0x4E
#define REG_GYRO_CONFIG0       0x4F
#define REG_ACCEL_CONFIG0      0x50
#define REG_GYRO_ACCEL_CONFIG0 0x52
#define REG_WHO_AM_I           0x75
#define REG_BANK_SEL           0x76

#define ICM42688_WHO_AM_I  0x47

// ── Sensitivity ─────────────────────────────────────────────────────────────
// ±8 g  => 4096 LSB/g  (we use a more sensitive range for gesture detection)
// ±2000 dps => 16.4 LSB/dps
#define ACCEL_SENSITIVITY  4096.0f
#define GYRO_SENSITIVITY   16.4f

// ── SPI ─────────────────────────────────────────────────────────────────────
#define SPI_CLOCK_HZ  8000000
SPISettings imuSPI(SPI_CLOCK_HZ, MSBFIRST, SPI_MODE0);

// ── Gesture thresholds (in g or dps) ────────────────────────────────────────
#define SHAKE_THRESHOLD       3.0f    // Total accel magnitude (g)
#define TILT_THRESHOLD        0.55f   // Single-axis tilt (g) — ~33°
#define TAP_Z_THRESHOLD       1.8f    // Z-axis spike above 1 g baseline
#define TAP_COOLDOWN_MS       400     // Minimum ms between tap detections
#define GESTURE_HOLD_MS       300     // How long the LED colour stays after gesture

// ── Gesture IDs ─────────────────────────────────────────────────────────────
enum Gesture {
  GESTURE_NONE = 0,
  GESTURE_SHAKE,
  GESTURE_TILT_LEFT,
  GESTURE_TILT_RIGHT,
  GESTURE_TILT_FORWARD,
  GESTURE_TILT_BACKWARD,
  GESTURE_TAP
};

// ── NeoPixel ────────────────────────────────────────────────────────────────
Adafruit_NeoPixel led(1, LED_PIN, NEO_GRB + NEO_KHZ800);

// ── Timing ──────────────────────────────────────────────────────────────────
#define IMU_READ_INTERVAL_MS  10   // 100 Hz reading
unsigned long lastRead       = 0;
unsigned long lastTap        = 0;
unsigned long gestureExpiry  = 0;
Gesture       currentGesture = GESTURE_NONE;

// ═════════════════════════════════════════════════════════════════════════════
//  SPI helpers
// ═════════════════════════════════════════════════════════════════════════════

void imuWrite(uint8_t reg, uint8_t val) {
  SPI.beginTransaction(imuSPI);
  digitalWrite(IMU_CS, LOW);
  SPI.transfer(reg & 0x7F);
  SPI.transfer(val);
  digitalWrite(IMU_CS, HIGH);
  SPI.endTransaction();
}

uint8_t imuRead(uint8_t reg) {
  uint8_t v;
  SPI.beginTransaction(imuSPI);
  digitalWrite(IMU_CS, LOW);
  SPI.transfer(reg | 0x80);
  v = SPI.transfer(0x00);
  digitalWrite(IMU_CS, HIGH);
  SPI.endTransaction();
  return v;
}

void imuBurstRead(uint8_t reg, uint8_t *buf, uint8_t len) {
  SPI.beginTransaction(imuSPI);
  digitalWrite(IMU_CS, LOW);
  SPI.transfer(reg | 0x80);
  for (uint8_t i = 0; i < len; i++) buf[i] = SPI.transfer(0x00);
  digitalWrite(IMU_CS, HIGH);
  SPI.endTransaction();
}

// ═════════════════════════════════════════════════════════════════════════════
//  LED colour helper
// ═════════════════════════════════════════════════════════════════════════════

void setLED(uint8_t r, uint8_t g, uint8_t b) {
  led.setPixelColor(0, led.Color(r, g, b));
  led.show();
}

// ═════════════════════════════════════════════════════════════════════════════
//  Gesture colour mapping
// ═════════════════════════════════════════════════════════════════════════════

void showGestureColour(Gesture g) {
  switch (g) {
    case GESTURE_SHAKE:         setLED(60, 60, 60);  break;  // White
    case GESTURE_TILT_LEFT:     setLED( 0, 60, 60);  break;  // Cyan
    case GESTURE_TILT_RIGHT:    setLED(60,  0, 60);  break;  // Magenta
    case GESTURE_TILT_FORWARD:  setLED(60, 60,  0);  break;  // Yellow
    case GESTURE_TILT_BACKWARD: setLED( 0,  0, 60);  break;  // Blue
    case GESTURE_TAP:           setLED(60,  0,  0);  break;  // Red
    default:                    setLED( 0,  8,  0);  break;  // Dim green (idle)
  }
}

const char* gestureName(Gesture g) {
  switch (g) {
    case GESTURE_SHAKE:         return "SHAKE";
    case GESTURE_TILT_LEFT:     return "TILT LEFT";
    case GESTURE_TILT_RIGHT:    return "TILT RIGHT";
    case GESTURE_TILT_FORWARD:  return "TILT FORWARD";
    case GESTURE_TILT_BACKWARD: return "TILT BACKWARD";
    case GESTURE_TAP:           return "TAP";
    default:                    return "IDLE";
  }
}

// ═════════════════════════════════════════════════════════════════════════════
//  Gesture detection
// ═════════════════════════════════════════════════════════════════════════════

Gesture detectGesture(float ax, float ay, float az) {
  unsigned long now = millis();

  // Overall acceleration magnitude
  float mag = sqrtf(ax * ax + ay * ay + az * az);

  // ── Shake: very high total acceleration ────────────────────────────────
  if (mag > SHAKE_THRESHOLD) {
    return GESTURE_SHAKE;
  }

  // ── Tap: sharp Z-axis spike (above the ≈1 g baseline of gravity) ──────
  if (az > TAP_Z_THRESHOLD && (now - lastTap > TAP_COOLDOWN_MS)) {
    lastTap = now;
    return GESTURE_TAP;
  }

  // ── Tilt detection (compared against gravity distribution) ─────────────
  if (ax < -TILT_THRESHOLD) return GESTURE_TILT_LEFT;
  if (ax >  TILT_THRESHOLD) return GESTURE_TILT_RIGHT;
  if (ay < -TILT_THRESHOLD) return GESTURE_TILT_FORWARD;
  if (ay >  TILT_THRESHOLD) return GESTURE_TILT_BACKWARD;

  return GESTURE_NONE;
}

// ═════════════════════════════════════════════════════════════════════════════
//  setup()
// ═════════════════════════════════════════════════════════════════════════════
void setup() {
  Serial.begin(115200);
  while (!Serial) { delay(10); }
  Serial.println("SenseCore — Gesture Demo");
  Serial.println("────────────────────────");

  // ── LED init ────────────────────────────────────────────────────────────
  led.begin();
  led.setBrightness(40);   // Keep brightness modest to avoid blinding
  setLED(0, 8, 0);         // Dim green = idle

  // ── Button init ─────────────────────────────────────────────────────────
  pinMode(BUTTON_PIN, INPUT_PULLUP);

  // ── SPI + IMU init ──────────────────────────────────────────────────────
  pinMode(IMU_CS, OUTPUT);
  digitalWrite(IMU_CS, HIGH);
  SPI.begin(IMU_SCK, IMU_MISO, IMU_MOSI, IMU_CS);
  delay(100);

  uint8_t whoAmI = imuRead(REG_WHO_AM_I);
  Serial.print("WHO_AM_I: 0x");
  Serial.println(whoAmI, HEX);
  if (whoAmI != ICM42688_WHO_AM_I) {
    Serial.println("ERROR: ICM-42688-P not found!");
    setLED(60, 0, 0);  // Red = error
    while (1) delay(1000);
  }

  // Soft reset
  imuWrite(REG_DEVICE_CONFIG, 0x01);
  delay(50);

  imuWrite(REG_BANK_SEL, 0x00);

  // ±8 g, 200 Hz ODR  (ACCEL_CONFIG0: bits 7:5 = 010, bits 3:0 = 0111)
  imuWrite(REG_ACCEL_CONFIG0, 0x47);

  // ±2000 dps, 200 Hz ODR
  imuWrite(REG_GYRO_CONFIG0, 0x07);

  // Anti-alias BW = ODR/4
  imuWrite(REG_GYRO_ACCEL_CONFIG0, 0x44);

  // Power on gyro + accel in Low-Noise mode
  imuWrite(REG_PWR_MGMT0, 0x0F);
  delay(50);

  Serial.println("IMU ready. Waiting for gestures...");
  Serial.println();
}

// ═════════════════════════════════════════════════════════════════════════════
//  loop()
// ═════════════════════════════════════════════════════════════════════════════
void loop() {
  unsigned long now = millis();

  // ── Read IMU at 100 Hz ─────────────────────────────────────────────────
  if (now - lastRead >= IMU_READ_INTERVAL_MS) {
    lastRead = now;

    uint8_t raw[12];
    imuBurstRead(REG_ACCEL_DATA_X1, raw, 12);

    int16_t rawAx = (int16_t)((raw[0]  << 8) | raw[1]);
    int16_t rawAy = (int16_t)((raw[2]  << 8) | raw[3]);
    int16_t rawAz = (int16_t)((raw[4]  << 8) | raw[5]);

    float ax = rawAx / ACCEL_SENSITIVITY;
    float ay = rawAy / ACCEL_SENSITIVITY;
    float az = rawAz / ACCEL_SENSITIVITY;

    Gesture g = detectGesture(ax, ay, az);

    // Only update if a new gesture is detected (avoid flicker)
    if (g != GESTURE_NONE) {
      if (g != currentGesture) {
        currentGesture = g;
        Serial.print("[Gesture] ");
        Serial.println(gestureName(g));
      }
      gestureExpiry = now + GESTURE_HOLD_MS;
      showGestureColour(g);
    }
  }

  // ── Return to idle colour after hold time expires ──────────────────────
  if (currentGesture != GESTURE_NONE && now > gestureExpiry) {
    currentGesture = GESTURE_NONE;
    showGestureColour(GESTURE_NONE);
  }
}
