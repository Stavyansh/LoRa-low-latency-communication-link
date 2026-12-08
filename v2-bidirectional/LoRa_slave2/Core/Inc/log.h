/* Non-blocking UART debug log: TX ring buffer drained by HAL_UART_Transmit_IT.
 *
 * log_printf() never waits for the UART. If the ring is full the whole message
 * is dropped and counted (see log_dropped()). Needs the USART1 global
 * interrupt enabled and USART1_IRQHandler calling HAL_UART_IRQHandler().
 */
#ifndef LOG_H
#define LOG_H

#include <stdint.h>
#include "main.h"

void log_init(UART_HandleTypeDef *huart);
void log_printf(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
uint32_t log_dropped(void);

#endif /* LOG_H */
