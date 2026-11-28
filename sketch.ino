
#include <Wire.h>
#include <math.h>
#include <WiFi.h>
#include <HTTPClient.h>
#include <WiFiClientSecure.h>
#include <mbedtls/md.h>
#include <time.h>

#include <Adafruit_MPU6050.h>
#include <Adafruit_Sensor.h>
#include <DHTesp.h>
#include <ESP32Servo.h>
#include <LiquidCrystal_I2C.h>

// ==================================================
//                 PIN CONFIGURATION
// ==================================================

#define DHT_PIN       4
#define MQ2_PIN       34

#define BUZZER_PIN    25

#define GREEN_LED     26
#define RED_LED       27
#define YELLOW_LED    14

#define SERVO_PIN     18

// ==================================================
//                 COMPONENT OBJECTS
// ==================================================

Adafruit_MPU6050 mpu;
DHTesp dht;
Servo valve;

LiquidCrystal_I2C lcd(0x27, 16, 2);

// ==================================================
//                 WIFI CONFIGURATION
// ==================================================

const char* WIFI_NAME = "Wokwi-GUEST";
const char* WIFI_PASSWORD = "";

// ==================================================
//             BACKEND API CONFIGURATION
// ==================================================
// Smart Road Accident Detection API.
// Leave API_BASE_URL empty to keep alerts serial-only.

const char* API_BASE_URL  = "";                  // e.g. "https://your-api.example.com"

const char* DEVICE_ID     = "car-safety-01";

const char* DEVICE_SECRET = "change-me";

// ==================================================
//                 SIMULATED GPS
// ==================================================

float latitude = 9.0192;
float longitude = 38.7525;

// ==================================================
//                 DETECTION THRESHOLDS
// ==================================================

const float ACCIDENT_THRESHOLD = 15.0;
const float FIRE_TEMPERATURE = 60.0;
const int GAS_THRESHOLD = 1800;

// ==================================================
//                 SYSTEM VARIABLES
// ==================================================

bool accidentDetected = false;
bool fireDetected = false;

bool accidentAlertSent = false;
bool fireAlertSent = false;

unsigned long previousRead = 0;

const unsigned long SENSOR_INTERVAL = 1000;

// ==================================================
//                 LCD DISPLAY FUNCTION
// ==================================================

void lcdLine(int row, String message) {

  lcd.setCursor(0, row);

  while (message.length() < 16) {
    message += " ";
  }

  lcd.print(message.substring(0, 16));
}

// ==================================================
//                 BUZZER CONTROL FUNCTION
// ==================================================

void controlBuzzer() {

  // Buzzer ON if accident OR fire is detected.
  if (accidentDetected || fireDetected) {

    digitalWrite(BUZZER_PIN, HIGH);

  }

  // Buzzer OFF only when both conditions are normal.
  else {

    digitalWrite(BUZZER_PIN, LOW);

  }
}

// ==================================================
//             HMAC-SHA256 SIGNATURE
// ==================================================

String hmacSha256Hex(const String& payload, const String& key) {

  byte digest[32];

  mbedtls_md_context_t ctx;

  mbedtls_md_init(&ctx);

  mbedtls_md_setup(
    &ctx,
    mbedtls_md_info_from_type(MBEDTLS_MD_SHA256),
    1
  );

  mbedtls_md_hmac_starts(
    &ctx,
    (const unsigned char*)key.c_str(),
    key.length()
  );

  mbedtls_md_hmac_update(
    &ctx,
    (const unsigned char*)payload.c_str(),
    payload.length()
  );

  mbedtls_md_hmac_finish(&ctx, digest);

  mbedtls_md_free(&ctx);

  char hex[65];

  for (int i = 0; i < 32; i++) {
    sprintf(hex + i * 2, "%02x", digest[i]);
  }

  hex[64] = '\0';

  return String(hex);
}

// ==================================================
//              SEND INCIDENT REPORT
// ==================================================
// POST /api/accidents
// Headers: X-Device-Id, X-Timestamp, X-Signature
// X-Signature = hex HMAC-SHA256(DEVICE_SECRET, raw body)

void sendIncidentReport(
  const char* incidentType,
  float impact,
  float carTemperature,
  int gasValue
) {

  if (WiFi.status() != WL_CONNECTED) {

    Serial.println("API: no WiFi, report not sent.");

    return;
  }

  if (String(API_BASE_URL).length() == 0) {

    Serial.println(
      "API not configured - set API_BASE_URL, "
      "DEVICE_ID and DEVICE_SECRET."
    );

    return;
  }

  char body[320];

  snprintf(
    body,
    sizeof(body),
    "{\"type\":\"%s\",\"latitude\":%.6f,"
    "\"longitude\":%.6f,\"impact\":%.2f,"
    "\"temperature\":%.2f,\"gas\":%d}",
    incidentType,
    latitude,
    longitude,
    impact,
    carTemperature,
    gasValue
  );

  String timestamp = String((unsigned long)time(nullptr));

  String signature = hmacSha256Hex(
    String(body),
    String(DEVICE_SECRET)
  );

  String url = String(API_BASE_URL) + "/api/accidents";

  HTTPClient http;

  WiFiClient plainClient;
  WiFiClientSecure secureClient;

  if (String(API_BASE_URL).startsWith("https://")) {

    // Class demo only: skips certificate validation.
    secureClient.setInsecure();
    http.begin(secureClient, url);

  } else {

    http.begin(plainClient, url);
  }

  http.setTimeout(8000);

  http.addHeader("Content-Type", "application/json");
  http.addHeader("X-Device-Id", DEVICE_ID);
  http.addHeader("X-Timestamp", timestamp);
  http.addHeader("X-Signature", signature);

  int response = http.POST(body);

  Serial.println("POST " + url);

  Serial.print("Server response: ");
  Serial.println(response);

  if (response == 200 || response == 201) {

    Serial.println("Incident report accepted.");

  } else if (response > 0) {

    Serial.println(http.getString());
  }

  http.end();
}

// ==================================================
//                 SEND ALERT FUNCTION
// ==================================================

void sendAlert(
  String alertType,
  const char* incidentType,
  float impact,
  float carTemperature,
  int gasValue
) {

  String mapsLink =
    "https://www.google.com/maps/search/hospitals/@"
    + String(latitude, 6) + ","
    + String(longitude, 6) + ",14z";

  Serial.println("\n========== EMERGENCY ALERT ==========");

  Serial.println("ALERT: " + alertType);

  Serial.print("Latitude: ");
  Serial.println(latitude, 6);

  Serial.print("Longitude: ");
  Serial.println(longitude, 6);

  Serial.println("Nearby hospital search:");
  Serial.println(mapsLink);

  Serial.println("=====================================");

  sendIncidentReport(
    incidentType,
    impact,
    carTemperature,
    gasValue
  );
}

// ==================================================
//                    SETUP
// ==================================================

void setup() {

  Serial.begin(115200);

  // Configure output pins.
  pinMode(BUZZER_PIN, OUTPUT);

  pinMode(GREEN_LED, OUTPUT);
  pinMode(RED_LED, OUTPUT);
  pinMode(YELLOW_LED, OUTPUT);

  // Initially turn OFF all outputs.
  digitalWrite(BUZZER_PIN, LOW);

  digitalWrite(GREEN_LED, LOW);
  digitalWrite(RED_LED, LOW);
  digitalWrite(YELLOW_LED, LOW);

  // Initialize I2C.
  Wire.begin(21, 22);

  // Initialize LCD.
  lcd.init();
  lcd.backlight();

  lcdLine(0, "CAR SAFETY SYS");
  lcdLine(1, "STARTING...");

  delay(2000);

  // Initialize MPU6050.
  if (!mpu.begin()) {

    lcdLine(0, "MPU6050 ERROR");
    lcdLine(1, "CHECK SENSOR");

    Serial.println("ERROR: MPU6050 not found!");

    while (true) {
      digitalWrite(BUZZER_PIN, LOW);
      delay(1000);
    }
  }

  Serial.println("MPU6050 initialized.");

  mpu.setAccelerometerRange(MPU6050_RANGE_8_G);
  mpu.setGyroRange(MPU6050_RANGE_500_DEG);
  mpu.setFilterBandwidth(MPU6050_BAND_21_HZ);

  // Initialize DHT22.
  dht.setup(DHT_PIN, DHTesp::DHT22);

  // Initialize servo.
  valve.setPeriodHertz(50);
  valve.attach(SERVO_PIN, 500, 2400);

  valve.write(0);

  // Connect WiFi.
  lcdLine(0, "CONNECTING WIFI");
  lcdLine(1, "PLEASE WAIT...");

  WiFi.begin(WIFI_NAME, WIFI_PASSWORD);

  unsigned long startTime = millis();

  while (WiFi.status() != WL_CONNECTED &&
         millis() - startTime < 15000) {

    delay(500);
    Serial.print(".");
  }

  if (WiFi.status() == WL_CONNECTED) {

    Serial.println("\nWiFi connected!");

    Serial.println(WiFi.localIP());

  } else {

    Serial.println("\nWiFi unavailable.");
  }

  // Sync the clock so X-Timestamp is real Unix time.
  configTime(0, 0, "pool.ntp.org", "time.google.com");

  Serial.print("Syncing clock");

  unsigned long clockStart = millis();

  while (time(nullptr) < 1700000000 &&
         millis() - clockStart < 10000) {

    delay(500);
    Serial.print(".");
  }

  if (time(nullptr) >= 1700000000) {

    Serial.println("\nClock synced.");

  } else {

    Serial.println(
      "\nClock not synced; signed reports may be rejected."
    );
  }

  // Initial normal display.
  lcdLine(0, "CAR SYSTEM READY");
  lcdLine(1, "MONITORING...");

  digitalWrite(GREEN_LED, HIGH);

  delay(2000);

  Serial.println("\nCAR SAFETY SYSTEM STARTED");
}

// ==================================================
//                    MAIN LOOP
// ==================================================

void loop() {

  if (millis() - previousRead < SENSOR_INTERVAL) {
    return;
  }

  previousRead = millis();

  // -----------------------------------------------
  //             READ MPU6050
  // -----------------------------------------------

  sensors_event_t acceleration;
  sensors_event_t gyro;
  sensors_event_t mpuTemperature;

  mpu.getEvent(
    &acceleration,
    &gyro,
    &mpuTemperature
  );

  float ax = acceleration.acceleration.x;
  float ay = acceleration.acceleration.y;
  float az = acceleration.acceleration.z;

  float totalAcceleration =
    sqrt(
      ax * ax +
      ay * ay +
      az * az
    );

  float impact = fabs(totalAcceleration - 9.81);

  // -----------------------------------------------
  //             READ DHT22
  // -----------------------------------------------

  TempAndHumidity data = dht.getTempAndHumidity();

  float carTemperature = data.temperature;

  // -----------------------------------------------
  //             READ MQ2
  // -----------------------------------------------

  int gasValue = analogRead(MQ2_PIN);

  // -----------------------------------------------
  //             DETECT ACCIDENT
  // -----------------------------------------------

  accidentDetected =
    (impact > ACCIDENT_THRESHOLD);

  // -----------------------------------------------
  //             DETECT FIRE
  // -----------------------------------------------

  bool highTemperature =
    (!isnan(carTemperature) &&
     carTemperature >= FIRE_TEMPERATURE);

  bool highGas =
    (gasValue >= GAS_THRESHOLD);

  fireDetected =
    (highTemperature || highGas);

  // -----------------------------------------------
  //             CONTROL BUZZER
  // -----------------------------------------------

  controlBuzzer();

  // -----------------------------------------------
  //             RESET ALERT FLAGS
  // -----------------------------------------------

  if (!accidentDetected) {
    accidentAlertSent = false;
  }

  if (!fireDetected) {
    fireAlertSent = false;
  }

  // -----------------------------------------------
  //             DISPLAY SENSOR READINGS
  // -----------------------------------------------

  Serial.println("\n========= LIVE READINGS =========");

  Serial.print("X acceleration: ");
  Serial.println(ax);

  Serial.print("Y acceleration: ");
  Serial.println(ay);

  Serial.print("Z acceleration: ");
  Serial.println(az);

  Serial.print("Total acceleration: ");
  Serial.println(totalAcceleration);

  Serial.print("Impact: ");
  Serial.println(impact);

  Serial.print("Temperature: ");
  Serial.println(carTemperature);

  Serial.print("Gas ADC: ");
  Serial.println(gasValue);

  Serial.print("Accident: ");
  Serial.println(accidentDetected ? "YES" : "NO");

  Serial.print("Fire: ");
  Serial.println(fireDetected ? "YES" : "NO");

  Serial.print("Buzzer: ");
  Serial.println(
    (accidentDetected || fireDetected) ? "ON" : "OFF"
  );

  // -----------------------------------------------
  //             NORMAL CONDITION
  // -----------------------------------------------

  if (!accidentDetected && !fireDetected) {

    digitalWrite(GREEN_LED, HIGH);
    digitalWrite(RED_LED, LOW);
    digitalWrite(YELLOW_LED, LOW);

    valve.write(0);

    lcdLine(0, "CAR STATUS: OK");

    if (isnan(carTemperature)) {

      lcdLine(1, "TEMP: SENSOR ERR");

    } else {

      lcdLine(
        1,
        "TEMP: " + String(carTemperature, 1) + " C"
      );
    }

    Serial.println("STATUS: NORMAL");
  }

  // -----------------------------------------------
  //             ACCIDENT ONLY
  // -----------------------------------------------

  else if (accidentDetected && !fireDetected) {

    digitalWrite(GREEN_LED, LOW);
    digitalWrite(RED_LED, HIGH);
    digitalWrite(YELLOW_LED, LOW);

    valve.write(0);

    lcdLine(0, "ACCIDENT ALERT!");
    lcdLine(1, "SENDING LOCATION");

    Serial.println("CAR ACCIDENT DETECTED!");

    if (!accidentAlertSent) {

      sendAlert(
        "CAR ACCIDENT DETECTED",
        "ACCIDENT",
        impact,
        carTemperature,
        gasValue
      );

      accidentAlertSent = true;
    }
  }

  // -----------------------------------------------
  //             FIRE ONLY
  // -----------------------------------------------

  else if (!accidentDetected && fireDetected) {

    digitalWrite(GREEN_LED, LOW);
    digitalWrite(RED_LED, LOW);
    digitalWrite(YELLOW_LED, HIGH);

    valve.write(90);

    lcdLine(0, "FIRE DETECTED!");
    lcdLine(1, "VALVE: OPEN");

    Serial.println("FIRE OR GAS DANGER!");

    if (!fireAlertSent) {

      sendAlert(
        "FIRE OR GAS DANGER DETECTED",
        "FIRE",
        impact,
        carTemperature,
        gasValue
      );

      fireAlertSent = true;
    }
  }

  // -----------------------------------------------
  //             ACCIDENT + FIRE
  // -----------------------------------------------

  else {

    digitalWrite(GREEN_LED, LOW);
    digitalWrite(RED_LED, HIGH);
    digitalWrite(YELLOW_LED, HIGH);

    valve.write(90);

    lcdLine(0, "ACCIDENT + FIRE");
    lcdLine(1, "VALVE: OPEN");

    Serial.println("ACCIDENT AND FIRE DETECTED!");

    if (!accidentAlertSent) {

      sendAlert(
        "CAR ACCIDENT DETECTED",
        "ACCIDENT",
        impact,
        carTemperature,
        gasValue
      );

      accidentAlertSent = true;
    }

    if (!fireAlertSent) {

      sendAlert(
        "FIRE OR GAS DANGER DETECTED",
        "FIRE",
        impact,
        carTemperature,
        gasValue
      );

      fireAlertSent = true;
    }
  }
}
