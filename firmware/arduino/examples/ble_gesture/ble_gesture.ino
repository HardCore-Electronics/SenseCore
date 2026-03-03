/*
 * SenseCore — BLE Gesture Input (HID Keyboard)
 *
 * Advertises as a Bluetooth Low Energy HID keyboard and maps simple
 * IMU-based gestures to key presses:
 *
 *   Gesture        →  Key
 *   ─────────────────────────
 *   Shake          →  Space
 *   Tilt left      →  Left arrow
 *   Tilt right     →  Right arrow
 *   Tap            →  Enter
 *
 * LED status colours:
 *   Blue   = advertising (not connected)
 *   Green  = connected
 *   Flash  = gesture detected
 *
 * This sketch uses the ESP32 BLE library that ships with arduino-esp32.
 * Pair the SenseCore from your computer or phone's Bluetooth settings —
 * it will appear as "SenseCore Gesture".
 *
 * NOTE: Gesture detection here is threshold-based for simplicity.
 *       For production use, consider Edge Impulse ML models.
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
#include <Adafruit_NeoPixel.h>
#include <BLEDevice.h>
#include <BLEServer.h>
#include <BLEHIDDevice.h>
#include <HIDTypes.h>
#include <HIDKeyboardTypes.h>

// ── Pin assignments ─────────────────────────────────────────────────────────
#define IMU_MOSI   11
#define IMU_MISO   10
#define IMU_SCK     9
#define IMU_CS      6
#define LED_PIN    48
#define BUTTON_PIN  5

// ── ICM-42688-P registers ───────────────────────────────────────────────────
#define REG_DEVICE_CONFIG      0x11
#define REG_ACCEL_DATA_X1      0x1F
#define REG_PWR_MGMT0          0x4E
#define REG_GYRO_CONFIG0       0x4F
#define REG_ACCEL_CONFIG0      0x50
#define REG_GYRO_ACCEL_CONFIG0 0x52
#define REG_WHO_AM_I           0x75
#define REG_BANK_SEL           0x76

#define ICM42688_WHO_AM_I  0x47

// ── Sensitivity (±8 g, ±2000 dps) ──────────────────────────────────────────
#define ACCEL_SENSITIVITY  4096.0f
#define GYRO_SENSITIVITY   16.4f

// ── SPI ─────────────────────────────────────────────────────────────────────
#define SPI_CLOCK_HZ  8000000
SPISettings imuSPI(SPI_CLOCK_HZ, MSBFIRST, SPI_MODE0);

// ── NeoPixel ────────────────────────────────────────────────────────────────
Adafruit_NeoPixel led(1, LED_PIN, NEO_GRB + NEO_KHZ800);

// ── Gesture thresholds (in g) ───────────────────────────────────────────────
#define SHAKE_THRESHOLD   3.0f
#define TILT_THRESHOLD    0.55f
#define TAP_Z_THRESHOLD   1.8f

// ── Gesture cooldowns (ms) ──────────────────────────────────────────────────
#define GESTURE_COOLDOWN_MS  400
#define TAP_COOLDOWN_MS      500
#define IMU_READ_INTERVAL_MS  10

// ── Gesture IDs ─────────────────────────────────────────────────────────────
enum Gesture {
  GESTURE_NONE = 0,
  GESTURE_SHAKE,
  GESTURE_TILT_LEFT,
  GESTURE_TILT_RIGHT,
  GESTURE_TAP
};

// ── USB HID Report Descriptor ───────────────────────────────────────────────
// Standard keyboard report descriptor
static const uint8_t hidReportDescriptor[] = {
  0x05, 0x01,  // Usage Page (Generic Desktop)
  0x09, 0x06,  // Usage (Keyboard)
  0xA1, 0x01,  // Collection (Application)
  0x85, 0x01,  //   Report ID (1)
  0x05, 0x07,  //   Usage Page (Key Codes)
  0x19, 0xE0,  //   Usage Minimum (224) — Left Control
  0x29, 0xE7,  //   Usage Maximum (231) — Right GUI
  0x15, 0x00,  //   Logical Minimum (0)
  0x25, 0x01,  //   Logical Maximum (1)
  0x75, 0x01,  //   Report Size (1)
  0x95, 0x08,  //   Report Count (8)
  0x81, 0x02,  //   Input (Data, Variable, Absolute) — modifier keys
  0x95, 0x01,  //   Report Count (1)
  0x75, 0x08,  //   Report Size (8)
  0x81, 0x01,  //   Input (Constant) — reserved byte
  0x95, 0x06,  //   Report Count (6)
  0x75, 0x08,  //   Report Size (8)
  0x15, 0x00,  //   Logical Minimum (0)
  0x25, 0x65,  //   Logical Maximum (101)
  0x05, 0x07,  //   Usage Page (Key Codes)
  0x19, 0x00,  //   Usage Minimum (0)
  0x29, 0x65,  //   Usage Maximum (101)
  0x81, 0x00,  //   Input (Data, Array) — key array
  0xC0         // End Collection
};

// ── HID key codes ───────────────────────────────────────────────────────────
#define KEY_SPACE        0x2C
#define KEY_ENTER        0x28
#define KEY_ARROW_LEFT   0x50
#define KEY_ARROW_RIGHT  0x4F

// ── BLE globals ─────────────────────────────────────────────────────────────
BLEHIDDevice *hidDevice     = nullptr;
BLECharacteristic *inputReport = nullptr;
BLEServer *bleServer        = nullptr;
bool bleConnected            = false;
bool wasConnected            = false;

// ── Timing ──────────────────────────────────────────────────────────────────
unsigned long lastRead           = 0;
unsigned long lastGesture        = 0;
unsigned long lastTap            = 0;
unsigned long ledFlashExpiry     = 0;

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
//  LED helpers
// ═════════════════════════════════════════════════════════════════════════════

void setLED(uint8_t r, uint8_t g, uint8_t b) {
  led.setPixelColor(0, led.Color(r, g, b));
  led.show();
}

void showConnectionStatus() {
  if (bleConnected) {
    setLED(0, 30, 0);    // Green = connected
  } else {
    setLED(0, 0, 40);    // Blue  = advertising
  }
}

// Flash the LED briefly on gesture detection
void flashLED(uint8_t r, uint8_t g, uint8_t b, unsigned long durationMs) {
  setLED(r, g, b);
  ledFlashExpiry = millis() + durationMs;
}

// ═════════════════════════════════════════════════════════════════════════════
//  BLE callbacks
// ═════════════════════════════════════════════════════════════════════════════

class ServerCallbacks : public BLEServerCallbacks {
  void onConnect(BLEServer *pServer) override {
    bleConnected = true;
    Serial.println("[BLE] Connected");
    showConnectionStatus();
  }
  void onDisconnect(BLEServer *pServer) override {
    bleConnected = false;
    Serial.println("[BLE] Disconnected — restarting advertising");
    showConnectionStatus();
    // Restart advertising so the device can be found again
    BLEDevice::startAdvertising();
  }
};

// ═════════════════════════════════════════════════════════════════════════════
//  IMU initialisation
// ═════════════════════════════════════════════════════════════════════════════

bool initIMU() {
  pinMode(IMU_CS, OUTPUT);
  digitalWrite(IMU_CS, HIGH);
  SPI.begin(IMU_SCK, IMU_MISO, IMU_MOSI, IMU_CS);
  delay(100);

  uint8_t whoAmI = imuRead(REG_WHO_AM_I);
  Serial.print("WHO_AM_I: 0x");
  Serial.println(whoAmI, HEX);
  if (whoAmI != ICM42688_WHO_AM_I) {
    Serial.println("ERROR: ICM-42688-P not found!");
    return false;
  }

  imuWrite(REG_DEVICE_CONFIG, 0x01);  // Soft reset
  delay(50);

  imuWrite(REG_BANK_SEL, 0x00);
  imuWrite(REG_ACCEL_CONFIG0, 0x47);  // ±8 g, 200 Hz
  imuWrite(REG_GYRO_CONFIG0,  0x07);  // ±2000 dps, 200 Hz
  imuWrite(REG_GYRO_ACCEL_CONFIG0, 0x44);
  imuWrite(REG_PWR_MGMT0, 0x0F);     // Accel + Gyro LN mode
  delay(50);

  Serial.println("IMU initialised.");
  return true;
}

// ═════════════════════════════════════════════════════════════════════════════
//  BLE HID initialisation
// ═════════════════════════════════════════════════════════════════════════════

void initBLE() {
  BLEDevice::init("SenseCore Gesture");

  bleServer = BLEDevice::createServer();
  bleServer->setCallbacks(new ServerCallbacks());

  // Create HID device on the server
  hidDevice = new BLEHIDDevice(bleServer);

  // Set manufacturer and PnP info
  hidDevice->manufacturer()->setValue("SenseCore");
  hidDevice->pnp(0x02,            // Vendor ID source: USB Implementers Forum
                 0x05AC, 0x820A,   // Vendor/Product (generic)
                 0x0100);          // Product version
  hidDevice->hidInfo(0x00, 0x01);  // Country: not localised, Flags: normally connectable

  // Set the HID report descriptor
  hidDevice->reportMap((uint8_t *)hidReportDescriptor, sizeof(hidReportDescriptor));

  // Create the input report characteristic (report ID = 1)
  inputReport = hidDevice->inputReport(1);

  // Security — enable bonding so hosts remember us
  BLESecurity *security = new BLESecurity();
  security->setAuthenticationMode(ESP_LE_AUTH_BOND);

  // Start the HID service and advertising
  hidDevice->startServices();

  BLEAdvertising *advertising = bleServer->getAdvertising();
  advertising->setAppearance(HID_KEYBOARD);
  advertising->addServiceUUID(hidDevice->hidService()->getUUID());
  advertising->start();

  Serial.println("[BLE] Advertising as \"SenseCore Gesture\"");
}

// ═════════════════════════════════════════════════════════════════════════════
//  Send an HID keyboard report
// ═════════════════════════════════════════════════════════════════════════════

/*
 * Send a key press followed by a key release.
 *   keyCode: USB HID key code (e.g. KEY_SPACE = 0x2C)
 *   modifier: modifier byte (0 = none)
 *
 * Report format (8 bytes):
 *   [modifier] [reserved] [key1] [key2] [key3] [key4] [key5] [key6]
 */
void sendKey(uint8_t keyCode, uint8_t modifier = 0) {
  if (!bleConnected || inputReport == nullptr) return;

  // Key press
  uint8_t report[8] = {0};
  report[0] = modifier;
  report[2] = keyCode;
  inputReport->setValue(report, sizeof(report));
  inputReport->notify();

  delay(20);

  // Key release (all zeros)
  memset(report, 0, sizeof(report));
  inputReport->setValue(report, sizeof(report));
  inputReport->notify();
}

// ═════════════════════════════════════════════════════════════════════════════
//  Gesture detection
// ═════════════════════════════════════════════════════════════════════════════

Gesture detectGesture(float ax, float ay, float az) {
  unsigned long now = millis();

  float mag = sqrtf(ax * ax + ay * ay + az * az);

  if (mag > SHAKE_THRESHOLD) {
    return GESTURE_SHAKE;
  }

  if (az > TAP_Z_THRESHOLD && (now - lastTap > TAP_COOLDOWN_MS)) {
    lastTap = now;
    return GESTURE_TAP;
  }

  if (ax < -TILT_THRESHOLD) return GESTURE_TILT_LEFT;
  if (ax >  TILT_THRESHOLD) return GESTURE_TILT_RIGHT;

  return GESTURE_NONE;
}

const char* gestureName(Gesture g) {
  switch (g) {
    case GESTURE_SHAKE:      return "SHAKE -> Space";
    case GESTURE_TILT_LEFT:  return "TILT LEFT -> Left Arrow";
    case GESTURE_TILT_RIGHT: return "TILT RIGHT -> Right Arrow";
    case GESTURE_TAP:        return "TAP -> Enter";
    default:                 return "";
  }
}

// ═════════════════════════════════════════════════════════════════════════════
//  setup()
// ═════════════════════════════════════════════════════════════════════════════
void setup() {
  Serial.begin(115200);
  while (!Serial) { delay(10); }
  Serial.println("SenseCore — BLE Gesture Input");
  Serial.println("─────────────────────────────");

  // ── LED ─────────────────────────────────────────────────────────────────
  led.begin();
  led.setBrightness(40);
  setLED(0, 0, 40);  // Blue = advertising

  // ── Button ──────────────────────────────────────────────────────────────
  pinMode(BUTTON_PIN, INPUT_PULLUP);

  // ── IMU ─────────────────────────────────────────────────────────────────
  if (!initIMU()) {
    setLED(60, 0, 0);  // Red = error
    while (1) delay(1000);
  }

  // ── BLE ─────────────────────────────────────────────────────────────────
  initBLE();

  Serial.println("Ready. Pair this device from your computer or phone.");
  Serial.println("Gestures will send keyboard inputs once connected.");
  Serial.println();
}

// ═════════════════════════════════════════════════════════════════════════════
//  loop()
// ═════════════════════════════════════════════════════════════════════════════
void loop() {
  unsigned long now = millis();

  // ── Restore status colour after a flash ────────────────────────────────
  if (ledFlashExpiry != 0 && now > ledFlashExpiry) {
    ledFlashExpiry = 0;
    showConnectionStatus();
  }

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

    // Only process gestures if enough cooldown has passed
    if (now - lastGesture < GESTURE_COOLDOWN_MS) return;

    Gesture g = detectGesture(ax, ay, az);
    if (g == GESTURE_NONE) return;

    lastGesture = now;

    // ── Log to Serial ────────────────────────────────────────────────────
    Serial.print("[Gesture] ");
    Serial.println(gestureName(g));

    // ── Flash LED white briefly ──────────────────────────────────────────
    flashLED(60, 60, 60, 150);

    // ── Send corresponding key press over BLE ────────────────────────────
    switch (g) {
      case GESTURE_SHAKE:      sendKey(KEY_SPACE);       break;
      case GESTURE_TILT_LEFT:  sendKey(KEY_ARROW_LEFT);  break;
      case GESTURE_TILT_RIGHT: sendKey(KEY_ARROW_RIGHT); break;
      case GESTURE_TAP:        sendKey(KEY_ENTER);       break;
      default: break;
    }
  }
}
