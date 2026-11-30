#pragma once
#include <stdint.h>
#include <stdio.h>
#include <stdbool.h>
#include "driver/gpio.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_timer.h"
#define UBYTE uint8_t
#define UWORD uint16_t
#define UDOUBLE uint32_t
#define EPD_SCK_PIN 13
#define EPD_MOSI_PIN 14
#define EPD_CS_PIN 15
#define EPD_RST_PIN 26
#define EPD_DC_PIN 27
#define EPD_BUSY_PIN 25
#define DEV_Digital_Write(p,v) gpio_set_level(p,v)
#define DEV_Digital_Read(p) gpio_get_level(p)
#define DEV_Delay_ms(ms) vTaskDelay(pdMS_TO_TICKS(ms))
extern bool display_fault;
UBYTE DEV_Module_Init(void);
void DEV_SPI_WriteByte(UBYTE data);
