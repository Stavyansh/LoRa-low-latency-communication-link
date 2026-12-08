[← back to the repo](../README.md)

# Fast Bidirectional LoRa Communication (Pseudo Full‑Duplex)

## Overview

This project implements a fast bidirectional wireless communication link using STM32 microcontrollers and SX1278 (RA‑02) LoRa modules. The firmware enables two nodes (Master and Slave) to exchange 128‑byte packets continuously with minimal latency.

Although LoRa radios are inherently half‑duplex (they cannot transmit and receive simultaneously), this system rapidly alternates between transmit and receive states. Because the turnaround time is very small, the link behaves similarly to full‑duplex communication from the perspective of the application.

The system was designed for robotics control and telemetry where communication latency must be kept extremely low so that a rover or remote system does not perceive a loss of connection.

---

# System Architecture

## Nodes

The system consists of two LoRa nodes.

### Master Node

The master initiates communication.

Responsibilities:

- transmit a 128 byte packet
- immediately switch to receive mode
- wait for the slave reply
- print diagnostic information over UART

### Slave Node

The slave listens for packets and immediately responds.

Responsibilities:

- remain in receive mode
- detect incoming packets using an interrupt
- read the received payload
- transmit a reply packet
- return to receive mode

---

# Communication Model

Communication follows a very fast request–response cycle.

```
MASTER → TX 128 bytes
SLAVE  → RX packet
SLAVE  → TX 128 bytes
MASTER → RX reply
```

This cycle repeats continuously.

Because the time between state changes is extremely small, the communication behaves similarly to full‑duplex operation even though the radio itself is half‑duplex.

---

# Hardware Components

## Microcontroller

Each node uses an STM32 microcontroller.

Responsibilities include:

- configuring the LoRa transceiver
- managing SPI communication
- handling interrupts
- processing received packets
- printing debug information through UART

## LoRa Radio

Radio module used:

SX1278 (RA‑02 LoRa module)

Interface:

- SPI communication with STM32
- DIO0 interrupt line for packet events

---

# Important Hardware Connections

| Signal | Purpose |
|------|------|
| MOSI | SPI data to radio |
| MISO | SPI data from radio |
| SCK | SPI clock |
| NSS | chip select |
| RESET | hardware reset |
| DIO0 | interrupt for RX/TX completion |

The DIO0 pin is connected to an external interrupt pin on the STM32.

---

# LoRa Radio Configuration

Both nodes must use identical radio parameters.

| Parameter | Value |
|------|------|
| Frequency | 433 MHz |
| Spreading Factor | SF7 |
| Bandwidth | 500 kHz |
| Coding Rate | 4/5 |
| Transmit Power | 14 dBm |
| Preamble | 6 |
| Sync Word | 0xF3 |

## Why These Settings Were Used

Bandwidth of 500 kHz significantly increases the data rate compared to the standard 125 kHz configuration.

A lower spreading factor (SF7) also reduces airtime and improves latency.

A shorter preamble reduces overhead so packets can start transmitting faster.

These parameters are chosen to minimize packet airtime and achieve very fast communication cycles.

---

# Interrupt Driven Packet Reception

The SX1278 raises the DIO0 pin when a packet has been received.

This triggers the STM32 external interrupt handler.

```
void HAL_GPIO_EXTI_Callback(uint16_t GPIO_Pin)
{
    if (GPIO_Pin == DIO0_Pin)
        rxDone = 1;
}
```

Instead of constantly polling the radio, the firmware simply waits until the interrupt flag is set.

Advantages:

- lower CPU usage
- faster packet detection
- more responsive communication

---

# Packet Structure

Packets exchanged between nodes are 128 bytes long.

## Master Transmission Pattern

The master sends a predictable byte pattern.

Example:

```
00 01 02 03 ... 7F
```

Each byte equals its index.

This pattern makes it easy to verify that packets are received correctly.

## Slave Response Pattern

The slave transmits the inverse pattern.

```
FF FE FD ... 80
```

Each byte equals `255 - index`.

This makes it easy to differentiate packets coming from the slave.

---

# Master Firmware Operation

## Startup

Steps executed during initialization:

1. Initialize STM32 HAL
2. Configure system clock
3. Initialize GPIO, SPI and UART peripherals
4. Print "MASTER BOOT" over UART
5. Configure LoRa parameters
6. Reset the SX1278 module
7. Initialize the LoRa driver
8. Set sync word

---

## Main Loop

### Step 1 – transmit packet

```
LoRa_transmit(&myLoRa, txBuf, 128, 1000);
```

The master sends a 128 byte packet.

### Step 2 – switch to receive mode

```
LoRa_startReceiving(&myLoRa);
```

The radio enters RX continuous mode.

### Step 3 – wait for interrupt

The master waits up to 200 ms for the slave response.

```
while (!rxDone && timeout)
```

### Step 4 – read packet

If a packet arrives, the master reads the payload.

```
LoRa_receive(&myLoRa, rxBuf, 128);
```

### Step 5 – debug output

The firmware prints the number of bytes received.

---

# Slave Firmware Operation

## Startup

The slave performs the same radio initialization steps as the master.

After initialization the slave enters receive mode.

```
LoRa_startReceiving(&myLoRa);
```

---

## Main Loop

### Step 1 – wait for packet

The slave waits until the interrupt flag indicates a packet has arrived.

### Step 2 – read received packet

```
LoRa_receive(&myLoRa, rxBuf, 128);
```

### Step 3 – print debug information

The slave prints the number of bytes received.

### Step 4 – transmit reply

The slave immediately sends a response packet.

```
LoRa_transmit(&myLoRa, txBuf, 128, 1000);
```

### Step 5 – return to receive mode

```
LoRa_startReceiving(&myLoRa);
```

The slave is ready for the next packet.

---

# Timing Behavior

Using SF7 and 500 kHz bandwidth significantly reduces packet airtime.

Typical timing sequence:

```
MASTER TX
SLAVE RX
SLAVE TX
MASTER RX
```

Airtime calculated from the SX1278 time-on-air formula (SF7, 500 kHz, CR 4/5, 6-symbol preamble, explicit header, CRC on): a 128-byte packet takes about **53 ms** on air, so one master-slave round trip spends about **107 ms** on air alone, before SPI, UART logging and mode switching. This is a calculation, not a bench measurement.

Shorter packets cut this sharply: a 16-byte control packet takes about 12 ms on air.

---

# Why This Approximates Full Duplex

LoRa radios cannot transmit and receive simultaneously.

However, by rapidly alternating between transmission and reception, the system creates a communication loop where packets are exchanged continuously.

From the perspective of the application layer, this behaves similarly to full‑duplex communication.

This technique is often referred to as pseudo full‑duplex communication.

---

# Applications

This architecture can be used in:

- rover control systems
- robotics telemetry
- long‑range wireless command links
- distributed sensor networks
- remote monitoring systems

---

# Possible Improvements

Future improvements may include:

- packet sequence numbers
- acknowledgement handling
- packet loss detection
- CRC validation
- adaptive data rate
- telemetry compression

---

# Conclusion

This project demonstrates a fast bidirectional LoRa communication system built using STM32 microcontrollers and SX1278 radio modules.

By combining interrupt driven packet detection with rapid transmit–receive switching, the system achieves low latency communication suitable for robotics and real‑time telemetry applications.

