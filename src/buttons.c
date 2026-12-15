#include <avr/io.h>
#include <stdbool.h>
#include <stdint.h>
#include "buttons.h"
#include "config.h"

static uint8_t pressed_state;

void buttons_init(void) {
  uint8_t i;

  // Entradas com pull-up interno (a placa também tem pull-up externo).
  for (i = 0; i < BUZZER_COUNT; ++i) {
    *BUTTON_PINS[i].ddr &= (uint8_t)~BUTTON_PINS[i].mask;
    *BUTTON_PINS[i].port |= BUTTON_PINS[i].mask;
  }
  pressed_state = 0U;
}

bool button_pressed(uint8_t index) {
  bool pressed;

  if (index >= BUZZER_COUNT) {
    return false;
  }

  if ((*BUTTON_PINS[index].pin & BUTTON_PINS[index].mask) != 0U) {
    pressed_state &= (uint8_t)~(1U << index);
    return false;
  }

  pressed = (pressed_state & (uint8_t)(1U << index)) == 0U;
  if (pressed) {
    pressed_state |= (uint8_t)(1U << index);
  }
  return pressed;
}
