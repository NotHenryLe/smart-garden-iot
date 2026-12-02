# Kịch bản video demo — Smart Garden IoT

Mục tiêu: video **8–9 phút** (đề cho phép 5–10 phút), mỗi mục tính điểm (T06, T07, T08, T10,
T11, T12, T13, T15, N07, và T14 nếu làm OTA) đều có **thao tác → kết quả nhìn thấy được**.
Giảng viên chấm theo bằng chứng, nên mỗi cảnh phải thấy rõ cả nguyên nhân (bạn bấm/tác động
gì) lẫn kết quả (thiết bị/màn hình thay đổi thế nào).

Quy tắc chung:
- **Nói rõ giá trị nào là mô phỏng.** Độ ẩm đất và chất lượng không khí đang mô phỏng (thẻ
  *Simulated (Node A)* trên dashboard hiện `soil`); bình nước dùng cảm biến siêu âm thật, chỉ
  mô phỏng khi cần cho bơm chạy (`sim tank 80`), và phải nói ra khi làm.
- Đọc mã mục (ví dụ "T12 — RuleChain") ở đầu mỗi cảnh, hoặc chèn chữ lên video khi dựng.
- Sau khi dựng xong, ghi **thời điểm bắt đầu mỗi cảnh** vào cột *Video* của
  `docs/evidence/evidence.md` và vào bảng tự đánh giá trong báo cáo.

## 1. Cách quay

- **Màn hình PC**: OBS Studio (miễn phí), độ phân giải 1920×1080, 30 fps. Một *scene* gồm
  màn hình + khung camera nhỏ (picture-in-picture) góc phải dưới.
- **Phần cứng**: điện thoại gắn giá đỡ chĩa vào bàn thí nghiệm (YoloUNO + module, Yolo:Bit,
  bơm trong cốc nước), làm nguồn camera trong OBS (ví dụ app *DroidCam* / *Camo*) hoặc quay
  riêng rồi ghép khi dựng. Lúc có hành động vật lý (bơm, quạt, đèn, servo, còi, lửa) thì
  phóng to khung camera.
- Âm thanh: thu giọng bằng micro tai nghe; còi Node B đã giới hạn 200 ms nên không ồn.
- Quay từng cảnh thành clip riêng → dựng nối lại (CapCut / DaVinci Resolve); dễ quay lại
  một cảnh hỏng mà không phải quay lại cả video.

## 2. Chuẩn bị trước khi quay (checklist)

Phần cứng
- [ ] Node A (YoloUNO, COM7) và Node B (Yolo:Bit, COM5) cắm điện, đủ module theo
      `docs/hardware/wiring.md`; bơm nhúng trong cốc nước, ống ra cốc khác.
- [ ] LCD hiện các trang; ma trận Node B có chấm **xanh** (đã link ESP-NOW).
- [ ] Bật lửa, remote IR, một tấm bìa/bàn tay để che cảm biến ánh sáng.
- [ ] (Nếu có) cảm biến siêu âm đặt trên một bình nước thật → hiệu chỉnh `TANK_EMPTY_MM`/
      `TANK_FULL_MM` trước để mực nước thật hiển thị đúng; nếu không thì dùng `sim tank 80`.

PC
- [ ] Docker Desktop chạy; `docker compose -f infra/docker-compose.yml up -d mosquitto`
      (và `--profile local-tb up -d` cho cảnh N07).
- [ ] Gateway chạy **với CoreIOT** trong một cửa sổ terminal nhìn thấy được:
      `gateway\.venv\Scripts\python.exe -m smart_gateway --target coreiot`
- [ ] Tab trình duyệt mở sẵn theo thứ tự:
      1. Trang gateway `http://localhost:8080`
      2. CoreIOT → Dashboards → **Smart Garden** (time window *Realtime – last 1 hour*)
      3. CoreIOT → Rule chains → **Garden automation**
      4. CoreIOT → Entities → **Gateways** (hoặc Devices) → `SG-Gateway`
      5. CoreIOT → Notification center → Rules → **Garden alarms**
      6. Gmail (hộp thư nhận cảnh báo)
      7. ThingsBoard local `http://localhost:9090` → Smart Garden (cho cảnh N07)
- [ ] Điện thoại thứ hai (hoặc chính điện thoại quay) mở trang Node A `http://192.168.1.56/`
      (IP xem trên trang 3 của LCD) — cùng Wi-Fi.
- [ ] Hai cửa sổ log serial (tuỳ chọn, cho cảnh T06):
      `~/.platformio/penv/Scripts/python.exe tools/serial_watch.py COM7 COM5`
- [ ] Trên dashboard CoreIOT: **AUTO mode = On**, xoá (✕) các cảnh báo cũ trong bảng Alarms
      để khi quay chỉ thấy cảnh báo mới.
- [ ] Template email trong Notification center đã có `${alarmType}`, `${alarmSeverity}`,
      `${alarmOriginatorName}` (để email ghi rõ cảnh báo gì).
- [ ] Tắt thông báo Windows/Zalo; đóng tab chứa thông tin cá nhân.

## 3. Phân cảnh

Thời gian là gợi ý; tổng ≈ 9 phút.

### Cảnh 1 — Giới thiệu (0:00–0:40)
- **Quay:** màn hình — sơ đồ kiến trúc (mục 4 của `docs/design/2026-11-29-smart-garden-design.md`
  hoặc một slide), sau đó lia camera qua bàn thí nghiệm.
- **Nói:** tên đề tài; 2 node + gateway PC + CoreIOT; mô hình IoT Gateway; danh sách mục
  claim: T06, T07, T08, T10, T11, T12, T13, T15, N07 (+T14 nếu có); cảm biến nào mô phỏng.

### Cảnh 2 — Phần cứng (0:40–1:20)
- **Quay:** camera cận cảnh.
- **Thao tác:** chỉ lần lượt Node A (YoloUNO ESP32-S3): DHT20, LCD, cảm biến ánh sáng,
  cảm biến đất (mô phỏng), 4 LED RGB, quạt, USB switch + bơm, mắt IR; Node B (Yolo:Bit
  ESP32-S3): cảm biến lửa, PIR, siêu âm, servo mái che, còi + ma trận 5×5.
- **Kết quả thấy được:** LCD đổi trang mỗi 3 s; ma trận Node B chấm xanh.

### Cảnh 3 — T06 ESP-NOW (1:20–2:10)
- **Quay:** chia đôi: camera (PIR, ma trận) + màn hình (trang gateway, hoặc 2 log serial).
- **Thao tác:**
  1. Chỉ chấm xanh trên ma trận = Node B đã ghép cặp với Node A qua ESP-NOW (Node B không
     dùng Wi-Fi, chỉ ESP-NOW).
  2. Vẫy tay trước PIR.
  3. Bấm **Beep (Node B)** trên trang gateway.
- **Kết quả:** trong ~1 s bảng Events của trang gateway có dòng `motion SG-NodeB-Tank`;
  *Motion events* tăng; còi Node B kêu ngắn và Events ghi `local_cmd buzz: ok` (lệnh đi
  PC → Node A → ESP-NOW → Node B, có ACK). Thẻ **ESP-NOW loss = 0 %**.

### Cảnh 4 — T07 Web server trên Node A (2:10–3:00)
- **Quay:** màn hình điện thoại (ghi màn hình điện thoại hoặc quay camera vào điện thoại) +
  camera phần cứng.
- **Thao tác:** mở `http://192.168.1.56/` → giá trị cập nhật mỗi 2 s; chuyển **Manual**; bấm
  **Fan 50 %** → **Fan 100 %** → **Off**; bấm **Shade 0°** rồi **180°**; mở khung *Simulation*
  và cho xem trạng thái mô phỏng.
- **Kết quả:** quạt đổi tốc độ / dừng; servo Node B quay (qua ESP-NOW); trang báo "Done" /
  "Sent to Node B". Nhấn mạnh: trang này chạy **ngay trên YoloUNO**, không cần Internet.

### Cảnh 5 — T08 + T10 Gateway trên PC (3:00–4:00)
- **Quay:** màn hình — terminal gateway + trang `http://localhost:8080`.
- **Thao tác:**
  1. Chỉ badge *cloud: coreiot connected*, 2 node *online*, *Messages up/down*, bảng Events.
  2. Bấm **Grow light On** trên trang gateway (đang Manual) → LED RGB sáng (camera).
  3. (Khuyến nghị, chứng minh gateway chịu mất mạng) **rút dây WAN/Internet của router**
     (không rút dây LAN của PC): badge chuyển *offline*, *Buffered points* tăng dần; trang
     gateway và trang Node A vẫn điều khiển được. Cắm lại sau ~30 s: badge *connected*,
     *Buffered points* về 0, biểu đồ CoreIOT không bị hổng dữ liệu.
- **Kết quả:** gateway gom dữ liệu 2 node, nhận lệnh và phân phối xuống đúng node, có
  giao diện giám sát/điều khiển cục bộ.

### Cảnh 6 — T11 Dashboard CoreIOT (4:00–5:00)
- **Quay:** màn hình CoreIOT Smart Garden + khung camera.
- **Thao tác:** lướt các khu: cảm biến, điều khiển, biểu đồ, ngưỡng, cảnh báo, gateway.
  Tắt **Grow light** trên dashboard → LED tắt; kéo **Fan** xuống 30 % → quạt chậm lại; kéo
  **Shade** → servo quay; bấm **Beep**. Cuối cảnh bật lại **AUTO mode**.
- **Nói:** dashboard dùng alias theo *device profile* (làm template, áp dụng cho mọi vườn);
  công tắc đọc trạng thái từ telemetry nên không lỗi "Request timeout".

### Cảnh 7 — T12 RuleChain tự động (5:00–6:20)
- **Quay:** màn hình rule chain (5 s) → dashboard + camera bơm.
- **Thao tác & kết quả:**
  1. Mở rule chain *Garden automation*, chỉ các nhánh: tưới, quạt, đèn, chuyển động ban đêm,
     node offline.
  2. **Đèn trồng (cảm biến thật):** dùng tay che cảm biến ánh sáng ~15 s → *Light* < 30 % →
     trong ≤ 10 s LED RGB **tự bật**; bỏ tay ra → tự tắt. Đèn chỉ tự bật trong giờ
     *Grow light from/until* (mặc định 6–18 h); quay buổi tối thì đặt 0 → 24 trên dashboard.
  3. **Quạt 2 mức:** > 33 °C quạt tự chạy 50 %, > 35 °C chạy 100 % (nếu phòng mát, hạ ngưỡng
     *Fan 50 % above* / *Fan 100 % above* xuống dưới nhiệt độ hiện tại ngay trên dashboard rồi
     lưu → quạt đổi tốc độ — đồng thời là cảnh T15 đồng bộ ngưỡng).
  4. **Tưới (đất mô phỏng):** trên trang Node A, khung *Simulation*: gõ `sim tank 80` vào ô
     lệnh → **Run** (nói rõ: bình mô phỏng) → bấm **Dry 20 %** ở Soil → trong ≤ 10 s **bơm thật chạy 15 s** (camera vào
     cốc nước), thẻ *Soil moisture* trên dashboard tăng ~20 → ~40 %.
  5. Bấm **Dry 20 %** lần nữa → **không** tưới lại: khoá an toàn 5 phút giữa hai lần tưới tự
     động (`pump_ready = false`).
- Sau cảnh: bấm **Real** ở hàng Tank (`sim tank real`).

### Cảnh 8 — T13 Cảnh báo + email (6:20–7:20)
- **Quay:** camera Node B → dashboard → Gmail.
- **Thao tác:** bật lửa cách cảm biến lửa 15–20 cm trong 2–3 s.
- **Kết quả:** Node B phản ứng **tại chỗ** (còi kêu ngắn, chấm ma trận nhấp nháy cam — không
  cần mạng); thẻ *Flame* trên dashboard chuyển đỏ **FIRE DETECTED**; bảng Alarms có
  *Fire detected – Critical*; chuông thông báo CoreIOT tăng; mở Gmail: email từ Core IoT
  (thường đến sau 10–60 s — nếu chậm, quay tiếp cảnh 9 rồi quay lại Gmail).
- Có thể nói thêm: *Tank low* (bình < 15 %), *High temperature* (> 35 °C), *Node offline*
  (mất dữ liệu 120 s), *Night motion* (22:00–05:00) cùng cơ chế.

### Cảnh 9 — T15 Gateway trên CoreIOT đồng bộ với gateway local (7:20–8:10)
- **Quay:** màn hình CoreIOT Gateways/Devices + trang gateway local + trang Node A.
- **Thao tác & kết quả:**
  1. CoreIOT → `SG-Gateway` (*Is gateway*): 2 thiết bị con `SG-NodeA-Controller`,
     `SG-NodeB-Tank` do gateway tạo/kết nối; tab *Latest telemetry* của gateway:
     `nodes_online = 2`, `msgs_up`, `buffer_len`; *Attributes*: `devices`, `target`.
  2. Sửa ngưỡng **Water below (soil %)** trên dashboard 35 → 40, **Save** → vài giây sau trang
     Node A (`/api/state` hoặc trang web) hiện ngưỡng mới: cấu hình đi từ CoreIOT → gateway →
     Node A. Đổi lại 35.

### Cảnh 10 — N07 ThingsBoard tự triển khai (8:10–8:50)
- **Quay:** màn hình.
- **Thao tác:** cho xem `docker ps` (container `smart-garden-thingsboard-1`), mở
  `http://localhost:9090` → dashboard Smart Garden giống hệt (cùng file JSON); dừng gateway
  (Ctrl-C) và chạy lại với `--target local` → dữ liệu 2 node chảy vào ThingsBoard local.
- **Nói:** cùng `provision.py` tạo profile, RuleChain, dashboard trên cả CoreIOT và server
  tự host. Chạy lại `--target coreiot` sau khi quay.

### (Cảnh T14 OTA — chỉ khi làm xong sau mốc 12/12)
- CoreIOT → OTA updates → package `garden-node-a` 1.1.0 → gán cho `SG-NodeA-Controller` →
  dashboard thẻ *Node A firmware* 1.0.0 → 1.1.0, trạng thái `fw_state` DOWNLOADING → …
  → UPDATED; LCD khởi động lại với phiên bản mới.

### Cảnh 11 — Tổng kết (8:50–9:15)
- **Quay:** màn hình — bảng tự đánh giá (Table A/B) hoặc slide tóm tắt.
- **Nói:** các mục đã làm và minh chứng; giới hạn (đất/không khí mô phỏng, chưa hiệu chỉnh
  bình thật nếu có), hướng phát triển.

## 4. Nếu có sự cố khi quay

| Sự cố | Xử lý nhanh |
|---|---|
| Ma trận Node B chấm đỏ (mất link) | Chờ ~5 s (tự ghép lại); hoặc rút/cắm lại Node B |
| Dashboard không đổi khi bấm | Kiểm tra badge gateway *cloud connected*; gateway terminal không lỗi |
| Bơm không chạy khi đất khô | AUTO đang bật? `pump_ready`? Bình < 10 % → `sim tank 80`; chưa đủ 5 phút từ lần tưới trước |
| Đèn/quạt tự đổi ngay sau khi bấm | Đang AUTO — RuleChain ghi đè; chuyển Manual trước |
| Email chưa đến | Đợi 1 phút, xem Spam; vẫn có chuông thông báo trên CoreIOT làm minh chứng |
| IP Node A đổi | Xem trang 3 của LCD hoặc `arp -a` |

## 5. Sau khi quay
- Upload YouTube (*Unlisted*) hoặc Google Drive (quyền xem cho giảng viên); dán link vào
  bảng *Submission information* của báo cáo.
- Điền cột *Video* trong `docs/evidence/evidence.md` (ví dụ `T12 — 05:00`).
- Chụp vài khung hình đẹp từ video để chèn vào chương 3 của báo cáo.
