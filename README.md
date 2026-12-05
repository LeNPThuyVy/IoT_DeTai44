# Đề Tài 44 — Hệ Thống Phân Loại Bưu Kiện Tự Động Theo Khối Lượng (IoT 4 Tầng)

[![PlatformIO](https://img.shields.io/badge/PlatformIO-ESP32%20DevKit%20V1-orange)](#cấu-trúc-thư-mục-dự-án)
[![Wokwi](https://img.shields.io/badge/Simulator-Wokwi%20Hybrid-blue)](https://wokwi.com/projects/476104815807100929)
[![MQTT](https://img.shields.io/badge/Protocol-MQTT%202--Way-brightgreen)](#quy-hoạch-mqtt-topics--lệnh-downlink)
[![Node-RED](https://img.shields.io/badge/Middleware-Node--RED%20%2B%20Dashboard-red)](#tầng-3--4-middleware-node-red--dashboard)

> **Nhóm thực hiện (3 sinh viên — 10 tuần × 6h/SV ≥ 180 giờ):** Thư • Duyên • Thùy  
> **Môi trường triển khai:** Wokwi (ESP32 DevKit V1) + PlatformIO + MQTT Broker (`broker.hivemq.com:1883`) + Node-RED Middleware & Dashboard + Telegram Bot Alert.

---

## 📋 Mục Lục
- [Tổng Quan & Luồng Sự Cố](#tổng-quan--luồng-sự-cố)
- [Kiến Trúc IoT 4 Tầng](#kiến-trúc-iot-4-tầng)
- [Cấu Trúc Thư Mục Dự Án](#cấu-trúc-thư-mục-dự-án)
- [Phần Cứng & Pin Mapping](#phần-cứng--pin-mapping)
- [State Machine & Chế Độ Tiết Kiệm Năng Lượng (ECO)](#state-machine--chế-độ-tiết-kiệm-năng-lượng-eco)
- [Quy Hoạch MQTT Topics & Lệnh Downlink](#quy-hoạch-mqtt-topics--lệnh-downlink)
- [Tầng 3 & 4: Middleware Node-RED & Dashboard](#tầng-3--4-middleware-node-red--dashboard)
- [Hướng Dẫn Build & Chạy Demo Trong 3 Phút](#hướng-dẫn-build--chạy-demo-trong-3-phút)
- [Kiểm Thử CLI & Kiểm Chứng Tự Động](#kiểm-thử-cli--kiểm-chứng-tự-động)
- [Tài Liệu, Slide & Bằng Chứng Demo](#tài-liệu-slide--bằng-chứng-demo)
- [Checklist Trước Khi Demo Nghiệm Thu](#checklist-trước-khi-demo-nghiệm-thu)

---

## 🎯 Tổng Quan & Luồng Sự Cố

Hệ thống tự động hóa quy trình cân, định tuyến và giám sát sản lượng bưu kiện trong kho vận Logistics theo chuẩn **IoT 4 tầng**:

1. **Cân trước – Định tuyến sau:** Loadcell 5kg + HX711 phát hiện kiện (`> 20g`), dừng băng tải `300ms` ổn định, đo trung bình `10` mẫu để phân loại:
   - **Nhẹ (`< 500g`):** Servo gạt `45°`, bật LED Xanh.
   - **Nặng (`500g – < 5000g`):** Servo gạt `135°`, bật LED Đỏ.
   - **Quá tải (`≥ 5000g`):** Chặn ngay tại bàn cân (không mở vào khu Servo).
2. **Giám sát 2 chặng bằng 3 cảm biến IR:** `IR_ENTRY` xác nhận kiện đi qua cổng vào; `IR_EXIT_LIGHT` và `IR_EXIT_HEAVY` xác nhận kiện ra đúng máng hứng.
3. **Xử lý 5 luồng ngoại lệ (Alternate Flows):**
   - `AF-1` **Quá tải (`≥ 5000g`):** Khóa băng tải, bật Buzzer, gửi Alert `OVERLOAD`, chờ nhấc kiện (`< 50g`) rồi tự `scale.tare()`.
   - `AF-2` **Kẹt băng tải (`> 10s`):** Timeout tại `WAIT_ENTRY` / `WAIT_EXIT` → phát Alert `JAM_ENTRY` / `JAM_EXIT` → Rule 1 tự gửi Downlink `STOP`.
   - `AF-3` **Mất Wi-Fi / MQTT:** Reconnect non-blocking mỗi `5s`, Tầng 1 tiếp tục phân loại độc lập không treo + Broker phát **LWT `OFFLINE`**.
   - `AF-4` **Trôi điểm 0 (`< -15g` trong `3s`):** Tự động gọi `scale.tare()` hiệu chuẩn lại bàn cân khi rảnh.
   - `AF-5` **Đi nhầm tuyến (`MISROUTE`):** Kiện phân loại Nhẹ nhưng chạm `IR_EXIT_HEAVY` (hoặc ngược lại) → bật còi, tăng `countMisroute`, gửi Alert.

---

## 🏗️ Kiến Trúc IoT 4 Tầng

```mermaid
flowchart TB
    subgraph L1["TẦNG 1: SENSING & PHYSICAL (Wokwi / Hardware)"]
        S1["Loadcell 5kg + HX711 (GPIO16, 4)"]
        S2["3x IR Sensor: Entry(17), ExitLight(19), ExitHeavy(26)"]
        A1["Servo SG90(13) • LEDs(27,32,33) • Buzzer(14)"]
    end

    subgraph L2["TẦNG 2: NETWORK & CONNECTIVITY"]
        MCU["ESP32 DevKit V1 (Wi-Fi + PubSubClient + ArduinoJson v7)"]
        MQTT["MQTT Broker (broker.hivemq.com:1883)"]
    end

    subgraph L3["TẦNG 3: MIDDLEWARE & AUTOMATION (Node-RED)"]
        R1["Rule 1: Safety Auto-Stop (Jam / >=2 lỗi -> STOP)"]
        R2["Rule 2: Bin Capacity 80%/100% + Shift Preset + 07:00 Reset"]
        R3["Rule 3: Heartbeat Watchdog 15s / LWT -> OFFLINE"]
        CSV["CSV Logger (package_sorting_log.csv)"]
    end

    subgraph L4["TẦNG 4: APPLICATION & PLATFORM"]
        UI["Node-RED Dashboard UI (4 Nhóm chức năng)"]
        TG["Telegram Bot Alert (HTTP REST API)"]
    end

    S1 & S2 --> MCU --> A1
    MCU -- "Uplink: telemetry | state | alert" --> MQTT
    MQTT --> R1 & R2 & R3 & CSV & UI
    R1 & R2 -- "Auto Downlink: cmd" --> MQTT
    R1 & R2 & R3 --> TG
    UI -- "Manual Downlink: cmd" --> MQTT
    MQTT -- "Subscribe: iot44/pkgsort/cmd" --> MCU
```

---

## 📁 Cấu Trúc Thư Mục Dự Án

```text
IoT_DeTai44/
├── include/
│   └── config.h                                  # Toàn bộ cấu hình Wi-Fi, MQTT, 10 GPIO, ngưỡng, timer & ECO
├── src/
│   └── main.cpp                                  # Firmware ESP32 (State Machine 7 trạng thái + MQTT 2 chiều + ECO)
├── middleware/
│   └── nodered_flows.json                        # Flow Node-RED (60 nodes: 3 Automation Rules + CSV + Dashboard + Telegram)
├── scripts/
│   ├── test_mqtt.py                              # CLI test MQTT 2 chiều (chạy thuần Python 3.12 stdlib hoặc paho-mqtt)
│   ├── verify_project.py                         # Script kiểm chứng tự động GPIO, MQTT, Node-RED JSON, Slides & Git
│   └── requirements.txt                          # Tùy chọn cài paho-mqtt
├── docs/
│   ├── Bao_Cao_Ky_Thuat_DeTai44_Full_10Tuan.md   # Báo cáo kỹ thuật tổng hợp (10 Deliverables + Power Budget + ECO)
│   ├── Huong_Dan_Chay_Demo_Va_QA_Nghiem_Thu.md   # Hướng dẫn chạy E2E, kịch bản Video 6 cảnh & 18 Q&A
│   ├── slides_detai44.html                       # Bộ trình chiếu 12 Slide HTML tự chứa (mở trực tiếp trên trình duyệt)
│   └── images/
│       └── README.md                             # Checklist ảnh chụp màn hình & bằng chứng demo
├── diagram.json                                  # Sơ đồ mạch Wokwi (ESP32 + HX711 + 3 Slide Switch + Servo + 3 LED + Buzzer)
├── libraries.txt                                 # Thư viện cho Wokwi Web Simulator
├── platformio.ini                                # Cấu hình build PlatformIO (espressif32, HX711, ESP32Servo, PubSubClient, ArduinoJson)
├── wokwi.toml                                    # Cấu hình chạy Wokwi VS Code với firmware.bin/.elf
├── wokwi-project.txt                             # Liên kết project Wokwi Web của nhóm
├── .gitignore                                    # Chặn .pio/, .history/, .env, CSV log, file IDE cục bộ
└── README.md                                     # Tài liệu hướng dẫn chính (tệp này)
```

---

## 🔌 Phần Cứng & Pin Mapping

Tất cả chân nối trong [`include/config.h`](include/config.h) khớp 100% với [`diagram.json`](diagram.json):

| Chân ESP32 | Macro trong `config.h` | Linh kiện (`diagram.json`) | Chức năng & Ghi chú |
| :--- | :--- | :--- | :--- |
| **GPIO 16** | `HX711_DOUT` | `cell1:DT` (Loadcell 5kg) | Dữ liệu cân số 24-bit |
| **GPIO 4** | `HX711_SCK` | `cell1:SCK` | Xung đồng hồ HX711 |
| **GPIO 17** | `IR_ENTRY_PIN` | `ir_entry:2` (Slide Switch) | Cảm biến cửa vào (`3V3` Phải = có kiện) |
| **GPIO 19** | `IR_EXIT_LIGHT_PIN` | `ir_exit_light:2` | Cảm biến cửa ra tuyến NHẸ |
| **GPIO 26** | `IR_EXIT_HEAVY_PIN` | `ir_exit_heavy:2` | Cảm biến cửa ra tuyến NẶNG |
| **GPIO 13** | `SERVO_PIN` | `servo1:PWM` (SG90) | Góc `45°` Nhẹ / `90°` Nghỉ / `135°` Nặng |
| **GPIO 27** | `LED_CONVEYOR` | `led2` Vàng (`220Ω`) | Mô phỏng trạng thái băng tải (`HIGH` = chạy) |
| **GPIO 32** | `LED_LIGHT` | `led1` Xanh (`220Ω`) | Đèn báo tuyến NHẸ |
| **GPIO 33** | `LED_HEAVY` | `led3` Đỏ (`220Ω`) | Đèn báo tuyến NẶNG |
| **GPIO 14** | `BUZZER_PIN` | `bz1:2` (Buzzer) | Còi cảnh báo Quá tải / Kẹt / Sai tuyến |

### Lưu ý nguồn thực tế & chuyển sang phần cứng thật
- **Nguồn phần cứng khuyến nghị:** Adapter tổng **`12V / 3A`** cấp cho Driver **L298N** (motor băng tải) và qua mạch hạ áp **Buck LM2596 `5V / 3A`** nuôi ESP32, HX711, cảm biến và Servo SG90 (mắc thêm tụ hóa **`470µF–1000µF / 16V`** song song chân `5V–GND` gần Servo để chống sụt áp reset ESP32).
- **Chuyển từ Wokwi sang cảm biến IR thật (`FC-51` / `E18-D80NK` active-low):** Mở [`include/config.h`](include/config.h) và đổi đúng 1 dòng `#define IR_ACTIVE_LEVEL HIGH` thành `#define IR_ACTIVE_LEVEL LOW`.

---

## ⚙️ State Machine & Chế Độ Tiết Kiệm Năng Lượng (ECO)

- **State Machine 7 trạng thái non-blocking (`millis()`):**
  `IDLE_STATE` → `STABILIZING (300ms)` → `WEIGHING (10 mẫu)` → `WAIT_ENTRY (<10s)` → `WAIT_EXIT (<10s)` → `EXIT_SETTLE (500ms & <50g)` → `IDLE_STATE` (hoặc `OVERLOAD_STATE` khi `≥ 5000g`).
- **Chế độ ECO (Save Mode):**
  - Tự động kích hoạt khi hệ thống ở `IDLE_STATE` rảnh liên tục **`60 giây`** (`ECO_IDLE_TIMEOUT_MS`), hoặc bật/tắt tức thì qua Dashboard (`{"cmd":"ECO","enable":true|false}`).
  - Hạ xung CPU ESP32 từ **`240 MHz → 80 MHz`**, bật **`WIFI_PS_MAX_MODEM`**, dừng băng tải (`STANDBY_ECO`), giãn Heartbeat từ `5s → 10s` (nhỏ hơn ngưỡng Watchdog `15s`, kết hợp `keepAlive = 30s`), hỗ trợ sẵn lát ngủ **`esp_light_sleep_start()` `200ms`** qua cờ `USE_FORCED_LIGHT_SLEEP` trong `include/config.h`.
  - Khi đặt kiện `> 20g` hoặc nhận bất kỳ lệnh Downlink nào, ESP32 tự đánh thức về `240 MHz` ngay lập tức mà không sót kiện.

---

## 📡 Quy Hoạch MQTT Topics & Lệnh Downlink

- **Broker:** `broker.hivemq.com` | **Port:** `1883` | **Buffer:** `512 bytes` | **LWT:** `{"online":false,"state":"OFFLINE","conveyor":"STOPPED"}`

| Topic | Hướng | Ý nghĩa & Nội dung |
| :--- | :---: | :--- |
| `iot44/pkgsort/telemetry` | **Uplink** | Phát mỗi khi 1 kiện hoàn tất (`weight_g`, `class`, `servo_angle`, 4 bộ đếm, `total_packages`, `threshold_g`, `uptime_s`) |
| `iot44/pkgsort/state` | **Uplink** | Phát khi đổi State / chế độ ECO & Heartbeat mỗi `5s` (`NORMAL`) hoặc `10s` (`ECO`), gồm `power_mode`, `cpu_mhz`, `rssi` |
| `iot44/pkgsort/alert` | **Uplink** | Phát ngay khi có sự cố: `OVERLOAD`, `JAM_ENTRY`, `JAM_EXIT`, `MISROUTE` |
| `iot44/pkgsort/cmd` | **Downlink** | Nhận 8 lệnh điều khiển từ xa dưới dạng JSON |

### 8 Lệnh Downlink ESP32 Hỗ Trợ (`iot44/pkgsort/cmd`)
```json
{"cmd": "STOP"}
{"cmd": "START"}
{"cmd": "SET_THRESHOLD", "threshold_g": 1000, "max_weight_g": 5000}
{"cmd": "RESET_COUNTS"}
{"cmd": "TARE"}
{"cmd": "CLEAR_ALERT"}
{"cmd": "TEST_SERVO", "angle": 135}
{"cmd": "ECO", "enable": true}
```

---

## 🖥️ Tầng 3 & 4: Middleware Node-RED & Dashboard

Tệp [`middleware/nodered_flows.json`](middleware/nodered_flows.json) (60 nodes) tích hợp đầy đủ:
- **Rule 1 — Safety Auto-Stop Interlock:** Tự động publish `{"cmd":"STOP"}` khóa băng tải khi xảy ra kẹt (`JAM_*`) hoặc `≥ 2` lỗi liên tiếp (`OVERLOAD` / `MISROUTE`), đồng thời bật Toast đỏ + gửi Telegram.
- **Rule 2 — Bin Capacity & Shift Preset:** Cảnh báo máng đầy `80%`, tự khóa ở `100%`, cho phép chọn nhanh ca làm việc (`300g / 500g / 1000g`) và tự động `RESET_COUNTS` lúc **07:00 hàng ngày**.
- **Rule 3 — Heartbeat Watchdog (`15s`):** Phát hiện ESP32 mất kết nối sau 15s (hoặc ngay lập tức qua LWT) → cập nhật `OFFLINE` và cảnh báo Telegram.
- **CSV Logger:** Ghi lịch sử từng kiện hàng ra `middleware/package_sorting_log.csv`.
- **Dashboard 4 Nhóm (`http://127.0.0.1:1880/ui`):** Gauge khối lượng, Trạng thái & Chế độ năng lượng (`NORMAL/ECO`), 4 bộ đếm + Biểu đồ đường real-time, 8 nút điều khiển + Slider đổi ngưỡng + Nhật ký cảnh báo.

---

## 🚀 Hướng Dẫn Build & Chạy Demo Trong 3 Phút

### Bước 1: Chạy Tầng 1 & Tầng 2 (ESP32 Wokwi)

- **Cách A — VS Code + PlatformIO + Wokwi Extension (Khuyên dùng):**
  1. Mở thư mục `IoT_DeTai44` bằng VS Code.
  2. Biên dịch firmware (đọc cấu hình từ `platformio.ini` & `include/config.h`):
     ```powershell
     pio run
     ```
  3. Mở `diagram.json` và chạy lệnh **`Wokwi: Start Simulator`** (`Ctrl+Shift+P`).

- **Cách B — Wokwi Web (`https://wokwi.com/projects/476104815807100929`):**
  1. Mở project Wokwi trên trình duyệt.
  2. Tạo tab mới đặt tên `config.h` và dán nội dung [`include/config.h`](include/config.h); dán [`src/main.cpp`](src/main.cpp) vào tab code chính (hoặc giữ 1 file gộp ở bản sao lưu `DoAn_IoT_New/src/sketch.ino`).
  3. Dán [`diagram.json`](diagram.json) vào tab `diagram.json` và [`libraries.txt`](libraries.txt) vào **Library Manager**.
  4. Nhấn **Start Simulation** và kiểm tra Serial Monitor báo `System READY!`.

### Bước 2: Chạy Tầng 3 & Tầng 4 (Node-RED + Dashboard)
1. Cài đặt Node-RED & Dashboard (nếu máy chưa có):
   ```powershell
   npm install -g --unsafe-perm node-red
   cd $env:USERPROFILE\.node-red
   npm install node-red-dashboard
   node-red
   ```
2. Mở `http://127.0.0.1:1880` → **Menu (≡) → Import → select a file to import** → chọn [`middleware/nodered_flows.json`](middleware/nodered_flows.json).
3. *(Tùy chọn)* Nhấp đúp node **`Telegram Bot Config (HTTP API)`** để điền `BOT_TOKEN` & `CHAT_ID` của nhóm.
4. Bấm **Deploy** → kiểm tra 3 node `MQTT In` hiện chấm xanh `connected` → mở Dashboard tại **`http://127.0.0.1:1880/ui`**.

---

## 🧪 Kiểm Thử CLI & Kiểm Chứng Tự Động

Repo đi kèm bộ script Python chuẩn hóa (chạy bằng `py -3.12` trên Windows):

```powershell
# 1. Mở menu CLI tương tác để lắng nghe Uplink & gửi nhanh 8 lệnh Downlink (chạy pure-stdlib, không cần cài gói ngoài)
py -3.12 scripts/test_mqtt.py

# Hoặc chạy lệnh nhanh một dòng:
py -3.12 scripts/test_mqtt.py --monitor
py -3.12 scripts/test_mqtt.py --cmd THRESHOLD --threshold 1000 --max-weight 5000
py -3.12 scripts/test_mqtt.py --cmd ECO_ON
py -3.12 scripts/test_mqtt.py --self-test

# 2. Kiểm tra tính toàn vẹn cấu hình GPIO, MQTT topics, Node-RED JSON, Slides HTML & Git hygiene
py -3.12 scripts/verify_project.py
```

---

## 📚 Tài Liệu, Slide & Bằng Chứng Demo

- **Báo cáo kỹ thuật 10 tuần (10 Deliverables, Power Budget, ECO):** [`docs/Bao_Cao_Ky_Thuat_DeTai44_Full_10Tuan.md`](docs/Bao_Cao_Ky_Thuat_DeTai44_Full_10Tuan.md)
- **Hướng dẫn chạy Demo 6 cảnh & Bộ Q&A nghiệm thu:** [`docs/Huong_Dan_Chay_Demo_Va_QA_Nghiem_Thu.md`](docs/Huong_Dan_Chay_Demo_Va_QA_Nghiem_Thu.md)
- **Slide thuyết trình 12 trang (HTML tự chứa, mở trực tiếp bằng trình duyệt):** [`docs/slides_detai44.html`](docs/slides_detai44.html)
- **Hướng dẫn ảnh chụp màn hình & CSV bằng chứng demo:** [`docs/images/README.md`](docs/images/README.md)
- **Video Demo (6 cảnh E2E — ~6 phút 16 giây, Full HD 1080p):** *(Đã quay cục bộ tại `task/demo_detai44_6scenes.mp4` — upload lên YouTube Unlisted / Google Drive và dán link tại đây trước khi nộp)*

### 📸 Ảnh Chụp Màn Hình Thực Tế Hệ Thống 4 Tầng

| Mạch Wokwi (Tầng 1 — Kiện Nhẹ 300g, Servo 45°, LED Xanh) | Serial Monitor (Tầng 1 & 2 — Wi-Fi, MQTT, Uplink & ECO) |
| :---: | :---: |
| ![Wokwi Circuit](docs/images/01_wokwi_circuit.png) | ![Serial Monitor](docs/images/02_serial_monitor.png) |

| Node-RED Flow & MQTT Connected (Tầng 3) | Node-RED Dashboard UI (Tầng 4 — Telemetry & Control) |
| :---: | :---: |
| ![Node-RED Flows](docs/images/03_nodered_flows.png) | ![Dashboard UI](docs/images/04_dashboard_ui.png) |

---

## ✅ Checklist Trước Khi Demo Nghiệm Thu

- [x] Chạy `pio run` thành công 0 lỗi (`RAM 13.8%`, `Flash 59.7%`).
- [x] Chạy `py -3.12 scripts/verify_project.py` đạt **PASSED** toàn bộ.
- [x] Bật mô phỏng Wokwi, xác nhận Serial Monitor báo Wi-Fi + MQTT `THANH CONG!`.
- [x] Deploy `middleware/nodered_flows.json`, mở `http://127.0.0.1:1880/ui` thấy `ONLINE` và `IDLE`.
- [x] Chạy thử đủ 6 cảnh Demo (Nhẹ `300g`, Nặng `1200g`, Quá tải `5000g` + Rule 1, Downlink đổi ngưỡng `1500g`, Watchdog `OFFLINE`, Chế độ `ECO`).
- [ ] Lưu ảnh chụp vào `docs/images/` *(đã hoàn tất 4/5 ảnh chính; nhóm có thể bổ sung `05_telegram_alert.png` nếu cấu hình BOT_TOKEN)* và cập nhật link Video Demo vào README.
