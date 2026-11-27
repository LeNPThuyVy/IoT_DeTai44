/* ================================================================
   DE TAI 44 - PHAN LOAI BUU KIEN THEO KHOI LUONG
   TUAN 2 - DEMO TANG 1 (SENSING / PHYSICAL) TREN WOKWI

   Board: ESP32 DevKit V1
   Thu vien can cai: HX711 (bogde/HX711), ESP32Servo

   Ghi chu:
   - HC-SR04 thay the mo phong cho IR sensor
   - LED bang tai thay the mo phong cho DC Motor + L298N
   ================================================================ */

#include <HX711.h>
#include <ESP32Servo.h>


// ---------- Cau hinh chan ----------

#define HX711_DOUT 16
#define HX711_SCK 4

// HC-SR04 Entry
#define HCSR04_ENTRY_TRIG 5
#define HCSR04_ENTRY_ECHO 17

// HC-SR04 Exit
#define HCSR04_EXIT_TRIG 18
#define HCSR04_EXIT_ECHO 19

// Servo
#define SERVO_PIN 13

// LED
#define LED_CONVEYOR 27   // LED vang - bang tai
#define LED_LIGHT 32      // LED xanh - kien nhe
#define LED_HEAVY 33      // LED do - kien nang

// Buzzer
#define BUZZER_PIN 14


// ---------- Thong so bai toan ----------

const float CALIBRATION_FACTOR = 2100.0 / 5000.0;
const float WEIGHT_THRESHOLD_G = 500.0;
const float MAX_WEIGHT_G = 5000.0;

const float DETECT_DISTANCE_CM = 8.0;

const int SERVO_ANGLE_LIGHT = 45;
const int SERVO_ANGLE_HEAVY = 135;
const int SERVO_ANGLE_IDLE = 90;


// ---------- Bien he thong ----------

HX711 scale;
Servo diverter;

long countLight = 0;
long countHeavy = 0;


// ---------- State Machine ----------

enum SystemState {
  IDLE_STATE,
  WEIGHING,
  ROUTING
};

SystemState state = IDLE_STATE;


// ---------- SETUP ----------

void setup() {

  Serial.begin(115200);

  // HC-SR04 Entry
  pinMode(HCSR04_ENTRY_TRIG, OUTPUT);
  pinMode(HCSR04_ENTRY_ECHO, INPUT);

  // HC-SR04 Exit
  pinMode(HCSR04_EXIT_TRIG, OUTPUT);
  pinMode(HCSR04_EXIT_ECHO, INPUT);

  // LED
  pinMode(LED_CONVEYOR, OUTPUT);
  pinMode(LED_LIGHT, OUTPUT);
  pinMode(LED_HEAVY, OUTPUT);

  // Buzzer
  pinMode(BUZZER_PIN, OUTPUT);

  // Servo
  diverter.attach(SERVO_PIN);
  diverter.write(SERVO_ANGLE_IDLE);

  // HX711
  scale.begin(HX711_DOUT, HX711_SCK);
  scale.set_scale(CALIBRATION_FACTOR);
  scale.tare();

  // Khoi dong bang tai
  conveyorRun();

  Serial.println("=== He thong phan loai buu kien - San sang ===");
}


// ---------- LOOP ----------

void loop() {

  switch (state) {

    // ============================================================
    // IDLE
    // ============================================================

    case IDLE_STATE:

      if (
        readDistanceCM(
          HCSR04_ENTRY_TRIG,
          HCSR04_ENTRY_ECHO
        ) < DETECT_DISTANCE_CM
      ) {

        // Kien da toi vung can
        conveyorStop();

        state = WEIGHING;

        // Cho kien on dinh tren Load Cell
        delay(300);
      }

      break;


    // ============================================================
    // WEIGHING
    // ============================================================

    case WEIGHING: {

      // Doc trung binh 10 mau
      float weight = readWeightAveraged(10);

      Serial.print("Khoi luong do duoc: ");
      Serial.print(weight);
      Serial.println(" g");


      // Qua tai
      // Dung >= de khop business rule: >= 5000g
      if (weight >= MAX_WEIGHT_G) {

        alertOverload();

      } else {

        // Phan loai nhe / nang
        routePackage(weight);
      }

      state = ROUTING;

      break;
    }


    // ============================================================
    // ROUTING
    // ============================================================

    case ROUTING:

      // Cho bang tai chay lai
      conveyorRun();

      // Kiem tra kien da ra khoi bang tai chua
      if (
        readDistanceCM(
          HCSR04_EXIT_TRIG,
          HCSR04_EXIT_ECHO
        ) < DETECT_DISTANCE_CM
      ) {

        delay(500);

        // Dua servo ve vi tri trung gian
        diverter.write(SERVO_ANGLE_IDLE);

        // In bao cao
        printReport();

        // Quay lai trang thai cho
        state = IDLE_STATE;
      }

      break;
  }
}


// ================================================================
// HAM DOC KHOANG CACH HC-SR04
// ================================================================

float readDistanceCM(int trigPin, int echoPin) {

  digitalWrite(trigPin, LOW);
  delayMicroseconds(2);

  digitalWrite(trigPin, HIGH);
  delayMicroseconds(10);

  digitalWrite(trigPin, LOW);

  long duration = pulseIn(
    echoPin,
    HIGH,
    30000
  );

  // Khong co vat can
  if (duration == 0) {
    return 999.0;
  }

  // Chuyen thoi gian sang cm
  return duration * 0.0343 / 2.0;
}


// ================================================================
// HAM DOC KHỐI LUONG TRUNG BINH
// ================================================================

float readWeightAveraged(int samples) {

  float w = scale.get_units(samples);

  if (w < 0) {
    w = 0;
  }

  return w;
}


// ================================================================
// HAM PHAN LOAI
// ================================================================

void routePackage(float weight) {

  if (weight < WEIGHT_THRESHOLD_G) {

    // Kien nhe
    diverter.write(SERVO_ANGLE_LIGHT);

    digitalWrite(LED_LIGHT, HIGH);
    digitalWrite(LED_HEAVY, LOW);

    countLight++;

    Serial.println("-> Phan loai: NHE (tuyen 1)");

  } else {

    // Kien nang
    diverter.write(SERVO_ANGLE_HEAVY);

    digitalWrite(LED_HEAVY, HIGH);
    digitalWrite(LED_LIGHT, LOW);

    countHeavy++;

    Serial.println("-> Phan loai: NANG (tuyen 2)");
  }
}


// ================================================================
// HAM CANH BAO QUA TAI
// ================================================================

void alertOverload() {

  Serial.println(
    "!!! CANH BAO: Kien vuot khoi luong cho phep !!!"
  );

  digitalWrite(BUZZER_PIN, HIGH);

  delay(500);

  digitalWrite(BUZZER_PIN, LOW);
}


// ================================================================
// BAT BANG TAI
// ================================================================

void conveyorRun() {

  // LED vang sang = bang tai dang chay
  digitalWrite(LED_CONVEYOR, HIGH);
}


// ================================================================
// DUNG BANG TAI
// ================================================================

void conveyorStop() {

  // LED vang tat = bang tai dang dung
  digitalWrite(LED_CONVEYOR, LOW);
}


// ================================================================
// IN BAO CAO
// ================================================================

void printReport() {

  Serial.println("---- Bao cao san luong ----");

  Serial.print("So kien NHE : ");
  Serial.println(countLight);

  Serial.print("So kien NANG: ");
  Serial.println(countHeavy);

  Serial.println("----------------------------");
}


