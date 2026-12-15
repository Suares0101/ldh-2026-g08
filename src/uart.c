#include <avr/interrupt.h>
#include <avr/io.h>
#include <avr/pgmspace.h>
#include "uart.h"

// Receção por interrupção para um buffer circular: a USART só guarda 2 bytes,
// e enquanto o programa envia uma resposta (≈ 1 ms por byte a 9600 baud) os
// bytes seguintes perdiam-se. Se o buffer encher, os bytes novos são descartados.
#define RX_BUFFER_SIZE 64U  // potência de 2
#define RX_BUFFER_MASK (RX_BUFFER_SIZE - 1U)

static volatile uint8_t rx_buffer[RX_BUFFER_SIZE];
static volatile uint8_t rx_head;  // escrito só pela ISR
static volatile uint8_t rx_tail;  // escrito só por uart_read

void uart_init(void) {
  const uint16_t divisor = (uint16_t)(F_CPU / (16UL * 9600UL) - 1UL);
  rx_head = 0;
  rx_tail = 0;
  UCSR0A = 0;
  UBRR0H = (uint8_t)(divisor >> 8);
  UBRR0L = (uint8_t)divisor;
  UCSR0C = _BV(UCSZ01) | _BV(UCSZ00);
  UCSR0B = _BV(RXEN0) | _BV(TXEN0) | _BV(RXCIE0);
}

ISR(USART_RX_vect) {
  const uint8_t value = UDR0;
  const uint8_t next = (uint8_t)((rx_head + 1U) & RX_BUFFER_MASK);
  if (next != rx_tail) {
    rx_buffer[rx_head] = value;
    rx_head = next;
  }
}

bool uart_read(uint8_t *value) {
  const uint8_t tail = rx_tail;
  if (tail == rx_head) {
    return false;
  }
  *value = rx_buffer[tail];
  rx_tail = (uint8_t)((tail + 1U) & RX_BUFFER_MASK);
  return true;
}

// Descarta os bytes recebidos que ainda não foram lidos.
void uart_rx_clear(void) {
  rx_tail = rx_head;
}

void uart_write(uint8_t value) {
  while ((UCSR0A & _BV(UDRE0)) == 0U) {
  }
  UDR0 = value;
}

void uart_write_string_P(const char *text) {
  uint8_t value;
  while ((value = pgm_read_byte(text++)) != '\0') {
    uart_write(value);
  }
}

void uart_write_u16(uint16_t value) {
  char digits[5];
  uint8_t length = 0;
  do {
    digits[length++] = (char)('0' + value % 10U);
    value /= 10U;
  } while (value > 0U);
  while (length > 0U) {
    uart_write((uint8_t)digits[--length]);
  }
}
