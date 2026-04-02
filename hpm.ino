#include <ESP8266WiFi.h>
#include <FirebaseESP8266.h>
#include <Wire.h>
#include "MAX30105.h"
#include "spo2_algorithm.h"

// WiFi Credentials
#define WIFI_SSID "Braniax"
#define WIFI_PASSWORD "aaaaaaaa"

// Firebase Credentials
#define FIREBASE_HOST "vitalwatch123-default-rtdb.firebaseio.com"
#define FIREBASE_AUTH "AIzaSyDHbSqJ0CPPGget2JsRZxXwCDY_A7uwC5E"
#define USER_EMAIL "braniax123@gmail.com"
#define USER_PASSWORD "aaaaaaaa"

// Firebase object
FirebaseData fbdo;
FirebaseAuth auth;
FirebaseConfig config;

MAX30105 particleSensor;
#define OUR_BUFFER_SIZE 50

uint32_t irBuffer[OUR_BUFFER_SIZE];
uint32_t redBuffer[OUR_BUFFER_SIZE];

bool resultPrinted = false;

void setup() {
  Serial.begin(115200);
  Wire.begin();

  // Connect to Wi-Fi
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  Serial.print("🔌 Connecting to WiFi");
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }
  Serial.println("\n✅ WiFi connected.");

  // Firebase config
  config.api_key = FIREBASE_AUTH;
  config.database_url = FIREBASE_HOST;
  auth.user.email = USER_EMAIL;
  auth.user.password = USER_PASSWORD;

  Firebase.begin(&config, &auth);
  Firebase.reconnectWiFi(true);

  // Initialize sensor
  if (!particleSensor.begin(Wire, I2C_SPEED_STANDARD)) {
    Serial.println("❌ MAX30102 not found. Check wiring.");
    while (1);
  }

  particleSensor.setup(60, 4, 2, 100, 411, 4096);
  particleSensor.setPulseAmplitudeRed(0x1F);
  particleSensor.setPulseAmplitudeIR(0x1F);

  Serial.println("🟢 Sensor ready. Place your finger on the sensor.");
}

void loop() {
  if (resultPrinted) return;

  long ir = particleSensor.getIR();
  if (ir < 50000) {
    Serial.println("🟡 Waiting for stable finger contact...");
    delay(500);
    return;
  }

  Serial.println("📊 Collecting samples...");
  for (byte i = 0; i < OUR_BUFFER_SIZE; i++) {
    while (!particleSensor.available()) particleSensor.check();
    redBuffer[i] = particleSensor.getRed();
    irBuffer[i] = particleSensor.getIR();
    particleSensor.nextSample();
  }

  int32_t spo2;
  int8_t validSPO2;
  int32_t heartRate;
  int8_t validHeartRate;

  maxim_heart_rate_and_oxygen_saturation(
    irBuffer, OUR_BUFFER_SIZE, redBuffer,
    &spo2, &validSPO2, &heartRate, &validHeartRate
  );

  // Filter unreasonable heart rate values
  if (heartRate < 30 || heartRate > 220 || !validHeartRate) {
    Serial.println("⚠️ Invalid heart rate detected. Skipping upload.");
    return;
  }

  // Filter unreasonable SpO2 values
  if (spo2 < 70 || spo2 > 100 || !validSPO2) {
    Serial.println("⚠️ Invalid SpO₂ detected. Skipping upload.");
    return;
  }

  Serial.print("❤ Heart Rate (BPM): ");
  Serial.println(heartRate);
  Serial.print("🫁 SpO₂ (%): ");
  Serial.println(spo2);

  // Upload to Firebase
  if (Firebase.ready()) {
    String path = "/vitals";
    FirebaseJson json;
    json.set("heartRate", heartRate);
    json.set("spo2", spo2);
    json.set("timestamp", millis());

    if (Firebase.pushJSON(fbdo, path, json)) {
      Serial.println("✅ Data uploaded to Firebase!");
    } else {
      Serial.print("❌ Firebase error: ");
      Serial.println(fbdo.errorReason());
    }
  }

  resultPrinted = true;
}
