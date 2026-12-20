#pragma once
// Waveshare ESP32-C6-LCD-1.47: 172x320 ST7789 screen, one RGB LED, BOOT + RESET buttons, microSD slot.
// No touch, no motion sensor, no battery charger. Pins from the Waveshare wiki.

static const int LCD_NATIVE_W = 172;
static const int LCD_NATIVE_H = 320;
static const int LCD_COL_OFFSET = 34;  // the 172-px panel sits 34 px into the ST7789's 240-px memory

static const int PIN_LCD_MOSI = 6;
static const int PIN_LCD_SCLK = 7;
static const int PIN_LCD_CS = 14;
static const int PIN_LCD_DC = 15;
static const int PIN_LCD_RST = 21;
static const int PIN_LCD_BL = 22;

static const int PIN_RGB = 8;   // addressable RGB LED
static const int PIN_BOOT = 9;  // BOOT button, LOW when pressed

static const int PIN_SD_MISO = 5;  // shares MOSI/SCLK with the screen
static const int PIN_SD_CS = 4;
