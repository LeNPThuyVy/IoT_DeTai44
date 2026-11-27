// /*  ===========
//    DE TAI 44 - PHAN LOAI BUU KIEN THEO KHOI LUONG
//    TUAN 2 - DEMO TANG 1 (SENSING / PHYSICAL) TREN WOKWI

//    Board: ESP32 DevKit V1
//    Thu vien can cai: HX711 (bogde/HX711), ESP32Servo
//     =========== */

#include <HX711.h>
#include <ESP32Servo.h>

// PIN MAPPING 
#define HX711_DOUT 16
#define HX711_SCK 4

#define HCSR04_ENTRY_TRIG 5
#define HCSR04_ENTRY_ECHO 17

#define HCSR04_EXIT_TRIG 18
#define HCSR04_EXIT_ECHO 19

#define SERVO_PIN 13

#define LED_CONVEYOR 27
#define LED_LIGHT 32
#define LED_HEAVY 33

#define BUZZER_PIN 14


 
// THÔNG SỐ PHÂN LOẠI
float CALIBRATION_FACTOR = 2100.0/5000.0;

const float WEIGHT_THRESHOLD_G = 500.0;

// >= 5000g -> Quá tải
const float MAX_WEIGHT_G = 5000.0;

// Quá tải được lấy ra khi cân < 50g
const float REMOVED_WEIGHT_G = 50.0;

// Khoảng cách phát hiện kiện
const float DETECT_DISTANCE_CM = 8.0;


 
// SERVO
const int SERVO_ANGLE_LIGHT = 45;
const int SERVO_ANGLE_HEAVY = 135;
const int SERVO_ANGLE_IDLE = 90;


 
// TIMER - NON-BLOCKING
const unsigned long STABILIZE_MS = 300;
const unsigned long EXIT_SETTLE_MS = 500;

// 10 giây không thấy Exit -> báo kẹt
const unsigned long JAM_TIMEOUT_MS = 10000;


 
// DEBOUNCE HC-SR04
const int DEBOUNCE_SAMPLES = 3;


 
// OBJECTS
HX711 scale;
Servo diverter;


 
// COUNTER
long countLight = 0;
long countHeavy = 0;
long countOverload = 0;


 
// STATE MACHINE
enum SystemState {
  IDLE_STATE,
  STABILIZING,
  WEIGHING,
  ROUTING,
  EXIT_SETTLE,
  OVERLOAD_STATE
};

SystemState state = IDLE_STATE;


// Timer dùng cho từng state
unsigned long stateTimer = 0;
unsigned long lastOverloadPrint = 0;
const unsigned long OVERLOAD_PRINT_INTERVAL = 1000;

 
// SETUP
void setup() {

  Serial.begin(115200);

  // HC-SR04 Entry
  pinMode(HCSR04_ENTRY_TRIG, OUTPUT);
  pinMode(HCSR04_ENTRY_ECHO, INPUT);

  // HC-SR04 Exit
  pinMode(HCSR04_EXIT_TRIG, OUTPUT);
  pinMode(HCSR04_EXIT_ECHO, INPUT);

  // LEDs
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

  // Đưa cân về 0
  scale.tare();

  // Băng tải bắt đầu chạy
  conveyorRun();

  Serial.println();
  Serial.println("======================================");
  Serial.println(" HE THONG PHAN LOAI BUU KIEN - TUAN 3");
  Serial.println("======================================");
  Serial.println("System READY");
  Serial.println();
}


 
// ĐỌC KHOẢNG CÁCH HC-SR04
float readDistanceCM(int trigPin, int echoPin) {

  digitalWrite(trigPin, LOW);
  delayMicroseconds(2);

  digitalWrite(trigPin, HIGH);
  delayMicroseconds(10);

  digitalWrite(trigPin, LOW);

  long duration = pulseIn(echoPin, HIGH, 30000);

  // Không nhận được echo
  if (duration == 0) {
    return 999.0;
  }

  return duration * 0.0343 / 2.0;
}


 
// DEBOUNCE HC-SR04
// Phải đọc 3 lần liên tiếp đều < 8cm
// mới xác nhận có kiện

bool distanceConfirmed(int trigPin, int echoPin) {

  for (int i = 0; i < DEBOUNCE_SAMPLES; i++) {

    float distance = readDistanceCM(trigPin, echoPin);

    if (distance >= DETECT_DISTANCE_CM) {
      return false;
    }
  }

  return true;
}


 
// ĐỌC KHỐI LƯỢNG TRUNG BÌNH
float readWeightAveraged(int samples) {

  float weight = scale.get_units(samples);

  // Không cho giá trị âm
  if (weight < 0) {
    weight = 0;
  }

  return weight;
}


 
// PHÂN LOẠI KIỆN
void routePackage(float weight) {

  if (weight < WEIGHT_THRESHOLD_G) {

    // -------------------------
    // KIỆN NHẸ
    // -------------------------

    diverter.write(SERVO_ANGLE_LIGHT);

    digitalWrite(LED_LIGHT, HIGH);
    digitalWrite(LED_HEAVY, LOW);

    countLight++;

    Serial.println("-> Phan loai: NHE");

  } else {

    // -------------------------
    // KIỆN NẶNG
    // -------------------------

    diverter.write(SERVO_ANGLE_HEAVY);

    digitalWrite(LED_HEAVY, HIGH);
    digitalWrite(LED_LIGHT, LOW);

    countHeavy++;

    Serial.println("-> Phan loai: NANG");
  }
}


 
// CẢNH BÁO QUÁ TẢI
 

void alertOverload() {

  Serial.println("!!! QUA TAI: cho lay kien ra thu cong !!!");

  digitalWrite(BUZZER_PIN, HIGH);

  // Quan trọng:
  // Không gọi conveyorRun()
  // Băng tải phải tiếp tục dừng.
}


 
// CẢNH BÁO KẸT BĂNG TẢI
void alertJam() {

  Serial.println("!!! CANH BAO KET BANG TAI !!!");

  digitalWrite(BUZZER_PIN, HIGH);
}


 
// BĂNG TẢI
// LED vàng sáng = băng tải đang chạy
// LED vàng tắt = băng tải đang dừng
void conveyorRun() {

  digitalWrite(LED_CONVEYOR, HIGH);
}


void conveyorStop() {

  digitalWrite(LED_CONVEYOR, LOW);
}


 
// BÁO CÁO
void printReport() {

  Serial.println();
  Serial.println("--- BAO CAO SAN LUONG ---");

  Serial.print("NHE: ");
  Serial.print(countLight);

  Serial.print(" | NANG: ");
  Serial.print(countHeavy);

  Serial.print(" | QUA TAI: ");
  Serial.println(countOverload);

  Serial.println("-------------------------");
  Serial.println();
}


 
// LOOP - STATE MACHINE
void loop() {

  switch (state) {


    // =================================================
    // 1. IDLE_STATE
    // =================================================

    case IDLE_STATE:

      // Đảm bảo buzzer tắt
      digitalWrite(BUZZER_PIN, LOW);

      // Băng tải đang chạy
      conveyorRun();

      // Chờ kiện đi vào
      if (distanceConfirmed(
            HCSR04_ENTRY_TRIG,
            HCSR04_ENTRY_ECHO
          )) {

        Serial.println("== Entry: Phat hien kien");

        // Dừng băng tải
        conveyorStop();

        // Bắt đầu timer
        stateTimer = millis();

        // Chuyển sang ổn định cân
        state = STABILIZING;
      }

      break;


    // =================================================
    // 2. STABILIZING
    // Chờ 300ms để kiện đứng yên
    // =================================================

    case STABILIZING:

      if (millis() - stateTimer >= STABILIZE_MS) {

        Serial.println("== Stabilizing DONE");

        state = WEIGHING;
      }

      break;


    // =================================================
    // 3. WEIGHING
    // =================================================

    case WEIGHING: {

      float weight = readWeightAveraged(10);

      Serial.print("Khoi luong: ");
      Serial.print(weight);
      Serial.println(" g");


      // -----------------------------------------------
      // QUÁ TẢI
      // -----------------------------------------------

      if (weight >= MAX_WEIGHT_G) {

        alertOverload();

        stateTimer = millis();

        state = OVERLOAD_STATE;
      }


      // -----------------------------------------------
      // NHẸ / NẶNG
      // -----------------------------------------------

      else {

        routePackage(weight);

        // Cho băng tải chạy
        conveyorRun();

        // Bắt đầu tính thời gian chống kẹt
        stateTimer = millis();

        state = ROUTING;
      }

      break;
    }


    // =================================================
    // 4. ROUTING
    // Chờ Exit phát hiện kiện
    // =================================================

    case ROUTING:

      // Kiện đã ra khỏi băng tải
      if (distanceConfirmed(
            HCSR04_EXIT_TRIG,
            HCSR04_EXIT_ECHO
          )) {

        Serial.println("Exit: Phat hien kien roi khoi bang tai");

        stateTimer = millis();

        state = EXIT_SETTLE;
      }


      // Không thấy Exit quá 10 giây
      else if (millis() - stateTimer >= JAM_TIMEOUT_MS) {

        alertJam();

        // Reset timer để không spam cảnh báo liên tục
        stateTimer = millis();
      }

      break;


    // =================================================
    // 5. EXIT_SETTLE
    // =================================================

    case EXIT_SETTLE:

      if (millis() - stateTimer >= EXIT_SETTLE_MS) {

        // Servo về giữa
        diverter.write(SERVO_ANGLE_IDLE);

        // Tắt LED phân loại
        digitalWrite(LED_LIGHT, LOW);
        digitalWrite(LED_HEAVY, LOW);

        // Tắt buzzer
        digitalWrite(BUZZER_PIN, LOW);

        // In báo cáo
        printReport();

        // Quay lại trạng thái chờ
        state = IDLE_STATE;
      }

      break;


    // =================================================
    // 6. OVERLOAD_STATE
    // =================================================

   case OVERLOAD_STATE: {

    float weight = readWeightAveraged(5);

    if (millis() - lastOverloadPrint >= OVERLOAD_PRINT_INTERVAL) {

        Serial.print("Dang cho lay kien qua tai. Khoi luong: ");
        Serial.print(weight);
        Serial.println(" g");

        lastOverloadPrint = millis();
    }

    if (weight < REMOVED_WEIGHT_G) {

        digitalWrite(BUZZER_PIN, LOW);

        scale.tare();
        conveyorRun();

        countOverload++;

        Serial.println("-> Da lay kien qua tai ra.");
        Serial.println("He thong san sang.");

        state = IDLE_STATE;
    }

      break;
    }
  }
}