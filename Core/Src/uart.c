#include "uart.h"
#include <stdio.h>
#include <stdarg.h>
#include <string.h>

void uart_print(UART_HandleTypeDef *huart, const char *fmt, ...) {
  char buffer[128]; // bufor dla gotowego stringa

  va_list args;
  va_start(args, fmt);
  vsnprintf(buffer, sizeof(buffer), fmt, args); // printf do bufora
  va_end(args);

  HAL_UART_Transmit(huart, (uint8_t *)buffer, strlen(buffer), HAL_MAX_DELAY);
}