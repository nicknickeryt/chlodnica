#include "app.h"
#include "ds18b20.h"
#include "gpio.h"
#include "ow.h"
#include "tim.h"
#include "usart.h"
#include "sim800.h"
#include "uart.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

ds18b20_t ds18;
int16_t temp_c[5];

uint8_t uart2_rx;
uint8_t uart1_rx;

void app_handleUartRxCallback(UART_HandleTypeDef *huart) {
  if (huart->Instance == USART2) {
    HAL_UART_Transmit(&huart1, &uart2_rx, 1, HAL_MAX_DELAY);
    sim800_handleRxByte(uart2_rx);
    HAL_UART_Receive_IT(&huart2, &uart2_rx, 1);
  }

  if (huart->Instance == USART1) {
    HAL_UART_Transmit(&huart2, &uart1_rx, 1, HAL_MAX_DELAY);
    HAL_UART_Receive_IT(&huart1, &uart1_rx, 1);
  }
}


void ds18_tim_cb(TIM_HandleTypeDef *htim) { ow_callback(&ds18.ow); }

void ds18_measure() {
  ds18b20_cnv(&ds18);
  while (ds18b20_is_busy(&ds18))
    ;
  while (!ds18b20_is_cnv_done(&ds18))
    ;
}

bool app_sim800_try_cgatt(uint8_t retries) {
  for (uint8_t i = 0; i < retries; i++) {
    if (sim800_get_cgatt() == 0)
      return 0; // GPRS gotowy
    uart_print(&huart1, "[SIM800] GPRS NOT READY, TRY %u/%u\r\n", i + 1,
               retries);
    HAL_Delay(3000); // czekaj 3 sekundy przed kolejną próbą
  }

  return 1; // po wszystkich próbach brak GPRS
}


uint8_t app_sim800_init() {
    // PRZYSZLY INIT
  // Reset dla pewnosci (10s)
  uart_print(&huart1, "[SIM800] RESET... WAITING 10S\r\n");
  sim800_reset();
  uart_print(&huart1, "[SIM800] RESET SHOULD BE FINISHED.\r\n");

  // Czy moduł żyje
  if (sim800_test() == 0)
    uart_print(&huart1, "[SIM800] INIT OK\r\n");
  else {
    uart_print(&huart1, "[SIM800] INIT ERR\r\n");

    return 1;
  }

  // Moduł żyje, sprawdzamy PIN
  uint8_t pin_status = sim800_handle_pin();

  if (pin_status == 0)
    uart_print(&huart1, "[SIM800] PIN OK\r\n");
  else {
    uart_print(&huart1, "[SIM800] PIN ERR: %u\r\n", pin_status);

    return 1;
  }

  // Sprawdzenie czy Calls i SMS są ready
  if (sim800_ready(30000)) // 30 sekund
    uart_print(&huart1, "[SIM800] CALLS & SMS OK\r\n");
  else {
    uart_print(&huart1, "[SIM800] CALLS & SMS ERR: TIMEOUT\r\n");

    return 1;
  }

  // Odczyt ID karty SIM
  if (sim800_get_ccid() == 0)
    uart_print(&huart1, "[SIM800] CCID OK\r\n");
  else {
    uart_print(&huart1, "[SIM800] CCID ERR\r\n");

    return 1;
  }

  // Odczyt sygnału
  if (sim800_get_csq() == 0)
    uart_print(&huart1, "[SIM800] SIGNAL OK\r\n");
  else {
    uart_print(&huart1, "[SIM800] SIGNAL ERR\r\n");

    return 1;
  }

  // Czy zarejestrowany w sieci?
  if (sim800_get_creg() == 0)
    uart_print(&huart1, "[SIM800] NETWORK REGISTER OK\r\n");
  else {
    uart_print(&huart1, "[SIM800] NETWORK REGISTER ERR\r\n");

    return 1;
  }

  // Czy GPRS gotowy? Często trzeba chwile poczekać, więc 3 razy próbujemy 
  if (app_sim800_try_cgatt(3) == 0)
    uart_print(&huart1, "[SIM800] GPRS ATTACH OK\r\n");
  else {
    uart_print(&huart1, "[SIM800] GPRS ATTACH ERR\r\n");

    return 1;
  }

  // Czyszczenie starych APN - jeśli ERROR - można zignorować
  if (sim800_sapbr_clear() == 0)
    uart_print(&huart1, "[SIM800] SAPBR CLEAR OK\r\n");
  else
    uart_print(&huart1,
               "[SIM800] SAPBR CLEAR OK, RESULT=ERROR CAN BE IGNORED\r\n");

  // Konfiguracja APN
  uint8_t apn_status = sim800_setup_apn();
  if (apn_status == 0)
    uart_print(&huart1, "[SIM800] APN SETUP OK\r\n");
  else {
    uart_print(&huart1, "[SIM800] APN SETUP ERROR: %u\r\n", apn_status);
    
    return 1;
  }

  // Aktywacja skonfigurowanego APN
  if (sim800_activate_apn() == 0)
    uart_print(&huart1, "[SIM800] APN ACTIVATE OK\r\n");
  else {
    uart_print(&huart1, "[SIM800] APN ACTIVATE ERROR\r\n");
    
    return 1;
  }

  // Czy jest jakieś IP? Jeśli 0.0.0.0 to nie działa
  if (sim800_check_ip() == 0)
    uart_print(&huart1, "[SIM800] IP OK\r\n"); 
  else
    uart_print(&huart1, "[SIM800] NO IP ERR (PROBABLZY TRUNCATED, IF ITS NOT 0.0.0.0 - OK\r\n");

  if (sim800_http_init() == 0)
    uart_print(&huart1, "[SIM800] HTTP INIT OK\r\n");
  else
    uart_print(&huart1, "[SIM800] HTTP INIT ERR\r\n");  

  return 0;
}

uint8_t app_init() {

  HAL_UART_Receive_IT(&huart2, &uart2_rx, 1);
  HAL_UART_Receive_IT(&huart1, &uart1_rx, 1);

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
  return app_sim800_init();
}



static uint32_t last_measure = 0;
char http_url[160];


void app_run()
{
    if (HAL_GetTick() - last_measure < APP_INTERVAL_MESURE_SEC * 1000)
        return;   // jeszcze nie minęła minuta

    last_measure = HAL_GetTick();

    uart_print(&huart1, "\r\n[APP] MEASURE START\r\n");

    ds18_measure();

    for (uint8_t i = 0; i < 5; i++)
    {
        ds18b20_req_read(&ds18, i);
        while (ds18b20_is_busy(&ds18));
        temp_c[i] = ds18b20_read_c(&ds18);
    }

    uart_print(&huart1,
        "T0:%d.%02dC T1:%d.%02dC T2:%d.%02dC T3:%d.%02dC T4:%d.%02dC\r\n",
        temp_c[0] / 100, temp_c[0] % 100,
        temp_c[1] / 100, temp_c[1] % 100,
        temp_c[2] / 100, temp_c[2] % 100,
        temp_c[3] / 100, temp_c[3] % 100,
        temp_c[4] / 100, temp_c[4] % 100
    );

    // ================= HTTP =================

    sprintf(http_url,
        "http://chlodziarka.dcrft.pl/?klucz=KlUczTajeMny"
        "&t0=%d.%02d&t1=%d.%02d&t2=%d.%02d&t3=%d.%02d&t4=%d.%02d&blad=0",

        temp_c[0] / 100, temp_c[0] % 100,
        temp_c[1] / 100, temp_c[1] % 100,
        temp_c[2] / 100, temp_c[2] % 100,
        temp_c[3] / 100, temp_c[3] % 100,
        temp_c[4] / 100, temp_c[4] % 100
    );

    uart_print(&huart1, "[SIM800] SET URL...\r\n");

    if (sim800_set_http_url(http_url) == 0)
        uart_print(&huart1, "[SIM800] URL SET OK\r\n");
    else
    {
        uart_print(&huart1, "[SIM800] URL SET ERR\r\n");
        return;
    }

    uart_print(&huart1, "[SIM800] HTTP GO...\r\n");

    if (sim800_http_go(10000) == 0)
        uart_print(&huart1, "[SIM800] HTTP ACTION DONE\r\n");
    else
        uart_print(&huart1, "[SIM800] HTTP ACTION ERR\r\n");
}
