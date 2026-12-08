/* Non-blocking UART debug log, see log.h.
 *
 * Messages are formatted into a small stack buffer, copied into a ring buffer
 * and sent in contiguous chunks with HAL_UART_Transmit_IT. The chunk in flight
 * is never overwritten: the read index only advances from the TX-complete
 * callback. Ring state is touched with interrupts masked (main context) or
 * from the UART ISR, so no further locking is needed.
 */
#include "log.h"
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#define LOG_RING_SIZE 512u /* bytes */
#define LOG_LINE_MAX   96u /* longest single message, incl. terminator */

static UART_HandleTypeDef *log_huart;
static uint8_t log_ring[LOG_RING_SIZE];
static uint16_t log_head;          /* next write index */
static uint16_t log_tail;          /* next byte to transmit */
static uint16_t log_used;          /* bytes queued, including chunk in flight */
static uint16_t log_inflight;      /* length of the chunk being transmitted */
static uint8_t log_busy;           /* a Transmit_IT is in progress */
static volatile uint32_t log_drops;

/* Start sending the next contiguous chunk if idle. Interrupts must be masked
 * or the caller must be the UART ISR. */
static void log_kick(void)
{
    if (log_busy || log_used == 0u) {
        return;
    }
    uint16_t chunk = log_used;
    if (chunk > (uint16_t)(LOG_RING_SIZE - log_tail)) {
        chunk = (uint16_t)(LOG_RING_SIZE - log_tail);
    }
    log_inflight = chunk;
    log_busy = 1u;
    if (HAL_UART_Transmit_IT(log_huart, &log_ring[log_tail], chunk) != HAL_OK) {
        log_busy = 0u; /* retried on the next log_printf */
    }
}

void log_init(UART_HandleTypeDef *huart)
{
    log_huart = huart;
    log_head = 0u;
    log_tail = 0u;
    log_used = 0u;
    log_inflight = 0u;
    log_busy = 0u;
    log_drops = 0u;
}

void log_printf(const char *fmt, ...)
{
    char line[LOG_LINE_MAX];
    va_list ap;

    va_start(ap, fmt);
    int n = vsnprintf(line, sizeof line, fmt, ap);
    va_end(ap);
    if (n <= 0) {
        return;
    }
    uint16_t len = (n >= (int)sizeof line) ? (uint16_t)(sizeof line - 1u) : (uint16_t)n;

    uint32_t primask = __get_PRIMASK();
    __disable_irq();
    if (len > (uint16_t)(LOG_RING_SIZE - log_used)) {
        log_drops++;
    } else {
        uint16_t first = (uint16_t)(LOG_RING_SIZE - log_head);
        if (first > len) {
            first = len;
        }
        memcpy(&log_ring[log_head], line, first);
        memcpy(&log_ring[0], line + first, (size_t)(len - first));
        log_head = (uint16_t)((log_head + len) % LOG_RING_SIZE);
        log_used = (uint16_t)(log_used + len);
        log_kick();
    }
    __set_PRIMASK(primask);
}

uint32_t log_dropped(void)
{
    return log_drops;
}

/* Overrides the weak HAL callback; runs in the USART1 interrupt. */
void HAL_UART_TxCpltCallback(UART_HandleTypeDef *huart)
{
    if (huart != log_huart) {
        return;
    }
    log_tail = (uint16_t)((log_tail + log_inflight) % LOG_RING_SIZE);
    log_used = (uint16_t)(log_used - log_inflight);
    log_inflight = 0u;
    log_busy = 0u;
    log_kick();
}
