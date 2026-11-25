"""
Tugas Individu Pertemuan 10 - Simulasi perangkat IoT (pengganti ESP32)

Fungsi:
1. Mengirim suhu (simulasi DHT22) setiap 3 detik
2. Menerima perintah relay "ON"/"OFF"  -> kontrol GPIO 26 (disimulasikan)
3. Menerima nilai PWM 0-255            -> kecerahan LED GPIO 2 (disimulasikan)
4. Mengirim feedback status relay & PWM ke broker
"""
import time
import random
import threading
import paho.mqtt.client as mqtt

# ================= KONFIGURASI =================
NIM = "2410010284"    

MQTT_BROKER = "localhost"
MQTT_PORT = 1883
MQTT_CLIENT_ID = f"PythonDevice-{NIM}"

TOPIC_SUHU = f"iot/{NIM}/sensor/suhu"
TOPIC_RELAY = f"iot/{NIM}/aktuator/relay"
TOPIC_PWM = f"iot/{NIM}/aktuator/pwm"
TOPIC_STATUS_RELAY = f"iot/{NIM}/status/relay"
TOPIC_STATUS_PWM = f"iot/{NIM}/status/pwm"

PIN_RELAY = 26   # GPIO relay
PIN_LED_PWM = 2  # GPIO LED PWM
INTERVAL_PUBLISH = 3  # detik

# ================= STATE GLOBAL =================
relay_state = "OFF"
pwm_value = 0


# ================= AKTUATOR (SIMULASI) =================
# Jika dijalankan di Raspberry Pi, ganti isi fungsi ini dengan RPi.GPIO / gpiozero
def set_relay(state):
    print(f"[GPIO {PIN_RELAY}] Relay -> {state}")


def set_pwm(value):
    persen = round(value / 255 * 100)
    print(f"[GPIO {PIN_LED_PWM}] PWM LED -> {value}/255 ({persen}%)")


# ================= SENSOR =================
def baca_suhu():
    """
    Simulasi DHT22. Untuk DHT22 asli (Raspberry Pi):
        import Adafruit_DHT
        hum, temp = Adafruit_DHT.read_retry(Adafruit_DHT.DHT22, 4)
        return round(temp, 2) if temp is not None else None
    """
    return round(27.0 + random.uniform(-1.5, 1.5), 2)


# ================= CALLBACK MQTT =================
def on_connect(client, userdata, flags, reason_code, properties=None):
    if reason_code == 0:
        print("[MQTT] Terhubung ke broker")
        client.subscribe(TOPIC_RELAY, qos=0)
        client.subscribe(TOPIC_PWM, qos=0)
        print(f"[MQTT] Subscribe: {TOPIC_RELAY}")
        print(f"[MQTT] Subscribe: {TOPIC_PWM}")
        # kirim status awal
        client.publish(TOPIC_STATUS_RELAY, relay_state)
        client.publish(TOPIC_STATUS_PWM, str(pwm_value))
    else:
        print(f"[MQTT] Gagal terhubung, kode: {reason_code}")


def on_message(client, userdata, msg):
    global relay_state, pwm_value
    payload = msg.payload.decode("utf-8").strip()
    print(f"[MQTT] Pesan masuk [{msg.topic}]: {payload}")

    if msg.topic == TOPIC_RELAY:
        if payload in ("ON", "1"):
            relay_state = "ON"
        elif payload in ("OFF", "0"):
            relay_state = "OFF"
        else:
            print(f"[RELAY] Perintah tidak dikenal: {payload}")
            return
        set_relay(relay_state)
        client.publish(TOPIC_STATUS_RELAY, relay_state)

    elif msg.topic == TOPIC_PWM:
        try:
            nilai = int(float(payload))
        except ValueError:
            print(f"[PWM] Nilai tidak valid: {payload}")
            return
        pwm_value = max(0, min(255, nilai))  # batasi 0-255
        set_pwm(pwm_value)
        client.publish(TOPIC_STATUS_PWM, str(pwm_value))


def on_disconnect(client, userdata, *args):
    print("[MQTT] Terputus. Mencoba reconnect...")


# ================= THREAD PUBLISH SENSOR =================
def publish_loop(client):
    while True:
        try:
            suhu = baca_suhu()
            if suhu is not None:
                client.publish(TOPIC_SUHU, str(suhu), qos=0)
                print(f"[SENSOR] Publish suhu: {TOPIC_SUHU} -> {suhu} °C")
        except Exception as e:
            print(f"[SENSOR] Error: {e}")
        time.sleep(INTERVAL_PUBLISH)


# ================= MAIN =================
def main():
    # CallbackAPIVersion.VERSION2 -> menghilangkan warning "Callback API version 1 is deprecated"
    client = mqtt.Client(
        mqtt.CallbackAPIVersion.VERSION2,
        client_id=MQTT_CLIENT_ID,
        protocol=mqtt.MQTTv311,
    )
    client.on_connect = on_connect
    client.on_message = on_message
    client.on_disconnect = on_disconnect
    client.reconnect_delay_set(min_delay=1, max_delay=30)

    print(f"[MQTT] Menghubungkan ke {MQTT_BROKER}:{MQTT_PORT}...")
    client.connect(MQTT_BROKER, MQTT_PORT, keepalive=60)
    client.loop_start()
    time.sleep(1)

    threading.Thread(target=publish_loop, args=(client,), daemon=True).start()

    try:
        while True:
            time.sleep(1)
    except KeyboardInterrupt:
        print("\n[MAIN] Menghentikan program...")
        client.loop_stop()
        client.disconnect()


if __name__ == "__main__":
    main()
    