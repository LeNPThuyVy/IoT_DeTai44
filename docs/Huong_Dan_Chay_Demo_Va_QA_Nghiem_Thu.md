# HƯỚNG DẪN CHẠY E2E, KỊCH BẢN VIDEO DEMO & BỘ Q&A NGHIỆM THU (TUẦN 8 – TUẦN 10)
## ĐỀ TÀI 44: HỆ THỐNG PHÂN LOẠI BƯU KIỆN THEO KHỐI LƯỢNG

---

## 1. Hướng Dẫn Cài Đặt & Chạy Hệ Thống 4 Tầng Trong 3 Phút

### Bước 1: Chạy Tầng 1 & Tầng 2 (Wokwi ESP32 Simulation)
Có 2 cách chạy đều dùng chung một bộ file trong thư mục `IoT_DeTai44/`:

- **Cách A — Chạy trực tiếp trên Wokwi Web (Nhanh nhất khi Demo trước giảng viên)**:
  1. Mở project Wokwi của nhóm: `https://wokwi.com/projects/476104815807100929` (hoặc tạo project ESP32 mới).
  2. Copy toàn bộ nội dung [IoT_DeTai44/diagram.json](../diagram.json) dán vào tab `diagram.json`.
  3. Copy toàn bộ nội dung [IoT_DeTai44/libraries.txt](../libraries.txt) dán vào Library Manager (đảm bảo đủ 4 thư viện: `HX711`, `ESP32Servo`, `PubSubClient`, `ArduinoJson`).
  4. Tạo tab mới đặt tên `config.h` trên Wokwi và dán [IoT_DeTai44/include/config.h](../include/config.h), rồi dán [IoT_DeTai44/src/main.cpp](../src/main.cpp) vào tab code chính `sketch.ino` (hoặc dùng bản 1 file gộp tại `DoAn_IoT_New/src/sketch.ino`).
  5. Nhấn **Start Simulation** (nút Play xanh lá). Quan sát Serial Monitor thấy dòng:
     `[WIFI] Ket noi thanh cong!` → `[MQTT] Dang ket noi broker broker.hivemq.com ... THANH CONG!` → `System READY!`.

- **Cách B — Chạy trên VS Code (PlatformIO + Wokwi Extension)**:
  1. Mở thư mục `IoT_DeTai44` bằng VS Code.
  2. Build firmware bằng PlatformIO (`pio run`).
  3. Mở `diagram.json` và chạy **Wokwi: Start Simulator**.

### Bước 2: Chạy Tầng 3 & Tầng 4 (Node-RED Middleware + Dashboard)
1. Cài đặt Node.js (LTS) nếu máy chưa có, sau đó cài Node-RED và gói Dashboard:
   ```bash
   npm install -g --unsafe-perm node-red
   cd ~/.node-red
   npm install node-red-dashboard
   node-red
   ```
2. Mở trình duyệt vào trình soạn thảo Node-RED: `http://127.0.0.1:1880`.
3. Vào góc trên bên phải **Menu (≡) → Import → select a file to import**, chọn file:
   `IoT_DeTai44/middleware/nodered_flows.json` → nhấn **Import**.
4. *(Tùy chọn bật Telegram Bot)*: Nhấp đúp vào node **`Telegram Bot Config (HTTP API)`**, điền `BOT_TOKEN` (tạo từ `@BotFather`) và `CHAT_ID` của nhóm, sau đó bấm **Done**. *(Nếu chưa điền Token, flow vẫn chạy hoàn toàn bình thường và ghi cảnh báo trên Dashboard + Debug tab mà không báo lỗi)*.
5. Nhấn nút **Deploy** (màu đỏ góc phải trên). Kiểm tra 3 node `MQTT In` đều hiện chấm xanh lá **`connected`**.
6. Mở giao diện **Node-RED Dashboard (Tầng 4)** tại: **`http://127.0.0.1:1880/ui`**.

### Bước 3: Kiểm Thử Nhanh Bằng CLI & Kiểm Chứng Tự Động (Tùy Chọn)
- Chạy `py -3.12 scripts/test_mqtt.py` trong `IoT_DeTai44/` để theo dõi 3 topic Uplink và gửi thử 8 lệnh Downlink trực tiếp từ terminal mà không cần cài thêm thư viện ngoài.
- Chạy `py -3.12 scripts/verify_project.py` để xác minh 10 chân GPIO, MQTT topics/commands, Node-RED JSON và bộ slide HTML.

---

## 2. Kịch Bản Live Demo & Quay Video Nghiệm Thu (4–5 Phút)

> **Mẹo bố trí màn hình khi quay video / demo trực tiếp**: Chia đôi màn hình máy tính — **Bên trái**: cửa sổ Wokwi (thấy rõ Loadcell, 3 công tắc IR, Servo, 3 LED, Buzzer và Serial Monitor); **Bên phải**: cửa sổ Node-RED Dashboard (`http://127.0.0.1:1880/ui`).

### Cảnh 1: Giới thiệu tổng quan & Kiểm tra trạng thái Online (30 giây)
- Bật mô phỏng Wokwi → chỉ cho thầy thấy trạng thái trên Dashboard chuyển sang **`ONLINE (RSSI: ... dBm)`**, State = **`IDLE`**, Băng tải = **`RUNNING`** (LED Vàng sáng), Servo đang ở **`90°`**.

### Cảnh 2: Demo Uplink — Phân loại kiện NHẸ và kiện NẶNG (1 phút)
1. **Kiện Nhẹ (`300g`)**:
   - Click vào Loadcell HX711 trên Wokwi, kéo thanh trượt lên **`0.30 kg` (300g)**.
   - Quan sát: LED Vàng tắt `300ms` để ổn định cân → Servo quay **`45°`**, LED Xanh sáng, LED Vàng sáng lại.
   - Click gạt **`IR ENTRY`** sang **PHẢI** → Serial báo kiện đã qua cửa Entry.
   - Click gạt **`IR EXIT NHE`** sang **PHẢI** → Serial báo `Exit NHE: Kien da ra dung tuyen`.
   - Kéo Loadcell về **`0 kg`** và gạt 2 công tắc IR về **TRÁI** → Servo về `90°`, **Dashboard lập tức nhảy `Kiện NHẸ = 1`**, Gauge hiện `300g`, biểu đồ vẽ điểm mới.
2. **Kiện Nặng (`1200g`)**:
   - Kéo Loadcell lên **`1.20 kg` (1200g)** → Servo quay **`135°`**, LED Đỏ sáng.
   - Gạt **`IR ENTRY`** sang Phải → gạt **`IR EXIT NANG`** sang Phải → kéo Loadcell về `0 kg` & trả công tắc IR về Trái.
   - **Dashboard nhảy `Kiện NẶNG = 1`**, cập nhật biểu đồ.

### Cảnh 3: Demo Abnormal Scenarios & Automation Rule 1 (1 phút 30 giây)
1. **Tình huống Quá tải (`AF-1`)**:
   - Kéo Loadcell lên **`5.00 kg` (5000g)** → LED Vàng tắt (dừng băng tải), Buzzer kêu, Servo đứng yên không gạt, **Dashboard bật Toast cảnh báo đỏ `OVERLOAD` + tin nhắn nhảy về Telegram**.
   - Kéo Loadcell về `0 kg` (giả lập người vận hành nhấc kiện quá khổ ra) → Còi tắt, cân tự `tare()`, `QUÁ TẢI = 1`, băng tải chạy lại.
2. **Tình huống Sai tuyến (`AF-5`) & Auto-Stop (`Rule 1`)**:
   - Đặt kiện `300g` (phân loại Nhẹ, LED Xanh) → Gạt **`IR ENTRY`** sang Phải → cố tình gạt nhầm **`IR EXIT NANG`** sang Phải!
   - Hệ thống bắt lỗi **`MISROUTE`** (`SAI TUYẾN = 1`), còi kêu và đẩy cảnh báo lên Dashboard/Telegram.
   - *(Hoặc đặt kiện `300g`, chờ 10 giây không gạt `IR ENTRY`)* → ESP32 phát **`JAM_ENTRY`** → **Automation Rule 1 trên Node-RED tự động gửi Downlink `{"cmd":"STOP"}`** → LED Vàng trên Wokwi tắt hẳn, Dashboard hiện **`STOPPED (PAUSED BY REMOTE/RULE)`**!

### Cảnh 4: Demo Downlink — Điều khiển từ xa & Đổi ngưỡng phân loại (1 phút)
1. Bấm nút **`▶️ CHẠY BĂNG TẢI (START)`** trên Dashboard → LED Vàng trên Wokwi sáng trở lại ngay lập tức.
2. Bấm nút **`🔧 TEST SERVO`** → Servo trên Wokwi xoay ngay theo lệnh từ Dashboard (`45° → 135° → 90°`).
3. Kéo thanh trượt **`Ngưỡng Nhẹ / Nặng (g)`** trên Dashboard từ **`500g`** lên **`1500g`** (hoặc chọn Dropdown **`Ca Hàng Nặng (1000g)`**).
   - Chỉ cho thầy thấy Serial Monitor ESP32 in: `>> [CMD] Cap nhat nguong thanh cong: Nhe/Nang=1500g`.
   - Thử cân lại kiện **`1200g`** → Lúc này kiện `1200g` được phân vào tuyến **NHẸ** (Servo `45°`, LED Xanh) thay vì tuyến Nặng như trước!
4. Bấm **`🔄 RESET SẢN LƯỢNG`** → Cả 4 bộ đếm về `0`.

### Cảnh 5: Demo Rule 3 (Watchdog Offline) & CSV Log (30 giây)
- Bấm Stop mô phỏng Wokwi → Chỉ cho thầy thấy Dashboard chuyển sang **`OFFLINE`** (nhờ LWT / Watchdog 15s) và mở file `package_sorting_log.csv` minh chứng dữ liệu đã được lưu trữ đầy đủ.

### Cảnh 6: Demo Chế độ Tiết kiệm Năng lượng (ECO / Save Mode) (45 giây)
1. Bấm nút **`🌙 BẬT ECO`** trên Dashboard (hoặc chờ đủ `60 giây` không có kiện ở `IDLE_STATE`).
   - Quan sát: LED Vàng băng tải trên Wokwi tắt để tiết kiệm điện cơ học, Serial Monitor in `[ECO] Vao che do tiet kiem nang luong ... -> CPU 80MHz, Wi-Fi MAX_MODEM, Bang tai STANDBY`.
   - Dashboard cập nhật băng tải thành **`STANDBY (ECO MODE)`** và ô **Chế độ năng lượng** đổi sang **`🌙 ECO (80 MHz | Modem Sleep)`**.
2. Kéo Loadcell trên Wokwi lên **`0.30 kg` (300g)**:
   - Hệ thống lập tức tự động thoát ECO (`[ECO] Thoat che do ECO -> CPU 240MHz, NORMAL`), quay Servo `45°`, bật LED Xanh và phân loại kiện Nhẹ bình thường mà không sót kiện.

---

## 3. Phân Công Nhóm 3 Sinh Viên (10 Tuần × 6h/SV = 180 Giờ)

| Tuần | Thư (SV1 — Sensing / Embedded) | Duyên (SV2 — Network / Middleware) | Thùy (SV3 — Application / Automation) |
| :-: | :--- | :--- | :--- |
| **1** | Problem Statement, Use Case chính & phụ | Bảng Input→Processing→Output, chốt ngưỡng phân loại | Sơ đồ kiến trúc 4 tầng V1, BOM, bảng phân công |
| **2** | Dựng mạch Wokwi (ESP32, HX711, IR, Servo, LED, Buzzer) | Viết hàm đọc Loadcell (`tare`, `get_units`) & cảm biến | Điều khiển Servo, LED, Buzzer & kiểm tra Wiring (M1) |
| **3** | Nâng cấp State Machine 7 trạng thái non-blocking (mạch mới `IoT_DeTai44`) | Hiệu chuẩn `CALIBRATION_FACTOR = 0.42`, thêm debounce | Chạy 10 test case vùng biên + kẹt + sai tuyến |
| **4** | Tích hợp `PubSubClient` + `ArduinoJson`, non-blocking reconnect | Thiết kế 4 MQTT Topics & JSON Payload mẫu (M2) | Test lệnh Downlink (`STOP/START/SET_THRESHOLD/TARE`) |
| **5** | Cross-review luồng MQTT Uplink/Downlink với ESP32 | Dựng Node-RED flow, kết nối HiveMQ Broker, CSV Logger | Thiết kế Rule 1 (Auto-Stop) & Rule 3 (Watchdog 15s) |
| **6** | Kiểm tra phản hồi vật lý trên Wokwi khi bấm nút Dashboard | Tích hợp Node-RED Dashboard 4 nhóm chức năng (M3) | Cấu hình Telegram Bot API & Popup Toast cảnh báo |
| **7** | Hoàn thiện xử lý `AF-4` (Zero-drift auto-tare) & `EXIT_SETTLE` | Kiểm thử chuỗi lỗi liên tiếp & độ trễ MQTT | Thiết kế Rule 2 (Bin Capacity 80%/100% & Shift Preset) |
| **8** | Chạy ghép nối E2E Uplink + Downlink (M4) | Bắt log Debug MQTT 2 chiều, xử lý lỗi integration | Test kịch bản rớt mạng (`AF-3`) & mất kết nối LWT |
| **9** | Chuẩn hóa code & sơ đồ wiring final | Xuất file `nodered_flows.json` & viết bảng Test Report | Quay Video Demo Draft & biên tập Báo cáo kỹ thuật |
| **10** | Tổng duyệt Demo Tầng 1–2 & ôn Q&A cả 4 tầng | Tổng duyệt Demo Tầng 2–3 & ôn Q&A cả 4 tầng | Tổng duyệt Slide/Poster, Demo Tầng 3–4 & ôn Q&A cả 4 tầng |

---

## 4. Dàn Ý Slide / Poster Tổng Kết (Deliverable #10 — 12 Slides)

> Đã đóng gói thành phẩm trình chiếu tự chứa tại [slides_detai44.html](slides_detai44.html) (mở trực tiếp bằng trình duyệt).
1. **Slide 1**: Tên đề tài 44, thông tin nhóm 3 SV (Thư, Duyên, Thùy), giảng viên hướng dẫn.
2. **Slide 2**: Bài toán thực tế Logistics & Mục tiêu hệ thống (Use Case + 5 luồng sự cố AF-1 → AF-5).
3. **Slide 3**: Kiến trúc IoT 4 tầng tổng thể & Luồng dữ liệu 2 chiều Uplink / Downlink.
4. **Slide 4**: Tầng 1 — Sơ đồ mạch Wokwi (`diagram.json`), bảng Pin Mapping & giải thích phương án Hybrid.
5. **Slide 5**: Thiết kế phần cứng, Sơ đồ khối phân phối nguồn (12V/3A → Buck 5V/3A + tụ lọc Servo) & Bảng tính công suất.
6. **Slide 6**: Tầng 1 — State Machine 7 trạng thái Non-blocking, Lưu đồ Firmware, Calibration `0.42` và Debounce IR.
7. **Slide 7**: Chế độ tiết kiệm năng lượng ECO (CPU 80MHz + Modem Sleep + Light Sleep) & So sánh tiêu thụ điện năng.
8. **Slide 8**: Tầng 2 — Quy hoạch 4 MQTT Topics, Payload JSON mẫu & cơ chế chống treo khi mất mạng (`AF-3`, LWT).
9. **Slide 9**: Tầng 3 — Sơ đồ Node-RED Flow & 3 Automation Rules (Safety Interlock, Bin Capacity, Watchdog).
10. **Slide 10**: Tầng 4 — Giao diện Node-RED Dashboard, 8 lệnh Downlink & Cảnh báo Telegram Bot.
11. **Slide 11**: Kết quả kiểm thử E2E (12 test cases Tầng 1 + 6 test cases E2E + trích xuất CSV Log).
12. **Slide 12**: Demo trực tiếp (Live Demo), đánh giá hạn chế & hướng phát triển Hardware thật (L298N + IR E18-D80NK).

---

## 5. Bộ 15 Câu Hỏi & Trả Lời Q&A Nghiệm Thu (Bắt Buộc Cả 3 Thành Viên Đều Nắm Vững)

> **Lưu ý từ Rubric của thầy**: Giảng viên có thể hỏi ngẫu nhiên bất kỳ thành viên nào về bất kỳ tầng nào (không giới hạn phần được phân công).

1. **Hỏi: Tại sao trên Wokwi nhóm dùng 3 công tắc trượt (Slide Switch) và LED Vàng thay cho cảm biến IR và động cơ băng tải DC?**
   - *Trả lời*: Theo quy định Hybrid của môn học, Wokwi không tích hợp sẵn linh kiện native "IR obstacle sensor" và "DC Motor + L298N". Slide Switch xuất mức logic số (`HIGH/LOW`) giống hệt chân `OUT` của cảm biến IR thật; LED Vàng thể hiện trực quan trạng thái chạy/dừng của băng tải. Khi chuyển sang phần cứng thật chỉ cần đổi duy nhất macro `#define IR_ACTIVE_LEVEL LOW` trong `include/config.h` và nối chân điều khiển sang L298N mà giữ nguyên 100% logic State Machine.

2. **Hỏi: Tại sao nhóm đổi từ luồng cũ (Entry trước → Cân sau) sang luồng mới (`IoT_DeTai44` — mạch mới: Cân trước → Entry → 2 Exit riêng)?**
   - *Trả lời*: Ở luồng mới, bản thân Loadcell (`> 20g`) phát hiện kiện đặt lên bàn cân trước khi cho vào khu định tuyến. Nếu kiện **quá tải (`≥ 5000g`)**, hệ thống chặn ngay ở trạm cân, không cho lọt vào khu Servo làm gãy cơ cấu gạt. Đồng thời tách riêng 2 cảm biến `IR_EXIT_LIGHT` và `IR_EXIT_HEAVY` giúp hệ thống bắt được lỗi **đi sai tuyến (`MISROUTE`)** khi cơ cấu gạt gặp trục trặc cơ khí.

3. **Hỏi: Tại sao không dùng `delay(300)` hay `delay(500)` trong `loop()`?**
   - *Trả lời*: `delay()` làm CPU ESP32 dừng hẳn, khiến `mqttClient.loop()` không được gọi kịp thời, gây mất gói lệnh Downlink (như nút dừng khẩn cấp `STOP`), bỏ lỡ tín hiệu IR và dễ bị broker ngắt kết nối. Nhóm sử dụng hoàn toàn bộ đếm non-blocking `millis()` kết hợp State Machine 7 trạng thái.

4. **Hỏi: Con số `CALIBRATION_FACTOR = 2100.0 / 5000.0 = 0.42` lấy từ đâu?**
   - *Trả lời*: Đây là tỷ số giữa giá trị raw ADC xuất ra từ module HX711 trên Wokwi khi đặt tải chuẩn `5000g` (`rawValue = 2100`) chia cho khối lượng chuẩn (`5000g`). Khi chạy hàm `scale.get_units(10)`, thư viện chia trung bình 10 mẫu raw cho `0.42` để trả về đúng đơn vị gram (sai số < ±1%).

5. **Hỏi: Điều gì xảy ra nếu đang chạy mà mất Wi-Fi hoặc rớt kết nối MQTT Broker?**
   - *Trả lời*: Theo Use Case `AF-3`, hàm `handleNetwork()` chỉ thử kết nối lại mỗi 5 giây bằng `millis()` (không dùng vòng lặp `while` chặn). Do đó Tầng 1 (cân, gạt Servo, báo quá tải/kẹt bằng LED & Buzzer) vẫn chạy hoàn toàn bình thường. Đồng thời phía Broker sẽ kích hoạt **Last Will & Testament (LWT)** báo `OFFLINE` cho Dashboard biết.

6. **Hỏi: Tại sao trong `setup()` phải gọi `mqttClient.setBufferSize(512)`?**
   - *Trả lời*: Thư viện `PubSubClient` mặc định giới hạn kích thước gói MQTT chỉ `256 bytes` (bao gồm cả header và tên topic). Bản tin JSON telemetry/state có nhiều trường dữ liệu (~230–300 bytes) sẽ bị rớt âm thầm nếu không tăng buffer lên `512 bytes`.

7. **Hỏi: Phân biệt sự khác nhau giữa 3 topic Uplink `telemetry`, `state` và `alert`?**
   - *Trả lời*:
     - `telemetry`: Chỉ gửi theo sự kiện khi hoàn tất xử lý 1 kiện hàng (dùng để cộng dồn sản lượng, vẽ biểu đồ và ghi log CSV).
     - `state`: Gửi định kỳ mỗi 5 giây (heartbeat) và khi chuyển State Machine (dùng để cập nhật trạng thái băng tải, góc Servo, ngưỡng hiện hành và nuôi Watchdog Online/Offline).
     - `alert`: Gửi ngay lập tức với độ ưu tiên cao khi có bất thường (`OVERLOAD`, `JAM_ENTRY`, `JAM_EXIT`, `MISROUTE`) để kích hoạt Automation Rule 1 và Telegram Bot.

8. **Hỏi: Luồng Downlink trong hệ thống chứng minh điều gì và hoạt động như thế nào?**
   - *Trả lời*: Chứng minh hệ thống IoT điều khiển 2 chiều trọn vẹn. Khi người dùng thao tác trên Dashboard (hoặc Rule trên Node-RED kích hoạt), Node-RED publish JSON lên topic `iot44/pkgsort/cmd`. ESP32 đang subscribe topic này sẽ nhảy vào hàm `mqttCallback()`, giải mã JSON bằng `ArduinoJson` và tác động ngay xuống phần cứng (tắt/bật băng tải, xoay Servo, tare cân, đổi biến động `weightThresholdG`).

9. **Hỏi: Middleware (Node-RED) có phải chỉ làm nhiệm vụ chuyển tiếp dữ liệu từ MQTT sang Dashboard không?**
   - *Trả lời*: Không. Node-RED thực hiện xử lý nghiệp vụ thực thụ với **3 Automation Rules**: (1) Rule 1 tự động gửi lệnh `STOP` khóa băng tải khi kẹt hoặc có `≥ 2` lỗi liên tiếp; (2) Rule 2 đếm sức chứa máng hứng cảnh báo 80% và tự khóa ở 100%, kèm đổi ngưỡng theo ca & Scheduler 07:00; (3) Rule 3 chạy Watchdog 15s phát hiện mất kết nối; ngoài ra còn ghi lịch sử ra file CSV.

10. **Hỏi: Khi đang ở giữa quá trình chờ kiện (`WAIT_ENTRY` / `WAIT_EXIT`) mà người dùng bấm `STOP` từ xa thì có bị báo lỗi kẹt giả sau 10 giây không?**
    - *Trả lời*: Không. Trong `loop()`, khi `systemPaused == true`, hệ thống vừa tắt băng tải vừa liên tục cập nhật `stateTimer = millis()` để "đóng băng" bộ đếm timeout kẹt. Khi người dùng bấm `START`, băng tải chạy lại và bộ đếm 10s bắt đầu tính lại sạch sẽ.

11. **Hỏi: Nếu người vận hành muốn đổi ngưỡng phân loại Nhẹ/Nặng từ `500g` thành `1000g` thì có phải nạp lại code ESP32 không?**
    - *Trả lời*: Không cần nạp lại code. Biến `weightThresholdG` và `maxWeightG` được khai báo là biến động. Chỉ cần kéo Slider hoặc chọn Preset ca trên Dashboard, lệnh `{"cmd":"SET_THRESHOLD","threshold_g":1000}` đi qua MQTT xuống ESP32, có kiểm tra hợp lệ (`20g < threshold < max <= 10000g`), rồi áp dụng ngay cho kiện kế tiếp.

12. **Hỏi: Làm sao hệ thống xử lý hiện tượng trôi số 0 (zero-drift) của cảm biến Loadcell khi chạy lâu?**
    - *Trả lời*: Hệ thống có 2 lớp bảo vệ: (1) Ở trạng thái `IDLE_STATE`, nếu giá trị cân thô âm `< -15g` liên tục `3s`, firmware tự động gọi `scale.tare()` (`AF-4`); (2) Sau mỗi lần nhấc kiện quá tải (`OVERLOAD_STATE`), firmware tự `tare()` lại; (3) Người vận hành có thể bấm nút `TARE CÂN (0g)` từ xa trên Dashboard bất cứ lúc nào.

13. **Hỏi: Tại sao dùng `broker.hivemq.com` và làm sao tránh trùng Client ID khi nhiều nhóm cùng demo?**
    - *Trả lời*: Wokwi chạy trên cloud nên cần kết nối tới public MQTT Broker có thể truy cập qua Internet (`broker.hivemq.com:1883`). Để tránh đá kết nối nhau, ESP32 tự sinh `mqttClientId` duy nhất ghép từ địa chỉ MAC (`ESP.getEfuseMac()`) và số ngẫu nhiên 4 chữ số, đồng thời dùng prefix topic riêng `iot44/pkgsort/...`.

14. **Hỏi: Cơ chế chống rung Servo và chống nhiễu cảm biến IR được cài đặt như thế nào?**
    - *Trả lời*: Hàm `setServoAngle()` lưu `currentServoAngle` và chỉ gọi `diverter.write()` khi góc thực sự thay đổi (tránh rung giật cơ khí). Hàm `irDetected()` đọc 3 mẫu liên tiếp cách nhau `2ms`, cả 3 lần đều bằng `IR_ACTIVE_LEVEL` mới xác nhận có kiện đi qua.

15. **Hỏi: Tích hợp Telegram Bot trong Node-RED hoạt động ra sao nếu chưa cấu hình Token?**
    - *Trả lời*: Node-RED gọi trực tiếp REST API chính thức của Telegram (`POST /bot<TOKEN>/sendMessage`) qua node `http request` mặc định nên không sợ lỗi thiếu plugin ngoài. Nếu chưa điền Token thật, hàm kiểm tra điều kiện sẽ bỏ qua bước gọi HTTP và chỉ hiện trạng thái vàng trên node để hệ thống Dashboard vẫn vận hành trơn tru 100%.

16. **Hỏi: Nhóm tính toán công suất và chọn bộ nguồn như thế nào nếu lắp mạch thật?**
    - *Trả lời*: Nhánh 5V (ESP32 phát Wi-Fi đỉnh 260mA, Servo SG90 đỉnh kẹt 650mA, HX711 + Loadcell ~8mA, LED/Buzzer/3 IR ~123mA) có dòng đỉnh tổng ~1.04A (~5.2W), nên nhóm chọn mạch hạ áp Buck 5V/3A (dư tải gần 3 lần) kèm tụ lọc `470µF–1000µF` song song Servo để chống sụt áp reset ESP32. Nhánh 12V cho motor băng tải (khởi động ~1.5A) dùng Adapter tổng 12V/3A cấp qua Buck 5V và trực tiếp cho cầu H L298N.

17. **Hỏi: Tại sao chế độ tiết kiệm năng lượng dùng Modem Sleep + Light Sleep chứ không dùng Deep Sleep?**
    - *Trả lời*: Deep Sleep tắt toàn bộ RAM và Wi-Fi, khi tỉnh dậy chip boot lại từ `setup()`, mất 2–5 giây kết nối lại Wi-Fi/MQTT và làm mất trạng thái hoặc bỏ lỡ kiện hàng đang tới. Chế độ ECO kết hợp hạ xung CPU `240 → 80 MHz`, dừng băng tải không tải, bật `WIFI_PS_MAX_MODEM` và hỗ trợ lát `esp_light_sleep_start()` 200ms giữ nguyên RAM và phiên MQTT, giúp giảm ~77% dòng ESP32 (~94% công suất toàn trạm khi rảnh) mà vẫn dậy ngay khi có kiện > 20g.

18. **Hỏi: Tại sao Heartbeat ở chế độ ECO là 10 giây chứ không phải 15 giây hay 30 giây, và Wokwi có đo được dòng điện thật không?**
    - *Trả lời*: Luật Watchdog trên Node-RED có timeout `15 giây`. Nếu để Heartbeat 15s hoặc 30s, Dashboard sẽ báo lỗi `OFFLINE` giả. Chọn `10 giây` giúp giảm một nửa số lần phát sóng RF (so với 5s bình thường) mà vẫn an toàn trước ngưỡng 15s, kết hợp `mqttClient.setKeepAlive(30)`. Wokwi không có đồng hồ đo dòng thực tế (mA), nên nhóm chứng minh ECO qua Serial log, trường `power_mode`/`cpu_mhz` trên Dashboard và bảng tính công suất lý thuyết.
