#include <avr/interrupt.h>
#include <avr/io.h>
#include <util/atomic.h>
#include "buzzer.h"
#include "config.h"

// Cada buzzer está na saída de comparação de um timer próprio, em CTC com toggle,
// por isso o tom é gerado em hardware e os três tocam de forma independente:
//   BUZ1 = PD3 = OC2B (Timer2), BUZ2 = PD6 = OC0A (Timer0), BUZ3 = PB1 = OC1A (Timer1).
//   f = F_CPU / (2 * N * (1 + OCR)), com N = prescaler.
//
// Base de tempo: o Timer0 nunca pára. A sua interrupção de comparação soma ao
// relógio os ciclos de CPU de cada período, (1 + OCR0A) * N, quer esteja a dar a
// nota do BUZ2 quer esteja parado em 1 ms (BUZ2 em silêncio). Durante uma nota
// grave no BUZ2 o relógio avança aos saltos de até ~5 ms (100 Hz).

#define CYCLES_PER_MS ((uint32_t)F_CPU / 1000UL)
#define BUZ1 0U
#define BUZ2 1U
#define BUZ3 2U

typedef struct {
  uint16_t divisor;
  uint8_t cs;  // bits CSx2..CSx0 do TCCRxB
} Prescaler;

// Timer0 e Timer1 têm os mesmos prescalers; o Timer2 tem mais dois (32 e 128).
static const Prescaler TIMER01_PRESCALERS[] = {
  {1U, 1U}, {8U, 2U}, {64U, 3U}, {256U, 4U}, {1024U, 5U}
};
static const Prescaler TIMER2_PRESCALERS[] = {
  {1U, 1U}, {8U, 2U}, {32U, 3U}, {64U, 4U}, {128U, 5U}, {256U, 6U}, {1024U, 7U}
};
#define TIMER01_PRESCALER_COUNT (sizeof(TIMER01_PRESCALERS) / sizeof(TIMER01_PRESCALERS[0]))
#define TIMER2_PRESCALER_COUNT (sizeof(TIMER2_PRESCALERS) / sizeof(TIMER2_PRESCALERS[0]))

// Timer0 com o BUZ2 em silêncio: N = 64, OCR0A = 249 -> uma interrupção por ms.
#define TIMER0_IDLE_OCR 249U
#define TIMER0_IDLE_PRESCALER 2U  // índice de N = 64 em TIMER01_PRESCALERS

// Partilhados com a interrupção do Timer0: só mexer com as interrupções desligadas.
static volatile uint16_t remaining_ms[BUZZER_COUNT];  // 0 = buzzer em silêncio
static volatile uint32_t elapsed_ms;
static volatile uint32_t pending_cycles;  // ciclos ainda não convertidos em ms
static volatile uint32_t timer0_period_cycles;  // (1 + OCR0A) * N
static volatile uint16_t timer0_divisor;  // N atual do Timer0

// Frequências das notas MIDI 60 (dó central) a 95, em Hz.
static const uint16_t NOTE_FREQUENCIES[MIDI_MAX_NOTE - MIDI_MIN_NOTE + 1U] = {
  262, 277, 294, 311, 330, 349, 370, 392, 415, 440, 466, 494,
  523, 554, 587, 622, 659, 698, 740, 784, 831, 880, 932, 988,
  1047, 1109, 1175, 1245, 1319, 1397, 1480, 1568, 1661, 1760, 1865, 1976
};

// Escolhe o menor prescaler em que o OCR cabe no timer (erro de arredondamento
// abaixo de 2 % em 100–2400 Hz). Devolve o índice do prescaler na tabela.
static uint8_t choose_timing(uint16_t frequency, const Prescaler *table,
                             uint8_t count, uint16_t max_ocr, uint16_t *ocr) {
  uint8_t i;

  for (i = 0; i < count; ++i) {
    const uint32_t divisor = 2UL * table[i].divisor * frequency;
    const uint32_t top = ((uint32_t)F_CPU + divisor / 2U) / divisor;
    if (top == 0U) {
      *ocr = 0U;
      return i;
    }
    if (top - 1U <= max_ocr) {
      *ocr = (uint16_t)(top - 1U);
      return i;
    }
  }

  // Frequência demasiado baixa para o timer: fica na mais grave possível.
  *ocr = max_ocr;
  return (uint8_t)(count - 1U);
}

// Muda o período do Timer0 sem perder tempo no relógio: soma os ciclos já
// contados no período a meio antes de recomeçar a contagem.
// Chamar com as interrupções desligadas (ATOMIC_BLOCK ou dentro da ISR).
static void timer0_set_period(uint8_t ocr, uint8_t prescaler_index) {
  const Prescaler *prescaler = &TIMER01_PRESCALERS[prescaler_index];
  uint8_t count;

  TCCR0B = 0;  // pára o contador enquanto se muda
  count = TCNT0;
  if ((TIFR0 & _BV(OCF0A)) != 0U) {
    // Houve uma comparação que a ISR ainda não tratou: conta já esse período.
    pending_cycles += timer0_period_cycles;
    TIFR0 = _BV(OCF0A);
  }
  pending_cycles += (uint32_t)count * timer0_divisor;

  TCNT0 = 0;
  OCR0A = ocr;
  timer0_divisor = prescaler->divisor;
  timer0_period_cycles = (uint32_t)(ocr + 1U) * prescaler->divisor;
  TCCR0B = prescaler->cs;
}

// Desliga a saída do timer e põe o pino a zero. Interrupções desligadas.
static void output_off(uint8_t index) {
  switch (index) {
    case BUZ1:
      TCCR2B = 0;                            // Timer2 parado
      TCCR2A &= (uint8_t)~_BV(COM2B0);
      break;
    case BUZ2:
      TCCR0A &= (uint8_t)~_BV(COM0A0);
      timer0_set_period(TIMER0_IDLE_OCR, TIMER0_IDLE_PRESCALER);  // continua como relógio
      break;
    case BUZ3:
      TCCR1B = _BV(WGM12);                   // Timer1 parado
      TCCR1A &= (uint8_t)~_BV(COM1A0);
      break;
    default:
      return;
  }
  *BUZZER_PINS[index].port &= (uint8_t)~BUZZER_PINS[index].mask;
}

// Põe o timer do buzzer a gerar a frequência pedida. Interrupções desligadas.
static void output_on(uint8_t index, uint16_t frequency) {
  uint16_t ocr;
  uint8_t prescaler;

  switch (index) {
    case BUZ1:
      prescaler = choose_timing(frequency, TIMER2_PRESCALERS, TIMER2_PRESCALER_COUNT,
                                255U, &ocr);
      TCCR2B = 0;
      TCNT2 = 0;
      OCR2A = (uint8_t)ocr;  // TOP: define a frequência
      OCR2B = 0;             // OC2B muda de estado uma vez por período
      TCCR2A = _BV(WGM21) | _BV(COM2B0);
      TCCR2B = TIMER2_PRESCALERS[prescaler].cs;
      break;
    case BUZ2:
      prescaler = choose_timing(frequency, TIMER01_PRESCALERS, TIMER01_PRESCALER_COUNT,
                                255U, &ocr);
      TCCR0A = _BV(WGM01) | _BV(COM0A0);
      timer0_set_period((uint8_t)ocr, prescaler);
      break;
    case BUZ3:
      prescaler = choose_timing(frequency, TIMER01_PRESCALERS, TIMER01_PRESCALER_COUNT,
                                65535U, &ocr);
      TCCR1B = _BV(WGM12);
      TCNT1 = 0;
      OCR1A = ocr;
      TCCR1A = _BV(COM1A0);
      TCCR1B = _BV(WGM12) | TIMER01_PRESCALERS[prescaler].cs;
      break;
    default:
      break;
  }
}

void buzzer_init(void) {
  uint8_t i;

  for (i = 0; i < BUZZER_COUNT; ++i) {
    *BUZZER_PINS[i].ddr |= BUZZER_PINS[i].mask;
    *BUZZER_PINS[i].port &= (uint8_t)~BUZZER_PINS[i].mask;
    remaining_ms[i] = 0;
  }

  elapsed_ms = 0;
  pending_cycles = 0;

  // Timer2 (BUZ1) e Timer1 (BUZ3): CTC, parados e com a saída desligada.
  TIMSK2 = 0;
  TCCR2B = 0;
  TCCR2A = _BV(WGM21);
  TIMSK1 = 0;
  TCCR1A = 0;
  TCCR1B = _BV(WGM12);

  // Timer0 (BUZ2 + relógio): CTC a 1 ms, saída desligada, interrupção ligada.
  TCCR0B = 0;
  TCCR0A = _BV(WGM01);
  TCNT0 = 0;
  timer0_divisor = TIMER01_PRESCALERS[TIMER0_IDLE_PRESCALER].divisor;
  timer0_period_cycles = 0;
  timer0_set_period(TIMER0_IDLE_OCR, TIMER0_IDLE_PRESCALER);
  pending_cycles = 0;
  TIFR0 = _BV(OCF0A);
  TIMSK0 = _BV(OCIE0A);
}

// Cala o buzzer e põe o pino a zero.
void buzzer_stop(uint8_t index) {
  if (index >= BUZZER_COUNT) {
    return;
  }

  ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {
    remaining_ms[index] = 0;
    output_off(index);
  }
}

void buzzer_stop_all(void) {
  uint8_t i;
  for (i = 0; i < BUZZER_COUNT; ++i) {
    buzzer_stop(i);
  }
}

// Toca em segundo plano (o timer gera o tom e a ISR do Timer0 conta a duração);
// frequência ou duração 0 = silêncio.
void buzzer_start(uint8_t index, uint16_t frequency, uint16_t duration_ms) {
  if (index >= BUZZER_COUNT) {
    return;
  }
  if (frequency == 0U || duration_ms == 0U) {
    buzzer_stop(index);
    return;
  }

  ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {
    remaining_ms[index] = duration_ms;
    output_on(index, frequency);
  }
}

// Milissegundos desde o arranque, contados pelo Timer0 (não usa o millis() do Arduino).
uint32_t buzzer_millis(void) {
  uint32_t now;
  ATOMIC_BLOCK(ATOMIC_RESTORESTATE) {
    now = elapsed_ms;
  }
  return now;
}

// Devolve 0 (silêncio) para a nota 0 ou fora da gama 60..95.
uint16_t midi_note_frequency(uint8_t note) {
  if (note < MIDI_MIN_NOTE || note > MIDI_MAX_NOTE) {
    return 0;
  }
  return NOTE_FREQUENCIES[note - MIDI_MIN_NOTE];
}

// Corre a cada período do Timer0 (1 ms em silêncio; 0,2–5 ms com nota no BUZ2):
// avança o relógio e cala os buzzers cuja duração acabou.
ISR(TIMER0_COMPA_vect) {
  uint16_t ms = 0;
  uint8_t i;

  pending_cycles += timer0_period_cycles;
  while (pending_cycles >= CYCLES_PER_MS) {
    pending_cycles -= CYCLES_PER_MS;
    ++ms;
  }
  if (ms == 0U) {
    return;
  }
  elapsed_ms += ms;

  for (i = 0; i < BUZZER_COUNT; ++i) {
    if (remaining_ms[i] == 0U) {
      continue;
    }
    if (remaining_ms[i] <= ms) {
      remaining_ms[i] = 0;
      output_off(i);
    } else {
      remaining_ms[i] -= ms;
    }
  }
}
