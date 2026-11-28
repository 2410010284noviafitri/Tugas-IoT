#include <WiFi.h>
#include <PubSubClient.h>
#include <DHT.h>

#define NIM "2410010284"

#define DHTPIN 15
#define DHTTYPE DHT22
#define LED_PIN 2
#define BATAS_SUHU 35.0

#define T_SUHU       "iot/" NIM "/sensor/suhu"
#define T_LED        "iot/" NIM "/aktuator/led"
#define T_STATUS_LED "iot/" NIM "/status/led"
#define T_PWM        "iot/" NIM "/aktuator/pwm"
#define T_ALARM      "iot/" NIM "/alarm/suhu"

const char* ssid = "Wokwi-GUEST";
const char* password = "";
const char* mqtt_server = "broker.emqx.io";
const int mqtt_port = 1883;

WiFiClient espClient;
PubSubClient client(espClient);
DHT dht(DHTPIN, DHTTYPE);
unsigned long lastPublish = 0;

#define PWM_FREQ 5000
#define PWM_RES 8
#define PWM_CH 5

void pwmInit() {
#if ESP_ARDUINO_VERSION_MAJOR >= 3
  ledcAttach(LED_PIN, PWM_FREQ, PWM_RES);
#else
  ledcSetup(PWM_CH, PWM_FREQ, PWM_RES);
  ledcAttachPin(LED_PIN, PWM_CH);
#endif
}
void pwmWrite(int duty) {
#if ESP_ARDUINO_VERSION_MAJOR >= 3
  ledcWrite(LED_PIN, duty);
#else
  ledcWrite(PWM_CH, duty);
#endif
}

void setLed(int duty) {
  duty = constrain(duty, 0, 255);
  pwmWrite(duty);
  client.publish(T_STATUS_LED, duty > 0 ? "ON" : "OFF", true);
  Serial.printf("[LED] duty=%d\n", duty);
}

void setup_wifi() {
  Serial.print("Connecting WiFi");
  WiFi.begin(ssid, password, 6);
  while (WiFi.status() != WL_CONNECTED) { delay(500); Serial.print("."); }
  Serial.println("\nWiFi connected");
}

void callback(char* topic, byte* payload, unsigned int length) {
  String msg = "";
  for (unsigned int i = 0; i < length; i++) msg += (char)payload[i];
  msg.trim();
  String t = String(topic);
  Serial.printf("[TERIMA] %s = %s\n", topic, msg.c_str());

  if (t == T_LED) {
    if (msg == "ON") setLed(255);
    else if (msg == "OFF") setLed(0);
  } else if (t == T_PWM) {
    setLed(msg.toInt());
  }
}

void reconnect() {
  while (!client.connected()) {
    Serial.print("Connecting MQTT...");
    String clientId = "esp32-" NIM "-" + String(random(0xffff), HEX);
    if (client.connect(clientId.c_str())) {
      Serial.println("connected");
      client.subscribe(T_LED);
      client.subscribe(T_PWM);
      client.publish(T_STATUS_LED, "OFF", true);
    } else {
      Serial.printf("gagal rc=%d\n", client.state());
      delay(3000);
    }
  }
}

void setup() {
  Serial.begin(115200);
  pwmInit();
  pwmWrite(0);
  dht.begin();
  setup_wifi();
  client.setServer(mqtt_server, mqtt_port);
  client.setCallback(callback);
}

void loop() {
  if (!client.connected()) reconnect();
  client.loop();

  if (millis() - lastPublish >= 5000) {
    lastPublish = millis();
    float t = dht.readTemperature();
    if (isnan(t)) { Serial.println("Gagal baca DHT22"); return; }

    client.publish(T_SUHU, String(t, 1).c_str());
    Serial.printf("[KIRIM] suhu = %.1f\n", t);

    if (t > BATAS_SUHU) {
      String a = "ALARM: Suhu tinggi " + String(t, 1) + " C";
      client.publish(T_ALARM, a.c_str());
      Serial.println("[KIRIM] " + a);
    } else {
      client.publish(T_ALARM, "NORMAL");
    }
  }
}