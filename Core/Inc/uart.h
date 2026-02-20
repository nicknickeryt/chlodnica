#ifndef __UART_H_
#define __UART_H_

#include "stm32f1xx_hal.h"
#include <stdarg.h>
#include <stdint.h>

void uart_print(UART_HandleTypeDef *huart, const char *fmt, ...);

#endif /* __UART_H_ */