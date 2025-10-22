#include <WiFi.h>
#include <PubSubClient.h>
#include <OneWire.h>
#include <DallasTemperature.h>
#include <LiquidCrystal_I2C.h>

// WiFi Configuration
const char* ssid = "Herlambang";
const char* password = "mbahyadi123";

// MQTT Configuration
const char* mqtt_server = "broker.emqx.io";
const int mqtt_port = 1883;
const char* mqtt_client_id = "alat1";

// MQTT Topics
const char* topic_suhu        = "ta/rizky/suhu";
const char* topic_tds         = "ta/rizky/tds";
const char* topic_ldr         = "ta/rizky/ldr";
const char* topic_relay_air   = "ta/rizky/relay/air";
const char* topic_relay_lampu = "ta/rizky/relay/lampu";

// Pin Configuration
#define TDS_SENSOR_PIN 34
#define ONE_WIRE_BUS 4
#define RELAY_NUTRISI_PIN 5
#define RELAY_AIR_PIN 18
#define RELAY_LAMPU_PIN 26
#define LDR_PIN 35

// LCD Configuration
#define LCD_ADDRESS 0x27
#define LCD_COLUMNS 16
#define LCD_ROWS 2

// TDS Configuration
#define ADC_RESOLUTION 4095.0
#define VREF 3.3
#define TEMPERATURE_COEFFICIENT 0.02
#define TDS_LOW_THRESHOLD 800
#define TDS_HIGH_THRESHOLD 900

#define LDR_THRESHOLD 1000

//Inisialisasi Objek
WiFiClient espClient;
PubSubClient client(espClient);
OneWire oneWire(ONE_WIRE_BUS);
DallasTemperature sensors(&oneWire);
LiquidCrystal_I2C lcd(LCD_ADDRESS, LCD_COLUMNS, LCD_ROWS);

// Manual override
bool lampu_manual = false;

void setup_wifi() {
  Serial.print("Menghubungkan ke WiFi: ");
  Serial.println(ssid);
  WiFi.begin(ssid, password);
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }
  Serial.println("\nWiFi terhubung!");
  Serial.print("IP: ");
  Serial.println(WiFi.localIP());
}

void reconnect_mqtt() {
  while (!client.connected()) {
    Serial.print("Menghubungkan ke MQTT...");
    if (client.connect(mqtt_client_id)) {
      Serial.println("terhubung!");
      client.subscribe(topic_relay_air);
      client.subscribe(topic_relay_lampu);
    } else {
      Serial.print("Gagal, rc=");
      Serial.print(client.state());
      delay(2000);
    }
  }
}

void callback(char* topic, byte* payload, unsigned int length) {
  String message;
  for (int i = 0; i < length; i++) {
    message += (char)payload[i];
  }

  Serial.print("Pesan diterima [");
  Serial.print(topic);
  Serial.print("]: ");
  Serial.println(message);

  if (String(topic) == topic_relay_air) {
    if (message == "1") {
      digitalWrite(RELAY_AIR_PIN, HIGH);
      Serial.println("Relay AIR ON via MQTT");
    } else if (message == "0") {
      digitalWrite(RELAY_AIR_PIN, LOW);
      Serial.println("Relay AIR OFF via MQTT");
    }
  }

  if (String(topic) == topic_relay_lampu) {
    if (message == "1") {
      lampu_manual = true;
      digitalWrite(RELAY_LAMPU_PIN, HIGH);
      Serial.println("Relay LAMPU ON via MQTT (Manual)");
    } else if (message == "0") {
      lampu_manual = false;
      Serial.println("Mode Lampu Otomatis Diaktifkan");
    }
  }
}

void controlRelayNutrisi(float tdsValue) {
  if (tdsValue < TDS_LOW_THRESHOLD) {
    digitalWrite(RELAY_NUTRISI_PIN, LOW);
    Serial.println("Relay NUTRISI ON - TDS rendah");
  } else if (tdsValue > TDS_HIGH_THRESHOLD) {
    digitalWrite(RELAY_NUTRISI_PIN, HIGH);
    Serial.println("Relay NUTRISI OFF - TDS tinggi");
  }
}

void controlRelayLampuOtomatis(int ldrValue) {
  if (!lampu_manual) {
    if (ldrValue < LDR_THRESHOLD) {
      digitalWrite(RELAY_LAMPU_PIN, LOW);
      Serial.println("Lampu ON (Otomatis - Gelap)");
    } else {
      digitalWrite(RELAY_LAMPU_PIN, HIGH);
      Serial.println("Lampu OFF (Otomatis - Terang)");
    }
  }
}

void setup() {
  Serial.begin(115200);
  
  lcd.init();
  lcd.backlight();
  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print("Inisialisasi...");

  pinMode(RELAY_NUTRISI_PIN, OUTPUT);
  pinMode(RELAY_AIR_PIN, OUTPUT);
  pinMode(RELAY_LAMPU_PIN, OUTPUT);
  digitalWrite(RELAY_NUTRISI_PIN, LOW);
  digitalWrite(RELAY_AIR_PIN, LOW);
  digitalWrite(RELAY_LAMPU_PIN, LOW);

  sensors.begin();
  analogReadResolution(12);

  setup_wifi();
  client.setServer(mqtt_server, mqtt_port);
  client.setCallback(callback);
}

void loop() {
  if (!client.connected()) {
    reconnect_mqtt();
  }
  client.loop();

  sensors.requestTemperatures();
  float temperature = sensors.getTempCByIndex(0);

  if (temperature == DEVICE_DISCONNECTED_C) {
    Serial.println("Sensor suhu tidak terdeteksi!");
    lcd.clear();
    lcd.setCursor(0, 0);
    lcd.print("Error Suhu!");
    delay(3000);
    return;
  }
//
  int tdsADC = analogRead(TDS_SENSOR_PIN);
  float voltage = tdsADC * VREF / ADC_RESOLUTION;
  float compensatedVoltage = voltage / (1.0 + TEMPERATURE_COEFFICIENT * (temperature - 25.0));
  float tds = (133.42 * pow(compensatedVoltage, 3)
              - 255.86 * pow(compensatedVoltage, 2)
              + 857.39 * compensatedVoltage) * 0.5;

  controlRelayNutrisi(tds);

  int ldrValue = analogRead(LDR_PIN);
  controlRelayLampuOtomatis(ldrValue);

  String suhuStr = String(temperature, 2);
  String tdsStr  = String(tds, 2);
  String ldrStr  = String(ldrValue);

  client.publish(topic_suhu, suhuStr.c_str());
  client.publish(topic_tds, tdsStr.c_str());
  client.publish(topic_ldr, ldrStr.c_str()); // ← Tambahan publish LDR

  lcd.clear();
  lcd.setCursor(0, 0);
  lcd.print("S:");
  lcd.print(suhuStr);
  lcd.print("C T:");
  lcd.print(tdsStr);

  lcd.setCursor(0, 1);
  lcd.print("A:");
  lcd.print(digitalRead(RELAY_AIR_PIN) ? "ON " : "OFF");
  lcd.print(" N:");
  lcd.print(digitalRead(RELAY_NUTRISI_PIN) ? "OFF" : "ON");
  lcd.print(" L:");
  lcd.print(digitalRead(RELAY_LAMPU_PIN) ? "OFF" : "ON");

  Serial.println("=== Data Dikirim ===");
  Serial.println("Suhu : " + suhuStr);
  Serial.println("TDS  : " + tdsStr);
  Serial.println("LDR  : " + ldrStr);
  Serial.println("Lampu: " + String(digitalRead(RELAY_LAMPU_PIN) ? "ON" : "OFF"));
  Serial.println("====================");

  delay(3000);
}