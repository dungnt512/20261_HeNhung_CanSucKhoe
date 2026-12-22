/**
  * @file   app.c
  * @brief  Smart scale application: HX711 load cell, RC522 card reader,
  *         ILI9341 LCD, 7-segment LEDs, flash history, RTC and UART log.
  */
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

/* UART output ----------------------------------------------------------- */

static void Pc_Print(const char *s)
{
  HAL_UART_Transmit(&huart1, (uint8_t *)s, strlen(s), 200);
}

/* 7-segment LEDs -------------------------------------------------------- */

static volatile int led_kg;
static volatile int led_dp;                        /* 1: show the decimal point */

/**
  * @brief  Drive one of the two digits, called every 2 ms by TIM6.
  */
static void Led_Scan(void)
{
  static const uint8_t seg[10] = {0x3F,0x06,0x5B,0x4F,0x66,0x6D,0x7D,0x07,0x7F,0x6F};
  static uint8_t tens;
  int v = led_kg;
  uint8_t m;

  tens ^= 1;
  if (v > 99)                         m = 0x40;
  else if (tens && v < 10 && !led_dp) m = 0;
  else                                m = seg[tens ? v / 10 : v % 10];
  if (tens && led_dp)                 m |= 0x80;   /* decimal point */

  GPIOG->BSRR = (uint32_t)(GPIO_PIN_2 | GPIO_PIN_3) << 16; /* both digits off */
  GPIOE->BSRR = 0xFF000000u | ((uint32_t)m << 8);  /* PE8..PE15 = segments a..dp */
  GPIOG->BSRR = tens ? GPIO_PIN_3 : GPIO_PIN_2;
}

void HAL_TIM_PeriodElapsedCallback(TIM_HandleTypeDef *htim)
{
  if (htim->Instance == TIM6) Led_Scan();
}

/* HX711 load cell ------------------------------------------------------- */

#define COUNTS_PER_KG  -103920                     /* ADC counts per kilogram (calibrated) */
#define N_SAMPLES      10                          /* moving average window, 1 s at 10 SPS */
#define STABLE_G       20                          /* max spread in grams to count as stable */
#define MIN_PERSON_G   100                         /* lighter loads are not saved */

static int32_t sample[N_SAMPLES], zero_raw, raw_avg, weight_g;
static int n_sample, stable;

static void Delay_1us(void)
{
  uint32_t t = DWT->CYCCNT;
  while (DWT->CYCCNT - t < 180) {}                 /* 180 cycles at 180 MHz */
}

/**
  * @brief  Clock out one 24-bit sample; the 25th pulse keeps channel A, gain 128.
  */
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
  return (int32_t)(v << 8) >> 8;                   /* sign-extend 24 to 32 bits */
}

static int32_t Raw_To_Gram(int32_t raw)
{
  return (int32_t)((int64_t)(raw - zero_raw) * 1000 / COUNTS_PER_KG);
}

/**
  * @brief  Read a sample if one is ready and update weight and stability.
  * @retval 1 when a new weight is available, 0 otherwise (never blocks).
  */
static int Scale_Poll(void)
{
  if (HAL_GPIO_ReadPin(GPIOE, GPIO_PIN_1) == GPIO_PIN_SET) return 0;
  sample[n_sample++ % N_SAMPLES] = Hx711_Read();
  if (n_sample < N_SAMPLES) return 0;              /* window not full yet */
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

/* Units and button ------------------------------------------------------ */

typedef enum { U_KG, U_G, U_LBS, U_COUNT } Unit;
static volatile Unit unit;

void HAL_GPIO_EXTI_Callback(uint16_t pin)
{
  static uint32_t last;
  if (pin != GPIO_PIN_0 || HAL_GetTick() - last < 200) return; /* debounce */
  last = HAL_GetTick();
  unit = (unit + 1) % U_COUNT;
}

/**
  * @brief  Format a weight in grams using the selected unit.
  */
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

/**
  * @brief  Format a signed difference, rounded like Format_Weight().
  */
static void Format_Diff(char *out, size_t n, int32_t g)
{
  char w[20];
  Format_Weight(w, sizeof w, abs(g));
  snprintf(out, n, "%c%s", g < 0 ? '-' : '+', w);
}

/**
  * @brief  Set the LED value: one decimal below 10 kg or lb, grams up to 99.
  */
static void Led_Show(int32_t g)
{
  if (g < 0) g = 0;
  if (unit == U_G) {
    led_dp = 0;
    led_kg = g;
  } else {
    int32_t v10 = unit == U_KG ? (g + 50) / 100
                : (int32_t)(((int64_t)g * 1000000 + 22679618) / 45359237);
    led_dp = v10 < 100;
    led_kg = led_dp ? v10 : (v10 + 5) / 10;
  }
}

/* LCD ------------------------------------------------------------------- */

#define LCD_LABEL_X   10                           /* x of the label column */
#define LCD_VALUE_X   122                          /* x of the value column */
#define LCD_VALUE_W   192

static int Lcd_Text_Width(const char *t, const uint8_t *font)
{
  int w = 0;
  for (; *t; t++) w += font[4 + (*t - ' ') * font[0]] + 2; /* 2 px gap between characters */
  return w;
}

/**
  * @brief  Draw text in a box of width w.
  * Background and text are sent together, so the screen does not flicker.
  */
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
      const uint8_t *glyph = &font[4 + (*t - ' ') * font[0]]; /* [0] = width, then column data */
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

#define LCD_ROWS      5
#define LCD_ROW_TIME  0                            /* small font, fits date and time */
#define LCD_ROW_BIG   1                            /* large font, weight */
static const uint8_t lcd_y[LCD_ROWS] = { 42, 74, 128, 164, 204 };

/**
  * @brief  Draw the title bar and row labels, once at start-up.
  * Rows: 0 date and time, 1 weight, 2 card, 3 status, 4 unit.
  */
static void Lcd_Frame(void)
{
  static const char *const label[LCD_ROWS] = { "Ngay gio:", "Can nang:", "Ma the:", "Trang thai:", "Don vi:" };
  static const char title[] = "CAN SUC KHOE";

  ILI9341_FillScreen(WHITE);
  ILI9341_DrawRectangle(0, 0, ILI9341_SCREEN_WIDTH, 30, NAVY);
  int w = (Lcd_Text_Width(title, FONT_BOLD) + 1) & ~1;
  Lcd_Text((ILI9341_SCREEN_WIDTH - w) / 2, 5, w, title, FONT_BOLD, WHITE, NAVY);
  for (int i = 0; i < LCD_ROWS; i++) {
    int y = lcd_y[i] + (i == LCD_ROW_BIG ? 14 : 0); /* align label with the large digits */
    Lcd_Text(LCD_LABEL_X, y, LCD_VALUE_X - LCD_LABEL_X, label[i], FONT_BOLD, BLACK, WHITE);
  }
  ILI9341_DrawRectangle(LCD_LABEL_X, 194, ILI9341_SCREEN_WIDTH - 2 * LCD_LABEL_X, 2, LIGHTGREY);
}

/**
  * @brief  Write the value of a row, only when the text has changed.
  */
static void Lcd_Line(int row, const char *text, uint16_t color)
{
  static char old[LCD_ROWS][40];
  if (strcmp(old[row], text) == 0) return;
  snprintf(old[row], sizeof old[row], "%s", text);
  const uint8_t *font = row == LCD_ROW_BIG ? FONT_BIG : row == LCD_ROW_TIME ? FONT_SMALL : FONT_BOLD;
  int y = lcd_y[row] + (row == LCD_ROW_TIME ? 1 : 0); /* align the small font baseline */
  Lcd_Text(LCD_VALUE_X, y, LCD_VALUE_W, text, font, color, WHITE);
}

/* RFID card ------------------------------------------------------------- */

static uint8_t  card[4];
static uint32_t card_until;                        /* tick when the scanned card expires */
static int      card_active;

/**
  * @brief  Check for a card every 100 ms.
  * @retval 1 when a card has just been read.
  */
static int Card_Poll(void)
{
  static uint32_t next;
  uint8_t id[16];
  if ((int32_t)(HAL_GetTick() - next) < 0) return 0;
  next = HAL_GetTick() + 100;
  if (TM_MFRC522_Check(id) != MI_OK) return 0;
  next = HAL_GetTick() + 2000;                     /* ignore repeated reads */
  memcpy(card, id, 4);
  card_until  = HAL_GetTick() + 30000;             /* 30 s to place the load */
  card_active = 1;
  return 1;
}

/* History in flash, RTC ------------------------------------------------- */

typedef struct {
  uint8_t  uid[4];
  int32_t  grams;
  uint8_t  year, month, day, hour;
  uint8_t  min, sec;
  uint16_t magic;
} Record;                                          /* 16 bytes */

#define REC_MAGIC  0xCA4D
#define REC_MAX    (128 * 1024 / sizeof(Record))   /* 8192 records */
#define REC_WARN   100                             /* warn when fewer slots are left */
#define HISTORY    ((const Record *)0x081E0000)    /* flash sector 23 */
static uint32_t rec_count;

static int Rec_Blank(const Record *r)
{
  uint32_t w[4];
  memcpy(w, r, sizeof w);
  return (w[0] & w[1] & w[2] & w[3]) == 0xFFFFFFFFu;
}

/**
  * @brief  Erase the history sector. Blocks for a second or two.
  * @retval 1 on success.
  */
static int History_Erase(void)
{
  FLASH_EraseInitTypeDef e = { .TypeErase = FLASH_TYPEERASE_SECTORS, .Sector = FLASH_SECTOR_23,
                               .NbSectors = 1, .VoltageRange = FLASH_VOLTAGE_RANGE_3 };
  uint32_t err;
  HAL_FLASH_Unlock();
  int ok = HAL_FLASHEx_Erase(&e, &err) == HAL_OK;
  HAL_FLASH_Lock();
  if (ok) rec_count = 0;
  return ok;
}

/**
  * @brief  Count the stored records; erase the sector once if it holds foreign data.
  */
static void History_Init(void)
{
  if (!Rec_Blank(&HISTORY[0]) && HISTORY[0].magic != REC_MAGIC && Rec_Blank(&HISTORY[1]) == 0
      && HISTORY[1].magic != REC_MAGIC) {
    History_Erase();
  }
  while (rec_count < REC_MAX && !Rec_Blank(&HISTORY[rec_count])) rec_count++;
}

static const Record *History_Last(const uint8_t *uid)
{
  for (uint32_t i = rec_count; i-- > 0; )
    if (HISTORY[i].magic == REC_MAGIC && memcmp(HISTORY[i].uid, uid, 4) == 0) return &HISTORY[i];
  return NULL;
}

/**
  * @brief  Append one record to flash.
  * @note   Saving stops when the sector is full; the DEL command erases it.
  * @retval 1 on success.
  */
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
  HAL_RTC_GetDate(&hrtc, &d, RTC_FORMAT_BIN);      /* date must be read after time */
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

/* PC commands ----------------------------------------------------------- */

static uint8_t rx_byte;
static char    rx_line[20];
static volatile int rx_len, rx_ready;

/**
  * @brief  Collect one command line, terminated by CR.
  */
void HAL_UART_RxCpltCallback(UART_HandleTypeDef *h)
{
  if (!rx_ready) {
    if (rx_byte == '\r') { rx_line[rx_len] = 0; rx_ready = 1; }
    else if (rx_byte != '\n' && rx_len < (int)sizeof rx_line - 1) rx_line[rx_len++] = rx_byte;
  }
  HAL_UART_Receive_IT(h, &rx_byte, 1);
}

/**
  * @brief  Restart reception after a line error.
  */
void HAL_UART_ErrorCallback(UART_HandleTypeDef *h)
{
  HAL_UART_Receive_IT(h, &rx_byte, 1);
}

/* RTC calibration ------------------------------------------------------- */

/**
  * @brief  Measure the LSI with TIM5 channel 4, using the 8 MHz crystal as reference.
  * @retval LSI frequency in Hz, or 0 on failure. Takes about 0.25 s.
  */
static uint32_t Lsi_Measure(void)
{
  enum { CAPTURES = 1000 };                        /* one capture per 8 LSI cycles */
  uint32_t first = 0, last = 0, start = HAL_GetTick();
  int n = 0;

  __HAL_RCC_TIM5_CLK_ENABLE();
  TIM5->CR1   = 0;
  TIM5->CCER  = 0;
  TIM5->PSC   = 0;
  TIM5->ARR   = 0xFFFFFFFFu;
  TIM5->OR    = TIM_OR_TI4_RMP_0;                  /* channel 4 input = LSI */
  TIM5->CCMR2 = TIM_CCMR2_CC4S_0 | TIM_CCMR2_IC4PSC;
  TIM5->CCER  = TIM_CCER_CC4E;
  TIM5->EGR   = TIM_EGR_UG;
  TIM5->SR    = 0;
  TIM5->CR1   = TIM_CR1_CEN;

  while (n <= CAPTURES && HAL_GetTick() - start < 1000) {
    if (!(TIM5->SR & TIM_SR_CC4IF)) continue;
    last = TIM5->CCR4;
    if (n++ == 0) first = last;
  }
  int missed = (TIM5->SR & TIM_SR_CC4OF) != 0;     /* an overrun spoils the result */
  TIM5->CR1 = 0;
  __HAL_RCC_TIM5_CLK_DISABLE();
  if (n <= CAPTURES || missed) return 0;

  uint32_t timer_hz = HAL_RCC_GetPCLK1Freq() * 2;  /* timer clock is 2 x APB1 */
  return (uint32_t)((uint64_t)timer_hz * 8 * CAPTURES / (last - first));
}

/**
  * @brief  Match the RTC prescaler to the measured LSI frequency.
  * @param  tolerance  Prescaler error to ignore, in 1/16000 steps.
  *                    Writing the prescaler loses the current sub-second.
  */
static void Lsi_Calibrate(uint32_t tolerance)
{
  if (__HAL_RCC_GET_RTC_SOURCE() != RCC_RTCCLKSOURCE_LSI) return; /* nothing to do on LSE */
  uint32_t hz = Lsi_Measure();
  if (hz < 15000 || hz > 60000) { Pc_Print("Khong do duoc LSI\r\n"); return; }

  uint32_t sync = (hz + 1) / 2 - 1;                /* 1 s = 2 * (sync + 1) LSI cycles */
  uint32_t old  = RTC->PRER;
  int32_t  diff = (int32_t)(old & RTC_PRER_PREDIV_S) - (int32_t)sync;
  if ((old >> RTC_PRER_PREDIV_A_Pos) != 1 || (uint32_t)abs(diff) > tolerance) {
    __HAL_RTC_WRITEPROTECTION_DISABLE(&hrtc);
    if (RTC_EnterInitMode(&hrtc) == HAL_OK) {
      RTC->PRER = sync;
      RTC->PRER |= 1u << RTC_PRER_PREDIV_A_Pos;
    }
    RTC_ExitInitMode(&hrtc);
    __HAL_RTC_WRITEPROTECTION_ENABLE(&hrtc);
  }
  char s[32];
  snprintf(s, sizeof s, "LSI = %lu Hz\r\n", (unsigned long)hz);
  Pc_Print(s);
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
  Lsi_Calibrate(0);                                /* chip is warm: measure again */
  RTC_TimeTypeDef t = { .Hours = v[3], .Minutes = v[4], .Seconds = v[5] };
  RTC_DateTypeDef d = { .Year = v[0], .Month = v[1], .Date = v[2], .WeekDay = RTC_WEEKDAY_MONDAY };
  if (HAL_RTC_SetTime(&hrtc, &t, RTC_FORMAT_BIN) != HAL_OK ||
      HAL_RTC_SetDate(&hrtc, &d, RTC_FORMAT_BIN) != HAL_OK) { Pc_Print("Loi RTC\r\n"); return; }
  HAL_RTCEx_BKUPWrite(&hrtc, RTC_BKP_DR0, 0x32F2); /* marks the time as set */
  Pc_Print("Da dat gio\r\n");
}

/**
  * @brief  Run a received command: TyyMMddHHmmss sets the time, H dumps the history,
  *         DEL erases it.
  */
static void Command_Poll(void)
{
  if (!rx_ready) return;
  if (rx_line[0] == 'T') Set_Time(rx_line + 1);
  else if (rx_line[0] == 'H') {
    Pc_Print("time,uid,grams\r\n");
    for (uint32_t i = 0; i < rec_count; i++)
      if (HISTORY[i].magic == REC_MAGIC) Pc_Record(&HISTORY[i]);
  }
  else if (strcmp(rx_line, "DEL") == 0)
    Pc_Print(History_Erase() ? "Da xoa lich su\r\n" : "LOI: khong xoa duoc\r\n");
  else Pc_Print("Lenh: TyyMMddHHmmss | H | DEL\r\n");
  rx_len = 0;
  rx_ready = 0;
}

/* Application ----------------------------------------------------------- */

static int32_t saved_diff;                         /* grams, against the previous record */
static int     show_diff;                          /* 1: status line shows saved_diff */

/**
  * @brief  Log "date time | text".
  * A blank line closes the group once no card is active.
  */
static void Pc_Log(const char *text)
{
  Record t;
  Now(&t);
  char s[180];
  snprintf(s, sizeof s, "%02d/%02d/20%02d %02d:%02d:%02d | %s\r\n%s",
           t.day, t.month, t.year, t.hour, t.min, t.sec, text, card_active ? "" : "\r\n");
  Pc_Print(s);
}

/**
  * @brief  Log the saved weight and compare it with the card's previous record.
  */
static void Pc_Saved(const Record *r, const Record *prev)
{
  char s[128], w[20], w0[20], diff[24];
  Format_Weight(w, sizeof w, r->grams);
  if (!prev) snprintf(s, sizeof s, "Da luu: %s (lan dau cua the nay)", w);
  else {
    Format_Weight(w0, sizeof w0, prev->grams);
    Format_Diff(diff, sizeof diff, r->grams - prev->grams);
    snprintf(s, sizeof s, "Da luu: %s | lan truoc %s (%02d/%02d/20%02d %02d:%02d) | chenh %s",
             w, w0, prev->day, prev->month, prev->year, prev->hour, prev->min, diff);
  }
  Pc_Log(s);
}

/**
  * @brief  Log the weight and card state.
  * Only when stable and changed by STABLE_G or more, unless force is set.
  */
static void Pc_Weight(int force)
{
  static int32_t sent = -1000000;
  int32_t g = weight_g > 0 ? weight_g : 0;
  if (!force && (!stable || abs(g - sent) < STABLE_G)) return;
  sent = g;

  char s[80], w[20], c[20] = "khong co the";
  Format_Weight(w, sizeof w, g);
  if (card_active) snprintf(c, sizeof c, "the %02X%02X%02X%02X", card[0], card[1], card[2], card[3]);
  snprintf(s, sizeof s, "%s | %s | raw=%ld", w, c, (long)raw_avg);
  Pc_Log(s);
}

/**
  * @brief  Save the current weighing for the active card.
  */
static void Save_Weighing(char *status, size_t n)
{
  Record r = { .grams = weight_g, .magic = REC_MAGIC };
  memcpy(r.uid, card, 4);
  Now(&r);
  const Record *prev = History_Last(card);         /* look up before writing */
  saved_diff = prev ? r.grams - prev->grams : 0;
  show_diff = 0;

  card_active = 0;
  if (!History_Add(&r)) {
    snprintf(status, n, rec_count >= REC_MAX ? "LOI: bo nho day" : "LOI: khong luu duoc");
    Pc_Log(status);
    return;
  }
  Pc_Saved(&r, prev);
  if (prev) show_diff = 1;
  else      snprintf(status, n, "Da luu lan dau");

  if (REC_MAX - rec_count < REC_WARN) {
    char s[40];
    snprintf(s, sizeof s, "Sap day bo nho: con %lu cho", (unsigned long)(REC_MAX - rec_count));
    Pc_Log(s);
  }
}

/**
  * @brief  Initialise peripherals and take the zero point; the scale must be empty.
  */
void App_Init(void)
{
  CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;  /* cycle counter for Delay_1us */
  DWT->CYCCNT = 0;
  DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;

  HAL_TIM_Base_Start_IT(&htim6);
  HAL_UART_Receive_IT(&huart1, &rx_byte, 1);
  History_Init();
  TM_MFRC522_Init();
  ILI9341_Init();
  ILI9341_SetRotation(SCREEN_HORIZONTAL_2);
  Lcd_Frame();

  Lcd_Line(3, "Dang lay moc 0...", BLUE);
  uint32_t start = HAL_GetTick();
  int rounds = 0;
  while (rounds < 2 * N_SAMPLES) {
    if (Scale_Poll()) rounds++;
    if (HAL_GetTick() - start > 8000) {
      Lcd_Line(3, "LOI: mat HX711", RED);
      Pc_Print("Loi: kiem tra day HX711\r\n");
      start = HAL_GetTick();
    }
  }
  zero_raw = raw_avg;
  Lsi_Calibrate(8);                                /* rewrite only if off by over 0.05 % */
}

/**
  * @brief  Main loop body; polls every task without HAL_Delay().
  */
void App_Loop(void)
{
  static char status[40] = "Moi quet the";
  static uint32_t next_show;
  static Unit shown_unit;
  char s[48], w[20], w2[24];
  Record now;

  Command_Poll();
  if (Card_Poll()) {
    show_diff = 0;
    snprintf(status, sizeof status, "Moi buoc len can");
    snprintf(s, sizeof s, "The %02X%02X%02X%02X", card[0], card[1], card[2], card[3]);
    Pc_Log(s);
  }

  if (Scale_Poll()) {
    Led_Show(weight_g);
    Pc_Weight(0);                                  /* before saving, so it shows the card */
    if (card_active && stable && weight_g >= MIN_PERSON_G) Save_Weighing(status, sizeof status);
  }
  if (card_active && (int32_t)(HAL_GetTick() - card_until) > 0) {
    card_active = 0;
    snprintf(status, sizeof status, "Het gio, quet lai");
    Pc_Weight(1);
  }

  if (unit != shown_unit) {                        /* B1 pressed: refresh all outputs */
    shown_unit = unit;
    Led_Show(weight_g);
    Pc_Weight(1);
    next_show = HAL_GetTick();
  }
  if ((int32_t)(HAL_GetTick() - next_show) < 0) return;
  next_show = HAL_GetTick() + 500;

  Now(&now);
  snprintf(s, sizeof s, "%02d/%02d/20%02d %02d:%02d:%02d",
           now.day, now.month, now.year, now.hour, now.min, now.sec);
  Lcd_Line(0, s, BLACK);
  Format_Weight(w, sizeof w, weight_g);
  Lcd_Line(1, w, RED);
  static const uint8_t no_card[4];
  if (memcmp(card, no_card, 4) == 0) snprintf(s, sizeof s, "Chua quet");
  else snprintf(s, sizeof s, "%02X%02X%02X%02X", card[0], card[1], card[2], card[3]);
  Lcd_Line(2, s, BLACK);
  if (show_diff) {
    Format_Diff(w2, sizeof w2, saved_diff);
    snprintf(status, sizeof status, "Da luu (%s)", w2);
  }
  Lcd_Line(3, status, strncmp(status, "LOI", 3) == 0 ? RED : BLUE);
  static const char *const unit_name[U_COUNT] = { "kg", "g", "lbs" };
  Lcd_Line(4, unit_name[unit], BLACK);
}
