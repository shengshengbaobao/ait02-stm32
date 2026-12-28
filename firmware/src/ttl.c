#include "ttl.h"

#include <string.h>

#include "bsp/board_api.h"
#include "tusb.h"

// CDC interface 0 is the relay command console, interface 1 is the raw TTL port.
#define TTL_CONSOLE_ITF 0u
#define TTL_BRIDGE_ITF 1u

#if defined(BOARD_FAMILY_RP2040)

#include "hardware/gpio.h"
#include "hardware/uart.h"

// RP2040-Zero through-hole pads "0" and "1" are UART0 TX/RX.
#define TTL_UART uart0
#define TTL_TX_PIN 0u
#define TTL_RX_PIN 1u

#define TTL_RING_SIZE 4096u
#define TTL_RING_MASK (TTL_RING_SIZE - 1u)
#define TTL_TX_PENDING_SIZE 256u

static uint32_t ttl_baud = 115200u;  // typical ONT console speed
static uint32_t rx_total;
static uint32_t tx_total;
static uint32_t rx_dropped;

static uint8_t rx_ring[TTL_RING_SIZE];
static uint32_t ring_head;  // next write slot
static uint32_t ring_tail;  // oldest unread byte
static uint32_t ring_count; // unread bytes held in rx_ring

// Bytes read from USB that still need to go out on UART0 TX.
static uint8_t tx_pending[TTL_TX_PENDING_SIZE];
static uint32_t tx_head;
static uint32_t tx_tail;
static uint32_t tx_count;

static void ring_push(uint8_t b) {
  if (ring_count == TTL_RING_SIZE) {
    // Keep the newest data: drop the oldest captured byte.
    ring_tail = (ring_tail + 1u) & TTL_RING_MASK;
    ring_count--;
    rx_dropped++;
  }
  rx_ring[ring_head] = b;
  ring_head = (ring_head + 1u) & TTL_RING_MASK;
  ring_count++;
}

void ttl_init(void) {
  gpio_set_function(TTL_TX_PIN, UART_FUNCSEL_NUM(TTL_UART, TTL_TX_PIN));
  gpio_set_function(TTL_RX_PIN, UART_FUNCSEL_NUM(TTL_UART, TTL_RX_PIN));
  // Idle-high when no modem TX is wired to GP1, avoids floating RX noise.
  gpio_pull_up(TTL_RX_PIN);
  uart_init(TTL_UART, ttl_baud);
  uart_set_format(TTL_UART, 8, 1, UART_PARITY_NONE);
  uart_set_hw_flow(TTL_UART, false, false);
  uart_set_fifo_enabled(TTL_UART, true);
}

void ttl_poll(void) {
  bool flush_bridge = false;

  // Modem -> RP2040 GP1 -> USB CDC interface 1 + capture ring.
  while (uart_is_readable(TTL_UART)) {
    uint8_t b = (uint8_t)uart_getc(TTL_UART);
    ring_push(b);
    rx_total++;
    // Stream whenever the bridge port is opened on the host; do not require
    // DTR because many serial tools open a port without asserting it.
    if (tud_cdc_n_ready(TTL_BRIDGE_ITF) &&
        tud_cdc_n_write_available(TTL_BRIDGE_ITF) > 0u) {
      tud_cdc_n_write(TTL_BRIDGE_ITF, &b, 1u);
      flush_bridge = true;
    }
  }
  if (flush_bridge) {
    tud_cdc_n_write_flush(TTL_BRIDGE_ITF);
  }

  // USB CDC interface 1 -> pending buffer.
  if (tud_cdc_n_available(TTL_BRIDGE_ITF)) {
    uint8_t tmp[64];
    uint32_t n = tud_cdc_n_read(TTL_BRIDGE_ITF, tmp, sizeof(tmp));
    for (uint32_t i = 0; i < n; i++) {
      if (tx_count < sizeof(tx_pending)) {
        tx_pending[tx_head] = tmp[i];
        tx_head = (tx_head + 1u) % sizeof(tx_pending);
        tx_count++;
      }
    }
  }

  // Pending buffer -> RP2040 GP0 -> modem RX.
  while (tx_count > 0u && uart_is_writable(TTL_UART)) {
    uart_putc_raw(TTL_UART, (char)tx_pending[tx_tail]);
    tx_tail = (tx_tail + 1u) % sizeof(tx_pending);
    tx_count--;
    tx_total++;
  }
}

bool ttl_available(void) {
  return true;
}

uint32_t ttl_get_baud(void) {
  return ttl_baud;
}

bool ttl_set_baud(uint32_t baud) {
  if (baud < 300u || baud > 2000000u) return false;
  ttl_baud = baud;
  uart_set_baudrate(TTL_UART, baud);
  return true;
}

void ttl_send(const char *data, uint32_t len) {
  for (uint32_t i = 0; i < len; i++) {
    uart_putc_raw(TTL_UART, data[i]);
    tx_total++;
  }
}

uint32_t ttl_dump(uint32_t max_bytes) {
  // Limit to what the console TX FIFO can take right now; never block here
  // because this runs from the CDC RX callback inside tud_task().
  uint32_t space = tud_cdc_n_write_available(TTL_CONSOLE_ITF);
  uint32_t n = ring_count;
  if (n > max_bytes) n = max_bytes;
  if (n > space) n = space;
  if (n == 0u) return 0u;

  uint32_t first = TTL_RING_SIZE - ring_tail;
  if (first > n) first = n;
  tud_cdc_n_write(TTL_CONSOLE_ITF, &rx_ring[ring_tail], first);
  if (n > first) {
    tud_cdc_n_write(TTL_CONSOLE_ITF, &rx_ring[0], n - first);
  }
  ring_tail = (ring_tail + n) & TTL_RING_MASK;
  ring_count -= n;
  tud_cdc_n_write_flush(TTL_CONSOLE_ITF);
  return n;
}

void ttl_clear(void) {
  ring_head = 0;
  ring_tail = 0;
  ring_count = 0;
  rx_total = 0;
  tx_total = 0;
  rx_dropped = 0;
}

const char *ttl_tx_pin_name(void) {
  return "GP0";
}

const char *ttl_rx_pin_name(void) {
  return "GP1";
}

uint32_t ttl_rx_bytes(void) {
  return rx_total;
}

uint32_t ttl_tx_bytes(void) {
  return tx_total;
}

uint32_t ttl_dropped_bytes(void) {
  return rx_dropped;
}

uint32_t ttl_pending_bytes(void) {
  return ring_count;
}

#elif defined(BOARD_FAMILY_STM32F1)

#include "stm32f1xx.h"

// STM32F103 USART1 on PA9 (TX) / PA10 (RX), 3.3V TTL levels.
// PA9  -> modem RX (光猫 RX)
// PA10 <- modem TX (光猫 TX)
#define TTL_UART USART1

#define TTL_RING_SIZE 4096u
#define TTL_RING_MASK (TTL_RING_SIZE - 1u)
#define TTL_TX_PENDING_SIZE 256u

static uint32_t ttl_baud = 115200u;  // typical ONT console speed
static uint32_t rx_total;
static uint32_t tx_total;
static uint32_t rx_dropped;

static uint8_t rx_ring[TTL_RING_SIZE];
static uint32_t ring_head;  // next write slot
static uint32_t ring_tail;  // oldest unread byte
static uint32_t ring_count; // unread bytes held in rx_ring

// Bytes read from USB that still need to go out on USART1 TX.
static uint8_t tx_pending[TTL_TX_PENDING_SIZE];
static uint32_t tx_head;
static uint32_t tx_tail;
static uint32_t tx_count;

static void ring_push(uint8_t b) {
  if (ring_count == TTL_RING_SIZE) {
    // Keep the newest data: drop the oldest captured byte.
    ring_tail = (ring_tail + 1u) & TTL_RING_MASK;
    ring_count--;
    rx_dropped++;
  }
  rx_ring[ring_head] = b;
  ring_head = (ring_head + 1u) & TTL_RING_MASK;
  ring_count++;
}

static void usart_apply_baud(uint32_t baud) {
  // TinyUSB STM32F1 BSP runs from 72 MHz PCLK2: BRR = round(72e6 / baud).
  TTL_UART->BRR = (72000000u + (baud / 2u)) / baud;
}

void ttl_init(void) {
  RCC->APB2ENR |= RCC_APB2ENR_IOPAEN | RCC_APB2ENR_USART1EN;
  (void)RCC->APB2ENR;  // read-back barrier

  // PA9: alternate-function push-pull, 50 MHz. PA10: input with pull-up.
  uint32_t crh = GPIOA->CRH;
  crh &= ~((0xFu << 4) | (0xFu << 8));
  crh |= (0xBu << 4);  // PA9  CNF=10 (AF push-pull), MODE=11 (50 MHz)
  crh |= (0x8u << 8);  // PA10 CNF=10 (input PU/PD), MODE=00
  GPIOA->CRH = crh;
  GPIOA->BSRR = (1u << 10);  // pull-up on PA10 (idle high)

  TTL_UART->CR1 = 0;
  TTL_UART->CR2 = 0;
  TTL_UART->CR3 = 0;
  usart_apply_baud(ttl_baud);
  TTL_UART->CR1 = USART_CR1_UE | USART_CR1_TE | USART_CR1_RE;
}

void ttl_poll(void) {
  bool flush_bridge = false;

  // Modem -> PA10 -> USB CDC interface 1 + capture ring.
  for (;;) {
    uint32_t sr = TTL_UART->SR;
    if (sr & USART_SR_RXNE) {
      uint8_t b = (uint8_t)(TTL_UART->DR & 0xFFu);
      ring_push(b);
      rx_total++;
      // Stream whenever the bridge port is opened on the host; do not
      // require DTR because many serial tools open a port without asserting it.
      if (tud_cdc_n_ready(TTL_BRIDGE_ITF) &&
          tud_cdc_n_write_available(TTL_BRIDGE_ITF) > 0u) {
        tud_cdc_n_write(TTL_BRIDGE_ITF, &b, 1u);
        flush_bridge = true;
      }
    } else if (sr & USART_SR_ORE) {
      // Clear overrun (SR read followed by DR read).
      (void)TTL_UART->DR;
      break;
    } else {
      break;
    }
  }
  if (flush_bridge) {
    tud_cdc_n_write_flush(TTL_BRIDGE_ITF);
  }

  // USB CDC interface 1 -> pending buffer.
  if (tud_cdc_n_available(TTL_BRIDGE_ITF)) {
    uint8_t tmp[64];
    uint32_t n = tud_cdc_n_read(TTL_BRIDGE_ITF, tmp, sizeof(tmp));
    for (uint32_t i = 0; i < n; i++) {
      if (tx_count < sizeof(tx_pending)) {
        tx_pending[tx_head] = tmp[i];
        tx_head = (tx_head + 1u) % sizeof(tx_pending);
        tx_count++;
      }
    }
  }

  // Pending buffer -> PA9 -> modem RX.
  while (tx_count > 0u && (TTL_UART->SR & USART_SR_TXE) != 0u) {
    TTL_UART->DR = tx_pending[tx_tail];
    tx_tail = (tx_tail + 1u) % sizeof(tx_pending);
    tx_count--;
    tx_total++;
  }
}

bool ttl_available(void) {
  return true;
}

uint32_t ttl_get_baud(void) {
  return ttl_baud;
}

bool ttl_set_baud(uint32_t baud) {
  if (baud < 300u || baud > 2000000u) return false;
  ttl_baud = baud;
  usart_apply_baud(baud);
  return true;
}

void ttl_send(const char *data, uint32_t len) {
  for (uint32_t i = 0; i < len; i++) {
    while ((TTL_UART->SR & USART_SR_TXE) == 0u) {
    }
    TTL_UART->DR = (uint8_t)data[i];
    tx_total++;
  }
}

uint32_t ttl_dump(uint32_t max_bytes) {
  // Limit to what the console TX FIFO can take right now; never block here
  // because this runs from the CDC RX callback inside tud_task().
  uint32_t space = tud_cdc_n_write_available(TTL_CONSOLE_ITF);
  uint32_t n = ring_count;
  if (n > max_bytes) n = max_bytes;
  if (n > space) n = space;
  if (n == 0u) return 0u;

  uint32_t first = TTL_RING_SIZE - ring_tail;
  if (first > n) first = n;
  tud_cdc_n_write(TTL_CONSOLE_ITF, &rx_ring[ring_tail], first);
  if (n > first) {
    tud_cdc_n_write(TTL_CONSOLE_ITF, &rx_ring[0], n - first);
  }
  ring_tail = (ring_tail + n) & TTL_RING_MASK;
  ring_count -= n;
  tud_cdc_n_write_flush(TTL_CONSOLE_ITF);
  return n;
}

void ttl_clear(void) {
  ring_head = 0;
  ring_tail = 0;
  ring_count = 0;
  rx_total = 0;
  tx_total = 0;
  rx_dropped = 0;
}

const char *ttl_tx_pin_name(void) {
  return "PA9";
}

const char *ttl_rx_pin_name(void) {
  return "PA10";
}

uint32_t ttl_rx_bytes(void) {
  return rx_total;
}

uint32_t ttl_tx_bytes(void) {
  return tx_total;
}

uint32_t ttl_dropped_bytes(void) {
  return rx_dropped;
}

uint32_t ttl_pending_bytes(void) {
  return ring_count;
}

#else  // !BOARD_FAMILY_RP2040 && !BOARD_FAMILY_STM32F1


void ttl_init(void) {
}

void ttl_poll(void) {
}

bool ttl_available(void) {
  return false;
}

uint32_t ttl_get_baud(void) {
  return 0u;
}

bool ttl_set_baud(uint32_t baud) {
  (void)baud;
  return false;
}

void ttl_send(const char *data, uint32_t len) {
  (void)data;
  (void)len;
}

uint32_t ttl_dump(uint32_t max_bytes) {
  (void)max_bytes;
  return 0u;
}

void ttl_clear(void) {
}

const char *ttl_tx_pin_name(void) {
  return "-";
}

const char *ttl_rx_pin_name(void) {
  return "-";
}

uint32_t ttl_rx_bytes(void) {
  return 0u;
}

uint32_t ttl_tx_bytes(void) {
  return 0u;
}

uint32_t ttl_dropped_bytes(void) {
  return 0u;
}

uint32_t ttl_pending_bytes(void) {
  return 0u;
}

#endif
