#include "app.h"
#include "ds18b20.h"
#include "gpio.h"
#include "ow.h"
#include "tim.h"
#include "usart.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

ds18b20_t ds18;
int16_t temp_c[5];

void ds18_tim_cb(TIM_HandleTypeDef *htim) { ow_callback(&ds18.ow); }

void ds18_measure() {
  ds18b20_cnv(&ds18);
  while (ds18b20_is_busy(&ds18))
    ;
  while (!ds18b20_is_cnv_done(&ds18))
    ;
}

uint8_t app_init() {
  ow_init_t ow_init_struct;
  ow_init_struct.tim_handle = &htim1;
  ow_init_struct.gpio = DS_GPIO_Port;
  ow_init_struct.pin = DS_Pin;
  ow_init_struct.tim_cb = ds18_tim_cb;
  ow_init_struct.done_cb = NULL; // Optional
  ow_init_struct.rom_id_filter = DS18B20_ID;

  ds18b20_init(&ds18, &ow_init_struct);

  // Update ROM IDs for all devices
  ds18b20_update_rom_id(&ds18);
  while (ds18b20_is_busy(&ds18))
    ;

  // Configure alarm thresholds and resolution
  ds18b20_config_t ds18_conf = {
      .alarm_high = 50, .alarm_low = -50, .cnv_bit = DS18B20_CNV_BIT_12};
  ds18b20_conf(&ds18, &ds18_conf);
  while (ds18b20_is_busy(&ds18))
    ;

  uint8_t device_count = ds18.ow.rom_id_found;
  char count_buffer[32];
  sprintf(count_buffer, "Znalezionych urządzeń: %d\r\n", device_count);
  HAL_UART_Transmit(&huart1, (uint8_t *)count_buffer, strlen(count_buffer),
                    HAL_MAX_DELAY);

  if (device_count < APP_TEMP_SENSOR_CNT) {
    char error_buffer[50];
    sprintf(error_buffer, "Błąd: Oczekiwano %d urządzeń, znaleziono %d\r\n",
            APP_TEMP_SENSOR_CNT, device_count);
    HAL_UART_Transmit(&huart1, (uint8_t *)error_buffer, strlen(error_buffer),
                      HAL_MAX_DELAY);
    return 1;
  }
  return 0;
}

void app_run() {
  ds18_measure();

  for (uint8_t i = 0; i < 5; i++) {
    ds18b20_req_read(&ds18, i);
    while (ds18b20_is_busy(&ds18))
      ;
    temp_c[i] = ds18b20_read_c(&ds18);
  }

  HAL_GPIO_TogglePin(LED_GPIO_Port, LED_Pin);

  char uart_buffer[100];
  sprintf(uart_buffer, "T0:%d.%dC T1:%d.%dC T2:%d.%dC T3:%d.%dC T4:%d.%dC\r\n",
          temp_c[0] / 100, temp_c[0] % 100, temp_c[1] / 100, temp_c[1] % 100,
          temp_c[2] / 100, temp_c[2] % 100, temp_c[3] / 100, temp_c[3] % 100,
          temp_c[4] / 100, temp_c[4] % 100);
  HAL_UART_Transmit(&huart1, (uint8_t *)uart_buffer, strlen(uart_buffer),
                    HAL_MAX_DELAY);
}