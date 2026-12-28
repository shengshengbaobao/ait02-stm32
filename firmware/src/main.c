#include <string.h>

#include "bsp/board_api.h"
#include "command.h"
#include "relay.h"
#include "ttl.h"
#include "tusb.h"

static char rx_line[128];
static uint32_t rx_len;

#if defined(BOARD_FAMILY_STM32F0)
#define USB_RELAY_BOARD_NAME "STM32F0"
#elif defined(BOARD_FAMILY_STM32F1)
#define USB_RELAY_BOARD_NAME "STM32F1"
#elif defined(BOARD_FAMILY_STM32F4)
#define USB_RELAY_BOARD_NAME "STM32F4"
#elif defined(BOARD_FAMILY_RP2040)
#define USB_RELAY_BOARD_NAME "RP2040"
#else
#define USB_RELAY_BOARD_NAME "UNKNOWN"
#endif

void tud_mount_cb(void) {
  char board_id[25];
  relay_serial_hex(board_id, sizeof(board_id));
#ifndef TEST_NO_MOUNT_HELLO
  command_writef("HELLO Anatol Pomozov USB Relay version=%s board=%s id=%s",
                 USB_RELAY_FW_GIT_VERSION,
                 USB_RELAY_BOARD_NAME,
                 board_id);
#endif
}

static volatile bool console_rx_pending;

void tud_cdc_rx_cb(uint8_t itf) {
  if (itf == 0u) console_rx_pending = true;
}

// Runs in the main loop, never inside a TinyUSB callback: reads console bytes
// and sends the response outside the USB stack's call stack.
static void console_poll(void) {
  if (!console_rx_pending) return;
  while (tud_cdc_available()) {
    char c;
    tud_cdc_read(&c, 1);
    if (c == '\r' || c == '\n') {
      if (rx_len > 0) {
        rx_line[rx_len] = '\0';
        rx_len = 0;
        console_rx_pending = false;
        command_process_line(rx_line);
      }
    } else if (rx_len < sizeof(rx_line) - 1u) {
      rx_line[rx_len++] = c;
    } else {
      rx_len = 0;
      command_write_line("error: command too long (max 127 chars)");
    }
  }
  if (!tud_cdc_available()) console_rx_pending = false;
}

int main(void) {
  // Hardware first, then protocol state, then USB stack.
  board_init();
  relay_init();
  command_init();
  ttl_init();

  tusb_init();

  while (1) {
    // Cooperative main loop: USB IRQ work + command/relay scheduling.
    tud_task();
    console_poll();
    command_poll();
    relay_pulse_poll(command_now_ms());
    ttl_poll();
  }
  return 0;
}
