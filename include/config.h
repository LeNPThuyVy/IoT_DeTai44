#pragma once

#include <Arduino.h>

// ============================================================================
//  DE TAI 44 - CAU HINH PHAN CUNG, MANG WI-FI, MQTT & THONG SO HE THONG
//  Chuan hoa module hoa theo cau truc PlatformIO (tuong thich ca Wokwi Web)
// ============================================================================

// ---------------- CAU HINH MANG & MQTT (TANG 2) ----------------
static const char* const WIFI_SSID        = "Wokwi-GUEST";
static const char* const WIFI_PASSWORD    = "";
static constexpr int     WIFI_CHANNEL     = 6;      // Kenh 6 giup ket noi nhanh hon tren Wokwi

static const char* const MQTT_BROKER      = "broker.hivemq.com";
static constexpr uint16_t MQTT_PORT       = 1883;
static constexpr uint16_t MQTT_BUFFER_SIZE = 512;   // Du chua payload JSON telemetry/state (>256 bytes)
static constexpr uint16_t MQTT_KEEPALIVE_S = 30;    // Keep-alive 30s dong bo voi che do ECO

// MQTT Topics chuan (khop 100% voi Node-RED Flow & scripts/test_mqtt.py)
static const char* const TOPIC_TELEMETRY  = "iot44/pkgsort/telemetry"; // Uplink: ket qua tung kien
static const char* const TOPIC_STATE      = "iot44/pkgsort/state";     // Uplink: trang thai & heartbeat
static const char* const TOPIC_ALERT      = "iot44/pkgsort/alert";     // Uplink: canh bao su co
static const char* const TOPIC_CMD        = "iot44/pkgsort/cmd";       // Downlink: lenh dieu khien tu xa

// ---------------- PIN MAPPING (KHOP 100% VOI diagram.json) ----------------
#define HX711_DOUT        16   // Loadcell HX711 Data
#define HX711_SCK         4    // Loadcell HX711 Clock

#define IR_ENTRY_PIN      17   // IR cua Entry (sau tram can)
#define IR_EXIT_LIGHT_PIN 19   // IR cua Exit tuyen NHE
#define IR_EXIT_HEAVY_PIN 26   // IR cua Exit tuyen NANG

#define SERVO_PIN         13   // Servo gat dinh tuyen (SG90)
#define LED_CONVEYOR      27   // LED vang: mo phong bang tai (HIGH = dang chay)
#define LED_LIGHT         32   // LED xanh: tuyen NHE
#define LED_HEAVY         33   // LED do  : tuyen NANG
#define BUZZER_PIN        14   // Coi canh bao qua tai / ket / sai tuyen

// ---------------- CAU HINH MUC KICH HOAT CAM BIEN IR ----------------
// Tren Wokwi (diagram.json): wokwi-slide-switch mac dinh ben TRAI (GND = LOW).
// Gat sang PHAI (3V3 = HIGH) de gia lap co kien di qua -> IR_ACTIVE_LEVEL = HIGH.
// Khi lap phan cung that (module FC-51 / E18-D80NK active-low): doi thanh LOW.
#define IR_ACTIVE_LEVEL HIGH

// ---------------- THONG SO HIEU CHUAN & NGUONG MAC DINH ----------------
static constexpr float CALIBRATION_FACTOR         = 2100.0f / 5000.0f; // 0.42 (da calibrate cho Wokwi HX711 5kg)

static constexpr float PRESENCE_WEIGHT_G          = 20.0f;   // > 20g => phat hien co kien tren tram can
static constexpr float REMOVED_WEIGHT_G           = 50.0f;   // < 50g => kien da roi khoi ban can
static constexpr float DRIFT_NEG_LIMIT_G          = -15.0f;  // AF-4: troi am < -15g -> tu dong tare

static constexpr float DEFAULT_WEIGHT_THRESHOLD_G = 500.0f;  // Mac dinh: < 500g NHE, >= 500g NANG
static constexpr float DEFAULT_MAX_WEIGHT_G       = 5000.0f; // Mac dinh: >= 5000g QUA TAI

// ---------------- GOC QUAY SERVO ----------------
static constexpr int SERVO_ANGLE_LIGHT = 45;
static constexpr int SERVO_ANGLE_HEAVY = 135;
static constexpr int SERVO_ANGLE_IDLE  = 90;

// ---------------- TIMER NON-BLOCKING (millis) ----------------
static constexpr unsigned long STABILIZE_MS            = 300;
static constexpr unsigned long EXIT_SETTLE_MS          = 500;
static constexpr unsigned long ENTRY_TIMEOUT_MS        = 10000; // 10s khong qua Entry -> JAM_ENTRY
static constexpr unsigned long EXIT_TIMEOUT_MS         = 10000; // 10s khong toi Exit  -> JAM_EXIT
static constexpr unsigned long OVERLOAD_PRINT_INTERVAL = 1500;
static constexpr unsigned long SETTLE_REMIND_INTERVAL  = 2000;
static constexpr unsigned long DRIFT_CHECK_MS          = 3000;
static constexpr unsigned long MQTT_RECONNECT_MS       = 5000;
static constexpr unsigned long HEARTBEAT_INTERVAL_MS   = 5000;

// ---------------- CHE DO TIET KIEM NANG LUONG (ECO / MODEM & LIGHT SLEEP) ----------------
// false (mac dinh cho Wokwi + MQTT giu ket noi): CPU 80MHz + Wi-Fi WIFI_PS_MAX_MODEM + dung bang tai + nghi 200ms
// true (phan cung that / khong can giu MQTT lien tuc): goi them esp_light_sleep_start() 200ms
static constexpr bool          USE_FORCED_LIGHT_SLEEP = false;
static constexpr unsigned long ECO_IDLE_TIMEOUT_MS    = 60000;  // 60s khong co kien -> tu dong vao ECO
static constexpr unsigned long ECO_HEARTBEAT_MS       = 10000;  // 10s (< 15s Watchdog Node-RED de khong bao OFFLINE gia!)
static constexpr unsigned long ECO_POLL_DELAY_MS      = 200;    // Chu ky quet can trong che do ECO (ms)
static constexpr uint64_t      LIGHT_SLEEP_SLICE_US   = 200000; // 200ms RTC timer light sleep (us)
static constexpr uint32_t      CPU_FREQ_NORMAL_MHZ    = 240;
static constexpr uint32_t      CPU_FREQ_ECO_MHZ       = 80;     // 80MHz la muc thap nhat van giu APB 80MHz & Wi-Fi on dinh

// ---------------- CHONG NHIEU CAM BIEN IR (DEBOUNCE) ----------------
static constexpr int DEBOUNCE_SAMPLES   = 3;
static constexpr int IR_SAMPLE_DELAY_MS = 2; // 3 * 2ms = 6ms, khong lam tre MQTT loop
