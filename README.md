# BÁO CÁO BÀI TẬP LỚN HỆ NHÚNG - CÂN SỨC KHỎE

Dự án thiết kế một thiết bị cân điện tử sử dụng kit STM32F429I-DISC1. Hệ thống đọc cảm biến lực (Loadcell) qua module **HX711**, tính khối lượng và hiển thị trên LED 7 thanh cùng màn hình LCD của kit, đồng thời gửi kết quả về máy tính qua UART. Người dùng quét thẻ RFID để định danh; khi số đo đứng yên, hệ thống tự lưu mã thẻ, khối lượng và thời điểm cân vào bộ nhớ Flash, nhờ đó theo dõi được cân nặng của từng người theo thời gian kể cả sau khi mất điện. Nút B1 dùng để đổi đơn vị đo.

## GIỚI THIỆU

__Đề bài__: Thiết kế chế tạo cân đo trọng lượng của người, hiển thị trên màn hình LED 7 thanh + gửi kết quả về PC qua UART.
Mở rộng: quét thẻ RFID để định danh người cân, lưu trữ và theo dõi cân nặng theo thời gian. Ghép nối RC522 để quét thẻ, và built-in Real-time clock (có pin vào chân VBAT) để giữ thời gian khi mạch mất điện.
Hiển thị khối lượng lên màn hình touch.
Bấm nút B1 để chuyển đơn vị đo: kg, g, lbs.

__Sản phẩm:__
1. Cân đo khối lượng, hiển thị trên LED 7 thanh và màn hình LCD của kit (mô hình dùng loadcell nhỏ, cân đồ vật)
2. Gửi kết quả cân về máy tính (PC) thông qua UART
3. Quét thẻ RFID để định danh người cân, lưu trữ và theo dõi cân nặng theo thời gian
4. Ghi nhận thời điểm cân bằng RTC tích hợp trong chip (chưa có pin VBAT, xem mục Kết luận)
5. Chuyển đơn vị kg, g, lbs bằng nút B1

- Ảnh chụp minh họa:

  <img src="images/mach.jpg" width="700" alt="Toàn mạch: LCD hiện 0.65 kg, LED 7 thanh hiện 0.7">

## TÁC GIẢ

- Tên nhóm: **ntd của ITTN**
- Thành viên trong nhóm

  |STT|Họ tên|MSSV|Công việc|
  |--:|--|--|--|
  |1|Nguyễn Tấn Dũng|20230021|Phát triển phần đo khối lượng và tích hợp hệ thống: giao tiếp Loadcell qua HX711; viết hàm đọc ADC 24 bit Hx711_Read() và tạo trễ Delay_1us(); lọc nhiễu, phát hiện cân đứng yên trong Scale_Poll(); hiệu chuẩn và tính khối lượng bằng Raw_To_Gram(); ghép các phần trong App_Init() và App_Loop()|
  |2|Nguyễn Phong|202400066|Phát triển phần nhận dạng và quản lý dữ liệu: cấu hình SPI4 kết nối RC522, đọc mã thẻ bằng Card_Poll(); lưu và tra cứu lịch sử cân trong Flash bằng History_Init(), History_Add(), History_Last(); đọc và đặt giờ RTC tích hợp bằng Now(), Set_Time()|
  |3|Nguyễn Hoàng Gia|202400040|Phát triển phần hiển thị và giao tiếp: cấu hình TIM6, quét LED 7 thanh bằng Led_Scan(); hiển thị LCD ILI9341 bằng Lcd_Line(), Format_Weight(); xử lý nút B1 đổi đơn vị; cấu hình USART1, xử lý lệnh từ PC bằng Command_Poll(); script đặt giờ datgio.ps1|

## MÔI TRƯỜNG HOẠT ĐỘNG

- **Module CPU/dev kit:** STM32F429I-DISC1 (board MB1075E)
- **Xung nhịp hệ thống:** SYSCLK 180 MHz (từ thạch anh ngoài HSE 8 MHz qua PLL, chế độ Over-Drive), bus APB1 và APB2 = 45 MHz (clock Timer trên APB1 = 90 MHz); RTC chạy dao động nội LSI (~32 kHz)
- **Kit, module phần cứng được sử dụng**
  + **STM32F429I Discovery kit:** vi điều khiển STM32F429ZIT6, có sẵn LCD, nút B1 và cổng ST-LINK
  + **Loadcell:** cảm biến lực, tải tối đa 20 kg
  + **Module HX711:** khuếch đại tín hiệu Loadcell và chuyển đổi sang số 24 bit
  + **Module RC522:** đọc mã thẻ RFID 13,56 MHz
  + **2 LED 7 thanh cathode chung:** kèm điện trở hạn dòng và 2 khóa điện tử chọn chữ số MOSFET
- **Phần mềm và công cụ phát triển**
  + **STM32CubeMX:** cấu hình chân, ngoại vi và sinh code khởi tạo
  + **VS Code + CMake + GCC cho ARM:** viết code, build, nạp và debug, dùng extension STM32CubeIDE for Visual Studio Code
  + **Hercules:** theo dõi dữ liệu và gửi lệnh qua UART
  + **Thư viện:** STM32 HAL; `tm_stm32f4_mfrc522` (Tilen Majerle, TrungNL sửa cho HAL, GNU GPL v3); `ILI9341_STM32_Driver` và `ILI9341_GFX` (Matej Artnak, MIT); font Noto Sans Bold (Google, SIL OFL 1.1). Các thư viện RC522 và LCD lấy từ dự án mẫu `20252_HeNhung_CanSucKhoe`, nhóm cũng tham khảo sơ đồ chân của dự án này
  + **Giấy phép:** file `LICENSE` (MIT) chỉ áp dụng cho phần code của nhóm; các thư viện trên giữ giấy phép gốc của chúng

## SƠ ĐỒ NGUYÊN LÝ

STM32F429ZIT6 là bộ điều khiển trung tâm: thu dữ liệu từ HX711, nhận mã thẻ từ RC522, xử lý, lưu trữ rồi đưa kết quả ra LED 7 thanh, LCD và máy tính.

> **Sơ đồ mạch & mô phỏng luồng Ngắt/Polling tương tác:** [Xem trực tuyến trên GitHub Pages](https://dungnt512.github.io/20261_HeNhung_CanSucKhoe/)

```mermaid
flowchart LR
    LC[Loadcell] --> HX[HX711]
    HX -- "PE0, PE1" --> MCU["STM32F429ZIT6<br/>(RTC và Flash trong chip)"]
    RFID[RC522] -- SPI4 --> MCU
    B1[Nút B1] -- "PA0" --> MCU
    MCU -- "PE8-PE15, PG2, PG3" --> LED[2 LED 7 thanh]
    MCU -- SPI5 --> LCD[LCD ILI9341]
    MCU <-- USART1 --> PC[Máy tính]
```

## ĐẤU NỐI PHẦN CỨNG

### 1. Kết nối Loadcell với HX711

Loadcell hoạt động theo nguyên lý cầu Wheatstone. Khi có tải, điện áp ra chỉ cỡ mV nên phải qua HX711 để khuếch đại và số hóa.

| Loadcell | HX711 | Vai trò |
|----------|-------|---------|
| E+ | E+ | Cấp nguồn cho cầu |
| E− | E− | Cấp nguồn cho cầu |
| A+ | A+ | Tín hiệu vi sai |
| A− | A− | Tín hiệu vi sai |

### 2. Kết nối HX711 với STM32

STM32 tự tạo xung clock và đọc dữ liệu bằng GPIO (bit-banging). Độ trễ 1 µs được tạo bằng bộ đếm chu kỳ DWT của CPU.

| HX711 | STM32F429I-DISC1 | Ghi chú |
|-------|------------------|---------|
| SCK | PE0 | GPIO Output |
| DT | PE1 | GPIO Input |
| VCC | 3V | |
| GND | GND | |

### 3. Kết nối RC522 với STM32

RC522 giao tiếp qua **SPI4**, tốc độ 2,8125 Mbit/s (Prescaler = 16).

| RC522 | STM32F429I-DISC1 | Ghi chú |
|-------|------------------|---------|
| SCK | PE2 | SPI4_SCK |
| MISO | PE5 | SPI4_MISO |
| MOSI | PE6 | SPI4_MOSI |
| SDA (CS) | PE4 | Điều khiển bằng GPIO |
| RST | 3V | Luôn ở mức cao |
| 3.3V | 3V | Không cấp 5 V |
| GND | GND | |

### 4. Kết nối màn hình LCD ILI9341

Màn hình có sẵn trên kit, giao tiếp qua **SPI5**, tốc độ 22,5 Mbit/s (Prescaler = 2). Dự án chỉ dùng để hiển thị, chưa dùng cảm ứng.

| Tín hiệu LCD | STM32F429I-DISC1 |
|--------------|------------------|
| SCK | PF7 |
| MOSI (SDI) | PF9 |
| CS | PC2 |
| RST | PD12 |
| DC | PD13 |

### 5. Kết nối LED 7 thanh

Hai LED dùng chung các chân đoạn và được bật luân phiên (quét multiplex) bằng ngắt **TIM6** mỗi 2 ms (PSC = 89, Period = 1999 trên clock 90 MHz).

| Chức năng | Số chân | GPIO |
|-----------|---------|------|
| Các đoạn a, b, c, d, e, f, g, dp | 8 | PE8 đến PE15 (theo thứ tự) |
| Chọn hàng đơn vị | 1 | PG2 |
| Chọn hàng chục | 1 | PG3 |

### 6. Kết nối USART1

Kết nối về máy tính qua cổng USB ST-LINK của kit, không cần dây ngoài.

| STM32 (USART1) | Máy tính |
|---------------|----------|
| PA9 (TX) | RX |
| PA10 (RX) | TX |

Thông số: 115200 bps, 8 bit dữ liệu, 1 stop bit, không parity, không flow control.

| Dữ liệu | Dạng |
|---|---|
| Khi quét thẻ | `22/12/2026 22:40:01 \| The 43B78234` |
| Khi ghi nhận cân, so với lần trước của thẻ | `22/12/2026 22:40:03 \| Da luu: 0.55 kg \| lan truoc 0.35 kg (22/12/2026 21:55) \| chenh +0.20 kg` |
| Số cân khi thay đổi (đứng yên, lệch từ 20 g), đổi đơn vị hoặc thẻ hết giờ | `22/12/2026 22:39:50 \| 0.25 kg \| khong co the \| raw=...` |
| Mỗi dòng lịch sử (trả lời lệnh `H`) | `ngày giờ,mã thẻ,gram` |
| Lệnh đặt giờ từ PC | `TyyMMddHHmmss` |
| Lệnh xuất toàn bộ lịch sử từ PC | `H` |
| Lệnh xóa toàn bộ lịch sử từ PC | `DEL` |
| Cảnh báo khi còn dưới 100 chỗ | `... \| Sap day bo nho: con 99 cho` |

Lệnh kết thúc bằng ký tự `\r`; trong Hercules gõ thêm `$0D`.

### 7. Nút bấm chuyển đơn vị

| Tín hiệu | STM32 |
|----------|--------|
| B1 | PA0 (ngắt EXTI0, cạnh lên) |

Mỗi lần nhấn, đơn vị trên cả LCD và LED chuyển theo chu kỳ:

```text
kg → g → lbs → kg → ...
```

### 8. RTC tích hợp

Dự án dùng RTC trong STM32F429, không cần module ngoài. RTC hiện chạy bằng dao động nội LSI. Tần số LSI mỗi chip một khác nên chương trình tự đo LSI theo thạch anh 8 MHz (dùng TIM5) rồi chỉnh bộ chia của RTC, khi bật máy và khi đặt giờ. Giờ được đặt bằng lệnh `T` hoặc script `datgio.ps1` lấy giờ của máy tính.

## TÍCH HỢP HỆ THỐNG

- Các thành phần phần cứng và vai trò:

| Thành phần | Vai trò chính |
|---|---|
| **STM32F429** | Đọc cảm biến, xử lý, lưu trữ, điều khiển hiển thị và giao tiếp |
| **Loadcell + HX711** | Đo lực và chuyển thành dữ liệu số |
| **Module RC522** | Quét thẻ, xác định người cân |
| **RTC trong chip** | Cung cấp ngày giờ cho mỗi lần cân |
| **LED 7 thanh** | Hiển thị nhanh số cân |
| **Màn hình LCD** | Hiển thị ngày giờ, khối lượng, mã thẻ, trạng thái, đơn vị |
| **Nút B1** | Đổi đơn vị kg, g, lbs |
| **PC (Máy trạm)** | Nhận kết quả, đặt giờ, lấy lịch sử |

- Các thành phần phần mềm và vai trò:

| Thành phần | Vai trò | Vị trí triển khai |
|---|---|---|
| **Firmware** | Toàn bộ logic đo, nhận dạng, hiển thị, giao tiếp | Trên **STM32** |
| **Lưu trữ lịch sử** | Lưu tối đa 8192 lần cân, không mất khi mất điện | Trên **STM32** (Flash, sector 23) |
| **Hercules** | Xem dữ liệu, gửi lệnh | Trên **PC** |
| **datgio.ps1** | Gửi giờ của máy tính xuống kit | Trên **PC** |

## ĐẶC TẢ HÀM

Các hàm nằm trong file [`Core/Src/app.c`](Core/Src/app.c). File `main.c` do CubeMX sinh ra, chỉ gọi `App_Init()` và `App_Loop()`.

**1. Các hàm đo khối lượng**

1.1. Hàm Hx711_Read()
```c
/*
  static int32_t Hx711_Read(void)

  . MỤC ĐÍCH: Đọc một mẫu ADC 24 bit từ HX711.

  . THAM SỐ:
      - Input: Không có
      - Output: int32_t - Giá trị ADC có dấu

  . HOẠT ĐỘNG/CHỨC NĂNG:
      - Phát 24 xung trên SCK, mỗi xung đọc một bit từ DT, bit cao trước.
      - Phát xung thứ 25 để chọn kênh A, hệ số khuếch đại 128.
      - Mở rộng dấu từ 24 bit thành 32 bit.
*/
```
1.2. Hàm Raw_To_Gram()
```c
/*
  static int32_t Raw_To_Gram(int32_t raw)

  . MỤC ĐÍCH: Đổi giá trị ADC thành khối lượng.

  . THAM SỐ:
      - Input: int32_t raw - Giá trị ADC
      - Output: int32_t - Khối lượng (gram)

  . HOẠT ĐỘNG/CHỨC NĂNG:
      gram = (raw - zero_raw) * 1000 / COUNTS_PER_KG
      Dùng số nguyên, trung gian 64 bit để không tràn.
*/
```
1.3. Hàm Scale_Poll()
```c
/*
  static int Scale_Poll(void)

  . MỤC ĐÍCH: Cập nhật khối lượng khi HX711 có mẫu mới, không chờ.

  . THAM SỐ:
      - Input: Không có
      - Output: int - 1 nếu có số đo mới, 0 nếu chưa

  . HOẠT ĐỘNG/CHỨC NĂNG:
      - DT còn ở mức cao (chưa có mẫu) thì thoát ngay.
      - Giữ 10 mẫu gần nhất, lấy trung bình để giảm nhiễu.
      - Mẫu lớn nhất và nhỏ nhất chênh nhau dưới 20 g thì coi là đứng yên.
*/
```

**2. Các hàm hiển thị và nút bấm**

2.1. Hàm Led_Scan()
```c
/*
  static void Led_Scan(void)

  . MỤC ĐÍCH: Quét hai LED 7 thanh.

  . THAM SỐ: Không có

  . HOẠT ĐỘNG/CHỨC NĂNG:
      - Được HAL_TIM_PeriodElapsedCallback() gọi mỗi 2 ms khi TIM6 ngắt.
      - Tắt cả hai LED, xuất mã đoạn, rồi bật LED của chữ số đang quét.
      - Hiện giá trị do Led_Show() tính sẵn, kèm dấu chấm nếu có số lẻ;
        quá 99 hiện "--".

  . NGUYÊN LÝ HOẠT ĐỘNG: Mỗi thời điểm chỉ một LED sáng nhưng chuyển đủ
      nhanh để mắt thấy cả hai cùng sáng.
*/
```
2.2. Hàm Format_Weight()
```c
/*
  static void Format_Weight(char *out, size_t n, int32_t g)

  . MỤC ĐÍCH: Tạo chuỗi khối lượng theo đơn vị đang chọn.

  . THAM SỐ:
      - Input: int32_t g - Khối lượng (gram); size_t n - Kích thước bộ đệm
      - Output: char *out - Chuỗi kết quả

  . HOẠT ĐỘNG/CHỨC NĂNG:
      - kg và lbs hiện hai số lẻ, g hiện số nguyên; số âm hiện là 0.
      - Chỉ quy đổi khi hiển thị, dữ liệu gốc luôn là gram.
*/
```
2.3. Hàm Lcd_Line()
```c
/*
  static void Lcd_Line(int row, const char *text, uint16_t color)

  . MỤC ĐÍCH: Ghi giá trị của một dòng trên LCD (ngày giờ, cân nặng,
      mã thẻ, trạng thái, đơn vị). Tiêu đề và nhãn do Lcd_Frame() vẽ một lần.

  . THAM SỐ:
      - Input: int row - Dòng (0-4); const char *text - Nội dung;
               uint16_t color - Màu chữ
      - Output: Không có (void)

  . HOẠT ĐỘNG/CHỨC NĂNG: So với nội dung cũ, chỉ vẽ lại khi có thay đổi
      để màn hình không nháy.
*/
```
2.4. Hàm HAL_GPIO_EXTI_Callback()
```c
/*
  void HAL_GPIO_EXTI_Callback(uint16_t pin)

  . MỤC ĐÍCH: Đổi đơn vị khi nhấn nút B1.

  . THAM SỐ:
      - Input: uint16_t pin - Chân gây ngắt
      - Output: Không có (void)

  . HOẠT ĐỘNG/CHỨC NĂNG: Bỏ qua các lần ngắt cách nhau dưới 200 ms để
      chống dội, sau đó chuyển sang đơn vị kế tiếp.
*/
```

2.5. Hàm Led_Show()
```c
/*
  static void Led_Show(int32_t g)

  . MỤC ĐÍCH: Đổi khối lượng thành giá trị hiện trên LED 7 thanh.

  . THAM SỐ:
      - Input: int32_t g - Khối lượng (gram)
      - Output: Không có (cập nhật led_kg, led_dp)

  . HOẠT ĐỘNG/CHỨC NĂNG: kg và lbs dưới 10 hiện một số lẻ, từ 10 làm tròn
      số nguyên. Đơn vị g hiện số nguyên, quá 99 hiện "--".
*/
```
2.6. Hàm Format_Diff()
```c
/*
  static void Format_Diff(char *out, size_t n, int32_t g)

  . MỤC ĐÍCH: Tạo chuỗi chênh lệch có dấu theo đơn vị đang chọn.

  . THAM SỐ:
      - Input: int32_t g - Chênh lệch (gram); size_t n - Kích thước bộ đệm
      - Output: char *out - Chuỗi kết quả

  . HOẠT ĐỘNG/CHỨC NĂNG: Thêm dấu + hoặc - vào kết quả của Format_Weight().
*/
```
2.7. Hàm Lcd_Text()
```c
/*
  static void Lcd_Text(int x, int y, int w, const char *text, const uint8_t *font,
                       uint16_t color, uint16_t bg)

  . MỤC ĐÍCH: Vẽ một chuỗi trong ô rộng w trên LCD.

  . THAM SỐ:
      - Input: int x, y, w - Vị trí và bề rộng ô; text, font; color, bg - Màu chữ, nền
      - Output: Không có (void)

  . HOẠT ĐỘNG/CHỨC NĂNG: Dựng từng hàng điểm ảnh gồm cả nền và chữ rồi
      gửi một lần qua SPI5 nên màn hình không nháy.
*/
```
2.8. Hàm Lcd_Frame()
```c
/*
  static void Lcd_Frame(void)

  . MỤC ĐÍCH: Vẽ phần cố định của màn hình.

  . THAM SỐ:
      - Input: Không có
      - Output: Không có (void)

  . HOẠT ĐỘNG/CHỨC NĂNG: Vẽ thanh tiêu đề, nhãn của từng dòng và đường
      kẻ, chỉ một lần khi khởi động.
*/
```

**3. Hàm đọc thẻ RFID**

3.1. Hàm Card_Poll()
```c
/*
  static int Card_Poll(void)

  . MỤC ĐÍCH: Kiểm tra thẻ RFID.

  . THAM SỐ:
      - Input: Không có
      - Output: int - 1 nếu vừa đọc được thẻ, 0 nếu không

  . HOẠT ĐỘNG/CHỨC NĂNG:
      - Gọi TM_MFRC522_Check() mỗi 100 ms.
      - Đọc được thì lưu mã 4 byte, cho thẻ hiệu lực 30 giây.
      - Nghỉ 2 giây để không đọc lặp.
*/
```

**4. Các hàm lưu trữ**

4.1. Hàm History_Init()
```c
/*
  static void History_Init(void)

  . MỤC ĐÍCH: Chuẩn bị vùng lưu lịch sử khi khởi động.

  . THAM SỐ: Không có

  . HOẠT ĐỘNG/CHỨC NĂNG: Xóa sector nếu đang chứa dữ liệu lạ, sau đó đếm
      số bản ghi đã có.
*/
```
4.2. Hàm History_Add()
```c
/*
  static int History_Add(const Record *r)

  . MỤC ĐÍCH: Ghi thêm một lần cân vào Flash.

  . THAM SỐ:
      - Input: const Record *r - Bản ghi cần lưu
      - Output: int - 1 nếu thành công, 0 nếu lỗi hoặc đã đầy

  . HOẠT ĐỘNG/CHỨC NĂNG: Ghi nối tiếp, không sửa bản ghi cũ. Trường magic
      nằm ở từ ghi cuối, nên bản ghi dở do mất điện sẽ bị bỏ qua.
*/
```
4.3. Hàm History_Last()
```c
/*
  static const Record *History_Last(const uint8_t *uid)

  . MỤC ĐÍCH: Tìm lần cân gần nhất của một thẻ.

  . THAM SỐ:
      - Input: const uint8_t *uid - Mã thẻ 4 byte
      - Output: Con trỏ tới bản ghi, NULL nếu chưa có

  . HOẠT ĐỘNG/CHỨC NĂNG: Duyệt từ bản ghi mới nhất về cũ nhất.
*/
```
4.4. Hàm Save_Weighing()
```c
/*
  static void Save_Weighing(char *status, size_t n)

  . MỤC ĐÍCH: Lưu lần cân hiện tại và so với lần trước của cùng thẻ.

  . THAM SỐ:
      - Input: size_t n - Kích thước bộ đệm
      - Output: char *status - Thông báo hiện trên LCD

  . HOẠT ĐỘNG/CHỨC NĂNG: Tạo bản ghi, tìm lần cân trước, ghi vào Flash,
      gửi về PC. Chênh lệch hiện theo đơn vị đang chọn, đổi theo khi nhấn B1.
*/
```

4.5. Hàm History_Erase()
```c
/*
  static int History_Erase(void)

  . MỤC ĐÍCH: Xóa toàn bộ lịch sử cân.

  . THAM SỐ:
      - Input: Không có
      - Output: int - 1 nếu thành công, 0 nếu lỗi

  . HOẠT ĐỘNG/CHỨC NĂNG: Xóa sector 23 và đặt lại số bản ghi về 0. Dùng
      cho lệnh DEL và History_Init().
*/
```

**5. Các hàm thời gian và UART**

5.1. Hàm Now()
```c
/*
  static void Now(Record *r)

  . MỤC ĐÍCH: Lấy ngày giờ hiện tại từ RTC.

  . THAM SỐ:
      - Input: Không có
      - Output: Record *r - Bản ghi nhận ngày giờ

  . HOẠT ĐỘNG/CHỨC NĂNG: Đọc giờ trước, ngày sau theo yêu cầu của RTC.
*/
```
5.2. Hàm Set_Time()
```c
/*
  static void Set_Time(const char *s)

  . MỤC ĐÍCH: Đặt ngày giờ cho RTC.

  . THAM SỐ:
      - Input: const char *s - 12 chữ số yyMMddHHmmss
      - Output: Không có (void)

  . HOẠT ĐỘNG/CHỨC NĂNG: Kiểm tra dữ liệu, ghi vào RTC, rồi đánh dấu vào
      thanh ghi backup (RTC_BKP_DR0 = 0x32F2) để khi RESET không bị đặt lại giờ mặc định.
*/
```
5.3. Hàm Lsi_Calibrate()
```c
/*
  static void Lsi_Calibrate(uint32_t tolerance)

  . MỤC ĐÍCH: Giảm sai số đồng hồ khi RTC chạy bằng LSI.

  . THAM SỐ:
      - Input: uint32_t tolerance - Độ lệch bộ chia được bỏ qua
      - Output: Không có (void)

  . HOẠT ĐỘNG/CHỨC NĂNG:
      - Lsi_Measure() dùng TIM5 kênh 4 đo 8000 chu kỳ LSI để tính tần số.
      - Đặt bộ chia sao cho 1 giây = 2 * (sync + 1) chu kỳ LSI.
      - Bỏ qua nếu RTC đã dùng thạch anh LSE.
*/
```
5.4. Hàm Command_Poll()
```c
/*
  static void Command_Poll(void)

  . MỤC ĐÍCH: Xử lý lệnh từ PC.

  . THAM SỐ: Không có

  . HOẠT ĐỘNG/CHỨC NĂNG: Ký tự được nhận bằng ngắt USART1. Khi đủ một dòng:
      lệnh T đặt giờ, lệnh H xuất lịch sử dạng CSV,
      lệnh DEL xóa toàn bộ lịch sử.
*/
```

5.5. Hàm Pc_Log()
```c
/*
  static void Pc_Log(const char *text)

  . MỤC ĐÍCH: Gửi một dòng log kèm ngày giờ về PC.

  . THAM SỐ:
      - Input: const char *text - Nội dung
      - Output: Không có (void)

  . HOẠT ĐỘNG/CHỨC NĂNG: Gửi "ngày giờ | nội dung". Chèn dòng trống khi
      không còn thẻ hiệu lực, để mỗi lần quét thẻ thành một cụm.
*/
```
5.6. Hàm Pc_Weight()
```c
/*
  static void Pc_Weight(int force)

  . MỤC ĐÍCH: Gửi số cân và trạng thái thẻ về PC.

  . THAM SỐ:
      - Input: int force - 1 để gửi ngay
      - Output: Không có (void)

  . HOẠT ĐỘNG/CHỨC NĂNG: Chỉ gửi khi cân đứng yên và lệch từ 20 g so với
      lần gửi trước, hoặc khi force = 1 (đổi đơn vị, thẻ hết giờ).
*/
```
5.7. Hàm Pc_Saved()
```c
/*
  static void Pc_Saved(const Record *r, const Record *prev)

  . MỤC ĐÍCH: Báo lần cân vừa lưu và so với lần trước.

  . THAM SỐ:
      - Input: const Record *r - Bản ghi mới; const Record *prev - Bản ghi trước, có thể NULL
      - Output: Không có (void)

  . HOẠT ĐỘNG/CHỨC NĂNG: Gửi khối lượng, lần trước, thời điểm và chênh
      lệch theo đơn vị đang chọn.
*/
```

**6. Struct dữ liệu**
```c
typedef struct {
  uint8_t  uid[4];                  // Mã thẻ RFID
  int32_t  grams;                   // Khối lượng (gram)
  uint8_t  year, month, day, hour;  // Thời điểm cân
  uint8_t  min, sec;
  uint16_t magic;                   // 0xCA4D: bản ghi hợp lệ
} Record;                           // Đúng 16 byte
```

**7. Các hằng số hiệu chuẩn**
```c
#define COUNTS_PER_KG  -103920   // Số đơn vị ADC ứng với 1 kg
#define N_SAMPLES      10        // Số mẫu lấy trung bình
#define STABLE_G       20        // Ngưỡng coi là đứng yên (gram)
#define MIN_PERSON_G   100       // Dưới mức này coi như cân trống (gram)
```
Cách hiệu chuẩn: `COUNTS_PER_KG = (R1 − R0) / M`. Nhóm đo được `R0 ≈ −224900` khi cân trống và `R1 ≈ −250880` với vật `M = 0,25 kg`. Dấu âm do chiều đấu dây của Loadcell. Mốc 0 (`zero_raw`) được lấy tự động mỗi lần bật nguồn.

**8. Logic chính của chương trình**

`App_Init()` khởi động các ngoại vi và lấy mốc 0 khi cân trống. Sau đó `App_Loop()` được gọi liên tục, không dùng lệnh chờ:

1. Xử lý lệnh từ PC nếu có.
2. Kiểm tra thẻ RFID. Có thẻ thì mời đặt tải trong 30 giây.
3. Đọc mẫu mới từ HX711, tính khối lượng, cập nhật LED.
4. Nếu thẻ còn hiệu lực, khối lượng từ 100 g trở lên và cân đứng yên:
   - Thẻ đã có lịch sử: lưu bản ghi mới, hiện chênh lệch so với lần trước.
   - Thẻ chưa có lịch sử: lưu bản ghi đầu tiên.
5. Quá 30 giây mà chưa cân thì hủy thẻ, không lưu.
6. Mỗi 0,5 giây cập nhật LCD. PC nhận dữ liệu khi quét thẻ, khi lưu và khi số cân thay đổi.

Khi không quét thẻ, cân vẫn hiển thị khối lượng nhưng không lưu.

**9. Kết luận**

Hệ thống đo, hiển thị, định danh, lưu trữ và gửi dữ liệu được ghép trong một chương trình không chặn. Các điểm còn hạn chế:

- **Chưa có pin VBAT:** kit không gắn sẵn thạch anh X2 (32,768 kHz) và VBAT nối thẳng vào VDD qua R52, nên giờ mất khi rút điện và phải đặt lại. Hướng khắc phục: hàn X2 cùng C23, C24, R53, R54; tháo R52 và cấp pin CR2032 vào VBAT; chuyển RTC sang LSE.
- **Chưa cân được người:** do Loadcell nhỏ. Thay Loadcell đủ tải thì cần hiệu chuẩn lại và chỉnh `STABLE_G`, `MIN_PERSON_G`.
- **Bộ nhớ lịch sử:** tối đa 8192 lần cân. Đầy thì LCD báo `LOI: bo nho day` và ngừng lưu; gửi `H` để sao lưu rồi `DEL` để xóa.
- **Chưa dùng cảm ứng:** đề yêu cầu màn hình touch, hiện LCD chỉ dùng để hiển thị; đổi đơn vị bằng nút B1.
- **LED chỉ có hai chữ số:** giá trị quá 99 hiện `--`.

### KẾT QUẢ

- Video demo: [xem trên Google Photos](https://photos.app.goo.gl/ubjzYdtwgQ1GvZ5G7)
- Hiển thị cân nặng trên LED 7 thanh (`1.4` lbs, khớp với `1.44 lbs` trên LCD):

  <img src="images/led.jpg" width="700" alt="Toàn mạch: LCD hiện 1.44 lbs, LED 7 thanh hiện 1.4">

- Gửi dữ liệu cân nặng về máy tính, hiển thị trên Hercules:

  Khi không có thẻ (ba đơn vị kg, g, lbs):

  ![Khi không có thẻ (ba đơn vị kg, g, lbs)](images/uart-no-card.png)

  Khi quét thẻ lần đầu (sau khi xóa lịch sử bằng lệnh `DEL`):

  ![Khi quét thẻ lần đầu (sau khi xóa lịch sử bằng lệnh DEL)](images/uart-first.png)

  Khi quét thẻ đã có lịch sử (so sánh):

  ![Khi quét thẻ đã có lịch sử (so sánh)](images/uart-compare.png)

  Lịch sử cân bằng lệnh `H`:

  ![Lịch sử cân bằng lệnh H](images/uart-history.png)

- Sai số đo: 

| Vật | Khối lượng thật (kg) | Lần 1 | Lần 2 | Lần 3 | Sai số trung bình (kg) |
|--|--:|--:|--:|--:|--:|
| Bình chứa ít nước | 0.65 | 0.65 | 0.65 | 0.65 | 0.00 |
| Cốc nước rỗng | 0.35 | 0.34 | 0.34 | 0.34 | 0.01 |
| Lõi nồi cơm điện | 0.85 | 0.85 | 0.85 | 0.85 | 0.00 |
