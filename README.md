# Firmware Nibble 65 của bồ

Đây là bộ source ZMK hoàn chỉnh cho PCB Nullbits Nibble và controller AITRIP nRF52840 tương thích nice!nano v2. Gói dùng ZMK v0.3.0, shield `nibble` và có sẵn GitHub Actions để tạo file `.uf2`. Matrix và encoder lấy từ shield Nibble của ZMK.

## 1. Tạo firmware trên GitHub

Cách này dùng GitHub Desktop để đưa cả thư mục workflow lên repo.

1. Mở [GitHub Desktop](https://desktop.github.com/) và đăng nhập GitHub. Chọn **File → New repository**. Đặt tên repo, ví dụ `my-nibble65`.
2. Giải nén file ZIP. Mở thư mục `Nibble65-ZMK-Firmware` bên trong. Chép **các file và thư mục bên trong** vào thư mục repo mới. Thư mục repo cần có `.github`, `config`, `dts`, `src`, `zephyr` và `build.yaml` ngay ở cấp đầu.
3. Quay lại GitHub Desktop. Nhập `Add Nibble firmware` ở ô Summary. Bấm **Commit to main**, rồi bấm **Publish repository**.
4. Mở repo trên GitHub, chọn **Actions → Build Nibble 65 firmware**. Mở lượt chạy có dấu tích xanh và tải mục **firmware** trong **Artifacts**. Nếu workflow chưa chạy, vào **Actions → Build Nibble 65 firmware → Run workflow**.
5. Giải nén artifact. Dùng `Nibble65.uf2` nếu chưa xác nhận dây xanh dương đã tách khỏi đường OLED. Dùng `Nibble65-Isolated-Blue.uf2` khi dây xanh dương đi riêng từ LED đến `P1.02` và không còn nối với đường OLED gốc.
6. Cắm bàn phím bằng cáp USB dữ liệu, bấm Reset hai lần nhanh và chép **một** file UF2 vào ổ bootloader. Chờ board khởi động lại rồi pair **Nibble 65** trong phần Bluetooth của máy tính. Nếu máy từng pair bản firmware cũ mà kết nối hoặc đèn Caps không cập nhật, xóa thiết bị ở máy tính, giữ **Fn + F13** để xóa pairing của profile đang chọn, rồi pair lại.

## 2. Phím và màn hình

| Thao tác | Chức năng |
| --- | --- |
| Xoay núm / nhấn núm | Tăng giảm volume / mute |
| Ba phím macro bên trái | F13, F14, F15 |
| Giữ Fn cạnh Space | Bật layer 1 đến khi thả tay |
| Fn + F13 | Xóa pairing của profile hiện tại |
| Fn + F14 / F15 | Chuyển profile Bluetooth trước / sau |
| Fn + E | Đổi ưu tiên gửi phím qua USB hoặc Bluetooth |
| Fn + A / S / D / W | Bật tắt underglow / chuyển hiệu ứng / đổi màu / tăng sáng |

OLED hiện mèo gõ trống khi bấm phím, `BAT xx%`, dấu `+` hoặc `-` cho Bluetooth và USB, và `FN ON/OFF`. Bluetooth báo kết nối của profile đang chọn. USB báo kết nối dữ liệu đã sẵn sàng. Underglow mặc định tắt khi cài mới. OLED và đèn trạng thái tắt khi bàn phím idle để tiết kiệm pin, rồi bật lại khi gõ.

## 3. Dây theo board của bồ

| Tín hiệu | Chân | Chức năng |
| --- | --- | --- |
| OLED SDA | `017` / `P0.17` | I²C SDA |
| OLED SCL | `020` / `P0.20` | I²C SCL |
| Big LED đỏ | `107` / `P1.07` | Caps Lock do máy tính báo |
| Big LED xanh dương | `102` / `P1.02` | Giữ Fn với bản Isolated-Blue |
| Big LED xanh lá | `101` / `P1.01` | ZMK ước tính pin đạt 100% |

OLED dự kiến là SSD1306 I²C 128×32 ở địa chỉ `0x3C`. File UF2 mẫu cũng có node OLED ở địa chỉ này. Mức pin dùng mạch đo của board tương thích nice!nano v2. Kiểm tra số % khi chạy bằng pin vì kết quả đọc lúc cắm USB có thể khác và không xác nhận mạch sạc đã kết thúc.

Big LED mặc định dùng chân chung nối GND, từng màu có điện trở nối tiếp. Nếu chân chung nối 3.3 V thì đổi cả ba cờ `GPIO_ACTIVE_HIGH` thành `GPIO_ACTIVE_LOW` trong `config/nibble.overlay`. Các kênh sáng độc lập nên có thể hòa màu khi các trạng thái trùng nhau. Trên PCB Nibble nguyên bản, kênh xanh dương của Big LED và một đường OLED dùng chung tín hiệu. Chỉ flash bản **Isolated-Blue** sau khi hai đường đã tách điện. Việc hàn thêm dây đến `P1.02` chưa tự tách đường mạch cũ.

[Tài liệu lắp Nibble của Nullbits](https://github.com/nullbitsco/docs/blob/main/nibble/build_guide_en.md#9-optional-solder-rotary-encoder-big-led-andor-oled) · [Shield Nibble trong ZMK v0.3.0](https://github.com/zmkfirmware/zmk/tree/v0.3.0/app/boards/shields/nibble)
