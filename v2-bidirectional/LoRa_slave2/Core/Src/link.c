/* SLAVE link: 128-byte request/reply over SX1278 (RA-02).
 *
 *   LISTEN --> RX_OK --> TX_REPLY --> LISTEN
 *
 *   LISTEN    radio in continuous RX; DIO0 flag set -> RX_OK
 *   RX_OK     clear the flag, read the request (expected 00..7F), log it
 *   TX_REPLY  LoRa_transmit 128 B (FF..80), back to continuous RX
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
#define TX_TIMEOUT_MS  1000u
#define SYNC_WORD      0xF3

typedef enum {
    LINK_LISTEN,
    LINK_RX_OK,
    LINK_TX_REPLY
} link_state_t;

static LoRa radio;
static uint8_t tx_buf[PKT_LEN];
static uint8_t rx_buf[PKT_LEN];
static volatile uint8_t dio0_flag;
static link_state_t state = LINK_LISTEN;

static uint32_t rx_count;
static uint32_t rx_mismatch;

void HAL_GPIO_EXTI_Callback(uint16_t GPIO_Pin)
{
    if (GPIO_Pin == DIO0_Pin) {
        dio0_flag = 1u;
    }
}

/* Request pattern from the master is the byte index. */
static int request_matches(uint8_t len)
{
    if (len != PKT_LEN) {
        return 0;
    }
    for (unsigned i = 0; i < PKT_LEN; i++) {
        if (rx_buf[i] != (uint8_t)i) {
            return 0;
        }
    }
    return 1;
}

void link_init(void)
{
    log_init(&huart1);
    log_printf("SLAVE BOOT\r\n");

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
        tx_buf[i] = (uint8_t)(255u - i);
    }
    state = LINK_LISTEN;
}

void link_poll(void)
{
    switch (state) {
    case LINK_LISTEN:
        if (dio0_flag) {
            state = LINK_RX_OK;
        }
        break;

    case LINK_RX_OK: {
        dio0_flag = 0u;
        uint8_t len = LoRa_receive(&radio, rx_buf, PKT_LEN);
        rx_count++;
        if (!request_matches(len)) {
            rx_mismatch++;
        }
        log_printf("SLAVE RX %d bytes\r\n", (int)len);
        log_printf("SLAVE rx=%lu mismatch=%lu logdrop=%lu\r\n",
                   (unsigned long)rx_count, (unsigned long)rx_mismatch,
                   (unsigned long)log_dropped());
        state = LINK_TX_REPLY;
        break;
    }

    case LINK_TX_REPLY:
        LoRa_transmit(&radio, tx_buf, PKT_LEN, TX_TIMEOUT_MS);
        LoRa_startReceiving(&radio);
        state = LINK_LISTEN;
        break;

    default:
        state = LINK_LISTEN;
        break;
    }
}
