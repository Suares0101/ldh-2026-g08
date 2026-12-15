#include <avr/interrupt.h>
#include <avr/io.h>
#include <avr/pgmspace.h>
#include <util/atomic.h>
#include "buttons.h"
#include "buzzer.h"
#include "config.h"
#include "presets.h"
#include "serial_modes.h"
#include "uart.h"

// Botões: B1/B2 tocam as músicas 1/2 (modo 1); B3 muda de modo. LED aceso = modo atual.
static SystemMode current_mode = MODE_PRESETS;

// Para tudo o que estava a tocar, limpa receções a meio e acende só o LED do novo modo.
static void set_mode(SystemMode mode) {
  uint8_t i;
  current_mode = mode;
  preset_stop_playback();
  buzzer_stop_all();
  serial_modes_reset();

  // Atómico: os LEDs partilham as portas B e D com os buzzers, que o Timer2 altera.
  ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {
    for (i = 0; i < BUZZER_COUNT; ++i) {
      if (i + 1U == (uint8_t)current_mode) {
        *LED_PINS[i].port |= LED_PINS[i].mask;
      } else {
        *LED_PINS[i].port &= (uint8_t)~LED_PINS[i].mask;
      }
    }
  }

  uart_write_string_P(PSTR("Modo "));
  uart_write_u16((uint8_t)current_mode);
  uart_write_string_P(PSTR("\r\n"));
}

// LEDs como saída e apagados; botões e buzzers são configurados nos seus init.
static void init_system(void) {
  uint8_t i;

  for (i = 0; i < BUZZER_COUNT; ++i) {
    *LED_PINS[i].ddr |= LED_PINS[i].mask;
    *LED_PINS[i].port &= (uint8_t)~LED_PINS[i].mask;
  }

  buzzer_init();
  uart_init();
  buttons_init();
  set_mode(MODE_PRESETS);
  uart_write_string_P(PSTR("Pronto: B3 muda de modo; modo 2 usa B1_300_250.\r\n"));
  sei();  // o Timer2 (buzzers e relógio) só começa a contar a partir daqui
}

// Sem bloqueios: cada modo só faz uma pequena tarefa por volta.
static void update_system(void) {
  if (button_pressed(2U)) {
    const SystemMode next_mode =
        current_mode == MODE_RECORD ? MODE_PRESETS : (SystemMode)(current_mode + 1);
    set_mode(next_mode);
  }

  if (current_mode == MODE_PRESETS) {
    if (button_pressed(0U)) {
      preset_play(1U);
    }
    if (button_pressed(1U)) {
      preset_play(2U);
    }
    preset_update();
  } else if (current_mode == MODE_LIVE) {
    serial_mode_live_update();
  } else {
    serial_mode_record_update();
  }
}

int main(void) {
  init_system();
  for (;;) {
    update_system();
  }
}
