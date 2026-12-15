#ifndef CONFIG_H
#define CONFIG_H

#include <avr/io.h>
#include <stdint.h>

#define BUZZER_COUNT 3U
#define MAX_SLOTS 2U                    // músicas guardadas na EEPROM (B1 e B2)
#define MAX_EVENTS 255U                 // eventos por música
#define EVENT_SIZE 3U                   // na trama: canal, nota, duração
#define EEPROM_MAGIC 0xA6U              // marca um slot com gravação completa
#define EEPROM_EVENT_SIZE 2U            // na EEPROM: canal+nota juntos, duração
#define SLOT_SIZE (2U + MAX_EVENTS * EEPROM_EVENT_SIZE) // magic + contagem + eventos
#define MIDI_HEADER 0xAAU               // primeiro byte da trama do modo 3
#define MAX_FRAME_DATA (MAX_EVENTS * EVENT_SIZE)

// Limites aceites (iguais aos do midi_para_trama.pyw); duração em unidades de 10 ms.
#define MIDI_MIN_NOTE 60U
#define MIDI_MAX_NOTE 95U
#define MIDI_MIN_DURATION 5U
#define MIDI_MAX_DURATION 200U
#define LIVE_MIN_FREQUENCY 100U
#define LIVE_MAX_FREQUENCY 2400U

typedef enum {
  MODE_PRESETS = 1,
  MODE_LIVE = 2,
  MODE_RECORD = 3
} SystemMode;

// Um pino de I/O: registos da sua porta e máscara do bit.
typedef struct {
  volatile uint8_t *port;
  volatile uint8_t *ddr;
  volatile uint8_t *pin;
  uint8_t mask;
} IoPin;

#define IO_PB(n) {&PORTB, &DDRB, &PINB, _BV(n)}
#define IO_PD(n) {&PORTD, &DDRD, &PIND, _BV(n)}

// Pinos da placa final (esquemático em hardware/):
// buzzers BUZ1 = PD3, BUZ2 = PD6, BUZ3 = PB1;
// botões  BTN1 = PD2, BTN2 = PB0, BTN3 = PD4;
// LEDs    verde = PD5 (modo 1), amarelo = PD7 (modo 2), vermelho = PB2 (modo 3).
// Os pinos dos buzzers não podem mudar só aqui: são as saídas OC2B, OC0A e OC1A
// dos timers usados em src/buzzer.c.
static const IoPin BUZZER_PINS[BUZZER_COUNT] = {IO_PD(PD3), IO_PD(PD6), IO_PB(PB1)};
static const IoPin BUTTON_PINS[BUZZER_COUNT] = {IO_PD(PD2), IO_PB(PB0), IO_PD(PD4)};
static const IoPin LED_PINS[BUZZER_COUNT] = {IO_PD(PD5), IO_PD(PD7), IO_PB(PB2)};

#endif
