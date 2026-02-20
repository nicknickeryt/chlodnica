#ifndef __APP_H_
#define __APP_H_

#include <stdint.h>

#include "usart.h"

#define APP_TEMP_SENSOR_CNT 5
#define APP_INTERVAL_MESURE_SEC 60

void app_handleUartRxCallback(UART_HandleTypeDef *huart);

uint8_t app_init();

void app_run();

#endif /* __APP_H_ */