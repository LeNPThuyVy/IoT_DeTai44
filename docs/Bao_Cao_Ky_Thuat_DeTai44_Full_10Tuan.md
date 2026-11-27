# BÁO CÁO KỸ THUẬT TỔNG HỢP — ĐỀ TÀI 44 (IoT 4 TẦNG)
## HỆ THỐNG PHÂN LOẠI BƯU KIỆN TỰ ĐỘNG THEO KHỐI LƯỢNG

- **Mã đề tài**: 44 (Nhóm ứng dụng: *Logistics* — Độ khó: *4/5*)
- **Nhóm sinh viên thực hiện (3 SV — ≥180 person-hours)**: Thư, Duyên, Thùy
- **Môi trường mô phỏng bắt buộc**: Wokwi (ESP32 DevKit V1) + MQTT Broker (`broker.hivemq.com`) + Node-RED (Middleware & Dashboard UI) + Telegram Bot Alert
- **Chuẩn đối chiếu**: File `Danh_sach_58_de_tai_IoT_Ke_hoach_10_tuan_60h.xlsx` (Rubric 100 điểm & Checklist 10 Deliverables bắt buộc)

---

## 1. Phân Tích Bài Toán, Use Case & BOM (Tuần 1)

### 1.1. Problem Statement (Phát biểu bài toán)
Trong kho vận và trung tâm khai thác bưu chính (Logistics), việc phân loại bưu kiện thủ công theo khối lượng tốn nhiều nhân lực, dễ sai sót và khó thống kê sản lượng theo ca. Hệ thống **Phân loại bưu kiện tự động theo khối lượng** ứng dụng kiến trúc **IoT 4 tầng** giúp:
1. Tự động phát hiện và cân khối lượng kiện hàng bằng **Loadcell + HX711** ngay khi kiện đặt lên trạm cân.
2. Tự động phân loại kiện thành 3 nhóm: **Nhẹ** (`< 500g`), **Nặng** (`500g – < 5000g`), và **Quá tải** (`≥ 5000g`), điều khiển **Servo Diverter** gạt đúng tuyến máng hứng.
3. Giám sát hành trình qua cửa **IR Entry** và **2 cửa IR Exit riêng biệt (Nhẹ / Nặng)** để bắt chính xác các sự cố: **Quá tải (Overload)**, **Kẹt băng tải (Jam Entry / Jam Exit)**, và **Đi sai tuyến (Misroute)**.
4. Đồng bộ sản lượng theo thời gian thực lên **Node-RED Dashboard**, chạy **Automation Rules** tự động khóa an toàn khi có sự cố, bắn cảnh báo qua **Telegram Bot**, và cho phép người vận hành gửi lệnh **Downlink** điều khiển băng tải / thay đổi ngưỡng cân từ xa.

### 1.2. Các Tác Nhân (Actors) & Luồng Use Case
| Actor | Vai trò trong hệ thống |
| :--- | :--- |
| **Kiện hàng (Package)** | Đối tượng vật lý đi qua trạm cân → cửa Entry → khu định tuyến → cửa Exit Nhẹ hoặc Exit Nặng. |
| **Người vận hành (Operator)** | Theo dõi Dashboard, lấy kiện quá tải / xử lý kẹt thủ công, điều khiển từ xa (`STOP/START`, `TARE`, `RESET`, đổi ngưỡng theo ca). |
| **Hệ thống Middleware (Node-RED)** | Tự động thực thi luật nghiệp vụ (Auto-Stop khi kẹt/lỗi liên tiếp, kiểm soát đầy máng, watchdog mất kết nối, lưu log CSV, gửi Telegram). |

- **Main Flow (Luồng chính)**:
  1. Kiện đặt lên trạm cân (`> 20g`) → Dừng băng tải → Chờ ổn định `300ms` (`STABILIZING`).
  2. Đọc trung bình 10 mẫu Loadcell (`WEIGHING`) → So sánh với `weightThresholdG` (mặc định `500g`) và `maxWeightG` (`5000g`).
  3. Gạt Servo (`45°` cho Nhẹ + LED Xanh; `135°` cho Nặng + LED Đỏ) → Bật băng tải chạy qua cửa Entry (`WAIT_ENTRY`).
  4. Kiện đi qua `IR_ENTRY` → Chuyển sang `WAIT_EXIT`, chờ đi đúng cửa `IR_EXIT_LIGHT` hoặc `IR_EXIT_HEAVY`.
  5. Xác nhận đúng tuyến → Tăng bộ đếm tương ứng → Chờ ổn định `500ms` và kiện rời bàn cân (`< 50g`) → Đưa Servo về `90°`, tắt LED tuyến, publish bản tin JSON telemetry lên MQTT Broker → Dashboard cập nhật biểu đồ & ghi CSV.
- **Alternate Flows (5 Luồng sự cố & ngoại lệ)**:
  - **AF-1 (Quá tải ≥ `5000g`)**: Chặn ngay tại trạm cân (không mở vào Entry), dừng băng tải, bật Buzzer, publish alert `OVERLOAD`, chờ nhấc kiện ra (`< 50g`) mới tự `scale.tare()` và chạy tiếp.
  - **AF-2 (Kẹt băng tải tại Entry / Exit)**: Nếu quá `10s` trong `WAIT_ENTRY` hoặc `WAIT_EXIT` chưa kích hoạt IR → bật Buzzer, publish alert `JAM_ENTRY` / `JAM_EXIT` → **Rule 1 trên Node-RED tự động gửi lệnh Downlink `STOP`** khóa băng tải an toàn.
  - **AF-3 (Mất kết nối Wi-Fi / MQTT)**: Cơ chế Non-blocking Reconnect (thử lại mỗi `5s` bằng `millis()`). Khi rớt mạng, toàn bộ luồng cân và gạt kiện ở Tầng 1 vẫn hoạt động bình thường không bị treo; khi có mạng trở lại tự động nối lại và tiếp tục publish.
  - **AF-4 (Trôi điểm 0 Loadcell – Zero Drift)**: Ở trạng thái `IDLE_STATE`, nếu giá trị cân thô âm `< -15g` liên tục quá `3s`, firmware tự động gọi `scale.tare()` để hiệu chuẩn lại điểm 0.
  - **AF-5 (Đi nhầm tuyến – Misroute)**: Trong `WAIT_EXIT`, nếu kiện phân loại Nhẹ nhưng lại kích hoạt `IR_EXIT_HEAVY` (hoặc ngược lại) → bật Buzzer, tăng `countMisroute`, publish alert `MISROUTE` lên Dashboard/Telegram.

### 1.3. Danh Sách Linh Kiện (BOM) & Phương Án Mô Phỏng Hybrid
| STT | Linh kiện | SL | Vai trò | Phân loại |
| :---: | :--- | :---: | :--- | :--- |
| 1 | ESP32 DevKit V1 (30 chân) | 1 | Vi điều khiển trung tâm (State Machine + Wi-Fi/MQTT) | Bắt buộc (Wokwi) |
| 2 | Load Cell 5kg + Module HX711 | 1 | Cảm biến phát hiện kiện (`> 20g`) và đo khối lượng | Bắt buộc (Wokwi) |
| 3 | Công tắc trượt `wokwi-slide-switch` (thay IR) | 3 | Giả lập `IR_ENTRY`, `IR_EXIT_LIGHT`, `IR_EXIT_HEAVY` (Wokwi không có sẵn part IR break-beam native) | Bắt buộc (Wokwi Hybrid) |
| 4 | Servo SG90 (`wokwi-servo`) | 1 | Cơ cấu gạt định tuyến (`45°` Nhẹ / `90°` Nghỉ / `135°` Nặng) | Bắt buộc (Wokwi) |
| 5 | LED Vàng (`220Ω`) thay Motor DC + L298N | 1 | Mô phỏng trạng thái băng tải (`HIGH` = chạy, `LOW` = dừng) | Bắt buộc (Wokwi Hybrid) |
| 6 | LED Xanh (`220Ω`) & LED Đỏ (`220Ω`) | 2 | Báo trạng thái tuyến phân loại Nhẹ (Xanh) / Nặng (Đỏ) | Bắt buộc (Wokwi) |
| 7 | Buzzer (`wokwi-buzzer`) | 1 | Còi cảnh báo Quá tải / Kẹt băng tải / Sai tuyến | Bắt buộc (Wokwi) |
| 8 | Cảm biến IR thật (FC-51 / E18-D80NK) | 3 | Thay 3 slide switch khi lắp mô hình vật lý (đổi `IR_ACTIVE_LEVEL` thành `LOW` trong `include/config.h`) | Tùy chọn (Hardware Bonus) |
| 9 | Động cơ DC giảm tốc + Module L298N + Khung băng tải & 2 máng | 1 | Mô hình cơ khí thật thay cho LED Vàng băng tải | Tùy chọn (Hardware Bonus) |

---

## 2. Kiến Trúc IoT 4 Tầng & Sơ Đồ Wiring (Tuần 1 – Tuần 2)

### 2.1. Sơ Đồ Kiến Trúc 4 Tầng (Deliverable #2)
```mermaid
flowchart TB
    subgraph L1["TẦNG 1: SENSING & PHYSICAL (Wokwi Simulation)"]
        S1["Loadcell 5kg + HX711\n(GPIO16, GPIO4)"]
        S2["3x IR Sensor (Slide Switch)\nEntry(17), Exit Nhe(19), Exit Nang(26)"]
        A1["Servo SG90 (GPIO13)\nLED Bang tai(27), Nhe(32), Nang(33)\nBuzzer(14)"]
    end

    subgraph L2["TẦNG 2: NETWORK & CONNECTIVITY"]
        MCU["ESP32 DevKit V1\nWi-Fi: Wokwi-GUEST\nPubSubClient + ArduinoJson"]
        MQTT["MQTT Broker\nbroker.hivemq.com:1883"]
    end

    subgraph L3["TẦNG 3: MIDDLEWARE & AUTOMATION (Node-RED)"]
        R1["Rule 1: Safety Auto-Stop\n(Jam / >=2 loi lien tiep -> gui STOP)"]
        R2["Rule 2: Bin Capacity & Shift Preset\n(Canh bao 80% / Auto-STOP 100%)"]
        R3["Rule 3: Heartbeat Watchdog\n(Timeout 15s / LWT -> bao OFFLINE)"]
        CSV["CSV Data Logger\n(package_sorting_log.csv)"]
    end

    subgraph L4["TẦNG 4: APPLICATION / PLATFORM"]
        UI["Node-RED Dashboard UI\n(Gauge, Biểu đồ, 4 Bộ đếm,\nNút STOP/START/TARE/RESET/Slider)"]
        TG["Telegram Bot Alert\n(HTTP API sendMessage)"]
    end

    S1 & S2 --> MCU
    MCU --> A1
    MCU -- "UPLINK: telemetry, state, alert" --> MQTT
    MQTT --> R1 & R2 & R3 & CSV & UI
    R1 & R2 -- "AUTO DOWNLINK: cmd" --> MQTT
    R1 & R2 & R3 --> TG
    UI -- "MANUAL DOWNLINK: cmd" --> MQTT
    MQTT -- "Subscribe: iot44/pkgsort/cmd" --> MCU
```

### 2.2. Bảng Pin Mapping Chính Xác Khớp `IoT_DeTai44/diagram.json` (Deliverable #3)
| Chân ESP32 | Linh kiện kết nối | ID trong `diagram.json` | Chức năng & Ghi chú kỹ thuật |
| :--- | :--- | :--- | :--- |
| **GPIO 16** | HX711 `DT` (DOUT) | `cell1` | Đọc dữ liệu số 24-bit từ Loadcell 5kg |
| **GPIO 4** | HX711 `SCK` | `cell1` | Xung đồng hồ giao tiếp HX711 |
| **GPIO 17** | IR Entry (`pin 2` chung) | `ir_entry` | `pin 1 → GND`, `pin 3 → 3V3`. Gạt Phải (`HIGH`) = phát hiện kiện |
| **GPIO 19** | IR Exit Nhẹ (`pin 2` chung) | `ir_exit_light` | Xác nhận kiện ra cửa máng Nhẹ |
| **GPIO 26** | IR Exit Nặng (`pin 2` chung) | `ir_exit_heavy` | Xác nhận kiện ra cửa máng Nặng |
| **GPIO 13** | Servo `PWM` | `servo1` | PWM điều khiển góc gạt (`45°` Nhẹ / `90°` Giữa / `135°` Nặng) |
| **GPIO 27** | LED Vàng (qua `R3 = 220Ω`) | `led2` | Mô phỏng băng tải (`HIGH` = chạy, `LOW` = dừng) |
| **GPIO 32** | LED Xanh (qua `R2 = 220Ω`) | `led1` | Báo kiện phân loại tuyến NHẸ |
| **GPIO 33** | LED Đỏ (qua `R1 = 220Ω`) | `led3` | Báo kiện phân loại tuyến NẶNG |
| **GPIO 14** | Buzzer (`pin 2`) | `bz1` | Còi cảnh báo Quá tải / Kẹt / Sai tuyến (`pin 1 → GND`) |
| **5V / 3V3 / GND** | Bus nguồn chung | `esp` | `5V` cấp HX711 & Servo; `3V3` cấp chân 3 của 3 Slide Switch |

### 2.3. Sơ Đồ Khối Phần Cứng & Phân Phối Nguồn (Hardware Block Diagram)
```mermaid
flowchart LR
    PWR["Nguồn Adapter\n12V / 3A DC"] --> BUCK["Mạch hạ áp Buck\nLM2596 5V / 3A"]
    PWR --> DRV["Driver Motor\nL298N / MOSFET"]
    DRV --> MOTOR["Động cơ DC 12V\nBăng tải thật\n(Mô phỏng: LED Vàng)"]

    BUCK --> ESP["ESP32 DevKit V1\n(VIN 5V -> LDO 3.3V)"]
    BUCK --> HX["Module HX711\n+ Loadcell 5kg (5V)"]
    BUCK --> CAP["Tụ lọc 470uF-1000uF\n(Chống sụt áp Servo)"]
    CAP --> SERVO["Servo SG90\n(5V, PWM GPIO13)"]

    ESP -- "GPIO16/4 (DT/SCK)" --> HX
    IR["3x Cảm biến IR\n(3.3V: GPIO17, 19, 26)"] --> ESP
    ESP -- "GPIO32, 33, 27" --> LEDS["3x LED + 220 Ohm\n(Nhẹ / Nặng / Băng tải)"]
    ESP -- "GPIO14" --> BZ["Buzzer cảnh báo"]
```

| Hạng mục | Trên mô phỏng Wokwi (`diagram.json`) | Trên phần cứng thật (Khuyến nghị) | Thay đổi code khi chuyển đổi |
| :--- | :--- | :--- | :--- |
| **Băng tải DC** | LED Vàng (`GPIO27`) qua `R3 = 220Ω` | Động cơ DC giảm tốc 12V + mạch cầu H **L298N** / MOSFET | Thay logic bật/tắt `LED_CONVEYOR` sang chân `IN1/IN2/ENA` |
| **3 Cảm biến IR** | 3 Slide Switch (`3V3` = có kiện, `GND` = rỗng) | 3 module **IR E18-D80NK / FC-51** cấp nguồn 3.3V–5V | Đổi đúng 1 dòng `#define IR_ACTIVE_LEVEL LOW` trong `include/config.h` |
| **Cơ cấu nguồn** | Nguồn ảo 5V/3.3V của trình giả lập | Adapter **12V/3A** + Buck **5V/3A** + tụ `470µF` song song Servo | Không cần sửa code (giữ nguyên chuẩn dòng/áp) |

---

## 3. Firmware Embedded Logic & Hiệu Chuẩn (Tuần 3)

### 3.1. Thông Số Calibration & Ngưỡng Phân Loại
- **Hệ số hiệu chuẩn Loadcell**: `CALIBRATION_FACTOR = 2100.0 / 5000.0 = 0.42` (khớp với đặc tính tuyến tính của part `wokwi-hx711` loại `5kg`: ở tải `5000g`, raw ADC xuất `2100` đơn vị chuẩn).
- **Lọc nhiễu cân**: Trung bình 10 mẫu (`scale.get_units(10)`) sau thời gian ổn định `STABILIZE_MS = 300ms`.
- **Chống nhiễu IR (Debounce)**: Đọc liên tiếp `DEBOUNCE_SAMPLES = 3` lần cách nhau `2ms` (`6ms` tổng — đủ chống nhiễu mà không chặn vòng lặp `mqttClient.loop()`).
- **Các ngưỡng mặc định (có thể thay đổi động qua MQTT)**:
  - `PRESENCE_WEIGHT_G = 20.0g`: Ngưỡng phát hiện có kiện trên trạm cân.
  - `REMOVED_WEIGHT_G = 50.0g`: Ngưỡng xác nhận kiện đã rời khỏi trạm cân.
  - `weightThresholdG = 500.0g`: Ranh giới Nhẹ (`< 500g`) / Nặng (`≥ 500g`).
  - `maxWeightG = 5000.0g`: Ranh giới Quá tải (`≥ 5000g`).
  - `ENTRY_TIMEOUT_MS = 10000ms` & `EXIT_TIMEOUT_MS = 10000ms`: Timeout phát hiện kẹt băng tải.

### 3.2. State Machine 7 Trạng Thái Non-Blocking (`IoT_DeTai44/src/main.cpp` & `include/config.h`)
```mermaid
stateDiagram-v2
    [*] --> IDLE_STATE
    IDLE_STATE --> STABILIZING : rawWeight > 20g (Dừng băng tải)
    STABILIZING --> WEIGHING : Sau 300ms (millis)
    WEIGHING --> OVERLOAD_STATE : weight >= maxWeightG (Buzzer + Alert)
    WEIGHING --> WAIT_ENTRY : weight < maxWeightG (Gạt Servo + Chạy băng tải)
    WAIT_ENTRY --> WAIT_EXIT : IR_ENTRY kích hoạt
    WAIT_ENTRY --> WAIT_ENTRY : Quá 10s -> Alert JAM_ENTRY
    WAIT_EXIT --> EXIT_SETTLE : Đúng cửa Exit -> countLight/Heavy++
    WAIT_EXIT --> EXIT_SETTLE : Sai cửa Exit -> Alert MISROUTE, countMisroute++
    WAIT_EXIT --> WAIT_EXIT : Quá 10s -> Alert JAM_EXIT
    EXIT_SETTLE --> IDLE_STATE : >= 500ms & weight < 50g & IR OFF (Publish Telemetry)
    OVERLOAD_STATE --> IDLE_STATE : weight < 50g (Tare + countOverload++ + Publish)
```

### 3.3. Lưu Đồ Thuật Toán Firmware (`setup()` & `loop()`)
```mermaid
flowchart TD
    START(["Bắt đầu / Cấp nguồn"]) --> SETUP["setup(): Khởi tạo GPIO, Servo 90 độ\nHX711 scale=0.42 & tare()\nWi-Fi 3s non-blocking, MQTT keepAlive=30s"]
    SETUP --> LOOP["Vòng lặp chính loop()"]
    LOOP --> NET["handleNetwork(): Duy trì Wi-Fi/MQTT\nSubscribe cmd & gửi Heartbeat (5s / 10s ECO)"]
    NET --> PAUSE{"systemPaused == true?"}
    PAUSE -- "Có (Nhấn STOP / Auto-Stop)" --> STOP_C["conveyorStop(), đóng băng timer kẹt"] --> LOOP
    PAUSE -- "Không" --> SW{"switch(state)"}

    SW -- "IDLE_STATE" --> IDLE_CHK{"Có kiện > 20g?"}
    IDLE_CHK -- "Có" --> WAKE{"Đang ECO?"}
    WAKE -- "Có" --> EXIT_ECO["exitEcoMode(): 240MHz, NORMAL"] --> STAB["Chuyển STABILIZING (300ms)"] --> LOOP
    WAKE -- "Không" --> STAB
    IDLE_CHK -- "Không (Cân rỗng)" --> DRIFT{"rawW < -15g đủ 3s?"}
    DRIFT -- "Có (AF-4)" --> TARE["scale.tare() chống trôi 0"] --> LOOP
    DRIFT -- "Không" --> ECO_CHK{"Idle >= 60s & không cảnh báo?"}
    ECO_CHK -- "Có" --> ENTER_ECO["enterEcoMode(): 80MHz, Modem Sleep\nDừng băng tải, ecoSleepSlice() 200ms"] --> LOOP
    ECO_CHK -- "Không" --> LOOP

    SW -- "STABILIZING / WEIGHING / WAIT_ENTRY / WAIT_EXIT / EXIT_SETTLE / OVERLOAD" --> FSM["Xử lý State Machine non-blocking (millis)\nĐọc 10 mẫu -> Phân loại / Gạt Servo / Bắt lỗi\nPublish Telemetry / Alert lên MQTT"] --> LOOP
```

### 3.4. Tính Toán Công Suất & Thiết Kế Nguồn (Power Budget)
1. **Bảng công suất từng thành phần** (tính theo mức điển hình khi vận hành và mức đỉnh khi khởi động / phát Wi-Fi / kẹt cơ khí):

| STT | Thành phần | Điện áp (V) | Dòng điển hình (mA) | Dòng đỉnh (mA) | Công suất điển hình (W) | Công suất đỉnh (W) | Ghi chú kỹ thuật |
| :-: | :--- | :---: | :---: | :---: | :---: | :---: | :--- |
| 1 | **ESP32 DevKit V1** (Active Wi-Fi 240 MHz) | 5.0V (qua LDO 3.3V) | 120 mA | 260 mA | 0.60 W | 1.30 W | Dòng đỉnh xuất hiện theo xung truyền gói Wi-Fi (TX burst) |
| 2 | **Module HX711 + Loadcell 5kg** (1 kΩ) | 5.0V | 6.5 mA | 8 mA | 0.03 W | 0.04 W | Chip HX711 ~1.5 mA + cầu điện trở Loadcell ~5 mA |
| 3 | **Servo SG90** (10 mA đứng / 200 mA quay) | 5.0V | 10 – 200 mA | 650 mA | 0.05 – 1.00 W | 3.25 W | Dòng đỉnh khi mới quay góc gạt hoặc bị kẹt cơ khí (stall) |
| 4 | **3× LED báo trạng thái** (220Ω) | 3.3V | 12 – 18 mA | 18 mA | 0.04 – 0.06 W | 0.06 W | Mỗi LED ăn ~6 mA: `(3.3V - 2.0V) / 220Ω ≈ 5.9 mA` |
| 5 | **Buzzer cảnh báo** (chỉ kêu khi lỗi) | 3.3V | 0 mA (bình thường) / 30 mA (báo động) | 30 mA | 0.00 – 0.10 W | 0.10 W | Bình thường tắt hoàn toàn |
| 6 | **3× Cảm biến IR thật** (FC-51 / E18-D80NK) | 5.0V | 45 – 60 mA | 75 mA | 0.23 – 0.30 W | 0.38 W | Trên Wokwi thay bằng Slide Switch ăn dòng không đáng kể (`< 1 mA`) |
| 7 | **Động cơ DC 12V + L298N** *(phần cứng thật)* | 12.0V | 300 mA | 1500 mA | 3.60 W | 18.00 W | Dòng khởi động (inrush/stall) có thể gấp 4–5 lần dòng chạy không tải |

2. **Tổng hợp công suất theo nhánh nguồn & Lựa chọn bộ nguồn**:
   - **Nhánh 5V (Khối điều khiển & cảm biến — áp dụng cho cả Wokwi và phần cứng thật)**:
     - Công suất điển hình khi đang gạt kiện: `P_5V_typ ≈ 0.60 + 0.03 + 1.00 + 0.06 + 0.30 ≈ 1.99 W` (~`400 mA`).
     - Dòng đỉnh đồng thời (Wi-Fi TX + Servo gạt + Buzzer kêu + 3 IR): `I_5V_peak ≈ 260 + 8 + 650 + 18 + 30 + 75 ≈ 1041 mA` (~`1.04 A`, tương đương `5.2 W`).
     - **Kết luận chọn nguồn 5V**: Chọn mạch hạ áp **Buck LM2596 / MP1584 5V – 3A** (dư tải gần `3×` mức đỉnh `1.04 A`), đồng thời mắc **tụ lọc hóa `470µF – 1000µF / 16V`** song song chân nguồn `5V–GND` gần Servo SG90 để tránh sụt áp gây reset ESP32 (Brownout Detector).
   - **Nhánh 12V (Nguồn tổng khi dựng mô hình băng tải thật)**:
     - Công suất điển hình toàn hệ thống (băng tải đang chạy + ESP32): `P_sys_typ ≈ 3.60 W (Motor) + 0.9–1.9 W (nhánh 5V qua Buck) ≈ 4.5 – 5.5 W`.
     - Dòng đỉnh khởi động motor + tải 5V: `I_12V_peak ≈ 1.5 A + (5.2 W / (12V × 0.85)) ≈ 2.01 A`.
     - **Kết luận chọn Adapter tổng**: Chọn **Adapter DC 12V – 3A (36W)** (tối thiểu `12V – 2A` nếu băng tải nhẹ) cấp trực tiếp cho L298N và qua mạch Buck `5V/3A` nuôi khối điều khiển.

3. **So sánh tiêu thụ điện năng giữa chế độ `NORMAL` và `ECO` (Save Mode)**:

| Chỉ số | Chế độ `NORMAL` (Đang phân loại) | Chế độ `ECO` (Wokwi & MQTT Online: 80 MHz + `MAX_MODEM` + Standby) | Chế độ `Light Sleep` (`USE_FORCED_LIGHT_SLEEP = true` trên mạch thật) |
| :--- | :---: | :---: | :---: |
| **Xung nhịp CPU ESP32** | `240 MHz` | `80 MHz` (hạ 3×) | Ngủ sâu phần lớn chu kỳ `200ms` |
| **Wi-Fi Power Save** | `WIFI_PS_MIN_MODEM` | `WIFI_PS_MAX_MODEM` (ngủ giữa các DTIM beacon) | Tạm ngắt khi sleep, thức dậy theo timer RTC |
| **Băng tải & Heartbeat** | Băng tải chạy (`RUNNING`), Heartbeat `5s` | Tắt băng tải (`STANDBY_ECO`), Heartbeat `10s` | Tắt băng tải, thức kiểm tra cân mỗi `200ms` |
| **Dòng trung bình riêng ESP32** | `~120 mA` (`0.60 W`) | **`~28 mA` (`0.14 W`) — Giảm ~77%** | **`~3 – 5 mA` (`0.02 W`) — Giảm >95%** |
| **Công suất toàn trạm thật (lúc rảnh)** | `~4.50 W` (Motor chạy không tải + ESP32) | **`~0.25 W` — Tiết kiệm ~94%** | **`~0.10 W` — Tiết kiệm ~97%** |
| **Ước tính 1 ngày (8h có hàng + 16h rảnh)** | `~108 Wh/ngày` | **`~40 Wh/ngày` — Giảm ~63% điện năng/ngày** | **`~37.6 Wh/ngày`** |

### 3.5. Chế Độ Tiết Kiệm Năng Lượng (Save Mode: Modem Sleep & Light Sleep)
1. **So sánh 3 cơ chế tiết kiệm điện của ESP32 & lý do lựa chọn**:

| Chế độ ngủ ESP32 | Bộ nhớ RAM | Giữ kết nối Wi-Fi / MQTT | Độ trễ đánh thức | Phù hợp Đề tài 44? |
| :--- | :---: | :---: | :---: | :--- |
| **Modem Sleep** (`esp_wifi_set_ps`) + Hạ xung `80 MHz` | Giữ nguyên | **Giữ nguyên 100%** — nhận lệnh Downlink `STOP/START/ECO` tức thì | `< 1 ms` | **Phù hợp nhất cho hệ thống MQTT thời gian thực & Wokwi** |
| **Light Sleep** (`esp_light_sleep_start`) | Giữ nguyên | Tạm dừng CPU & ngoại vi; phải quản lý keep-alive / reconnect nếu ngủ lâu | `~1 – 3 ms` | **Phù hợp** khi dùng trên phần cứng thật cần tối ưu pin, ngủ từng lát ngắn `200ms` |
| **Deep Sleep** (`esp_deep_sleep`) | **Mất toàn bộ RAM** (trừ RTC memory) | **Mất kết nối hoàn toàn**, khi dậy phải boot lại từ đầu (`setup()`), tốn 2–5s nối lại Wi-Fi | `2 – 5 giây` | **Không phù hợp** vì sẽ mất nhịp băng tải khi kiện tới liên tục và mất trạng thái tức thời |

2. **Cơ chế triển khai trong `IoT_DeTai44/src/main.cpp` & `include/config.h`**:
   - **Tự động kích hoạt (`ECO_IDLE_TIMEOUT_MS = 60000`)**: Khi hệ thống ở `IDLE_STATE` đủ `60 giây` không có kiện đi qua cân, không có cảnh báo (`!alertActive`) và không bị khóa từ xa (`!systemPaused`), firmware tự gọi `enterEcoMode()`: dừng motor băng tải (`STANDBY_ECO`), hạ xung CPU từ `240 MHz → 80 MHz` (`setCpuFrequencyMhz(80)`), bật `esp_wifi_set_ps(WIFI_PS_MAX_MODEM)`, giãn chu kỳ Heartbeat từ `5s → 10s`, và lặp theo lát nghỉ `200ms` (`ecoSleepSlice()`).
   - **Đồng bộ hoàn hảo với Watchdog Middleware**: Chu kỳ Heartbeat ở chế độ `ECO` được chọn là **`10 giây`** (`< 15 giây` timeout của Rule 3 Watchdog trên Node-RED) và đặt `mqttClient.setKeepAlive(30)` để Broker/Dashboard không bao giờ báo `OFFLINE` nhầm trong lúc tiết kiệm điện.
   - **Điều khiển & đánh thức tức thì**: (1) Đặt kiện hàng `> 20g` lên bàn cân → tự động gọi `exitEcoMode()` tăng xung lên `240 MHz`, `WIFI_PS_MIN_MODEM`, chuyển ngay sang `STABILIZING` mà không làm rơi/sót kiện; (2) Nhận bất kỳ lệnh Downlink nào (`START`, `STOP`, `ECO:false`, …) → thoát ECO ngay; (3) Trên Dashboard có sẵn 2 nút **`🌙 BẬT ECO`** / **`☀️ TẮT ECO`** (`{"cmd":"ECO","enable":true|false}`) để demo không cần chờ 60 giây.
   - **Lưu ý trung thực về mô phỏng Wokwi**: Trình mô phỏng Wokwi không có ampe kế đo dòng thực tế (mA) và kiến trúc ESP-IDF trên Wokwi dễ rớt socket Wi-Fi nếu ép `esp_light_sleep_start()` thủ công. Vì vậy trong code đặt cờ `const bool USE_FORCED_LIGHT_SLEEP = false;` (luôn được trình biên dịch kiểm tra hợp lệ) để mặc định chạy `CPU 80 MHz + WIFI_PS_MAX_MODEM + Standby` mượt mà với MQTT khi demo; khi nạp lên mạch thật chỉ cần đổi cờ thành `true` để kích hoạt ngắt xung CPU bằng RTC timer `200ms`. Phần tiết kiệm năng lượng trên Wokwi được chứng minh trực quan qua Serial log (`[ECO]...`), trường `"power_mode":"ECO","cpu_mhz":80` và ô **"Chế độ năng lượng"** trên Node-RED Dashboard.

---

## 4. Thiết Kế Tầng 2 – MQTT Topic Map & Payload Mẫu (Tuần 4 – Deliverable #5)

- **MQTT Broker**: `broker.hivemq.com` | **Port**: `1883` (TCP, không TLS để ESP32 Wokwi kết nối nhẹ và ổn định)
- **Wi-Fi Wokwi**: SSID `Wokwi-GUEST`, Password `""`, Channel `6`
- **Cơ chế tin cậy**: Client ID duy nhất theo MAC ESP32 + số ngẫu nhiên; `setBufferSize(512)` tránh cắt gói JSON; `setKeepAlive(30)` giữ phiên ổn định khi vào chế độ ECO; **LWT (Last Will & Testament)** tự động phát `{"online":false,"state":"OFFLINE"}` nếu mất nguồn/rớt mạng đột ngột.

| STT | Topic | Hướng | QoS | Thời điểm gửi | Payload JSON mẫu |
| :---: | :--- | :---: | :---: | :--- | :--- |
| 1 | `iot44/pkgsort/telemetry` | **Uplink** (ESP32 → Node-RED) | 0/1 | Sau khi 1 kiện hoàn tất phân loại (`LIGHT`, `HEAVY`, `MISROUTE`, `OVERLOAD`) hoặc khi `RESET` | `{"weight_g":350.0,"class":"LIGHT","servo_angle":45,"count_light":4,"count_heavy":2,"count_overload":0,"count_misroute":0,"total_packages":6,"threshold_g":500,"max_weight_g":5000,"uptime_s":125}` |
| 2 | `iot44/pkgsort/state` | **Uplink** (ESP32 → Node-RED) | 0/1 | Mỗi khi đổi State / đổi chế độ ECO + Heartbeat định kỳ mỗi `5s` (`NORMAL`) hoặc `10s` (`ECO`), và LWT khi mất mạng | `{"online":true,"state":"WAIT_ENTRY","conveyor":"RUNNING","paused":false,"alert_active":false,"power_mode":"NORMAL","cpu_mhz":240,"servo_angle":45,"current_weight_g":350.0,"threshold_g":500,"max_weight_g":5000,"count_light":4,"count_heavy":2,"count_overload":0,"count_misroute":0,"rssi":-52,"uptime_s":120}` |
| 3 | `iot44/pkgsort/alert` | **Uplink** (ESP32 → Node-RED) | 0/1 | Ngay lập tức khi có `OVERLOAD`, `JAM_ENTRY`, `JAM_EXIT`, hoặc `MISROUTE` | `{"type":"OVERLOAD","weight_g":5200.0,"state":"WEIGHING","message":"Kien hang vuot nguong qua tai, da chan tai tram can!","count_overload":0,"count_misroute":0,"uptime_s":180}` |
| 4 | `iot44/pkgsort/cmd` | **Downlink** (Node-RED → ESP32) | 1 | Khi người dùng bấm nút/kéo slider trên Dashboard hoặc khi Automation Rule / Scheduler kích hoạt | `{"cmd":"STOP"}`<br>`{"cmd":"START"}`<br>`{"cmd":"SET_THRESHOLD","threshold_g":1000,"max_weight_g":5000}`<br>`{"cmd":"RESET_COUNTS"}`<br>`{"cmd":"TARE"}`<br>`{"cmd":"CLEAR_ALERT"}`<br>`{"cmd":"TEST_SERVO","angle":135}`<br>`{"cmd":"ECO","enable":true}` |

---

## 5. Thiết Kế Tầng 3 (Middleware Node-RED) & Tầng 4 (Dashboard + Telegram) (Tuần 5 – Tuần 7 – Deliverable #4 & #6)

Toàn bộ cấu hình được đóng gói sẵn trong file **`IoT_DeTai44/middleware/nodered_flows.json`**. Ngoài ra nhóm bổ sung bộ công cụ kiểm thử CLI **`scripts/test_mqtt.py`**, kiểm chứng tự động **`scripts/verify_project.py`**, và slide trình chiếu **`docs/slides_detai44.html`**.

### 5.1. Ba Automation Rules & Xử Lý Abnormal Scenarios Trên Middleware (Không Chỉ Forward Dữ Liệu)
1. **Automation Rule 1 — Safety Auto-Stop Interlock (`fn_rule1_safety_interlock`)**:
   - Theo dõi các cảnh báo từ `iot44/pkgsort/alert` và duy trì biến đếm `consecutive_errors` trong `flow` context.
   - **Kích hoạt**: Nếu phát sinh kẹt băng tải (`JAM_ENTRY` / `JAM_EXIT`) hoặc có `≥ 2` sự cố liên tiếp (`OVERLOAD` / `MISROUTE`), Middleware **tự động publish lệnh Downlink `{"cmd":"STOP"}`** xuống ESP32 để ngắt băng tải ngay lập tức, ngăn hư hại cơ khí và bắn thông báo khẩn lên Dashboard Toast + Telegram Bot.
   - Khi kiện hàng tiếp theo phân loại thành công hoặc người vận hành nhấn nút **START**, bộ đếm lỗi tự reset về `0`.
2. **Automation Rule 2 — Bin Capacity Monitor & Shift Preset / Scheduler (`fn_rule2_bin_capacity`, `fn_shift_preset`, `inj_daily_reset`)**:
   - Giám sát số lượng kiện trong từng máng hứng so với sức chứa `bin_capacity` (mặc định `10 kiện/máng` để dễ demo).
   - **Ngưỡng 80%**: Gửi cảnh báo sớm `BIN_NEAR_FULL` để nhân viên chuẩn bị thu gom.
   - **Ngưỡng 100%**: Tự động gửi lệnh Downlink `{"cmd":"STOP"}` khóa băng tải và báo `BIN_FULL_LIGHT` / `BIN_FULL_HEAVY`.
   - **Preset theo ca & Scheduler**: Cho phép chuyển nhanh chế độ ca (*Ca Tiêu Chuẩn 500g / Ca Bưu Kiện Nhỏ 300g / Ca Hàng Nặng 1000g*) và tự động gửi lệnh `{"cmd":"RESET_COUNTS"}` vào `07:00` sáng hàng ngày bằng node `inject` crontab.
3. **Automation Rule 3 — Heartbeat Offline Watchdog (`fn_watchdog_filter`, `trigger_watchdog`, `fn_watchdog_alert`)**:
   - Mỗi lần nhận bản tin `iot44/pkgsort/state` với `online: true`, bộ đếm thời gian `15s` được làm mới.
   - Nếu quá `15s` không nhận được heartbeat (hoặc nhận gói LWT `online: false`), Middleware tự động cập nhật trạng thái thiết bị sang `OFFLINE (Timeout >15s)` và gửi cảnh báo mất kết nối lên Dashboard + Telegram.
4. **Ghi Log Dữ Liệu Lịch Sử (`fn_csv_logger` → `file_csv_log`)**:
   - Tự động lưu từng kiện hàng đã xử lý vào tệp `package_sorting_log.csv` (Timestamp ISO, Khối lượng, Phân loại, Góc Servo, 4 bộ đếm, Ngưỡng cân) phục vụ đối soát sản lượng.

### 5.2. Tầng 4 — Node-RED Dashboard & Telegram Bot
- **Nhóm 1 — Giám Sát Trạm Cân & Thiết Bị**: Gauge khối lượng thực (`0–5500g`, đổi màu Xanh/Vàng/Đỏ theo ngưỡng), Trạng thái kết nối (`ONLINE/RSSI` hoặc `OFFLINE`), State hiện tại, Trạng thái băng tải (`RUNNING / STOPPED / STANDBY (ECO MODE)`), Góc Servo, Ngưỡng hiện hành, và **Chế độ năng lượng (`NORMAL 240MHz / ECO 80MHz`)**.
- **Nhóm 2 — Thống Kê Sản Lượng Theo Tuyến**: 4 bộ đếm (`Kiện NHẸ`, `Kiện NẶNG`, `QUÁ TẢI`, `SAI TUYẾN`), Kiện gần nhất, và Biểu đồ đường khối lượng theo thời gian thực phân màu theo nhóm.
- **Nhóm 3 — Điều Khiển Từ Xa (Downlink)**: 8 nút lệnh (`STOP`, `START`, `TARE`, `RESET`, `TẮT CÒI`, `TEST SERVO`, `🌙 BẬT ECO`, `☀️ TẮT ECO`), Slider đổi ngưỡng Nhẹ/Nặng (`100g – 3000g`), và Dropdown chọn chế độ ca làm việc.
- **Nhóm 4 — Nhật Ký Cảnh Báo & Telegram Bot**: Danh sách 8 sự cố gần nhất kèm Popup Toast góc phải màn hình, kết hợp node HTTP Request gọi trực tiếp Telegram Bot API (`https://api.telegram.org/bot<TOKEN>/sendMessage`).

---

## 6. Bảng Kế Hoạch & Kết Quả Kiểm Thử (Tuần 3, Tuần 8 & Tuần 9)

### 6.1. Bảng Test Tầng 1 — Firmware Input → Processing → Output (Tuần 3, Mạch Mới `IoT_DeTai44`)
| # | Kịch bản / Đầu vào (HX711 + 3 IR Switch) | Xử lý kỳ vọng (State Machine) | Đầu ra Actuator & MQTT | Trạng thái |
| :-: | :--- | :--- | :--- | :---: |
| 1 | `100g` → `IR_ENTRY` ON → `IR_EXIT_LIGHT` ON → kéo cân `0g`, IR OFF | `IDLE → STABILIZING → WEIGHING → WAIT_ENTRY → WAIT_EXIT → EXIT_SETTLE → IDLE` | Servo `45°`, LED Xanh, `countLight++`, Publish `class:"LIGHT"` | Chuẩn hóa |
| 2 | `495g` (vùng biên dưới `500g`) → qua Entry → `IR_EXIT_LIGHT` | So sánh `495 < 500` → Nhẹ | Servo `45°`, LED Xanh, `countLight++` | Chuẩn hóa |
| 3 | `500g` (đúng ngưỡng biên) → qua Entry → `IR_EXIT_HEAVY` | So sánh `500 >= 500` → Nặng | Servo `135°`, LED Đỏ, `countHeavy++`, Publish `class:"HEAVY"` | Chuẩn hóa |
| 4 | `2000g` → qua Entry → `IR_EXIT_HEAVY` | Phân loại Nặng | Servo `135°`, LED Đỏ, `countHeavy++` | Chuẩn hóa |
| 5 | `4995g` (vùng biên dưới quá tải) → qua Entry → `IR_EXIT_HEAVY` | So sánh `< 5000` → Nặng | Servo `135°`, LED Đỏ, `countHeavy++` | Chuẩn hóa |
| 6 | `5000g` (đúng ngưỡng quá tải — **AF-1**) | Vào `OVERLOAD_STATE`, khóa băng tải, không gạt Servo | LED Vàng tắt, Buzzer kêu, Publish alert `OVERLOAD`; kéo cân `< 50g` → `tare()`, `countOverload++` | Chuẩn hóa |
| 7 | `300g` (Nhẹ) → KHÔNG gạt `IR_ENTRY` quá `10s` (**AF-2a**) | Hết `ENTRY_TIMEOUT_MS` | Buzzer kêu, Publish alert `JAM_ENTRY` → Rule 1 gửi `STOP` | Chuẩn hóa |
| 8 | `300g` (Nhẹ) → gạt `IR_ENTRY` → KHÔNG gạt `IR_EXIT_LIGHT` quá `10s` (**AF-2b**) | Hết `EXIT_TIMEOUT_MS` | Buzzer kêu, Publish alert `JAM_EXIT` → Rule 1 gửi `STOP` | Chuẩn hóa |
| 9 | `300g` (Nhẹ) → gạt `IR_ENTRY` → cố tình gạt nhầm `IR_EXIT_HEAVY` (**AF-5**) | Phát hiện `wrongHit = true` | Buzzer kêu, `countMisroute++`, Publish alert `MISROUTE` | Chuẩn hóa |
| 10 | Ngắt Wi-Fi / Broker không khả dụng (**AF-3**) | `handleNetwork()` thử reconnect mỗi 5s non-blocking | Cân & phân loại Tầng 1 vẫn chạy bình thường, không treo | Chuẩn hóa |
| 11 | Không có kiện đủ `60s` ở `IDLE` (hoặc bấm `🌙 BẬT ECO`) | Gọi `enterEcoMode()`: hạ CPU `80 MHz`, `WIFI_PS_MAX_MODEM`, nghỉ lát `200ms` | LED Vàng tắt (`STANDBY_ECO`), Serial in `[ECO] Vao che do...`, Dashboard hiện `ECO (80 MHz)` | Chuẩn hóa |
| 12 | Đang ở `ECO` → kéo Loadcell lên `300g` | Gọi `exitEcoMode()` tăng lại `240 MHz` rồi vào `STABILIZING` | Băng tải chạy lại, Servo quay `45°`, phân loại kiện Nhẹ bình thường, không sót kiện | Chuẩn hóa |

### 6.2. Bảng Test End-to-End 4 Tầng Hai Chiều (Tuần 8 & Tuần 9 — Milestone M4)
| Mã TC | Luồng kiểm thử | Thao tác thực hiện | Kết quả kỳ vọng (End-to-End) |
| :---: | :--- | :--- | :--- |
| **E2E-01** | **Uplink bình thường** | Cân kiện `300g` & `1200g` trên Wokwi qua đúng cửa Exit | Dashboard cập nhật Gauge, Biểu đồ, `Kiện NHẸ = 1`, `Kiện NẶNG = 1`; xuất hiện 2 dòng trong `package_sorting_log.csv` |
| **E2E-02** | **Downlink đổi ngưỡng** | Kéo Slider trên Dashboard từ `500g` lên `1500g` → cân lại kiện `1200g` | Serial ESP32 in `Cap nhat nguong: 1500g`; kiện `1200g` giờ đi vào tuyến **NHẸ** (Servo `45°`, LED Xanh) |
| **E2E-03** | **Downlink điều khiển cơ cấu** | Nhấn `STOP`, `TEST SERVO`, `START`, `RESET SẢN LƯỢNG` trên Dashboard | LED Vàng tắt khi `STOP`, Servo quay `45°/135°/90°` theo lệnh, LED sáng lại khi `START`, các bộ đếm về `0` |
| **E2E-04** | **Automation Rule 1 (Auto-Stop)** | Đặt kiện `300g`, để quá `10s` không gạt `IR_ENTRY` (hoặc gây 2 lỗi `OVERLOAD`/`MISROUTE` liên tiếp) | Node-RED tự gửi `{"cmd":"STOP"}` xuống ESP32, LED Vàng băng tải tắt, hiện Toast đỏ & tin nhắn Telegram |
| **E2E-05** | **Automation Rule 2 (Bin Full)** | Chọn chế độ ca & chạy đủ `10` kiện vào 1 máng (hoặc hạ `bin_capacity` xuống `2` khi demo) | Đạt 80% hiện cảnh báo sắp đầy; đạt 100% Node-RED tự gửi `STOP` khóa băng tải và báo đầy máng |
| **E2E-06** | **Automation Rule 3 (Watchdog)** | Dừng mô phỏng Wokwi (Stop Simulation) | Sau ≤15s (hoặc ngay lập tức qua LWT), Dashboard chuyển trạng thái thành `OFFLINE` và phát cảnh báo mất kết nối |

---

## 7. Đánh Giá Hạn Chế & Hướng Cải Tiến (Tuần 9 – Tuần 10)
- **Giới hạn môi trường mô phỏng**: Wokwi dùng 3 Slide Switch thay IR quang học và LED Vàng thay Motor DC/L298N; người demo cần gạt công tắc tuần tự và kéo Loadcell về `< 50g` sau mỗi kiện (code đã có thông báo `[NHAC WOKWI]` hỗ trợ).
- **Hướng phát triển thực tế (Hardware Bonus +5 điểm)**:
  1. Lắp khung băng chuyền mini dùng Motor DC giảm tốc + mạch cầu H **L298N** (thay 2 hàm `conveyorRun()`/`conveyorStop()` bằng điều khiển chân `IN1/IN2/ENA`).
  2. Thay 3 Slide Switch bằng 3 module **IR E18-D80NK / FC-51** và đổi đúng 1 dòng `#define IR_ACTIVE_LEVEL LOW` trong `include/config.h`.
  3. Bổ sung **máy quét mã vạch (Barcode/QR)** hoặc **ESP32-CAM** kết hợp cân khối lượng để đồng bộ mã vận đơn trực tiếp vào hệ thống quản lý kho (WMS).
