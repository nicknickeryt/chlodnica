#include "display.h"
void display_init() {
  ILI9488_Init();

  HAL_Delay(1000);
  setRotation(1);

  fillScreen(ILI9488_RED);
  ILI9488_printText("siema", 10, 10, ILI9488_WHITE, ILI9488_RED, 3);
}