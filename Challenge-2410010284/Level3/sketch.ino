#include <WiFi.h>
#include <PubSubClient.h>
#include "DHT.h"
#include <ESP32Servo.h>

#define NIM "2410010284"

const char* WIFI_SSID = "Wokwi-GUEST";
const char* WIFI_PASS = "";
const char* MQTT_HOST = "broker.emqx.io";
const int   MQTT_PORT = 1883;

#define DHT_PIN    15
#define LED_PIN    2
#define BUZZER_PIN 4
#define SERVO_PIN  13
#define SUHU_BATAS 35.0

// Topik perintah (dari Node-RED) dan data (dari ESP32)
const char* T_SUHU      = "iot/" NIM "/sensor/suhu";
const char* T_LED       = "iot/" NIM "/aktuator/led";
const char* T_ST_LED    = "iot/" NIM "/status/led";
const char* T_PWM       = "iot/" NIM "/aktuator/pwm";
const char* T_ALARM     = "iot/" NIM "/alarm/suhu";
const char* T_MODE      = "iot/" NIM "/mode";
const char* T_BUZZER    = "iot/" NIM "/aktuator/buzzer";
const char* T_SERVO     = "iot/" NIM "/aktuator/servo";
const char* T_ST_MODE   = "iot/" NIM "/status/mode";
const char* T_ST_BUZZER = "iot/" NIM "/status/buzzer";
const char* T_ST_SERVO  = "iot/" NIM "/status/servo";

DHT dht(DHT_PIN, DHT22);
WiFiClient espClient;
PubSubClient client(espClient);
Servo servo;

bool autoMode = false;       // default MANUAL
bool ledOn = false;
bool buzzerOn = false;
int servoAngle = 0;
int lastDuty = 255;
float lastTemp = NAN;
unsigned long lastPublish = 0;

// ---------- LED ----------
void setLedDuty(int v) {
#if ESP_ARDUINO_VERSION_MAJOR >= 3
  ledcWrite(LED_PIN, v);
#else
  ledcWrite(0, v);
#endif
}

void publishLed()    { client.publish(T_ST_LED, ledOn ? "ON" : "OFF", true); }
void publishMode()   { client.publish(T_ST_MODE, autoMode ? "AUTO" : "MANUAL", true); }
void publishBuzzer() { client.publish(T_ST_BUZZER, buzzerOn ? "ON" : "OFF", true); }
void publishServo()  { client.publish(T_ST_SERVO, String(servoAngle).c_str(), true); }

void applyLed(int duty) {
  duty = constrain(duty, 0, 255);
  setLedDuty(duty);
  ledOn = duty > 0;
  if (duty > 0) lastDuty = duty;
  Serial.print("[LED] duty=");
  Serial.println(duty);
  publishLed();
}

// ---------- Buzzer & Servo ----------
void applyBuzzer(bool on) {
  buzzerOn = on;
  if (on) tone(BUZZER_PIN, 1000);
  else noTone(BUZZER_PIN);
  Serial.print("[BUZZER] ");
  Serial.println(on ? "ON" : "OFF");
  publishBuzzer();
}

void applyServo(int angle) {
  servoAngle = constrain(angle, 0, 180);
  servo.write(servoAngle);
  Serial.print("[SERVO] ");
  Serial.print(servoAngle);
  Serial.println(" derajat");
  publishServo();
}

// Logika mode AUTO
void runAuto(float t) {
  bool panas = t > SUHU_BATAS;
  applyBuzzer(panas);
  applyServo(panas ? 90 : 0);
}

// ---------- MQTT callback ----------
void callback(char* topic, byte* payload, unsigned int length) {
  String msg;
  for (unsigned int i = 0; i < length; i++) msg += (char)payload[i];
  msg.trim();
  msg.toUpperCase();

  Serial.print("[TERIMA] ");
  Serial.print(topic);
  Serial.print(" = ");
  Serial.println(msg);

  String t = String(topic);

  if (t == T_LED) {
    if (msg == "ON") applyLed(lastDuty);
    else if (msg == "OFF") applyLed(0);
  }
  else if (t == T_PWM) {
    applyLed(msg.toInt());
  }
  else if (t == T_MODE) {
    if (msg == "AUTO") autoMode = true;
    else if (msg == "MANUAL") autoMode = false;
    else return;
    Serial.print("[MODE] ");
    Serial.println(autoMode ? "AUTO" : "MANUAL");
    publishMode();
    if (autoMode && !isnan(lastTemp)) runAuto(lastTemp);
  }
  else if (t == T_BUZZER) {
    if (autoMode) {
      Serial.println("Ditolak: mode AUTO");
      publishBuzzer();
    } else {
      applyBuzzer(msg == "ON");
    }
  }
  else if (t == T_SERVO) {
    if (autoMode) {
      Serial.println("Ditolak: mode AUTO");
      publishServo();
    } else {
      applyServo(msg.toInt());
    }
  }
}

// ---------- Koneksi ----------
void connectWiFi() {
  Serial.print("Connecting WiFi");
  WiFi.begin(WIFI_SSID, WIFI_PASS, 6);
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }
  Serial.println("\nWiFi connected");
}

void reconnectMQTT() {
  while (!client.connected()) {
    Serial.print("Connecting MQTT...");
    String id = String("esp32-") + NIM + "-" + String(random(0xffff), HEX);
    if (client.connect(id.c_str())) {
      Serial.println("MQTT connected");
      client.subscribe(T_LED);
      client.subscribe(T_PWM);
      client.subscribe(T_MODE);
      client.subscribe(T_BUZZER);
      client.subscribe(T_SERVO);
      publishLed();
      publishMode();
      publishBuzzer();
      publishServo();
    } else {
      Serial.print(" gagal, rc=");
      Serial.println(client.state());
      delay(3000);
    }
  }
}

void setup() {
  Serial.begin(115200);

#if ESP_ARDUINO_VERSION_MAJOR >= 3
  ledcAttach(LED_PIN, 5000, 8);
#else
  ledcSetup(0, 5000, 8);
  ledcAttachPin(LED_PIN, 0);
#endif
  setLedDuty(0);

  pinMode(BUZZER_PIN, OUTPUT);
  ESP32PWM::allocateTimer(2);
  ESP32PWM::allocateTimer(3);
  servo.setPeriodHertz(50);
  servo.attach(SERVO_PIN, 500, 2400);
  servo.write(0);

  dht.begin();
  connectWiFi();
  client.setServer(MQTT_HOST, MQTT_PORT);
  client.setCallback(callback);
}

void loop() {
  if (!client.connected()) reconnectMQTT();
  client.loop();

  if (millis() - lastPublish >= 5000) {
    lastPublish = millis();
    float t = dht.readTemperature();
    if (isnan(t)) {
      Serial.println("Gagal baca DHT22");
      return;
    }
    lastTemp = t;
    client.publish(T_SUHU, String(t, 1).c_str());
    Serial.print("[KIRIM] suhu = ");
    Serial.println(t, 1);

    client.publish(T_ALARM, t > SUHU_BATAS ? "ALARM" : "NORMAL");
    if (t > SUHU_BATAS) Serial.println("!!! ALARM suhu > 35C");

    if (autoMode) runAuto(t);
  }
}
