/*
 * SenseCore — Basic IMU Reading Example
 *
 * Reads 6-axis data (accelerometer + gyroscope) from the on-board
 * ICM-42688-P IMU over SPI and prints the values to Serial at 50 Hz.
 *
 * Output is formatted for the Arduino Serial Plotter:
 *   accX  accY  accZ  gyroX  gyroY  gyroZ
 *
 * Hardware:
 *   - SenseCore board (ESP32-S3 + ICM-42688-P)
 *   - SPI wiring: MOSI=11, MISO=10, SCK=9, CS=6
 *
 * Board setup:
 *   - Board:  ESP32-S3 Dev Module
 *   - USB CDC On Boot: Enabled
 *   - Flash Size: 16MB
 *   - PSRAM: OPI PSRAM
 *
 * ICM-42688-P datasheet:
 *   https://invensense.tdk.com/products/motion-tracking/6-axis/icm-42688-p/
 */

#include <SPI.h>

// ── Pin assignments ─────────────────────────────────────────────────────────
#define IMU_MOSI  11
#define IMU_MISO  10
#define IMU_SCK    9
#define IMU_CS     6
#define IMU_INT1  13
#define IMU_INT2  12

// ── ICM-42688-P register addresses ──────────────────────────────────────────
// User Bank 0
#define REG_DEVICE_CONFIG     0x11
#define REG_DRIVE_CONFIG      0x13
#define REG_INT_CONFIG        0x14
#define REG_TEMP_DATA1        0x1D
#define REG_TEMP_DATA0        0x1E
#define REG_ACCEL_DATA_X1     0x1F
#define REG_ACCEL_DATA_X0     0x20
#define REG_ACCEL_DATA_Y1     0x21
#define REG_ACCEL_DATA_Y0     0x22
#define REG_ACCEL_DATA_Z1     0x23
#define REG_ACCEL_DATA_Z0     0x24
#define REG_GYRO_DATA_X1      0x25
#define REG_GYRO_DATA_X0      0x26
#define REG_GYRO_DATA_Y1      0x27
#define REG_GYRO_DATA_Y0      0x28
#define REG_GYRO_DATA_Z1      0x29
#define REG_GYRO_DATA_Z0      0x2A
#define REG_INT_STATUS        0x2D
#define REG_PWR_MGMT0         0x4E
#define REG_GYRO_CONFIG0      0x4F
#define REG_ACCEL_CONFIG0     0x50
#define REG_GYRO_CONFIG1      0x51
#define REG_GYRO_ACCEL_CONFIG0 0x52
#define REG_WHO_AM_I          0x75
#define REG_BANK_SEL          0x76

// Expected WHO_AM_I value for ICM-42688-P
#define ICM42688_WHO_AM_I     0x47

// ── SPI settings ────────────────────────────────────────────────────────────
// ICM-42688-P supports SPI up to 24 MHz; we use 8 MHz for reliability.
#define SPI_CLOCK_HZ  8000000
SPISettings imuSPISettings(SPI_CLOCK_HZ, MSBFIRST, SPI_MODE0);

// ── Sensitivity scale factors ───────────────────────────────────────────────
// ±16 g full-scale  => 2048 LSB/g
// ±2000 dps full-scale => 16.4 LSB/dps
#define ACCEL_SENSITIVITY  2048.0f
#define GYRO_SENSITIVITY   16.4f

// ── Output rate ─────────────────────────────────────────────────────────────
#define PRINT_INTERVAL_MS  20  // 50 Hz Serial output

// ── Forward declarations ────────────────────────────────────────────────────
void    imuWriteRegister(uint8_t reg, uint8_t value);
uint8_t imuReadRegister(uint8_t reg);
void    imuReadRegisters(uint8_t startReg, uint8_t *buffer, uint8_t count);

// ═════════════════════════════════════════════════════════════════════════════
//  SPI helper functions
// ═════════════════════════════════════════════════════════════════════════════

/*
 * Write a single byte to an ICM-42688-P register.
 *   Bit 7 of the first byte = 0 for write.
 */
void imuWriteRegister(uint8_t reg, uint8_t value) {
  SPI.beginTransaction(imuSPISettings);
  digitalWrite(IMU_CS, LOW);
  SPI.transfer(reg & 0x7F);   // Bit 7 = 0 → write
  SPI.transfer(value);
  digitalWrite(IMU_CS, HIGH);
  SPI.endTransaction();
}

/*
 * Read a single byte from an ICM-42688-P register.
 *   Bit 7 of the first byte = 1 for read.
 */
uint8_t imuReadRegister(uint8_t reg) {
  uint8_t value;
  SPI.beginTransaction(imuSPISettings);
  digitalWrite(IMU_CS, LOW);
  SPI.transfer(reg | 0x80);   // Bit 7 = 1 → read
  value = SPI.transfer(0x00);
  digitalWrite(IMU_CS, HIGH);
  SPI.endTransaction();
  return value;
}

/*
 * Burst-read multiple consecutive registers starting at startReg.
 */
void imuReadRegisters(uint8_t startReg, uint8_t *buffer, uint8_t count) {
  SPI.beginTransaction(imuSPISettings);
  digitalWrite(IMU_CS, LOW);
  SPI.transfer(startReg | 0x80);
  for (uint8_t i = 0; i < count; i++) {
    buffer[i] = SPI.transfer(0x00);
  }
  digitalWrite(IMU_CS, HIGH);
  SPI.endTransaction();
}

// ═════════════════════════════════════════════════════════════════════════════
//  setup()
// ═════════════════════════════════════════════════════════════════════════════
void setup() {
  Serial.begin(115200);
  while (!Serial) { delay(10); }  // Wait for USB CDC serial connection
  Serial.println("SenseCore — Basic IMU Example");
  Serial.println("─────────────────────────────");

  // ── Initialise SPI bus ──────────────────────────────────────────────────
  pinMode(IMU_CS, OUTPUT);
  digitalWrite(IMU_CS, HIGH);  // Deselect IMU

  SPI.begin(IMU_SCK, IMU_MISO, IMU_MOSI, IMU_CS);

  // Small delay for ICM-42688-P to come out of reset
  delay(100);

  // ── Verify WHO_AM_I ─────────────────────────────────────────────────────
  uint8_t whoAmI = imuReadRegister(REG_WHO_AM_I);
  Serial.print("WHO_AM_I: 0x");
  Serial.println(whoAmI, HEX);

  if (whoAmI != ICM42688_WHO_AM_I) {
    Serial.println("ERROR: ICM-42688-P not found! Check wiring.");
    while (1) { delay(1000); }  // Halt
  }
  Serial.println("ICM-42688-P detected.");

  // ── Reset device ────────────────────────────────────────────────────────
  imuWriteRegister(REG_DEVICE_CONFIG, 0x01);  // Soft reset
  delay(50);  // Wait for reset to complete

  // ── Select User Bank 0 ─────────────────────────────────────────────────
  imuWriteRegister(REG_BANK_SEL, 0x00);

  // ── Configure gyroscope ─────────────────────────────────────────────────
  // GYRO_CONFIG0: ±2000 dps (bits 7:5 = 000), 200 Hz ODR (bits 3:0 = 0111)
  imuWriteRegister(REG_GYRO_CONFIG0, 0x07);

  // ── Configure accelerometer ─────────────────────────────────────────────
  // ACCEL_CONFIG0: ±16 g (bits 7:5 = 001), 200 Hz ODR (bits 3:0 = 0111)
  imuWriteRegister(REG_ACCEL_CONFIG0, 0x27);

  // ── Configure anti-alias filter bandwidth ───────────────────────────────
  // GYRO_ACCEL_CONFIG0: set accel and gyro BW to ODR/4
  imuWriteRegister(REG_GYRO_ACCEL_CONFIG0, 0x44);

  // ── Power on accel and gyro in Low-Noise mode ──────────────────────────
  // PWR_MGMT0: Gyro LN mode (bits 3:2 = 11), Accel LN mode (bits 1:0 = 11)
  imuWriteRegister(REG_PWR_MGMT0, 0x0F);
  delay(50);  // Wait for sensors to stabilise

  Serial.println("IMU configured: ±16 g accel, ±2000 dps gyro, 200 Hz ODR");
  Serial.println();

  // Print header for Serial Plotter (tab-separated labels)
  Serial.println("accX\taccY\taccZ\tgyroX\tgyroY\tgyroZ");
}

// ═════════════════════════════════════════════════════════════════════════════
//  loop()
// ═════════════════════════════════════════════════════════════════════════════
void loop() {
  static unsigned long lastPrint = 0;
  unsigned long now = millis();

  if (now - lastPrint < PRINT_INTERVAL_MS) {
    return;  // Not time to print yet
  }
  lastPrint = now;

  // ── Burst-read 12 bytes: accel XYZ (6 bytes) + gyro XYZ (6 bytes) ─────
  uint8_t rawData[12];
  imuReadRegisters(REG_ACCEL_DATA_X1, rawData, 12);

  // ── Assemble 16-bit signed values (big-endian from sensor) ─────────────
  int16_t rawAccX  = (int16_t)((rawData[0]  << 8) | rawData[1]);
  int16_t rawAccY  = (int16_t)((rawData[2]  << 8) | rawData[3]);
  int16_t rawAccZ  = (int16_t)((rawData[4]  << 8) | rawData[5]);
  int16_t rawGyroX = (int16_t)((rawData[6]  << 8) | rawData[7]);
  int16_t rawGyroY = (int16_t)((rawData[8]  << 8) | rawData[9]);
  int16_t rawGyroZ = (int16_t)((rawData[10] << 8) | rawData[11]);

  // ── Convert to physical units ──────────────────────────────────────────
  float accX  = rawAccX  / ACCEL_SENSITIVITY;   // g
  float accY  = rawAccY  / ACCEL_SENSITIVITY;   // g
  float accZ  = rawAccZ  / ACCEL_SENSITIVITY;   // g
  float gyroX = rawGyroX / GYRO_SENSITIVITY;    // dps
  float gyroY = rawGyroY / GYRO_SENSITIVITY;    // dps
  float gyroZ = rawGyroZ / GYRO_SENSITIVITY;    // dps

  // ── Print tab-separated values (Arduino Serial Plotter format) ─────────
  Serial.print(accX, 3);   Serial.print('\t');
  Serial.print(accY, 3);   Serial.print('\t');
  Serial.print(accZ, 3);   Serial.print('\t');
  Serial.print(gyroX, 2);  Serial.print('\t');
  Serial.print(gyroY, 2);  Serial.print('\t');
  Serial.println(gyroZ, 2);
}
