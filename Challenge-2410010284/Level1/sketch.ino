#include <WiFi.h>
#include <PubSubClient.h>
#include <DHT.h>

#define NIM "2410010284"

#define DHTPIN 15
#define DHTTYPE DHT22
#define LED_PIN 2

#define T_SUHU       "iot/" NIM "/sensor/suhu"
#define T_LED        "iot/" NIM "/aktuator/led"
#define T_STATUS_LED "iot/" NIM "/status/led"

const char* ssid = "Wokwi-GUEST";
const char* password = "";
const char* mqtt_server = "broker.emqx.io";
const int mqtt_port = 1883;

WiFiClient espClient;
PubSubClient client(espClient);
DHT dht(DHTPIN, DHTTYPE);
unsigned long lastPublish = 0;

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
  Serial.printf("[TERIMA] %s = %s\n", topic, msg.c_str());

  if (String(topic) == T_LED) {
    if (msg == "ON") {
      digitalWrite(LED_PIN, HIGH);
      client.publish(T_STATUS_LED, "ON", true);
      Serial.println("[KIRIM] status LED = ON");
    } else if (msg == "OFF") {
      digitalWrite(LED_PIN, LOW);
      client.publish(T_STATUS_LED, "OFF", true);
      Serial.println("[KIRIM] status LED = OFF");
    }
  }
}

void reconnect() {
  while (!client.connected()) {
    Serial.print("Connecting MQTT...");
    String clientId = "esp32-" NIM "-" + String(random(0xffff), HEX);
    if (client.connect(clientId.c_str())) {
      Serial.println("connected");
      client.subscribe(T_LED);
      client.publish(T_STATUS_LED, "OFF", true);
    } else {
      Serial.printf("gagal rc=%d, coba lagi 3 detik\n", client.state());
      delay(3000);
    }
  }
}

void setup() {
  Serial.begin(115200);
  pinMode(LED_PIN, OUTPUT);
  digitalWrite(LED_PIN, LOW);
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
  }
}