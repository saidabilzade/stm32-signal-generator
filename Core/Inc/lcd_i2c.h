#ifndef LCD_I2C_H
#define LCD_I2C_H

#include "stm32f4xx_hal.h"
#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>

/* Çox yayılmış PCF8574 və yaxud HLF8574T xəritəsi:
   P0=RS, P1=RW, P2=EN, P3=BL, P4=D4, P5=D5, P6=D6, P7=D7  */

#define LCD_I2C_ADDR_7BIT   (0x27)      // Lazım olsa 0x3F edin
#define LCD_COLS            16
#define LCD_ROWS            2

#ifdef __cplusplus
extern "C" {
#endif

void LCD_Init(I2C_HandleTypeDef *hi2c);
void LCD_Backlight(uint8_t on);
void LCD_Clear(void);
void LCD_Home(void);
void LCD_SetCursor(uint8_t row, uint8_t col);
void LCD_Print(const char *s);
void LCD_Printf(const char *fmt, ...);
void LCD_PrintFloat(const char *text, float value, int decimals); // <- float əlavə edildi
void LCD_CreateChar(uint8_t location, const uint8_t map[8]);
void LCD_SendCmd(uint8_t cmd);   // istəsən birbaşa əmrlə işlət
void LCD_SendData(uint8_t data); // birbaşa data göndər

#ifdef __cplusplus
}
#endif
#endif /* LCD_I2C_H */
