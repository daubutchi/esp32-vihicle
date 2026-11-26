#include <Arduino.h>
#include <WiFi.h>
#include <PubSubClient.h>
#include <Wire.h>
#include <LiquidCrystal_I2C.h>
#include <DHT.h>
#include <sys/time.h>

// 1. Cấu hình Wi-Fi & MQTT Broker (điền thông số thật, KHÔNG commit lên Git)
const char* ssid        = "YOUR_WIFI_SSID";
const char* password    = "YOUR_WIFI_PASSWORD";
const char* mqtt_server = "192.168.0.188"; // IP LAN của Pi: kiểm tra bằng hostname -I
const int   mqtt_port   = 1883;
const char* mqtt_topic  = "vehicle/01/telemetry";
const char* device_id   = "vehicle_01";

// 2. NTP (UTC). Sau này đổi sang IP của Pi khi đã cài chrony
const char* ntpServer = "pool.ntp.org";

// 3. Ngoại vi
DHT dht(4, DHT11);
LiquidCrystal_I2C lcd(0x27, 16, 2); // đổi 0x3F nếu mạch dùng địa chỉ này
WiFiClient espClient;
PubSubClient client(espClient);

// 4. Định danh & định thời không chặn
uint32_t boot_id = 0;
uint32_t sequence = 0;
unsigned long lastPublishMs = 0;

// Exponential backoff: 1s -> 2s -> 4s -> ... tối đa 30s
unsigned long lastReconnectAttempt = 0;
unsigned long backoffMs = 1000;
uint32_t reconnectCount = 0;

// Epoch tính bằng mili giây; trả 0 nếu chưa đồng bộ NTP
uint64_t nowEpochMs() {
  struct timeval tv;
  gettimeofday(&tv, nullptr);
  if (tv.tv_sec < 1700000000) return 0;
  return (uint64_t)tv.tv_sec * 1000ULL + tv.tv_usec / 1000;
}

void setupWiFi() {
  lcd.setCursor(0, 0);
  lcd.print("Ket noi Wi-Fi...");
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.begin(ssid, password);
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }
  Serial.println("\n[WiFi] Connected! IP: " + WiFi.localIP().toString());
}

bool tryReconnectMQTT() {
  String clientId = "ESP32_Vehicle01_" + String(boot_id);
  Serial.printf("[MQTT] Dang ket noi toi %s (backoff = %lu ms)...\n", mqtt_server, backoffMs);
  if (client.connect(clientId.c_str())) {
    Serial.println("[MQTT] Ket noi thanh cong!");
    backoffMs = 1000;
    return true;
  }
  Serial.printf("[MQTT] That bai! client.state() = %d\n", client.state());
  backoffMs = min(backoffMs * 2, 30000UL);
  return false;
}

void setup() {
  Serial.begin(115200);
  Wire.begin(21, 22);
  dht.begin();
  lcd.init();
  lcd.backlight();

  randomSeed(esp_random());
  boot_id = random(100000, 999999);

  setupWiFi();
  configTime(0, 0, ntpServer);

  client.setServer(mqtt_server, mqtt_port);
  client.setBufferSize(512);
  lcd.clear();
}

void loop() {
  unsigned long now = millis();

  if (WiFi.status() == WL_CONNECTED) {
    if (!client.connected()) {
      if (now - lastReconnectAttempt >= backoffMs) {
        lastReconnectAttempt = now;
        reconnectCount++;
        if (tryReconnectMQTT()) lastReconnectAttempt = 0;
      }
    } else {
      client.loop();
    }
  }

  if (now - lastPublishMs >= 1000) {
    lastPublishMs = now;

    float h = dht.readHumidity();
    float t = dht.readTemperature();
    long rssi = WiFi.RSSI();

    // Hiển thị LCD
    lcd.setCursor(0, 0);
    if (isnan(h) || isnan(t)) {
      lcd.print("Loi doc DHT11!  ");
    } else {
      lcd.print("T:"); lcd.print(t, 1); lcd.print("C H:"); lcd.print(h, 0); lcd.print("%   ");
    }
    lcd.setCursor(0, 1);
    lcd.print(client.connected() ? "MQTT:OK " : "MQTT:ERR");
    lcd.print(" R:"); lcd.print(rssi);

    // Đọc lỗi: không gửi, không tăng sequence
    if (isnan(h) || isnan(t)) {
      Serial.println("[SENSOR] Loi doc DHT11, bo qua mau nay");
      return;
    }

    sequence++;
    uint64_t ts = nowEpochMs();

    char payload[256];
    snprintf(payload, sizeof(payload),
             "{\"device_id\":\"%s\",\"boot_id\":%lu,\"sequence\":%lu,"
             "\"timestamp_ms\":%llu,\"uptime_ms\":%lu,"
             "\"temperature\":%.1f,\"humidity\":%.1f,"
             "\"rssi\":%ld,\"reconnect_count\":%lu}",
             device_id, (unsigned long)boot_id, (unsigned long)sequence,
             (unsigned long long)ts, now,
             t, h, rssi, (unsigned long)reconnectCount);

    if (client.connected()) {
      if (client.publish(mqtt_topic, payload)) {
        Serial.printf("[PUB OK] %s\n", payload);
      } else {
        Serial.printf("[PUB FAIL] state=%d | %s\n", client.state(), payload);
      }
    } else {
      Serial.printf("[OFFLINE] Chua ket noi Broker | %s\n", payload);
    }
  }
}