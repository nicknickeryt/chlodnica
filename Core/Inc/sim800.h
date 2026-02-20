#ifndef __SIM800_H_
#define __SIM800_H_

#include <stdint.h>
#include <stdbool.h>

#include "stm32f1xx_hal.h" 

//#define SIM800_PIN "0000" // Podaj PIN w formacie string: "1234"
#ifndef SIM800_PIN
  #error "SIM800_PIN niezdefiniowany. W pliku sim800.h zdefiniuj SIM800_PIN jako string z PINem karty SIM. Jeśli karta SIM nie ma PINu, wpisz cokolwiek."
#endif
#define SIM800_USER "internet" 
#define SIM800_PWD "internet" 
#define SIM800_APN "internet" 

void sim800_handleRxByte(uint8_t byte);

uint8_t sim800_test(void);
uint8_t sim800_handle_pin(void);
bool sim800_ready(uint32_t timeout);
uint8_t sim800_reset(void);

bool sim800_read_line(char *line_buf, uint16_t buf_size, uint32_t timeout);

uint8_t sim800_get_ccid(void);
uint8_t sim800_get_csq(void);
uint8_t sim800_get_creg(void);
uint8_t sim800_get_cgatt(void);
uint8_t sim800_sapbr_clear(void);

uint8_t sim800_setup_apn(void);
uint8_t sim800_activate_apn(void);

uint8_t sim800_check_ip(void);

uint8_t sim800_http_init(void);
uint8_t sim800_http_go(uint32_t timeout);
uint8_t sim800_set_http_url(const char *url);

#endif /* __SIM800_H_ */