/* MASTER link: 128-byte request/reply over SX1278 (RA-02).
 *
 *   IDLE --> TX --> WAIT_RX --+--> RX_OK ---+--> IDLE
 *     ^                       |             |
 *     |                       +--> TIMEOUT -+
 *     +-----------------------------------------
 *
 *   IDLE     clear the DIO0 flag, log "TX", go to TX
 *   TX       LoRa_transmit 128 B (00..7F), switch to RX, start 200 ms timer
 *   WAIT_RX  DIO0 flag set -> RX_OK; 200 ms elapsed -> TIMEOUT
 *   RX_OK    read the reply (expected FF..80), log it, update counters
 *   TIMEOUT  log it, update counters
 *
 * The DIO0 EXTI callback only sets a volatile flag; all SPI traffic happens in
 * link_poll(). Radio settings and on-air behaviour are unchanged from the
 * previous inline main.c.
 */
#include "link.h"
#include "main.h"
#include "spi.h"
#include "usart.h"
#include "LoRa.h"
#include "log.h"

#define PKT_LEN        128u
#define RX_TIMEOUT_MS  200u
#define TX_TIMEOUT_MS  1000u
#define SYNC_WORD      0xF3

typedef enum {
    LINK_IDLE,
    LINK_TX,
    LINK_WAIT_RX,
    LINK_RX_OK,
    LINK_TIMEOUT
} link_state_t;

static LoRa radio;
static uint8_t tx_buf[PKT_LEN];
static uint8_t rx_buf[PKT_LEN];
static volatile uint8_t dio0_flag;
static link_state_t state = LINK_IDLE;

static uint32_t t_tx_start;  /* HAL tick when the current TX began */
static uint32_t t_wait_start; /* HAL tick when WAIT_RX began */
static uint32_t rt_ok;
static uint32_t rt_timeout;
static uint32_t rx_mismatch;

void HAL_GPIO_EXTI_Callback(uint16_t GPIO_Pin)
{
    if (GPIO_Pin == DIO0_Pin) {
        dio0_flag = 1u;
    }
}

/* Reply pattern from the slave is 255 - index. */
static int reply_matches(uint8_t len)
{
    if (len != PKT_LEN) {
        return 0;
    }
    for (unsigned i = 0; i < PKT_LEN; i++) {
        if (rx_buf[i] != (uint8_t)(255u - i)) {
            return 0;
        }
    }
    return 1;
}

void link_init(void)
{
    log_init(&huart1);
    log_printf("MASTER BOOT\r\n");

    radio = newLoRa();
    radio.CS_port = NSS_GPIO_Port;
    radio.CS_pin = NSS_Pin;
    radio.reset_port = RST_GPIO_Port;
    radio.reset_pin = RST_Pin;
    radio.DIO0_port = DIO0_GPIO_Port;
    radio.DIO0_pin = DIO0_Pin;
    radio.hSPIx = &hspi1;

    radio.frequency = 433;
    radio.spredingFactor = SF_7;
    radio.bandWidth = BW_500KHz;
    radio.crcRate = CR_4_5;
    radio.power = POWER_14db;
    radio.preamble = 6;

    HAL_GPIO_WritePin(RST_GPIO_Port, RST_Pin, GPIO_PIN_RESET);
    HAL_Delay(5);
    HAL_GPIO_WritePin(RST_GPIO_Port, RST_Pin, GPIO_PIN_SET);
    HAL_Delay(50);

    if (LoRa_init(&radio) != LORA_OK) {
        log_printf("LoRa init FAIL\r\n");
        while (1) {
            /* radio unusable: stay here, the log drains from the UART ISR */
        }
    }

    LoRa_setSyncWord(&radio, SYNC_WORD);
    LoRa_startReceiving(&radio);

    for (unsigned i = 0; i < PKT_LEN; i++) {
        tx_buf[i] = (uint8_t)i;
    }
    state = LINK_IDLE;
}

void link_poll(void)
{
    switch (state) {
    case LINK_IDLE:
        dio0_flag = 0u;
        log_printf("MASTER TX 128\r\n");
        state = LINK_TX;
        break;

    case LINK_TX:
        t_tx_start = HAL_GetTick();
        LoRa_transmit(&radio, tx_buf, PKT_LEN, TX_TIMEOUT_MS);
        LoRa_startReceiving(&radio);
        t_wait_start = HAL_GetTick();
        state = LINK_WAIT_RX;
        break;

    case LINK_WAIT_RX:
        if (dio0_flag) {
            state = LINK_RX_OK;
        } else if ((HAL_GetTick() - t_wait_start) >= RX_TIMEOUT_MS) {
            state = LINK_TIMEOUT;
        }
        break;

    case LINK_RX_OK: {
        uint8_t len = LoRa_receive(&radio, rx_buf, PKT_LEN);
        uint32_t rtt_ms = HAL_GetTick() - t_tx_start;
        rt_ok++;
        if (!reply_matches(len)) {
            rx_mismatch++;
        }
        log_printf("MASTER RX %d bytes\r\n", (int)len);
        log_printf("MASTER rtt=%lu ms ok=%lu timeout=%lu mismatch=%lu logdrop=%lu\r\n",
                   (unsigned long)rtt_ms, (unsigned long)rt_ok,
                   (unsigned long)rt_timeout, (unsigned long)rx_mismatch,
                   (unsigned long)log_dropped());
        state = LINK_IDLE;
        break;
    }

    case LINK_TIMEOUT:
        rt_timeout++;
        log_printf("MASTER RX TIMEOUT\r\n");
        state = LINK_IDLE;
        break;

    default:
        state = LINK_IDLE;
        break;
    }
}
