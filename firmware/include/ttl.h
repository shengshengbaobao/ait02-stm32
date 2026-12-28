#pragma once

#include <stdbool.h>
#include <stdint.h>

// TTL bridge (USB CDC interface 1 <-> on-board UART):
//   RP2040: GP0 = UART0 TX -> modem RX, GP1 = UART0 RX <- modem TX
//   STM32F1: PA9 = USART1 TX -> modem RX, PA10 = USART1 RX <- modem TX
// Data received on the modem side is both streamed to USB CDC interface 1
// (a dedicated raw TTL port) and captured in a ring buffer that can be read
// with the "ttl dump" console command.

void ttl_init(void);
void ttl_poll(void);

bool ttl_available(void);
uint32_t ttl_get_baud(void);
bool ttl_set_baud(uint32_t baud);

// Queue a blocking write of raw bytes to the modem side (UART0 TX).
void ttl_send(const char *data, uint32_t len);

// Emit up to max_bytes of unread captured RX data to the console CDC port.
// Returns the number of bytes emitted.
uint32_t ttl_dump(uint32_t max_bytes);

// Clear captured data and counters.
void ttl_clear(void);

const char *ttl_tx_pin_name(void);
const char *ttl_rx_pin_name(void);

uint32_t ttl_rx_bytes(void);
uint32_t ttl_tx_bytes(void);
uint32_t ttl_dropped_bytes(void);
uint32_t ttl_pending_bytes(void);
