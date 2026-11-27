/* ===========
   DE TAI 44 - PHAN LOAI BUU KIEN THEO KHOI LUONG
   LUONG MOI: CAN TRUOC -> CUA ENTRY -> DINH TUYEN -> CUA EXIT RIENG MOI TUYEN

   Board: ESP32 DevKit
   Thu vien: HX711 (bogde/HX711), ESP32Servo
   =========== */

#include <HX711.h>
#include <ESP32Servo.h>

// ---------------- PIN MAPPING ----------------
#define HX711_DOUT 16
#define HX711_SCK 4

   #define IR_ACTIVE_LEVEL HIGH
#define IR_ENTRY_PIN 17        // IR cua Entry (sau tram can)

#define IR_EXIT_LIGHT_PIN 19   // IR cua Exit tuyen NHE

#define IR_EXIT_HEAVY_PIN 26   // IR cua Exit tuyen NANG

#define SERVO_PIN 13
#define LED_CONVEYOR 27
#define LED_LIGHT 32
#define LED_HEAVY 33
#define BUZZER_PIN 14

// ---------------- THONG SO ----------------
float CALIBRATION_FACTOR = 2100.0 / 5000.0;

const float PRESENCE_WEIGHT_G  = 20.0;    // > 20g => co kien tren tram can
const float WEIGHT_THRESHOLD_G = 500.0;   // < 500g NHE, >= 500g NANG
const float MAX_WEIGHT_G       = 5000.0;  // >= 5000g QUA TAI
const float REMOVED_WEIGHT_G   = 50.0;    // < 50g => kien da roi can

// Cam bien IR vat can (FC-51 / E18-D80NK): co kien -> OUT = LOW
// Neu mach cua ban nguoc lai thi doi thanh HIGH
#define IR_ACTIVE_LEVEL LOW
const int IR_SAMPLE_DELAY_MS = 10;

const int SERVO_ANGLE_LIGHT = 45;
const int SERVO_ANGLE_HEAVY = 135;
const int SERVO_ANGLE_IDLE  = 90;

const unsigned long STABILIZE_MS    = 300;
const unsigned long EXIT_SETTLE_MS  = 500;
const unsigned long ENTRY_TIMEOUT_MS = 10000;  // kien khong qua duoc cua Entry
const unsigned long EXIT_TIMEOUT_MS  = 10000;  // kien khong toi Exit dung tuyen
const int DEBOUNCE_SAMPLES = 3;   // doc 3 lan lien tiep deu co kien moi xac nhan

// ---------------- OBJECTS ----------------
HX711 scale;
Servo diverter;

long countLight = 0;
long countHeavy = 0;
long countOverload = 0;
long countMisroute = 0;

enum PackageClass { CLASS_LIGHT, CLASS_HEAVY };
PackageClass currentClass = CLASS_LIGHT;

enum SystemState {
  IDLE_STATE,       // cho kien dat len tram can
  STABILIZING,      // cho can on dinh
  WEIGHING,         // doc khoi luong + phan loai
  WAIT_ENTRY,       // cho kien qua cua Entry
  WAIT_EXIT,        // cho kien toi cua Exit DUNG tuyen
  EXIT_SETTLE,      // cho kien roi han, reset
  OVERLOAD_STATE    // qua tai: chan, khong cho vao Entry
};

SystemState state = IDLE_STATE;

unsigned long stateTimer = 0;
unsigned long lastOverloadPrint = 0;
const unsigned long OVERLOAD_PRINT_INTERVAL = 1000;

// ---------------- SETUP ----------------
void setup() {
  Serial.begin(115200);

  pinMode(IR_ENTRY_PIN, INPUT);
  pinMode(IR_EXIT_LIGHT_PIN, INPUT);
  pinMode(IR_EXIT_HEAVY_PIN, INPUT);

  pinMode(LED_CONVEYOR, OUTPUT);
  pinMode(LED_LIGHT, OUTPUT);
  pinMode(LED_HEAVY, OUTPUT);
  pinMode(BUZZER_PIN, OUTPUT);

  diverter.attach(SERVO_PIN);
  diverter.write(SERVO_ANGLE_IDLE);

  scale.begin(HX711_DOUT, HX711_SCK);
  scale.set_scale(CALIBRATION_FACTOR);
  scale.tare();

  conveyorRun();

  Serial.println();
  Serial.println("======================================");
  Serial.println(" PHAN LOAI BUU KIEN - LUONG MOI");
  Serial.println(" Can -> Entry -> Dinh tuyen -> Exit rieng");
  Serial.println("======================================");
  Serial.println("System READY");
}

// ---------------- IR SENSOR ----------------
// Doc nhieu lan lien tiep de chong nhieu
bool irDetected(int pin) {
  for (int i = 0; i < DEBOUNCE_SAMPLES; i++) {
    if (digitalRead(pin) != IR_ACTIVE_LEVEL) return false;
    delay(IR_SAMPLE_DELAY_MS);
  }
  return true;
}

// ---------------- HX711 ----------------
float readWeightAveraged(int samples) {
  float w = scale.get_units(samples);
  if (w < 0) w = 0;
  return w;
}

// ---------------- BANG TAI / CANH BAO ----------------
void conveyorRun()  { digitalWrite(LED_CONVEYOR, HIGH); }
void conveyorStop() { digitalWrite(LED_CONVEYOR, LOW); }

void alertOverload() {
  Serial.println("!!! QUA TAI: chan o tram can, lay kien ra thu cong !!!");
  digitalWrite(BUZZER_PIN, HIGH);
}

void alertJam(const char* where) {
  Serial.print("!!! CANH BAO KET BANG TAI tai: ");
  Serial.println(where);
  digitalWrite(BUZZER_PIN, HIGH);
}

void alertMisroute() {
  Serial.println("!!! SAI TUYEN: kien ra nham cua Exit !!!");
  digitalWrite(BUZZER_PIN, HIGH);
}

// ---------------- DINH TUYEN ----------------
// Dat servo + LED NGAY SAU KHI CAN, truoc khi kien toi cua Entry
void setRoute(PackageClass c) {
  currentClass = c;
  if (c == CLASS_LIGHT) {
    diverter.write(SERVO_ANGLE_LIGHT);
    digitalWrite(LED_LIGHT, HIGH);
    digitalWrite(LED_HEAVY, LOW);
    Serial.println("-> Phan loai: NHE  (di Exit NHE)");
  } else {
    diverter.write(SERVO_ANGLE_HEAVY);
    digitalWrite(LED_HEAVY, HIGH);
    digitalWrite(LED_LIGHT, LOW);
    Serial.println("-> Phan loai: NANG (di Exit NANG)");
  }
}

void printReport() {
  Serial.println();
  Serial.println("--- BAO CAO SAN LUONG ---");
  Serial.print("NHE: ");      Serial.print(countLight);
  Serial.print(" | NANG: ");  Serial.print(countHeavy);
  Serial.print(" | QUA TAI: "); Serial.print(countOverload);
  Serial.print(" | SAI TUYEN: "); Serial.println(countMisroute);
  Serial.println("-------------------------");
}

// ---------------- LOOP ----------------
void loop() {
  switch (state) {

    // 1. Kien dat len tram can (loadcell dong vai tro cam bien phat hien)
    case IDLE_STATE: {
      digitalWrite(BUZZER_PIN, LOW);
      conveyorRun();

      float w = readWeightAveraged(3);
      if (w > PRESENCE_WEIGHT_G) {
        Serial.println("== Can: phat hien kien tren tram can");
        conveyorStop();
        stateTimer = millis();
        state = STABILIZING;
      }
      break;
    }

    // 2. Cho kien dung yen
    case STABILIZING:
      if (millis() - stateTimer >= STABILIZE_MS) {
        state = WEIGHING;
      }
      break;

    // 3. Can + phan loai (TRUOC cua Entry)
    case WEIGHING: {
      float weight = readWeightAveraged(10);
      Serial.print("Khoi luong: ");
      Serial.print(weight);
      Serial.println(" g");

      if (weight >= MAX_WEIGHT_G) {
        alertOverload();        // khong mo duong, khong cho vao Entry
        state = OVERLOAD_STATE;
      } else {
        setRoute(weight < WEIGHT_THRESHOLD_G ? CLASS_LIGHT : CLASS_HEAVY);
        conveyorRun();          // cho kien di tiep toi cua Entry
        stateTimer = millis();
        state = WAIT_ENTRY;
      }
      break;
    }

    // 4. Cho kien qua cua Entry
    case WAIT_ENTRY:
      if (irDetected(IR_ENTRY_PIN)) {
        Serial.println("== Entry: kien da qua cua vao khu dinh tuyen");
        stateTimer = millis();
        state = WAIT_EXIT;
      } else if (millis() - stateTimer >= ENTRY_TIMEOUT_MS) {
        alertJam("Entry");
        stateTimer = millis();
      }
      break;

    // 5. Cho kien toi cua Exit DUNG tuyen (kiem tra ca Exit con lai)
    case WAIT_EXIT: {
      bool lightHit = irDetected(IR_EXIT_LIGHT_PIN);
      bool heavyHit = irDetected(IR_EXIT_HEAVY_PIN);

      bool expectedHit = (currentClass == CLASS_LIGHT) ? lightHit : heavyHit;
      bool wrongHit    = (currentClass == CLASS_LIGHT) ? heavyHit : lightHit;

      if (wrongHit) {
        alertMisroute();
        countMisroute++;
        stateTimer = millis();
        state = EXIT_SETTLE;
      } else if (expectedHit) {
        if (currentClass == CLASS_LIGHT) {
          countLight++;
          Serial.println("Exit NHE: kien da ra dung tuyen");
        } else {
          countHeavy++;
          Serial.println("Exit NANG: kien da ra dung tuyen");
        }
        stateTimer = millis();
        state = EXIT_SETTLE;
      } else if (millis() - stateTimer >= EXIT_TIMEOUT_MS) {
        alertJam("Exit");
        stateTimer = millis();
      }
      break;
    }

    // 6. Reset ve trang thai cho (chi khi kien da roi can)
    case EXIT_SETTLE:
      if (millis() - stateTimer >= EXIT_SETTLE_MS &&
          readWeightAveraged(3) < REMOVED_WEIGHT_G) {
        diverter.write(SERVO_ANGLE_IDLE);
        digitalWrite(LED_LIGHT, LOW);
        digitalWrite(LED_HEAVY, LOW);
        digitalWrite(BUZZER_PIN, LOW);
        printReport();
        state = IDLE_STATE;
      }
      break;

    // 7. Qua tai: giu o tram can den khi lay ra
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
        Serial.println("-> Da lay kien qua tai ra. He thong san sang.");
        state = IDLE_STATE;
      }
      break;
    }
  }
}
