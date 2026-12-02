
#include <Wire.h>
#include <math.h>
#include <WiFi.h>
#include <HTTPClient.h>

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
//                 BACKEND CONFIGURATION
// ==================================================

const char* BACKEND_URL     = "https://smart-road-accident-backend.vercel.app";
const char* WORKER_EMAIL    = "yoha@gmail.com";
const char* WORKER_PASSWORD = "yoha@123";
const char* DEVICE_ID       = "wokwi-esp32-001";

String bearerToken = "";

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
const int GAS_THRESHOLD = 3800;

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
//                 LOGIN FUNCTION
// ==================================================

void loginToBackend() {

  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("Login skipped — no WiFi.");
    return;
  }

  Serial.println("Logging in to backend...");

  HTTPClient http;

  String url = String(BACKEND_URL) + "/api/auth/login";
  http.begin(url);
  http.addHeader("Content-Type", "application/json");

  String body = "{\"email\":\"" + String(WORKER_EMAIL) + "\","
                + "\"password\":\"" + String(WORKER_PASSWORD) + "\"}";

  int code = http.POST(body);

  Serial.print("Login HTTP code: ");
  Serial.println(code);

  if (code == 200) {

    String response = http.getString();
    Serial.println("Login response: " + response);

    // Parse token from: {"accessToken":"..."}
    int tokenStart = response.indexOf("\"accessToken\":\"") + 15;
    int tokenEnd   = response.indexOf("\"", tokenStart);

    if (tokenStart > 15 && tokenEnd > tokenStart) {

      bearerToken = response.substring(tokenStart, tokenEnd);

      Serial.println("Token obtained successfully.");

    } else {

      Serial.println("Could not parse token from response.");
    }

  } else {

    Serial.print("Login failed. Response: ");
    Serial.println(http.getString());
  }

  http.end();
}

// ==================================================
//                 POST ACCIDENT FUNCTION
// ==================================================

void postAccident(String eventType, String notes) {

  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("No WiFi — accident not posted.");
    return;
  }

  if (bearerToken.length() == 0) {
    Serial.println("No token — attempting login...");
    loginToBackend();
    if (bearerToken.length() == 0) {
      Serial.println("Login failed — cannot post accident.");
      return;
    }
  }

  HTTPClient http;

  String url = String(BACKEND_URL) + "/api/accidents";
  http.begin(url);
  http.addHeader("Content-Type", "application/json");
  http.addHeader("Authorization", "Bearer " + bearerToken);

  String json = "{";
  json += "\"deviceId\":\"" + String(DEVICE_ID) + "\",";
  json += "\"eventType\":\"" + eventType + "\",";
  json += "\"latitude\":"   + String(latitude, 6) + ",";
  json += "\"longitude\":"  + String(longitude, 6) + ",";
  json += "\"source\":\"wokwi-simulation\",";
  json += "\"notes\":\""    + notes + "\"";
  json += "}";

  Serial.println("Posting accident to backend...");
  Serial.println("URL: " + url);
  Serial.println("Body: " + json);

  int code = http.POST(json);

  Serial.print("POST /api/accidents response: ");
  Serial.println(code);

  if (code == 401) {
    Serial.println("Token expired. Will re-login on next alert.");
    bearerToken = "";
  } else if (code == 201) {
    Serial.println("Accident posted successfully!");
    Serial.println(http.getString());
  } else {
    Serial.print("Unexpected response: ");
    Serial.println(http.getString());
  }

  http.end();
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
         millis() - startTime < 30000) {

    delay(500);
    Serial.print(".");
  }

  if (WiFi.status() == WL_CONNECTED) {

    Serial.println("\nWiFi connected!");

    Serial.println(WiFi.localIP());

    loginToBackend();

  } else {

    Serial.println("\nWiFi unavailable.");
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

  Serial.print("WiFi: ");
  Serial.println(WiFi.status() == WL_CONNECTED ? "CONNECTED" : "DISCONNECTED");

  Serial.print("Token: ");
  Serial.println(bearerToken.length() > 0 ? "OK" : "MISSING");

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
  Serial.print(gasValue);
  Serial.print(" (threshold: ");
  Serial.print(GAS_THRESHOLD);
  Serial.println(")");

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

      postAccident("ACCIDENT", "Impact detected by MPU6050");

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

      postAccident("FIRE", "High temperature or gas detected");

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

      postAccident("ACCIDENT", "Impact detected by MPU6050");

      accidentAlertSent = true;
    }

    if (!fireAlertSent) {

      postAccident("FIRE", "High temperature or gas detected");

      fireAlertSent = true;
    }
  }
}
