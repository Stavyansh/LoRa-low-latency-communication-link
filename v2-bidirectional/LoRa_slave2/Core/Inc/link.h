/* LoRa link layer: radio setup plus the master/slave state machine. */
#ifndef LINK_H
#define LINK_H

/* Reset and configure the radio, start the log. Call once after the
 * HAL/peripheral init. Does not return if the radio fails to initialise. */
void link_init(void);

/* Advance the state machine. Call repeatedly from the main loop. */
void link_poll(void);

#endif /* LINK_H */
