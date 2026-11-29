Bạn là Claude Code chạy trên laptop của tôi. Nhiệm vụ: chuẩn bị laptop để làm **IoT Gateway trên PC** cho đồ án IoT "Smart Garden", rồi cùng tôi kiểm tra phần cứng (bench check) và cấu hình CoreIOT. Hãy trao đổi với tôi bằng tiếng Việt.

## 1. Bối cảnh dự án

- Đồ án môn IoT (HCMUT, HK 261), làm một mình, **hạn nộp 18/12/2026**. Nền tảng bắt buộc: CoreIOT (dựa trên ThingsBoard) và board YoloUNO (ESP32-S3).
- Repo private: https://github.com/NotHenryLe/smart-garden-iot (nhánh `main`).
- Trước khi làm gì, hãy đọc:
  - `docs/design/2026-11-29-smart-garden-design.md` (bản thiết kế)
  - `docs/superpowers/plans/2026-11-29-smart-garden.md` (kế hoạch 22 task)
  - `docs/bench/bring_up.md` (checklist phần cứng và CoreIOT, **đây là việc chính của bạn**)
  - `git log --oneline`, vì các commit message ghi lại các quyết định đã chốt.
- Kiến trúc:
  - Node B (Yolo:Bit, ESP32 đời đầu: siêu âm đo bình nước, PIR, servo, buzzer) gửi qua **ESP-NOW** cho Node A.
  - Node A (YoloUNO: DHT20, ánh sáng, độ ẩm đất, bơm qua module USB, quạt, LED RGB, LCD, remote IR, web server cổng 80) gửi qua **MQTT** tới Mosquitto trên laptop.
  - Gateway Python trên laptop chuyển dữ liệu lên CoreIOT bằng **ThingsBoard Gateway API**.
  - Trên CoreIOT có device profile kèm alarm rule và RuleChain "Garden automation".
- Tình trạng hiện tại:
  - **Đã làm và đã kiểm thử trên PC khác:** Task 1–5, 11–17. Gồm gateway, trang web gateway, alarm, RuleChain; tất cả pass test end-to-end trên ThingsBoard 4.2.1 chạy local bằng Docker với node giả lập.
  - **Mới viết code, chưa chạy trên board thật:** Task 6–10 (firmware Node A, Node B). Cả hai đã biên dịch được.
  - **Chưa làm:** Task 18 (dashboard), Task 19–20 (OTA, chỉ quyết định làm hay không vào ngày 12/12, **đừng bắt đầu**), Task 21–22 (đo đạc, báo cáo).

## 2. Kiểm tra môi trường (chỉ đọc, chưa cài gì)

Báo cho tôi kết quả của từng mục:
- Hệ điều hành. Checklist viết cho Windows; nếu laptop là macOS/Linux thì đổi đường dẫn tương ứng (ví dụ `.venv/bin/python`, `~/.platformio/penv/bin/pio`).
- `git --version`, `gh auth status` (repo private nên cần đăng nhập GitHub).
- Python ≥ 3.12 (`python --version` hoặc `py -0p`).
- Docker Desktop đã chạy chưa (`docker info`), `docker compose version`.
- PlatformIO: thử `~/.platformio/penv/Scripts/pio.exe --version` hoặc `pio --version`.
- Cổng 1885, 8080 (và 9090, 1884 nếu dùng ThingsBoard local) đã bị chương trình khác chiếm chưa (`netstat -ano`).
- IP LAN của laptop (`ipconfig`). Laptop phải cùng mạng Wi-Fi với hai board.

## 3. Cài phần mềm còn thiếu

**Hỏi tôi trước khi cài bất cứ thứ gì.** Gợi ý trên Windows:
- `winget install Python.Python.3.12`
- `winget install Docker.DockerDesktop` (cần WSL2)
- `winget install Git.Git GitHub.cli`
- PlatformIO: extension "PlatformIO IDE" trong VS Code, hoặc `pip install -U platformio`.
- Driver USB: YoloUNO dùng USB gốc của ESP32-S3, Windows 10/11 tự nhận. Nếu Yolo:Bit không hiện cổng COM, cài driver theo hướng dẫn của OhStem (docs.ohstem.vn → Yolo:Bit → Cài đặt driver).
- Không bắt buộc: MSYS2 GCC, chỉ cần nếu muốn chạy test firmware trên PC (`pio test -e native -d firmware`; cấu hình link tĩnh đã có sẵn trong repo).

## 4. Lấy code và kiểm tra nhanh

```
git clone https://github.com/NotHenryLe/smart-garden-iot.git
cd smart-garden-iot
git config user.name "NotHenryLe"
git config user.email "151821536+NotHenryLe@users.noreply.github.com"
python -m venv gateway/.venv
gateway/.venv/Scripts/python.exe -m pip install -e "gateway[dev]"
gateway/.venv/Scripts/python.exe -m pytest -q gateway coreiot/tests      # kỳ vọng: 69 passed, 10 skipped
~/.platformio/penv/Scripts/pio.exe run -d firmware                       # kỳ vọng: node_a và node_b SUCCESS
```

- Nếu báo `ModuleNotFoundError: smart_gateway`, chạy lại lệnh `pip install -e "gateway[dev]"`.
- 10 test integration được bỏ qua là bình thường. Chúng chỉ chạy khi có `RUN_INTEGRATION=1` và ThingsBoard local ở cổng 9090.

## 5. Các file bí mật phải tạo (đều đã nằm trong `.gitignore`, **không bao giờ commit**)

- `firmware/include/secrets.h`: chép từ `secrets.example.h`. Tôi tự điền `WIFI_SSID` và `WIFI_PASS`. `MQTT_HOST` là IP LAN của laptop, `MQTT_PORT` để **1885**.
- `coreiot/.env`: gồm `TB_URL=https://app.coreiot.io`, `TB_USER`, `TB_PASSWORD`. **Tôi tự điền. Bạn không được đọc, in ra hay chép mật khẩu này đi đâu.**
- `gateway/.env`: không tạo tay. `coreiot/provision.py` tự ghi token vào file này.
- Trước mỗi lần push, chạy `git status` và `git ls-files` để chắc chắn không có file bí mật nào bị đưa vào.

## 6. Hạ tầng trên laptop

- Mosquitto: `docker compose -f infra/docker-compose.yml up -d mosquitto` (cổng **1885** trên máy, 1883 bên trong container).
- ThingsBoard local (N07, không bắt buộc ngay): `docker compose -f infra/docker-compose.yml --profile local-tb up -d`. Image khoảng 1,5 GB, cần khoảng 8 GB RAM, chạy lần đầu mất vài phút. Tài khoản mặc định chỉ dùng local: `tenant@thingsboard.org` / `tenant`.
- Firewall: mở cổng TCP 1885 và 8080 cho mạng Private. **Đây là thay đổi cài đặt bảo mật, phải hỏi tôi trước.** Lệnh cụ thể nằm trong `docs/bench/bring_up.md` (Part 3), tôi sẽ tự chạy bằng PowerShell Administrator.

## 7. Bench check và CoreIOT

Làm theo `docs/bench/bring_up.md` từ Part 1 đến Part 4. Tôi cắm dây và báo kết quả; bạn đọc log serial và giúp tôi xử lý lỗi. Khi đã có số liệu đo:
- Cập nhật `firmware/include/fw_config.h`: `LCD_ADDR`, `SOIL_RAW_DRY/WET`, `LIGHT_INVERTED`, các mã `IR_KEY_*`, `USB_SWITCH_ACTIVE_HIGH`, `TANK_EMPTY_MM/FULL_MM`, `ULTRASONIC_SINGLE_PIN`.
- Nếu flash của YoloUNO ≥ 8 MB, đổi partition trong `platformio.ini` sang `default_8MB.csv` hoặc `default_16MB.csv`.
- Nạp lại firmware và kiểm tra lại.
- Hỏi tôi **phiên bản ThingsBoard của CoreIOT**. File RuleChain (`coreiot/rule_chains/garden_automation.json`, sinh ra bởi `coreiot/rule_chain.py`) đang theo cấu hình node của ThingsBoard 4.2.1. Nếu `provision.py --env-prefix COREIOT` báo lỗi import RuleChain, đọc thông báo lỗi và chỉnh `coreiot/rule_chain.py` cho hợp phiên bản. Không sửa tay file JSON.
- Chạy gateway với `gateway/.venv/Scripts/python.exe -m smart_gateway --target coreiot`; trang web local ở `http://localhost:8080`. Thử trước bằng `tools/sim_nodes.py` khi chưa có board.

## 8. Những lưu ý đã chốt (không tự ý thay đổi)

- **MQTT cổng 1885**, không dùng 1883.
- **Wi-Fi khi demo:** dùng router ở nhà hoặc hotspot điện thoại, không dùng Wi-Fi của trường (thường chặn các thiết bị trong cùng mạng nói chuyện với nhau). Laptop, Node A, Node B cùng một mạng. Node B tự tìm kênh Wi-Fi bằng cách quét SSID trong `secrets.h`, nên trong buổi demo kênh của router phải cố định.
- Nạp YoloUNO bị lỗi thì giữ **BOOT**, bấm **RESET**, thả **BOOT**, rồi nạp lại.
- **Bơm có khóa an toàn ngay trên Node A:**
  - Tối đa 30 giây mỗi lần bơm.
  - Không bơm khi bình dưới 10% hoặc khi mực nước không rõ.
  - Khi Node B chưa chạy, lệnh bơm bị từ chối với lỗi `tank_unknown`. **Đây là đúng thiết kế**, không phải lỗi.
- Bơm hoặc quạt làm board tự reset thì cấp nguồn 5 V riêng cho module USB switch.
- RuleChain phải giữ nhánh **"RPC Request to Device" → Send RPC**. Thiếu nhánh này thì các nút trên dashboard không điều khiển được thiết bị.
- Định dạng message giữa node và gateway nằm trong `firmware/lib/garden_msgs` và `gateway/smart_gateway/local_api.py`. Sửa bên nào phải sửa cả bên kia, kèm test.
- **Quy trình làm việc:** viết test trước khi sửa code (TDD). Commit message theo kiểu conventional (`feat:`, `fix:`, `docs:`…), đứng tên NotHenryLe. **Hỏi tôi trước khi push.**
- Mỗi tính năng làm xong thì lưu ảnh chụp, log vào `docs/evidence/` và cập nhật `docs/evidence/evidence.md`. Không có bằng chứng thì giảng viên không cho điểm.
- Báo cáo phải khai báo mức độ dùng AI.

## 9. Khi xong mỗi phần

Tóm tắt cho tôi: các giá trị đã đo, cái gì đã chạy (kèm bằng chứng), cái gì lỗi và lỗi gì, những thay đổi đã commit. Tôi sẽ mang bản tóm tắt này về session chính trên máy bàn để làm tiếp dashboard (Task 18).
