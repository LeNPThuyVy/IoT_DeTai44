# Hướng Dẫn Bổ Sung Bằng Chứng Demo (`docs/images/`)

Thư mục này dùng để lưu **ảnh chụp màn hình thực tế** khi nhóm chạy hệ thống 4 tầng (Wokwi + Node-RED Dashboard + Telegram) phục vụ hiển thị trong `README.md`, slide và hồ sơ nghiệm thu.

> **Lưu ý**: Chỉ đưa ảnh chụp màn hình **thật** do nhóm tự chạy trên máy (không dùng ảnh minh họa giả lập hay đẩy file video `.mp4` dung lượng lớn lên Git).

---

## 1. Danh Sách Ảnh Khuyến Nghị Chụp & Lưu Vào Thư Mục Này

| STT | Tên tệp khuyến nghị | Nội dung cần thấy rõ trong ảnh |
| :-: | :--- | :--- |
| 1 | `01_wokwi_circuit.png` | Toàn cảnh mạch Wokwi đang chạy mô phỏng: ESP32, Loadcell HX711, 3 Slide Switch IR, Servo SG90 ở góc `45°` hoặc `135°`, LED sáng tương ứng. |
| 2 | `02_serial_monitor.png` | Serial Monitor tốc độ `115200` baud hiển thị kết nối Wi-Fi, MQTT `THANH CONG!`, log cân kiện, phân loại và `[MQTT UPLINK]` / `[ECO]`. |
| 3 | `03_nodered_flows.png` | Giao diện trình soạn thảo Node-RED (`http://127.0.0.1:1880`) sau khi Import & Deploy `middleware/nodered_flows.json`, thấy rõ các node `MQTT In` trạng thái `connected` (chấm xanh). |
| 4 | `04_dashboard_ui.png` | Giao diện Node-RED Dashboard (`http://127.0.0.1:1880/ui`) đủ 4 nhóm: Gauge khối lượng, 4 bộ đếm sản lượng, biểu đồ đường, nút điều khiển + trạng thái `ONLINE` / `NORMAL` / `ECO`. |
| 5 | `05_telegram_alert.png` | Ảnh chụp tin nhắn cảnh báo từ Telegram Bot (`OVERLOAD`, `JAM_ENTRY`, `MISROUTE`, hoặc `OFFLINE` Watchdog) do Middleware tự động gửi. |

---

## 2. Video Demo & File Log CSV Thực Tế

1. **Video Demo (4–5 phút theo kịch bản 6 cảnh):**
   - Quay màn hình theo [Huong_Dan_Chay_Demo_Va_QA_Nghiem_Thu.md](../Huong_Dan_Chay_Demo_Va_QA_Nghiem_Thu.md), upload lên **YouTube (Unlisted)** hoặc **Google Drive**.
   - Dán link vào mục **Bằng Chứng Demo & Video** trong file [`README.md`](../../README.md) ở thư mục gốc.
2. **Dữ liệu log lịch sử (`package_sorting_log.csv`):**
   - Khi chạy Node-RED thật, node `fn_csv_logger` tự ghi lịch sử từng kiện hàng ra tệp `middleware/package_sorting_log.csv` theo schema:
     ```csv
     timestamp,weight_g,class,servo_angle,count_light,count_heavy,count_overload,count_misroute,total_packages,threshold_g
     ```
   - Tệp `middleware/*.csv` được cấu hình bỏ qua trong `.gitignore` để không làm bẩn Git khi thử nghiệm nhiều lần; nhóm có thể mở bằng Excel hoặc trích dẫn kết quả thật vào slide/báo cáo khi nghiệm thu.
