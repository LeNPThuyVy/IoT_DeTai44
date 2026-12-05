/* ============================================================================
   DE TAI 44 - HE THONG PHAN LOAI BUU KIEN THEO KHOI LUONG (IoT 4 TANG)
   TANG 1 (Sensing/Physical) + TANG 2 (Wi-Fi + MQTT Uplink/Downlink)
   LUONG HOAT DONG:
     Can truoc (HX711) -> Cua Entry (IR) -> Dinh tuyen (Servo) -> Cua Exit rieng
     (IR Exit Nhe / IR Exit Nang) -> Cap nhat san luong & Publish MQTT

   Board   : ESP32 DevKit V1 (Wokwi / Hardware)
   Cau hinh: include/config.h
   Thu vien: HX711 (bogde/HX711), ESP32Servo, PubSubClient, ArduinoJson (v7)
   ============================================================================ */

#include <Arduino.h>
#include <WiFi.h>
#include <PubSubClient.h>
#include <ArduinoJson.h>
#include <HX711.h>
#include <ESP32Servo.h>
#include <esp_sleep.h>
#include <esp_wifi.h>
#include <math.h>

#include "config.h"

// ---------------- DOI TUONG PHAN CUNG & MANG ----------------
HX711 scale;
Servo diverter;
WiFiClient espClient;
PubSubClient mqttClient(espClient);

// ---------------- NGUONG PHAN LOAI DONG (CAP NHAT QUA MQTT) ----------------
float weightThresholdG = DEFAULT_WEIGHT_THRESHOLD_G;
float maxWeightG       = DEFAULT_MAX_WEIGHT_G;

// ---------------- BIEN TRANG THAI & THONG KE ----------------
long countLight    = 0;
long countHeavy    = 0;
long countOverload = 0;
long countMisroute = 0;

enum PackageClass { CLASS_LIGHT, CLASS_HEAVY };
PackageClass currentClass = CLASS_LIGHT;

enum SystemState {
  IDLE_STATE,       // Cho kien dat len tram can
  STABILIZING,      // Cho can on dinh 300ms
  WEIGHING,         // Doc trung binh 10 mau + phan loai
  WAIT_ENTRY,       // Cho kien qua cua Entry
  WAIT_EXIT,        // Cho kien toi cua Exit dung tuyen
  EXIT_SETTLE,      // Cho kien roi han & dua sensor ve trang thai nghi
  OVERLOAD_STATE    // Qua tai: chan o tram can, cho lay kien ra thu cong
};

SystemState state = IDLE_STATE;

bool conveyorIsRunning     = false;
bool systemPaused          = false;   // Dieu khien STOP/START tu xa (Downlink / Auto-Stop)
bool alertActive           = false;
bool ecoMode               = false;   // Trang thai che do tiet kiem nang luong
int  currentServoAngle     = SERVO_ANGLE_IDLE;

float lastMeasuredWeight   = 0.0f;
String lastOutcomeClass    = "NONE";

unsigned long stateTimer         = 0;
unsigned long lastOverloadPrint  = 0;
unsigned long lastSettleRemind   = 0;
unsigned long driftStartTimer    = 0;
unsigned long lastMqttAttempt    = 0;
unsigned long lastHeartbeatSent  = 0;
unsigned long lastActivityMs     = 0;

String mqttClientId;

// ---------------- KHAI BAO NGUYEN MAU HAM (C++ FORWARD DECLARATIONS) ----------------
const char* stateToString(SystemState s);
void changeState(SystemState nextState);

void conveyorRun();
void conveyorStop();
void setServoAngle(int angle);
void setBuzzer(bool on);

void enterEcoMode(const char* reason);
void exitEcoMode(const char* reason);
void ecoSleepSlice();

bool irDetected(int pin);
float readWeightRawAveraged(int samples, bool waitReady = false);
float readWeightAveraged(int samples, bool waitReady = false);

void alertOverload(float weightG);
void alertJam(const char* where, const char* alertCode);
void alertMisroute(float weightG);
void setRoute(PackageClass c);
void printReport();

void publishTelemetry(float weightG, const char* resultClass, int servoAngle);
void publishState(bool forceNow);
void publishAlert(const char* alertType, float weightG, const char* detail);
void mqttCallback(char* topic, byte* payload, unsigned int length);
void handleNetwork();

// ---------------- TEN TRANG THAI ----------------
const char* stateToString(SystemState s) {
  switch (s) {
    case IDLE_STATE:     return "IDLE";
    case STABILIZING:    return "STABILIZING";
    case WEIGHING:       return "WEIGHING";
    case WAIT_ENTRY:     return "WAIT_ENTRY";
    case WAIT_EXIT:      return "WAIT_EXIT";
    case EXIT_SETTLE:    return "EXIT_SETTLE";
    case OVERLOAD_STATE: return "OVERLOAD";
    default:             return "UNKNOWN";
  }
}

void changeState(SystemState nextState) {
  if (state != nextState) {
    state = nextState;
    lastActivityMs = millis();
    publishState(true);
  }
}

// ---------------- DIEU KHIEN ACTUATOR ----------------
void conveyorRun() {
  if (systemPaused) {
    digitalWrite(LED_CONVEYOR, LOW);
    conveyorIsRunning = false;
    return;
  }
  digitalWrite(LED_CONVEYOR, HIGH);
  conveyorIsRunning = true;
}

void conveyorStop() {
  digitalWrite(LED_CONVEYOR, LOW);
  conveyorIsRunning = false;
}

void setServoAngle(int angle) {
  if (currentServoAngle != angle) {
    diverter.write(angle);
    currentServoAngle = angle;
  }
}

void setBuzzer(bool on) {
  digitalWrite(BUZZER_PIN, on ? HIGH : LOW);
  alertActive = on;
}

// ---------------- CHE DO TIET KIEM NANG LUONG (ECO / LIGHT SLEEP) ----------------
void enterEcoMode(const char* reason) {
  if (ecoMode) return;
  ecoMode = true;
  conveyorStop();
  setCpuFrequencyMhz(CPU_FREQ_ECO_MHZ);
  esp_wifi_set_ps(WIFI_PS_MAX_MODEM);
  Serial.print("[ECO] Vao che do tiet kiem nang luong (");
  Serial.print(reason);
  Serial.print(") -> CPU ");
  Serial.print(getCpuFrequencyMhz());
  Serial.println("MHz, Wi-Fi MAX_MODEM, Bang tai STANDBY");
  publishState(true);
}

void exitEcoMode(const char* reason) {
  if (!ecoMode) return;
  ecoMode = false;
  lastActivityMs = millis();
  setCpuFrequencyMhz(CPU_FREQ_NORMAL_MHZ);
  esp_wifi_set_ps(WIFI_PS_MIN_MODEM);
  Serial.print("[ECO] Thoat che do ECO (");
  Serial.print(reason);
  Serial.print(") -> CPU ");
  Serial.print(getCpuFrequencyMhz());
  Serial.println("MHz, NORMAL");
  publishState(true);
}

void ecoSleepSlice() {
  if (USE_FORCED_LIGHT_SLEEP) {
    Serial.flush();
    esp_sleep_enable_timer_wakeup(LIGHT_SLEEP_SLICE_US);
    esp_light_sleep_start();
  } else {
    delay(ECO_POLL_DELAY_MS);
  }
}

// ---------------- DOC CAM BIEN ----------------
bool irDetected(int pin) {
  for (int i = 0; i < DEBOUNCE_SAMPLES; i++) {
    if (digitalRead(pin) != IR_ACTIVE_LEVEL) {
      return false;
    }
    if (i < DEBOUNCE_SAMPLES - 1) {
      delay(IR_SAMPLE_DELAY_MS);
    }
  }
  return true;
}

float readWeightRawAveraged(int samples, bool waitReady) {
  if (waitReady) {
    if (!scale.wait_ready_timeout(250)) {
      return 0.0f;
    }
  } else if (!scale.is_ready()) {
    return 0.0f;
  }
  return scale.get_units(samples);
}

float readWeightAveraged(int samples, bool waitReady) {
  float w = readWeightRawAveraged(samples, waitReady);
  if (w < 0.0f) w = 0.0f;
  return w;
}

// ---------------- CANH BAO & DINH TUYEN ----------------
void alertOverload(float weightG) {
  Serial.println("!!! QUA TAI: chan o tram can, lay kien ra thu cong !!!");
  conveyorStop();
  setBuzzer(true);
  publishAlert("OVERLOAD", weightG, "Kien hang vuot nguong qua tai, da chan tai tram can!");
}

void alertJam(const char* where, const char* alertCode) {
  Serial.print("!!! CANH BAO KET BANG TAI tai: ");
  Serial.println(where);
  setBuzzer(true);
  String msg = String("Ket bang tai tai khu vuc ") + where + " qua 10 giay!";
  publishAlert(alertCode, lastMeasuredWeight, msg.c_str());
}

void alertMisroute(float weightG) {
  Serial.println("!!! SAI TUYEN: kien ra nham cua Exit !!!");
  setBuzzer(true);
  const char* expectedStr = (currentClass == CLASS_LIGHT) ? "NHE" : "NANG";
  String msg = String("Kien di nham cua Exit (ky vong tuyen ") + expectedStr + ")!";
  publishAlert("MISROUTE", weightG, msg.c_str());
}

void setRoute(PackageClass c) {
  currentClass = c;
  if (c == CLASS_LIGHT) {
    setServoAngle(SERVO_ANGLE_LIGHT);
    digitalWrite(LED_LIGHT, HIGH);
    digitalWrite(LED_HEAVY, LOW);
    Serial.println("-> Phan loai: NHE  (Servo 45 deg -> di Exit NHE)");
  } else {
    setServoAngle(SERVO_ANGLE_HEAVY);
    digitalWrite(LED_HEAVY, HIGH);
    digitalWrite(LED_LIGHT, LOW);
    Serial.println("-> Phan loai: NANG (Servo 135 deg -> di Exit NANG)");
  }
}

void printReport() {
  Serial.println();
  Serial.println("--------- BAO CAO SAN LUONG ---------");
  Serial.print("NHE: ");       Serial.print(countLight);
  Serial.print(" | NANG: ");   Serial.print(countHeavy);
  Serial.print(" | QUA TAI: "); Serial.print(countOverload);
  Serial.print(" | SAI TUYEN: "); Serial.println(countMisroute);
  Serial.print("Nguong hien tai: Nhe/Nang = "); Serial.print(weightThresholdG, 0);
  Serial.print("g | Qua tai = "); Serial.print(maxWeightG, 0); Serial.println("g");
  Serial.println("-------------------------------------");
}

// ---------------- MQTT PUBLISH (UPLINK) ----------------
void publishTelemetry(float weightG, const char* resultClass, int servoAngle) {
  if (!mqttClient.connected()) return;

  JsonDocument doc;
  doc["weight_g"]       = roundf(weightG * 10.0f) / 10.0f;
  doc["class"]          = resultClass;
  doc["servo_angle"]    = servoAngle;
  doc["count_light"]    = countLight;
  doc["count_heavy"]    = countHeavy;
  doc["count_overload"] = countOverload;
  doc["count_misroute"] = countMisroute;
  doc["total_packages"] = countLight + countHeavy + countOverload + countMisroute;
  doc["threshold_g"]    = weightThresholdG;
  doc["max_weight_g"]   = maxWeightG;
  doc["uptime_s"]       = millis() / 1000;

  char buffer[384];
  size_t len = serializeJson(doc, buffer, sizeof(buffer));
  bool ok = mqttClient.publish(TOPIC_TELEMETRY, buffer, len);
  Serial.print("[MQTT UPLINK] telemetry -> ");
  Serial.println(ok ? buffer : "FAILED");
}

void publishState(bool forceNow) {
  if (!mqttClient.connected()) return;

  unsigned long now = millis();
  unsigned long hbInterval = ecoMode ? ECO_HEARTBEAT_MS : HEARTBEAT_INTERVAL_MS;
  if (!forceNow && (now - lastHeartbeatSent < hbInterval)) {
    return;
  }
  lastHeartbeatSent = now;

  JsonDocument doc;
  doc["online"]           = true;
  doc["state"]            = stateToString(state);
  doc["conveyor"]         = conveyorIsRunning ? "RUNNING" : (ecoMode ? "STANDBY_ECO" : "STOPPED");
  doc["paused"]           = systemPaused;
  doc["alert_active"]     = alertActive;
  doc["power_mode"]       = ecoMode ? "ECO" : "NORMAL";
  doc["cpu_mhz"]          = getCpuFrequencyMhz();
  doc["servo_angle"]      = currentServoAngle;
  doc["current_weight_g"] = roundf(readWeightAveraged(2) * 10.0f) / 10.0f;
  doc["threshold_g"]      = weightThresholdG;
  doc["max_weight_g"]     = maxWeightG;
  doc["count_light"]      = countLight;
  doc["count_heavy"]      = countHeavy;
  doc["count_overload"]   = countOverload;
  doc["count_misroute"]   = countMisroute;
  doc["rssi"]             = WiFi.RSSI();
  doc["uptime_s"]         = now / 1000;

  char buffer[460];
  size_t len = serializeJson(doc, buffer, sizeof(buffer));
  mqttClient.publish(TOPIC_STATE, buffer, len);
}

void publishAlert(const char* alertType, float weightG, const char* detail) {
  if (!mqttClient.connected()) return;

  JsonDocument doc;
  doc["type"]           = alertType;
  doc["weight_g"]       = roundf(weightG * 10.0f) / 10.0f;
  doc["state"]          = stateToString(state);
  doc["message"]        = detail;
  doc["count_overload"] = countOverload;
  doc["count_misroute"] = countMisroute;
  doc["uptime_s"]       = millis() / 1000;

  char buffer[320];
  size_t len = serializeJson(doc, buffer, sizeof(buffer));
  bool ok = mqttClient.publish(TOPIC_ALERT, buffer, len);
  Serial.print("[MQTT ALERT] -> ");
  Serial.println(ok ? buffer : "FAILED");
}

// ---------------- MQTT SUBSCRIBE CALLBACK (DOWNLINK) ----------------
void mqttCallback(char* topic, byte* payload, unsigned int length) {
  Serial.print("[MQTT DOWNLINK] Topic: ");
  Serial.print(topic);
  Serial.print(" | Payload: ");
  for (unsigned int i = 0; i < length; i++) {
    Serial.print((char)payload[i]);
  }
  Serial.println();

  JsonDocument doc;
  DeserializationError err = deserializeJson(doc, payload, length);
  if (err) {
    Serial.print("[MQTT DOWNLINK] Loi JSON: ");
    Serial.println(err.c_str());
    return;
  }

  const char* cmd = doc["cmd"] | "";

  if (strcmp(cmd, "ECO") == 0) {
    lastActivityMs = millis();
    bool wantEco = true;
    if (doc["enable"].is<bool>()) {
      wantEco = doc["enable"].as<bool>();
    }
    if (wantEco) {
      if (state == IDLE_STATE && !systemPaused && !alertActive) {
        enterEcoMode("Lenh tu xa");
      } else {
        Serial.println(">> [CMD] Chi vao ECO khi he thong dang IDLE, khong PAUSE va khong co canh bao!");
      }
    } else {
      if (ecoMode) {
        exitEcoMode("Lenh tu xa");
        if (state == IDLE_STATE && !systemPaused) {
          conveyorRun();
          publishState(true);
        }
      } else {
        Serial.println(">> [CMD] He thong dang o che do NORMAL.");
        publishState(true);
      }
    }
    return;
  }

  if (strcmp(cmd, "STOP") == 0 || strcmp(cmd, "START") == 0 ||
      strcmp(cmd, "SET_THRESHOLD") == 0 || strcmp(cmd, "RESET_COUNTS") == 0 ||
      strcmp(cmd, "TARE") == 0 || strcmp(cmd, "CLEAR_ALERT") == 0 ||
      strcmp(cmd, "TEST_SERVO") == 0) {
    lastActivityMs = millis();
    if (ecoMode) {
      exitEcoMode("Lenh Downlink");
    }
  }

  if (strcmp(cmd, "STOP") == 0) {
    systemPaused = true;
    conveyorStop();
    Serial.println(">> [CMD] DA DUNG BANG TAI TU XA (PAUSED)");
    publishState(true);
  }
  else if (strcmp(cmd, "START") == 0) {
    systemPaused = false;
    setBuzzer(false);
    if (state == IDLE_STATE || state == WAIT_ENTRY || state == WAIT_EXIT) {
      conveyorRun();
      stateTimer = millis(); // Reset timeout ket khi chay lai
    }
    Serial.println(">> [CMD] DA CHO BANG TAI CHAY LAI (RESUMED)");
    publishState(true);
  }
  else if (strcmp(cmd, "SET_THRESHOLD") == 0) {
    bool updated = false;
    if (doc["max_weight_g"].is<float>() || doc["max_weight_g"].is<int>()) {
      float newMax = doc["max_weight_g"].as<float>();
      if (newMax > weightThresholdG && newMax <= 10000.0f) {
        maxWeightG = newMax;
        updated = true;
      }
    }
    if (doc["threshold_g"].is<float>() || doc["threshold_g"].is<int>()) {
      float newTh = doc["threshold_g"].as<float>();
      if (newTh > PRESENCE_WEIGHT_G && newTh < maxWeightG) {
        weightThresholdG = newTh;
        updated = true;
      }
    }
    if (updated) {
      Serial.print(">> [CMD] Cap nhat nguong thanh cong: Nhe/Nang=");
      Serial.print(weightThresholdG, 0);
      Serial.print("g | Qua tai=");
      Serial.print(maxWeightG, 0);
      Serial.println("g");
      publishState(true);
    } else {
      Serial.println(">> [CMD] Nguong khong hop le (yeu cau 20g < threshold < max <= 10000g)");
    }
  }
  else if (strcmp(cmd, "RESET_COUNTS") == 0) {
    countLight    = 0;
    countHeavy    = 0;
    countOverload = 0;
    countMisroute = 0;
    Serial.println(">> [CMD] DA RESET BO DEM SAN LUONG VE 0");
    printReport();
    publishTelemetry(0.0f, "RESET", currentServoAngle);
    publishState(true);
  }
  else if (strcmp(cmd, "TARE") == 0) {
    if (state == IDLE_STATE) {
      scale.tare();
      Serial.println(">> [CMD] DA TARE CAN VE 0g");
      publishState(true);
    } else {
      Serial.println(">> [CMD] Khong the TARE khi dang xu ly kien hang!");
    }
  }
  else if (strcmp(cmd, "CLEAR_ALERT") == 0) {
    setBuzzer(false);
    Serial.println(">> [CMD] DA TAT COI CANH BAO");
    publishState(true);
  }
  else if (strcmp(cmd, "TEST_SERVO") == 0) {
    if (state == IDLE_STATE && (doc["angle"].is<int>())) {
      int angle = constrain(doc["angle"].as<int>(), 0, 180);
      setServoAngle(angle);
      Serial.print(">> [CMD] TEST SERVO goc: ");
      Serial.println(angle);
      publishState(true);
    }
  }
  else {
    Serial.print(">> [CMD] Lenh khong ho tro: ");
    Serial.println(cmd);
  }
}

// ---------------- QUAN LY KET NOI NON-BLOCKING (AF-3) ----------------
void handleNetwork() {
  unsigned long now = millis();

  if (WiFi.status() != WL_CONNECTED) {
    if (now - lastMqttAttempt >= MQTT_RECONNECT_MS) {
      lastMqttAttempt = now;
      Serial.println("[NET] Dang thu ket noi lai Wi-Fi (Tang 1 van chay doc lap)...");
      WiFi.begin(WIFI_SSID, WIFI_PASSWORD, WIFI_CHANNEL);
    }
    return;
  }

  if (!mqttClient.connected()) {
    if (now - lastMqttAttempt >= MQTT_RECONNECT_MS) {
      lastMqttAttempt = now;
      Serial.print("[MQTT] Dang ket noi broker ");
      Serial.print(MQTT_BROKER);
      Serial.print(" ... ");

      // LWT (Last Will): neu mat ket noi dot ngot, broker tu bao OFFLINE
      const char* lwtPayload = "{\"online\":false,\"state\":\"OFFLINE\",\"conveyor\":\"STOPPED\"}";
      if (mqttClient.connect(mqttClientId.c_str(), TOPIC_STATE, 1, true, lwtPayload)) {
        Serial.println("THANH CONG!");
        mqttClient.subscribe(TOPIC_CMD);
        Serial.print("[MQTT] Da subscribe Downlink: ");
        Serial.println(TOPIC_CMD);
        publishState(true);
      } else {
        Serial.print("THAT BAI, rc=");
        Serial.println(mqttClient.state());
      }
    }
    return;
  }

  mqttClient.loop();
  publishState(false); // Heartbeat dinh ky moi 5 giay
}

// ---------------- SETUP ----------------
void setup() {
  Serial.begin(115200);
  delay(200);

  pinMode(IR_ENTRY_PIN, INPUT);
  pinMode(IR_EXIT_LIGHT_PIN, INPUT);
  pinMode(IR_EXIT_HEAVY_PIN, INPUT);

  pinMode(LED_CONVEYOR, OUTPUT);
  pinMode(LED_LIGHT, OUTPUT);
  pinMode(LED_HEAVY, OUTPUT);
  pinMode(BUZZER_PIN, OUTPUT);

  digitalWrite(LED_LIGHT, LOW);
  digitalWrite(LED_HEAVY, LOW);
  setBuzzer(false);

  diverter.attach(SERVO_PIN);
  diverter.write(SERVO_ANGLE_IDLE);
  currentServoAngle = SERVO_ANGLE_IDLE;

  scale.begin(HX711_DOUT, HX711_SCK);
  scale.set_scale(CALIBRATION_FACTOR);
  scale.tare();

  conveyorRun();

  // Tao Client ID duy nhat tranh trung lap tren public broker
  randomSeed(micros());
  mqttClientId = "esp32-iot44-" + String((uint32_t)ESP.getEfuseMac(), HEX) + "-" + String(random(1000, 9999));

  Serial.println();
  Serial.println("======================================================");
  Serial.println(" DE TAI 44 - PHAN LOAI BUU KIEN THEO KHOI LUONG (IoT)");
  Serial.println(" Tang 1: HX711 + 3x IR + Servo + LED + Buzzer");
  Serial.println(" Tang 2: ESP32 Wi-Fi + MQTT Uplink/Downlink");
  Serial.println("======================================================");
  Serial.print("IR_ACTIVE_LEVEL = ");
  Serial.println(IR_ACTIVE_LEVEL == HIGH ? "HIGH (Wokwi: gat PHAI = Co kien)" : "LOW (IR that active-low)");

  // Ket noi Wi-Fi ban dau toi da 3s, sau do vao loop de khong chan Tang 1 (AF-3)
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD, WIFI_CHANNEL);
  Serial.print("[WIFI] Dang ket noi ");
  Serial.print(WIFI_SSID);
  unsigned long wifiStart = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - wifiStart < 3000) {
    delay(200);
    Serial.print(".");
  }
  if (WiFi.status() == WL_CONNECTED) {
    Serial.print("\n[WIFI] Ket noi thanh cong! IP: ");
    Serial.println(WiFi.localIP());
  } else {
    Serial.println("\n[WIFI] Chua ket noi kip -> chuyen sang reconnect nen (AF-3).");
  }

  mqttClient.setServer(MQTT_BROKER, MQTT_PORT);
  mqttClient.setBufferSize(MQTT_BUFFER_SIZE);
  mqttClient.setKeepAlive(MQTT_KEEPALIVE_S);
  mqttClient.setCallback(mqttCallback);

  lastActivityMs = millis();
  Serial.println("System READY!");
}

// ---------------- MAIN LOOP ----------------
void loop() {
  // Luon duy tri mang & nhan lenh Downlink non-blocking
  handleNetwork();

  // Neu dang bi PAUSE tu xa (STOP), giu bang tai dung va dong bang timer ket
  if (systemPaused) {
    conveyorStop();
    if (state == WAIT_ENTRY || state == WAIT_EXIT) {
      stateTimer = millis();
    }
    return;
  }

  switch (state) {

    // 1. IDLE_STATE: Cho kien dat len tram can
    case IDLE_STATE: {
      if (!ecoMode) {
        conveyorRun();
      } else {
        conveyorStop();
      }

      float rawW = readWeightRawAveraged(3);

      // AF-4: Kiem tra troi diem 0 am keo dai -> tu dong tare
      if (rawW < DRIFT_NEG_LIMIT_G) {
        if (driftStartTimer == 0) {
          driftStartTimer = millis();
        } else if (millis() - driftStartTimer >= DRIFT_CHECK_MS) {
          Serial.println("[AF-4] Phat hien troi diem 0 am -> Tu dong scale.tare()");
          scale.tare();
          driftStartTimer = 0;
        }
        break;
      } else {
        driftStartTimer = 0;
      }

      if (rawW > PRESENCE_WEIGHT_G) {
        if (ecoMode) {
          exitEcoMode("Phat hien kien tren can");
        }
        Serial.println("== Can: Phat hien kien tren tram can");
        setBuzzer(false);
        conveyorStop();
        stateTimer = millis();
        changeState(STABILIZING);
      } else {
        if (!ecoMode && !alertActive && (millis() - lastActivityMs >= ECO_IDLE_TIMEOUT_MS)) {
          enterEcoMode("Idle >= 60s");
        }
        if (ecoMode) {
          ecoSleepSlice();
        }
      }
      break;
    }

    // 2. STABILIZING: Cho 300ms non-blocking de kien dung yen
    case STABILIZING:
      if (millis() - stateTimer >= STABILIZE_MS) {
        changeState(WEIGHING);
      }
      break;

    // 3. WEIGHING: Doc trung binh 10 mau & phan loai
    case WEIGHING: {
      float weight = readWeightAveraged(10, true);
      lastMeasuredWeight = weight;
      Serial.print("Khoi luong do duoc: ");
      Serial.print(weight, 1);
      Serial.println(" g");

      if (weight >= maxWeightG) {
        alertOverload(weight);
        lastOverloadPrint = millis();
        changeState(OVERLOAD_STATE);
      } else {
        setRoute(weight < weightThresholdG ? CLASS_LIGHT : CLASS_HEAVY);
        conveyorRun();
        stateTimer = millis();
        changeState(WAIT_ENTRY);
      }
      break;
    }

    // 4. WAIT_ENTRY: Cho kien di qua cua Entry
    case WAIT_ENTRY:
      if (irDetected(IR_ENTRY_PIN)) {
        Serial.println("== Entry: Kien da qua cua vao khu dinh tuyen");
        setBuzzer(false);
        stateTimer = millis();
        changeState(WAIT_EXIT);
      } else if (millis() - stateTimer >= ENTRY_TIMEOUT_MS) {
        alertJam("Entry", "JAM_ENTRY");
        stateTimer = millis();
      }
      break;

    // 5. WAIT_EXIT: Cho kien ra cua Exit dung tuyen (bat luon loi sai tuyen)
    case WAIT_EXIT: {
      bool lightHit = irDetected(IR_EXIT_LIGHT_PIN);
      bool heavyHit = irDetected(IR_EXIT_HEAVY_PIN);

      bool expectedHit = (currentClass == CLASS_LIGHT) ? lightHit : heavyHit;
      bool wrongHit    = (currentClass == CLASS_LIGHT) ? heavyHit : lightHit;

      if (wrongHit) {
        alertMisroute(lastMeasuredWeight);
        countMisroute++;
        lastOutcomeClass = "MISROUTE";
        stateTimer = millis();
        lastSettleRemind = millis();
        changeState(EXIT_SETTLE);
      } else if (expectedHit) {
        if (currentClass == CLASS_LIGHT) {
          countLight++;
          lastOutcomeClass = "LIGHT";
          Serial.println("== Exit NHE: Kien da ra dung tuyen");
        } else {
          countHeavy++;
          lastOutcomeClass = "HEAVY";
          Serial.println("== Exit NANG: Kien da ra dung tuyen");
        }
        setBuzzer(false);
        stateTimer = millis();
        lastSettleRemind = millis();
        changeState(EXIT_SETTLE);
      } else if (millis() - stateTimer >= EXIT_TIMEOUT_MS) {
        alertJam("Exit", "JAM_EXIT");
        stateTimer = millis();
      }
      break;
    }

    // 6. EXIT_SETTLE: Cho kien roi can (< 50g) & cac IR ve muc nghi
    case EXIT_SETTLE: {
      bool settledTime = (millis() - stateTimer >= EXIT_SETTLE_MS);
      float wNow       = readWeightAveraged(3, true);
      bool scaleClear  = (wNow < REMOVED_WEIGHT_G);
      bool irClear     = !irDetected(IR_ENTRY_PIN) &&
                         !irDetected(IR_EXIT_LIGHT_PIN) &&
                         !irDetected(IR_EXIT_HEAVY_PIN);

      if (settledTime && scaleClear && irClear) {
        int finalAngle = currentServoAngle;
        setServoAngle(SERVO_ANGLE_IDLE);
        digitalWrite(LED_LIGHT, LOW);
        digitalWrite(LED_HEAVY, LOW);
        setBuzzer(false);

        printReport();
        publishTelemetry(lastMeasuredWeight, lastOutcomeClass.c_str(), finalAngle);
        changeState(IDLE_STATE);
      } else if (settledTime && (millis() - lastSettleRemind >= SETTLE_REMIND_INTERVAL)) {
        lastSettleRemind = millis();
        if (!scaleClear) {
          Serial.print("[NHAC WOKWI] Keo Loadcell ve < 50g de ket thuc chu trinh (hien tai: ");
          Serial.print(wNow, 1);
          Serial.println(" g)");
        }
        if (!irClear) {
          Serial.println("[NHAC WOKWI] Gat cac cong tac IR (Entry/Exit) ve ben TRAI (OFF) de nhan kien moi.");
        }
      }
      break;
    }

    // 7. OVERLOAD_STATE: Giu o tram can den khi nguoi van hanh nhac ra
    case OVERLOAD_STATE: {
      conveyorStop();
      float weight = readWeightAveraged(5, true);

      if (millis() - lastOverloadPrint >= OVERLOAD_PRINT_INTERVAL) {
        Serial.print("[QUA TAI] Dang cho lay kien ra thu cong. Khoi luong: ");
        Serial.print(weight, 1);
        Serial.println(" g");
        lastOverloadPrint = millis();
      }

      if (weight < REMOVED_WEIGHT_G) {
        setBuzzer(false);
        scale.tare();
        countOverload++;
        Serial.println("-> Da lay kien qua tai ra. He thong san sang.");
        printReport();
        publishTelemetry(lastMeasuredWeight, "OVERLOAD", SERVO_ANGLE_IDLE);
        conveyorRun();
        changeState(IDLE_STATE);
      }
      break;
    }
  }
}
