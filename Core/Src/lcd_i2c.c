#include "lcd_i2c.h"
#include <string.h>
#include <math.h>
#include <stdio.h>
#include <stdarg.h>

/* PCF8574 və yaxud HLF8574T bitləri */
#define LCD_RS  0x01
#define LCD_RW  0x02
#define LCD_EN  0x04
#define LCD_BL  0x08

#define I2C_TIMEOUT_MS  10

/* Lokal vəziyyət */
static I2C_HandleTypeDef *lcd_i2c = NULL;
static uint8_t lcd_backlight = LCD_BL;              // default: ON
static const uint16_t LCD_ADDR = (LCD_I2C_ADDR_7BIT << 1); // HAL üçün 8-bit

/* Kiçik gecikmə (EN pulse üçün ~us) */
static void tiny_delay(void) {
    for (volatile int i = 0; i < 80; i++) { __NOP(); }
}

/* PCF8574-ə 1 bayt yaz */
static void i2c_write(uint8_t byte) {
    (void)HAL_I2C_Master_Transmit(lcd_i2c, LCD_ADDR, &byte, 1, I2C_TIMEOUT_MS);
}

/* EN siqnalı ilə nibble göndər (data artıq üst 4 bitdədir) */
static void lcd_pulse(uint8_t data_with_ctrl) {
    i2c_write(data_with_ctrl | LCD_EN | lcd_backlight);
    tiny_delay();
    i2c_write((data_with_ctrl & ~LCD_EN) | lcd_backlight);
    tiny_delay();
}

/* Tam 8-bit göndər: əvvəl yüksək, sonra aşağı nibble */
static void lcd_write8(uint8_t val, uint8_t ctrl) {
    uint8_t hi = (val & 0xF0) | ctrl;
    uint8_t lo = ((val << 4) & 0xF0) | ctrl;
    lcd_pulse(hi);
    lcd_pulse(lo);
}

/* Publik primitvlər */
void LCD_SendCmd(uint8_t cmd)  { lcd_write8(cmd, (lcd_backlight | 0x00)); }
void LCD_SendData(uint8_t data){ lcd_write8(data,(lcd_backlight | LCD_RS)); }

void LCD_Backlight(uint8_t on) {
    lcd_backlight = on ? LCD_BL : 0x00;
    i2c_write(lcd_backlight);
}

/* Datasheet-ə uyğun init (4-bit mode) */
void LCD_Init(I2C_HandleTypeDef *hi2c) {
    lcd_i2c = hi2c;

    HAL_Delay(50);                         // LCD açılış gecikməsi

    uint8_t seq = 0x30;
    lcd_pulse((seq & 0xF0) | 0x00);
    HAL_Delay(5);
    lcd_pulse((seq & 0xF0) | 0x00);
    HAL_Delay(5);
    lcd_pulse((seq & 0xF0) | 0x00);
    HAL_Delay(5);

    seq = 0x20; // 4-bit
    lcd_pulse((seq & 0xF0) | 0x00);
    HAL_Delay(5);

    LCD_SendCmd(0x28);
    LCD_SendCmd(0x08);
    LCD_Clear();
    LCD_SendCmd(0x06);
    LCD_SendCmd(0x0C);
}

void LCD_Clear(void) {
    LCD_SendCmd(0x01);
    HAL_Delay(2);
}

void LCD_Home(void) {
    LCD_SendCmd(0x02);
    HAL_Delay(2);
}

void LCD_SetCursor(uint8_t row, uint8_t col) {
    if (row >= LCD_ROWS) row = 0;
    if (col >= LCD_COLS) col = 0;
    uint8_t addr = (row == 0) ? (0x00 + col) : (0x40 + col);
    LCD_SendCmd(0x80 | addr);
}

void LCD_Print(const char *s) {
    while (*s) {
        LCD_SendData((uint8_t)*s++);
    }
}

void LCD_Printf(const char *fmt, ...) {
    char buf[32];
    va_list ap;
    va_start(ap, fmt);
    (void)vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    LCD_Print(buf);
}

/* ---- FLOAT dəstəyi üçün xüsusi funksiyası ---- */
void LCD_PrintFloat(const char *text, float value, int decimals) {
    char buf[32];
    int whole = (int)value;
    int frac = (int)(fabs(value - whole) * pow(10, decimals) + 0.5f);
    snprintf(buf, sizeof(buf), "%s %d.%0*d", text, whole, decimals, frac);
    LCD_Print(buf);
}

/* Xüsusi simvol (CGRAM) – location: 0..7 */
void LCD_CreateChar(uint8_t location, const uint8_t map[8]) {
    location &= 0x07;
    LCD_SendCmd(0x40 | (location << 3));
    for (int i = 0; i < 8; i++) {
        LCD_SendData(map[i] & 0x1F);
    }
}
