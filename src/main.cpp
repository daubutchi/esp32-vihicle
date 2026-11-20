#include <Arduino.h>
#include <WiFi.h>
#include <PubSubClient.h>
#include <DHT.h>

#define WIFI_SSID "TEN_WIFI"
#define WIFI_PASS "MAT_KHAU"
#define MQTT_HOST "192.168.0.187"


#define DHTPIN 4
#define DHTTYPE DHT11

DHT dht(DHTPIN, DHTTYPE);
WiFiClient espClient;
PubSubClient mqtt(espClient);

void connectWiFi() {
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }
  Serial.println("\nWiFi OK: " + WiFi.localIP().toString());
}

void connectMQTT() {
  while (!mqtt.connected()) {
    Serial.print("Ket noi MQTT...");
    if (mqtt.connect("esp32-node1")) {
      Serial.println("OK");
    } else {
      Serial.printf("loi rc=%d, thu lai sau 2s\n", mqtt.state());
      delay(2000);
    }
  }
}

void setup() {
  Serial.begin(115200);
  dht.begin();
  connectWiFi();
  mqtt.setServer(MQTT_HOST, 1883);
}

void loop() {
  if (WiFi.status() != WL_CONNECTED) connectWiFi();
  if (!mqtt.connected()) connectMQTT();
  mqtt.loop();

  float t = dht.readTemperature();
  float h = dht.readHumidity();
  if (!isnan(t) && !isnan(h)) {
    char buf[16];
    snprintf(buf, sizeof(buf), "%.1f", t);
    mqtt.publish("sensor/esp32-1/temp", buf);
    snprintf(buf, sizeof(buf), "%.1f", h);
    mqtt.publish("sensor/esp32-1/humi", buf);
    Serial.printf("Gui: %.1f C, %.1f %%\n", t, h);
  } else {
    Serial.println("Loi doc cam bien DHT11");
  }
  delay(5000);
}