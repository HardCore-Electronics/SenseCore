/*
 * SenseCore — Edge Impulse Data Forwarder
 *
 * Streams 6-axis IMU data (accel + gyro) over USB Serial in the format
 * expected by the Edge Impulse CLI data forwarder tool:
 *
 *   ax,ay,az,gx,gy,gz\r\n
 *
 * Usage:
 *   1. Upload this sketch to the SenseCore board.
 *   2. Install the Edge Impulse CLI:
 *        npm install -g edge-impulse-cli
 *   3. Run:
 *        edge-impulse-data-forwarder --frequency 100
 *   4. Press the user button (GPIO 5) to start/stop recording.
 *      - LED is RED  while recording (data is streaming).
 *      - LED is GREEN when idle (data is paused).
 *
 * The data forwarder will prompt you to label the data and upload it to
 * your Edge Impulse project for training.
 *
 * For more information:
 *   https://docs.edgeimpulse.com/docs/tools/edge-impulse-cli/cli-data-forwarder
 *
 * Hardware:
 *   - SenseCore board (ESP32-S3 + ICM-42688-P)
 *   - SPI:  MOSI=11, MISO=10, SCK=9, CS=6
 *   - WS2812B LED on GPIO 48
 *   - User button on GPIO 5 (active low, internal pull-up)
 *
 * Board setup:
 *   - Board:  ESP32-S3 Dev Module
 *   - USB CDC On Boot: Enabled
 *   - Flash Size: 16MB, PSRAM: OPI PSRAM
 */

#include <SPI.h>
#include <Adafruit_NeoPixel.h>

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

// ── Sensitivity ─────────────────────────────────────────────────────────────
// ±16 g  => 2048 LSB/g
// ±2000 dps => 16.4 LSB/dps
#define ACCEL_SENSITIVITY  2048.0f
#define GYRO_SENSITIVITY   16.4f

// ── Configurable sample rate ────────────────────────────────────────────────
// Change this to match the --frequency flag you pass to edge-impulse-data-forwarder.
#define SAMPLE_RATE_HZ     100
#define SAMPLE_INTERVAL_US (1000000UL / SAMPLE_RATE_HZ)

// ── SPI ─────────────────────────────────────────────────────────────────────
#define SPI_CLOCK_HZ  8000000
SPISettings imuSPI(SPI_CLOCK_HZ, MSBFIRST, SPI_MODE0);

// ── NeoPixel ────────────────────────────────────────────────────────────────
Adafruit_NeoPixel led(1, LED_PIN, NEO_GRB + NEO_KHZ800);

// ── State ───────────────────────────────────────────────────────────────────
bool recording = false;

// Debounce
#define DEBOUNCE_MS  200
unsigned long lastButtonPress = 0;

// Timing — use micros() for more accurate sample intervals
unsigned long lastSampleUs = 0;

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

void showRecordingState() {
  if (recording) {
    setLED(60, 0, 0);   // Red — recording
  } else {
    setLED(0, 30, 0);   // Green — idle
  }
}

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

  // Soft reset
  imuWrite(REG_DEVICE_CONFIG, 0x01);
  delay(50);

  imuWrite(REG_BANK_SEL, 0x00);

  // ±16 g, 200 Hz ODR (sensor runs at 200 Hz; we down-sample in SW to SAMPLE_RATE_HZ)
  imuWrite(REG_ACCEL_CONFIG0, 0x27);

  // ±2000 dps, 200 Hz ODR
  imuWrite(REG_GYRO_CONFIG0, 0x07);

  // Anti-alias BW = ODR/4
  imuWrite(REG_GYRO_ACCEL_CONFIG0, 0x44);

  // Power on gyro + accel in Low-Noise mode
  imuWrite(REG_PWR_MGMT0, 0x0F);
  delay(50);

  return true;
}

// ═════════════════════════════════════════════════════════════════════════════
//  setup()
// ═════════════════════════════════════════════════════════════════════════════
void setup() {
  Serial.begin(115200);
  while (!Serial) { delay(10); }

  // ── LED ─────────────────────────────────────────────────────────────────
  led.begin();
  led.setBrightness(40);
  showRecordingState();

  // ── Button ──────────────────────────────────────────────────────────────
  pinMode(BUTTON_PIN, INPUT_PULLUP);

  // ── IMU ─────────────────────────────────────────────────────────────────
  if (!initIMU()) {
    setLED(60, 60, 0);  // Yellow = IMU error
    while (1) delay(1000);
  }

  Serial.println("SenseCore — Edge Impulse Data Forwarder");
  Serial.println("───────────────────────────────────────");
  Serial.print("Sample rate: ");
  Serial.print(SAMPLE_RATE_HZ);
  Serial.println(" Hz");
  Serial.println("Press the user button to start/stop recording.");
  Serial.println("Run:  edge-impulse-data-forwarder --frequency 100");
  Serial.println();

  lastSampleUs = micros();
}

// ═════════════════════════════════════════════════════════════════════════════
//  loop()
// ═════════════════════════════════════════════════════════════════════════════
void loop() {
  unsigned long now = millis();

  // ── Button handling (toggle recording) ─────────────────────────────────
  if (digitalRead(BUTTON_PIN) == LOW && (now - lastButtonPress > DEBOUNCE_MS)) {
    lastButtonPress = now;
    recording = !recording;
    showRecordingState();

    if (recording) {
      Serial.println(">> Recording started");
    } else {
      Serial.println(">> Recording stopped");
    }

    // Wait for button release to avoid repeated toggles
    while (digitalRead(BUTTON_PIN) == LOW) {
      delay(1);
    }
  }

  // ── Sample and stream at the configured rate ──────────────────────────
  unsigned long nowUs = micros();
  if (nowUs - lastSampleUs >= SAMPLE_INTERVAL_US) {
    lastSampleUs += SAMPLE_INTERVAL_US;

    // Always read the IMU to keep the FIFO flushed, but only print
    // when recording is active.
    uint8_t raw[12];
    imuBurstRead(REG_ACCEL_DATA_X1, raw, 12);

    if (recording) {
      int16_t rawAx = (int16_t)((raw[0]  << 8) | raw[1]);
      int16_t rawAy = (int16_t)((raw[2]  << 8) | raw[3]);
      int16_t rawAz = (int16_t)((raw[4]  << 8) | raw[5]);
      int16_t rawGx = (int16_t)((raw[6]  << 8) | raw[7]);
      int16_t rawGy = (int16_t)((raw[8]  << 8) | raw[9]);
      int16_t rawGz = (int16_t)((raw[10] << 8) | raw[11]);

      float ax = rawAx / ACCEL_SENSITIVITY;
      float ay = rawAy / ACCEL_SENSITIVITY;
      float az = rawAz / ACCEL_SENSITIVITY;
      float gx = rawGx / GYRO_SENSITIVITY;
      float gy = rawGy / GYRO_SENSITIVITY;
      float gz = rawGz / GYRO_SENSITIVITY;

      // Edge Impulse data forwarder format: comma-separated values, \r\n
      Serial.print(ax, 4);  Serial.print(',');
      Serial.print(ay, 4);  Serial.print(',');
      Serial.print(az, 4);  Serial.print(',');
      Serial.print(gx, 4);  Serial.print(',');
      Serial.print(gy, 4);  Serial.print(',');
      Serial.print(gz, 4);
      Serial.print("\r\n");
    }
  }
}
