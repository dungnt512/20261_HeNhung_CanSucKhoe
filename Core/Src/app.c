#include "main.h"
#include "app.h"
#include "ILI9341_STM32_Driver.h"
#include "ILI9341_GFX.h"
#include "tm_stm32f4_mfrc522.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern UART_HandleTypeDef huart1;
extern TIM_HandleTypeDef htim6;
extern RTC_HandleTypeDef hrtc;

static void Pc_Print(const char *s)
{
  HAL_UART_Transmit(&huart1, (uint8_t *)s, strlen(s), 200);
}

static volatile int led_kg;
static volatile int led_dp;      
static void Led_Scan(void)
{
  static const uint8_t seg[10] = {0x3F,0x06,0x5B,0x4F,0x66,0x6D,0x7D,0x07,0x7F,0x6F};
  static uint8_t tens;
  int v = led_kg;
  uint8_t m;

  tens ^= 1;
  // if (v > 99)              m = 0x40;            
  // else if (tens && v < 10) m = 0;               
  // else                     m = seg[tens ? v / 10 : v % 10];
  if (v > 99)                         m = 0x40;
  else if (tens && v < 10 && !led_dp) m = 0;
  else                                m = seg[tens ? v / 10 : v % 10];
  if (tens && led_dp)                 m |= 0x80;   // dau cham

  GPIOG->BSRR = (uint32_t)(GPIO_PIN_2 | GPIO_PIN_3) << 16;   // turn off both
  GPIOE->BSRR = 0xFF000000u | ((uint32_t)m << 8);            // PE8..PE15 = a..dp
  GPIOG->BSRR = tens ? GPIO_PIN_3 : GPIO_PIN_2;
}

void HAL_TIM_PeriodElapsedCallback(TIM_HandleTypeDef *htim)
{
  if (htim->Instance == TIM6) Led_Scan();
}


// HX711
#define COUNTS_PER_KG  -103920
#define N_SAMPLES      10        // 1 giay o toc do 10 mau/giay
#define STABLE_G       20        // dao dong duoi 20 g trong 1 giay = dung yen
#define MIN_PERSON_G   100       // duoi 100 g coi nhu can trong

static int32_t sample[N_SAMPLES], zero_raw, raw_avg, weight_g;
static int n_sample, stable;

static void Delay_1us(void)
{
  uint32_t t = DWT->CYCCNT;
  while (DWT->CYCCNT - t < 180) {}              // 180 MHz
}

static int32_t Hx711_Read(void)
{
  uint32_t v = 0;
  for (int i = 0; i < 25; i++) {
    HAL_GPIO_WritePin(GPIOE, GPIO_PIN_0, GPIO_PIN_SET);
    Delay_1us();
    if (i < 24) v = (v << 1) | HAL_GPIO_ReadPin(GPIOE, GPIO_PIN_1);
    HAL_GPIO_WritePin(GPIOE, GPIO_PIN_0, GPIO_PIN_RESET);
    Delay_1us();
  }
  return (int32_t)(v << 8) >> 8;                // mo rong dau 24 bit -> 32 bit
}

static int32_t Raw_To_Gram(int32_t raw)
{
  return (int32_t)((int64_t)(raw - zero_raw) * 1000 / COUNTS_PER_KG);
}

// Tra ve 1 khi vua co mau moi. Khong cho doi.
static int Scale_Poll(void)
{
  if (HAL_GPIO_ReadPin(GPIOE, GPIO_PIN_1) == GPIO_PIN_SET) return 0;
  sample[n_sample++ % N_SAMPLES] = Hx711_Read();
  if (n_sample < N_SAMPLES) return 0;           // chua du mau
  if (n_sample == 2 * N_SAMPLES) n_sample = N_SAMPLES;

  int64_t sum = 0;
  int32_t lo = sample[0], hi = sample[0];
  for (int i = 0; i < N_SAMPLES; i++) {
    sum += sample[i];
    if (sample[i] < lo) lo = sample[i];
    if (sample[i] > hi) hi = sample[i];
  }
  raw_avg  = (int32_t)(sum / N_SAMPLES);
  weight_g = Raw_To_Gram(raw_avg);
  stable   = abs(Raw_To_Gram(hi) - Raw_To_Gram(lo)) < STABLE_G;
  return 1;
}

// LCD
typedef enum { U_KG, U_G, U_LBS, U_COUNT } Unit;
static volatile Unit unit;

void HAL_GPIO_EXTI_Callback(uint16_t pin)
{
  static uint32_t last;
  if (pin != GPIO_PIN_0 || HAL_GetTick() - last < 200) return;   // chong doi nut
  last = HAL_GetTick();
  unit = (unit + 1) % U_COUNT;
}

static void Format_Weight(char *out, size_t n, int32_t g)
{
  if (g < 0) g = 0;
  long c;
  switch (unit) {
    case U_KG:  c = (g + 5) / 10;
                snprintf(out, n, "%ld.%02ld kg", c / 100, c % 100);  break;
    case U_G:   snprintf(out, n, "%ld g", (long)g);                  break;
    default:    c = (long)(((int64_t)g * 10000000 + 22679619) / 45359237);
                snprintf(out, n, "%ld.%02ld lbs", c / 100, c % 100); break;
  }
}

#define LCD_LABEL_X   10         // cot nhan
#define LCD_VALUE_X   122        // cot gia tri, moi dong thang hang tai day
#define LCD_VALUE_W   192

static int Lcd_Text_Width(const char *t, const uint8_t *font)
{
  int w = 0;
  for (; *t; t++) w += font[4 + (*t - ' ') * font[0]] + 2;   // 2 cot trong giua hai chu
  return w;
}

// Ve chu trong o rong w (so chan, toi da 320). Gui ca nen lan chu mot luot nen khong nhay
static void Lcd_Text(int x, int y, int w, const char *text, const uint8_t *font,
                     uint16_t color, uint16_t bg)
{
  static uint8_t line[2 * ILI9341_SCREEN_WIDTH];
  int height = font[2], bytes = font[3];

  ILI9341_SetAddress(x, y, x + w - 1, y + height - 1);
  for (int row = 0; row < height; row++) {
    for (int i = 0; i < w; i++) { line[2 * i] = bg >> 8; line[2 * i + 1] = bg; }
    int px = 0;
    for (const char *t = text; *t; t++) {
      const uint8_t *glyph = &font[4 + (*t - ' ') * font[0]];   // [0] = be rong, sau do la tung cot
      for (int c = 0; c < glyph[0] && px + c < w; c++)
        if (glyph[1 + c * bytes + row / 8] & (1 << (row % 8))) {
          line[2 * (px + c)] = color >> 8;
          line[2 * (px + c) + 1] = color;
        }
      px += glyph[0] + 2;
    }
    ILI9341_WriteBuffer(line, 2 * w);
  }
}

// Cac dong: 0 ngay, 1 gio, 2 can nang, 3 ma the, 4 trang thai, 5 nut B1
#define LCD_ROWS      6
#define LCD_ROW_BIG   2          // dong so can, dung chu lon
static const uint8_t lcd_y[LCD_ROWS] = { 38, 63, 88, 138, 166, 204 };

// Phan co dinh: tieu de va nhan cua tung dong, chi ve mot lan
static void Lcd_Frame(void)
{
  static const char *const label[LCD_ROWS] = { "Ngay:", "Gio:", "Can nang:", "Ma the:", "Trang thai:", "Nut B1:" };
  static const char title[] = "CAN SUC KHOE";

  ILI9341_FillScreen(WHITE);
  ILI9341_DrawRectangle(0, 0, ILI9341_SCREEN_WIDTH, 30, NAVY);
  int w = (Lcd_Text_Width(title, FONT_BOLD) + 1) & ~1;
  Lcd_Text((ILI9341_SCREEN_WIDTH - w) / 2, 5, w, title, FONT_BOLD, WHITE, NAVY);
  for (int i = 0; i < LCD_ROWS; i++) {
    int y = lcd_y[i] + (i == LCD_ROW_BIG ? 14 : 0);        // so can cao hon: ha nhan xuong cho ngang chan chu so
    Lcd_Text(LCD_LABEL_X, y, LCD_VALUE_X - LCD_LABEL_X, label[i], FONT_BOLD, BLACK, WHITE);
  }
  ILI9341_DrawRectangle(LCD_LABEL_X, 194, ILI9341_SCREEN_WIDTH - 2 * LCD_LABEL_X, 2, LIGHTGREY);
}

// Ghi gia tri cua mot dong, chi ve lai khi noi dung thay doi
static void Lcd_Line(int row, const char *text, uint16_t color)
{
  static char old[LCD_ROWS][40];
  if (strcmp(old[row], text) == 0) return;
  snprintf(old[row], sizeof old[row], "%s", text);
  Lcd_Text(LCD_VALUE_X, lcd_y[row], LCD_VALUE_W, text, row == LCD_ROW_BIG ? FONT_BIG : FONT_BOLD, color, WHITE);
}

// RFID
// app.c
static uint8_t  card[4];
static uint32_t card_until;      // the con hieu luc den thoi diem nay
static int      card_active;

static int Card_Poll(void)
{
  static uint32_t next;
  uint8_t id[16];
  if ((int32_t)(HAL_GetTick() - next) < 0) return 0;
  next = HAL_GetTick() + 100;
  if (TM_MFRC522_Check(id) != MI_OK) return 0;
  next = HAL_GetTick() + 2000;                  // chong doc lap
  memcpy(card, id, 4);
  card_until  = HAL_GetTick() + 30000;          // 30 giay de buoc len can
  card_active = 1;
  return 1;
}

// RTC
// app.c
typedef struct {
  uint8_t  uid[4];
  int32_t  grams;
  uint8_t  year, month, day, hour;
  uint8_t  min, sec;
  uint16_t magic;
} Record;                                       // dung 16 byte

#define REC_MAGIC  0xCA4D
#define REC_MAX    (128 * 1024 / sizeof(Record))   // 8192 lan can
#define HISTORY    ((const Record *)0x081E0000)    // sector 23
static uint32_t rec_count;

static int Rec_Blank(const Record *r)
{
  uint32_t w[4];
  memcpy(w, r, sizeof w);
  return (w[0] & w[1] & w[2] & w[3]) == 0xFFFFFFFFu;
}

static void History_Init(void)
{
  // Lan dau dung chip: sector chua du lieu la thi xoa mot lan
  if (!Rec_Blank(&HISTORY[0]) && HISTORY[0].magic != REC_MAGIC && Rec_Blank(&HISTORY[1]) == 0
      && HISTORY[1].magic != REC_MAGIC) {
    FLASH_EraseInitTypeDef e = { .TypeErase = FLASH_TYPEERASE_SECTORS, .Sector = FLASH_SECTOR_23,
                                 .NbSectors = 1, .VoltageRange = FLASH_VOLTAGE_RANGE_3 };
    uint32_t err;
    HAL_FLASH_Unlock();
    HAL_FLASHEx_Erase(&e, &err);
    HAL_FLASH_Lock();
  }
  while (rec_count < REC_MAX && !Rec_Blank(&HISTORY[rec_count])) rec_count++;
}

static const Record *History_Last(const uint8_t *uid)
{
  for (uint32_t i = rec_count; i-- > 0; )
    if (HISTORY[i].magic == REC_MAGIC && memcmp(HISTORY[i].uid, uid, 4) == 0) return &HISTORY[i];
  return NULL;
}

// shortcut: day 8192 ban ghi thi ngung luu, can them lenh xoa neu dung lau dai
static int History_Add(const Record *r)
{
  if (rec_count >= REC_MAX) return 0;
  uint32_t w[4];
  memcpy(w, r, sizeof w);
  uint32_t addr = (uint32_t)(uintptr_t)&HISTORY[rec_count];
  int ok = 1;
  HAL_FLASH_Unlock();
  for (int i = 0; i < 4 && ok; i++)
    ok = HAL_FLASH_Program(FLASH_TYPEPROGRAM_WORD, addr + 4 * i, w[i]) == HAL_OK;
  HAL_FLASH_Lock();
  while (rec_count < REC_MAX && !Rec_Blank(&HISTORY[rec_count])) rec_count++;
  return ok;
}

static void Now(Record *r)
{
  RTC_TimeTypeDef t;
  RTC_DateTypeDef d;
  HAL_RTC_GetTime(&hrtc, &t, RTC_FORMAT_BIN);
  HAL_RTC_GetDate(&hrtc, &d, RTC_FORMAT_BIN);   // bat buoc doc Date sau Time
  r->year = d.Year; r->month = d.Month; r->day = d.Date;
  r->hour = t.Hours; r->min = t.Minutes; r->sec = t.Seconds;
}

static void Pc_Record(const Record *r)
{
  char s[80];
  snprintf(s, sizeof s, "20%02d-%02d-%02d %02d:%02d:%02d,%02X%02X%02X%02X,%ld\r\n",
           r->year, r->month, r->day, r->hour, r->min, r->sec,
           r->uid[0], r->uid[1], r->uid[2], r->uid[3], (long)r->grams);
  Pc_Print(s);
}

// app.c
static uint8_t rx_byte;
static char    rx_line[20];
static volatile int rx_len, rx_ready;

void HAL_UART_RxCpltCallback(UART_HandleTypeDef *h)
{
  if (!rx_ready) {
    if (rx_byte == '\r') { rx_line[rx_len] = 0; rx_ready = 1; }
    else if (rx_byte != '\n' && rx_len < (int)sizeof rx_line - 1) rx_line[rx_len++] = rx_byte;
  }
  HAL_UART_Receive_IT(h, &rx_byte, 1);
}

void HAL_UART_ErrorCallback(UART_HandleTypeDef *h)
{
  HAL_UART_Receive_IT(h, &rx_byte, 1);          // loi duong truyen: nhan tiep
}

static void Set_Time(const char *s)
{
  int v[6];
  if (strlen(s) != 12 || strspn(s, "0123456789") != 12) { Pc_Print("Sai dang: TyyMMddHHmmss\r\n"); return; }
  for (int i = 0; i < 6; i++) v[i] = (s[2 * i] - '0') * 10 + s[2 * i + 1] - '0';
  if (v[1] < 1 || v[1] > 12 || v[2] < 1 || v[2] > 31 || v[3] > 23 || v[4] > 59 || v[5] > 59) {
    Pc_Print("Ngay gio khong hop le\r\n");
    return;
  }
  RTC_TimeTypeDef t = { .Hours = v[3], .Minutes = v[4], .Seconds = v[5] };
  RTC_DateTypeDef d = { .Year = v[0], .Month = v[1], .Date = v[2], .WeekDay = RTC_WEEKDAY_MONDAY };
  if (HAL_RTC_SetTime(&hrtc, &t, RTC_FORMAT_BIN) != HAL_OK ||
      HAL_RTC_SetDate(&hrtc, &d, RTC_FORMAT_BIN) != HAL_OK) { Pc_Print("Loi RTC\r\n"); return; }
  HAL_RTCEx_BKUPWrite(&hrtc, RTC_BKP_DR0, 0x32F2);   // danh dau: gio da duoc dat
  Pc_Print("Da dat gio\r\n");
}

static void Command_Poll(void)
{
  if (!rx_ready) return;
  if (rx_line[0] == 'T') Set_Time(rx_line + 1);
  else if (rx_line[0] == 'H') {
    Pc_Print("time,uid,grams\r\n");
    for (uint32_t i = 0; i < rec_count; i++)
      if (HISTORY[i].magic == REC_MAGIC) Pc_Record(&HISTORY[i]);
  }
  else Pc_Print("Lenh: TyyMMddHHmmss | H\r\n");
  rx_len = 0;
  rx_ready = 0;
}

// void App_Init(void)
// {
//   Pc_Print("hello\r\n");
// }

// void App_Loop(void)
// {
// }

// void App_Init(void)
// {

//   // led_kg = 84;
//   // HAL_TIM_Base_Start_IT(&htim6);

//   CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;   // cho Delay_1us
//   DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;
//   Pc_Print("Chang 3: de trong can\r\n");
//   int rounds = 0;
//   while (rounds < 20) if (Scale_Poll()) rounds++;   // dung o day neu HX711 khong phan hoi
//   zero_raw = raw_avg;
//   ILI9341_Init();
//   ILI9341_SetRotation(SCREEN_HORIZONTAL_1);
//   ILI9341_FillScreen(WHITE);
//   TM_MFRC522_Init();
//   char s[40];
//   snprintf(s, sizeof s, "RC522 version: %02X\r\n", TM_MFRC522_ReadRegister(0x37));
//   Pc_Print(s);
//   History_Init();
//   HAL_UART_Receive_IT(&huart1, &rx_byte, 1);
  
// }

// void App_Loop(void)
// {
//   // static uint32_t next;
//   // char s[48];
//   // Scale_Poll();
//   // if (HAL_GetTick() < next) return;
//   // next = HAL_GetTick() + 500;
//   // snprintf(s, sizeof s, "# %ld g raw=%ld\r\n", (long)weight_g, (long)raw_avg);
//   // Pc_Print(s);
//   static uint32_t next;
//   char w[20];
//   Command_Poll();
//   Scale_Poll();
//   if (Card_Poll()) {
//     char t[40];
//     snprintf(t, sizeof t, "The: %02X%02X%02X%02X\r\n", card[0], card[1], card[2], card[3]);
//     Pc_Print(t);
//     Lcd_Line(2, t + 0, BLACK);
//     Record r = { .grams = weight_g, .magic = REC_MAGIC };
//     memcpy(r.uid, card, 4);
//     Now(&r);
//     if (History_Add(&r)) Pc_Record(&r);
//     else Pc_Print("LOI: khong luu duoc\r\n");
//   }
//   if (HAL_GetTick() < next) return;
//   next = HAL_GetTick() + 200;
//   Format_Weight(w, sizeof w, weight_g);
//   Lcd_Line(1, w, RED);
// }

// app.c
static void Save_Weighing(char *status, size_t n)
{
  Record r = { .grams = weight_g, .magic = REC_MAGIC };
  memcpy(r.uid, card, 4);
  Now(&r);
  const Record *prev = History_Last(card);      // tim truoc khi ghi ban moi
  long diff = prev ? (long)(r.grams - prev->grams) : 0;

  card_active = 0;
  if (!History_Add(&r)) { snprintf(status, n, "LOI: khong luu duoc"); return; }
  Pc_Record(&r);
  if (prev) snprintf(status, n, "Da luu (%+ld g)", diff);
  else      snprintf(status, n, "Da luu lan dau");
}

void App_Init(void)
{
  CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;    // bat bo dem chu ky cho Delay_1us
  DWT->CYCCNT = 0;
  DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;

  HAL_TIM_Base_Start_IT(&htim6);
  HAL_UART_Receive_IT(&huart1, &rx_byte, 1);
  History_Init();
  TM_MFRC522_Init();
  ILI9341_Init();
  ILI9341_SetRotation(SCREEN_HORIZONTAL_2);
  Lcd_Frame();

  // Lay moc 0: mat can phai trong. Bo 1 giay dau cho HX711 on dinh.
  Lcd_Line(4, "Dang lay moc 0...", BLUE);
  uint32_t start = HAL_GetTick();
  int rounds = 0;
  while (rounds < 2 * N_SAMPLES) {
    if (Scale_Poll()) rounds++;
    if (HAL_GetTick() - start > 8000) {
      Lcd_Line(4, "LOI: mat HX711", RED);
      Pc_Print("Loi: kiem tra day HX711\r\n");
      start = HAL_GetTick();
    }
  }
  zero_raw = raw_avg;
}

void App_Loop(void)
{
  static char status[40] = "Moi quet the";
  static uint32_t next_show;
  char s[40], w[20];

  Command_Poll();
  if (Card_Poll()) snprintf(status, sizeof status, "Moi buoc len can");

  if (Scale_Poll()) {
    // led_kg = weight_g > 0 ? (weight_g + 500) / 1000 : 0;
    // int32_t g = weight_g > 0 ? weight_g : 0;
    // led_dp = g < 9950;
    // led_kg = led_dp ? (g + 50) / 100 : (g + 500) / 1000;

    int32_t g = weight_g > 0 ? weight_g : 0;
    if (unit == U_G) {                  
      led_dp = 0;
      led_kg = g;
    } else {
      int32_t v10 = unit == U_KG ? (g + 50) / 100
                  : (int32_t)(((int64_t)g * 1000000 + 22679618) / 45359237);
      led_dp = v10 < 100;
      led_kg = led_dp ? v10 : (v10 + 5) / 10;
    }
    if (card_active && stable && weight_g >= MIN_PERSON_G) Save_Weighing(status, sizeof status);
  }
  if (card_active && (int32_t)(HAL_GetTick() - card_until) > 0) {
    card_active = 0;
    snprintf(status, sizeof status, "Het gio, quet lai");
  }

  if ((int32_t)(HAL_GetTick() - next_show) < 0) return;
  next_show = HAL_GetTick() + 500;

  Record now;
  Now(&now);
  snprintf(s, sizeof s, "%02d/%02d/20%02d", now.day, now.month, now.year);
  Lcd_Line(0, s, BLACK);
  snprintf(s, sizeof s, "%02d:%02d:%02d", now.hour, now.min, now.sec);
  Lcd_Line(1, s, BLACK);
  Format_Weight(w, sizeof w, weight_g);
  Lcd_Line(2, w, RED);
  static const uint8_t no_card[4];
  if (memcmp(card, no_card, 4) == 0) snprintf(s, sizeof s, "Chua quet");
  else snprintf(s, sizeof s, "%02X%02X%02X%02X", card[0], card[1], card[2], card[3]);
  Lcd_Line(3, s, BLACK);
  Lcd_Line(4, status, strncmp(status, "LOI", 3) == 0 ? RED : BLUE);
  Lcd_Line(5, "Doi kg / g / lbs", BLACK);

  snprintf(s, sizeof s, "# %s raw=%ld\r\n", w, (long)raw_avg);
  Pc_Print(s);                                  // dong bat dau bang # la so do truc tiep
}
