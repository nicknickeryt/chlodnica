#include "sim800.h"

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define SIM800_RX_BUF 256

extern UART_HandleTypeDef huart2;

static uint8_t rx_buf[SIM800_RX_BUF];
static volatile uint16_t rx_head = 0;
static volatile uint16_t rx_tail = 0;

static bool pin_attempted = false;
static bool pin_locked = false;

void sim800_handleRxByte(uint8_t byte) {
  uint16_t next = rx_head + 1;
  if (next >= SIM800_RX_BUF)
    next = 0;

  if (next != rx_tail) // ochrona przed overflow
  {
    rx_buf[rx_head] = byte;
    rx_head = next;
  }
}

static bool sim800_available(void) { return rx_head != rx_tail; }

static uint8_t sim800_read(void) {
  uint8_t b = rx_buf[rx_tail++];

  if (rx_tail >= SIM800_RX_BUF)
    rx_tail = 0;

  return b;
}

// Pobiera linię zakończoną \r\n lub timeout (ms)
// Bufor nie jest destrukcyjnie usuwany
bool sim800_read_line(char *line_buf, uint16_t buf_size, uint32_t timeout) {
  uint32_t start = HAL_GetTick();
  uint16_t idx = 0;

  while (HAL_GetTick() - start < timeout) {
    while (sim800_available()) {
      char c = sim800_read();

      if (idx < buf_size - 1)
        line_buf[idx++] = c;

      if (c == '\n') // koniec linii
      {
        line_buf[idx] = '\0';
        return true;
      }
    }
  }

  if (idx > 0) {
    line_buf[idx] = '\0';
    return true;
  }

  return false; // timeout
}

static bool sim800_wait_for(const char *resp, uint32_t timeout) {
  uint32_t start = HAL_GetTick();

  char window[32] = {0};
  uint8_t idx = 0;

  while (HAL_GetTick() - start < timeout) {
    while (sim800_available()) {
      char c = sim800_read();

      window[idx++] = c;
      if (idx >= sizeof(window) - 1)
        idx = 0;

      if (strstr(window, resp))
        return true;
    }
  }
  return false;
}

static bool sim800_wait_for_ok(uint32_t timeout) {
  uint32_t start = HAL_GetTick();

  char window[8] = {0};
  uint8_t idx = 0;

  while (HAL_GetTick() - start < timeout) {
    while (sim800_available()) {
      char c = sim800_read();

      window[idx++] = c;
      if (idx >= sizeof(window) - 1)
        idx = 0;

      if (strstr(window, "OK"))
        return true;
    }
  }

  return false;
}

bool sim800_ready(uint32_t timeout) {
  uint32_t start = HAL_GetTick();
  bool call_ready = false;
  bool sms_ready = false;

  char window[64];
  uint8_t idx = 0;

  while (HAL_GetTick() - start < timeout) {
    while (sim800_available()) {
      char c = sim800_read();
      window[idx++] = c;

      // utrzymuj bufor okna
      if (idx >= sizeof(window) - 1)
        idx = sizeof(window) - 1;

      window[idx] = '\0'; // terminator

      // szukaj odpowiedzi
      if (!call_ready && strstr(window, "Call Ready"))
        call_ready = true;

      if (!sms_ready && strstr(window, "SMS Ready"))
        sms_ready = true;

      if (call_ready && sms_ready)
        return true;
    }
  }

  // timeout
  return false;
}

uint8_t sim800_reset(void) {
  const char *cmd = "AT+CFUN=1,1\r\n";

  // Wyślij komendę resetu
  HAL_UART_Transmit(&huart2, (uint8_t *)cmd, strlen(cmd), HAL_MAX_DELAY);

  // Odczekaj chwilę, modem się resetuje
  HAL_Delay(10000); // 3 sekundy

  return 0; // Możesz w przyszłości rozszerzyć o sprawdzenie OK
}

uint8_t sim800_handle_pin(void) {
  if (pin_locked) // Raz wpisany wczesniej zle PIN - nie wpisujemy ponownie
    return 1;

  // Zapytanie czy PIN potrzeny?
  HAL_UART_Transmit(&huart2, (uint8_t *)"AT+CPIN?\r\n", 10, HAL_MAX_DELAY);

  if (!sim800_wait_for("+CPIN: ",
                       5000)) // Jesli brak odpowiedzi - moduł nie działa
    return 2;

  if (sim800_wait_for("READY",
                      50)) /// Jesli od razu READY - PIN nie jest potrzebny
    return 0;

  // Jesli nie bylo READY, bylo cos innego - testujemy jeszcze raz
  HAL_UART_Transmit(&huart2, (uint8_t *)"AT+CPIN?\r\n", 10, HAL_MAX_DELAY);

  // Pin wymagany
  if (sim800_wait_for("SIM PIN", 200)) {
    if (pin_attempted) {
      pin_locked = true;
      return 3;
    }

    pin_attempted = true;

    char cmd[32];
    sprintf(cmd, "AT+CPIN=%s\r\n", SIM800_PIN); // Wpisujemy PIN
    HAL_UART_Transmit(&huart2, (uint8_t *)cmd, strlen(cmd), HAL_MAX_DELAY);

    if (!sim800_wait_for("OK", 5000)) // Jesli brak OK - zły PIN, rzeźnia śmierć
    {
      pin_locked = true;
      return 4;
    }

    HAL_Delay(1000);

    // Sprawdzamy czy na pewno READY
    HAL_UART_Transmit(&huart2, (uint8_t *)"AT+CPIN?\r\n", 10, HAL_MAX_DELAY);

    if (!sim800_wait_for("+CPIN:", 2000)) {
      pin_locked = true;
      return 5;
    }

    if (sim800_wait_for("READY", 50))
      return 0;

    pin_locked = true;
    return 6;
  }

  return 7;
}

uint8_t sim800_test(void) {
  const char *cmd = "AT\r\n";

  HAL_UART_Transmit(&huart2, (uint8_t *)cmd, strlen(cmd), HAL_MAX_DELAY);

  if (sim800_wait_for_ok(2000))
    return 0;

  return 1;
}

// --- AT+CCID ---
uint8_t sim800_get_ccid(void) {
  const char *cmd = "AT+CCID\r\n";
  HAL_UART_Transmit(&huart2, (uint8_t *)cmd, strlen(cmd), HAL_MAX_DELAY);

  // opcjonalnie możesz sprawdzić OK
  if (sim800_wait_for_ok(2000))
    return 0;
  return 1;
}

// --- AT+CSQ ---
uint8_t sim800_get_csq(void) {
  const char *cmd = "AT+CSQ\r\n";
  HAL_UART_Transmit(&huart2, (uint8_t *)cmd, strlen(cmd), HAL_MAX_DELAY);

  if (sim800_wait_for_ok(2000))
    return 0;
  return 1;
}

// --- AT+CREG? ---
uint8_t sim800_get_creg(void) {
  const char *cmd = "AT+CREG?\r\n";
  HAL_UART_Transmit(&huart2, (uint8_t *)cmd, strlen(cmd), HAL_MAX_DELAY);

  if (sim800_wait_for("+CREG: 0,1", 2000))
    return 0;
  return 1;
}

// --- AT+CGATT? ---
uint8_t sim800_get_cgatt(void) {
  const char *cmd = "AT+CGATT?\r\n";
  HAL_UART_Transmit(&huart2, (uint8_t *)cmd, strlen(cmd), HAL_MAX_DELAY);

  if (sim800_wait_for("+CGATT: 1", 2000))
    return 0;
  return 1;
}

// --- AT+SAPBR=0,1 ---
uint8_t sim800_sapbr_clear(void) {
  const char *cmd = "AT+SAPBR=0,1\r\n";
  HAL_UART_Transmit(&huart2, (uint8_t *)cmd, strlen(cmd), HAL_MAX_DELAY);

  // tu może chwilę poczekać bo moduł czasem potrzebuje
  HAL_Delay(2000);

  if (sim800_wait_for("OK", 2000))
    return 0;
  return 1;
}

// Funkcja pomocnicza: wysyła komendę i czeka na OK (max timeout w ms)
static bool sim800_send_cmd_ok(const char *cmd, uint32_t timeout) {
  HAL_UART_Transmit(&huart2, (uint8_t *)cmd, strlen(cmd), HAL_MAX_DELAY);
  return sim800_wait_for("OK", timeout);
}

uint8_t sim800_activate_apn(void) {
  if (!sim800_send_cmd_ok("AT+SAPBR=1,1\r\n", 5000))
    return 1;
  return 0;
}

// --- Ustawienie APN ---
uint8_t sim800_setup_apn(void) {
  char cmd[64];

  // 1. Ustaw USER
  sprintf(cmd, "AT+SAPBR=3,1,\"USER\",\"%s\"\r\n", SIM800_USER);
  if (!sim800_send_cmd_ok(cmd, 5000))
    return 1;

  // 2. Ustaw PWD
  sprintf(cmd, "AT+SAPBR=3,1,\"PWD\",\"%s\"\r\n", SIM800_PWD);
  if (!sim800_send_cmd_ok(cmd, 5000))
    return 2;

  // 3. Ustaw Contype
  sprintf(cmd, "AT+SAPBR=3,1,\"Contype\",\"GPRS\"\r\n");
  if (!sim800_send_cmd_ok(cmd, 5000))
    return 3;

  // 4. Ustaw APN
  sprintf(cmd, "AT+SAPBR=3,1,\"APN\",\"%s\"\r\n", SIM800_APN);
  if (!sim800_send_cmd_ok(cmd, 5000))
    return 4;

  return 0; // wszystko OK
}

uint8_t sim800_check_ip(void)
{
    const char *cmd = "AT+SAPBR=2,1\r\n";

    // Wyślij komendę do SIM800
    HAL_UART_Transmit(&huart2, (uint8_t*)cmd, strlen(cmd), HAL_MAX_DELAY);

    // Poczekaj maksymalnie 15 sekund na OK
    if (sim800_wait_for("OK", 15000))
        return 0; // IP OK, odpowiedź OK od modułu

    return 1; // timeout lub brak OK
}

uint8_t sim800_http_init(void)
{
    const char *cmd_httpinit = "AT+HTTPINIT\r\n";
    const char *cmd_cid      = "AT+HTTPPARA=\"CID\",1\r\n";

    // 1. HTTPINIT
    HAL_UART_Transmit(&huart2, (uint8_t*)cmd_httpinit, strlen(cmd_httpinit), HAL_MAX_DELAY);
    if (!sim800_wait_for("OK", 5000))
        return 1; // błąd inicjalizacji HTTP

    // 2. HTTPPARA CID
    HAL_UART_Transmit(&huart2, (uint8_t*)cmd_cid, strlen(cmd_cid), HAL_MAX_DELAY);
    if (!sim800_wait_for("OK", 5000))
        return 2; // błąd ustawienia CID

    return 0; // wszystko OK
}

uint8_t sim800_set_http_url(const char *url)
{
    char cmd[256]; // dopasuj rozmiar w razie potrzeby
    snprintf(cmd, sizeof(cmd), "AT+HTTPPARA=\"URL\",\"%s\"\r\n", url);

    HAL_UART_Transmit(&huart2, (uint8_t*)cmd, strlen(cmd), HAL_MAX_DELAY);
    if (!sim800_wait_for("OK", 5000))
        return 1; // błąd ustawienia URL

    return 0; // OK
}

// --- Wykonanie HTTP GET ---
uint8_t sim800_http_go(uint32_t timeout)
{
    const char *cmd = "AT+HTTPACTION=0\r\n";

    HAL_UART_Transmit(&huart2, (uint8_t*)cmd, strlen(cmd), HAL_MAX_DELAY);
    if (!sim800_wait_for("OK", 5000))
        return 1; // brak potwierdzenia rozpoczęcia

    // czekamy na +HTTPACTION: 0,XXX,YYY
    if (!sim800_wait_for("+HTTPACTION: 0,200,2", timeout))
        return 2; // brak odpowiedzi statusowej

    return 0; // OK, odpowiedź modułu przyszła
}