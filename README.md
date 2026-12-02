# MELPL RX/TX Receiver

An ESP32-based LoRa receiver that controls an active-low relay and reports its state back to the transmitter.

![Platform](https://img.shields.io/badge/Platform-ESP32-blue)
![Radio](https://img.shields.io/badge/Radio-LoRa%20433%20MHz-orange)
![License](https://img.shields.io/badge/License-Open%20Source-green)

## Overview

This receiver listens for short LoRa command packets, controls a relay, and sends an acknowledgement containing the resulting relay state. It also supports a local hardware override and automatically reinitializes the radio if it appears to stop receiving.

## Features

- Receives `AB` / `BA` relay commands
- Controls an active-low relay
- Returns `ON` or `OFF` acknowledgements
- Deduplicates packets using a packet identifier
- Provides a GPIO hardware override
- Uses a 30-second LoRa receive watchdog
- Prints detailed status and diagnostics over the serial monitor

## Hardware

| Component | Detail |
| --- | --- |
| Microcontroller | ESP32 |
| LoRa module | SX1276/SX1278 compatible |
| Frequency | 433 MHz |
| Relay interface | Active-low relay output |
| Override input | GPIO27 |
| Serial monitor | 115200 baud |

## Pin Connections

| ESP32 Pin | Connection |
| ---: | --- |
| GPIO5 | LoRa NSS / CS |
| GPIO14 | LoRa RESET |
| GPIO26 | LoRa DIO0 |
| GPIO33 | Relay control input |
| GPIO27 | Hardware override input |
| 3.3V / GND | LoRa module and ESP32 supply |

> **Warning:** Verify the voltage requirements of your relay module. A 3.3V logic-compatible relay or relay driver board is recommended. GPIO27 should not be driven above 3.3V.

## LoRa Configuration

| Setting | Value |
| --- | --- |
| Frequency | 433 MHz |
| Spreading factor | 12 |
| Bandwidth | 31.25 kHz |
| Coding rate | 4/8 |
| Sync word | `0xF3` |
| TX power | 20 dBm |
| CRC | Enabled |
| Low-data-rate optimization | Enabled |

## Packet Protocol

Commands use the following format:

```text
COMMAND|PACKET_ID
```

| Command | Action | Reply |
| --- | --- | --- |
| `AB` | Turn relay ON | `ON` |
| `BA` | Turn relay OFF | `OFF` |

For example:

```text
AB|A123
```

After receiving a new command, the relay changes immediately and an acknowledgement is scheduled after 500 ms. Receiving the same packet ID again triggers a re-acknowledgement of the current relay state.

The acknowledgement is sent as plain text:

```text
ON
```

or

```text
OFF
```

## Hardware Override

GPIO27 is configured with an internal pulldown resistor.

- `HIGH` on GPIO27 forces the relay OFF and makes the receiver immediately acknowledge `OFF`
- `LOW` returns control to normal
- Incoming commands are ignored while the override is active

If GPIO27 is released, the relay remains in its forced-OFF state until a valid command turns it back ON.

## Setup

1. Install the [Arduino IDE](https://www.arduino.cc/en/software).
2. Add ESP32 board support using the Boards Manager.
3. Install the `LoRa` library by Sandeep Mistry.
4. Select an ESP32 board and the appropriate serial port.
5. Connect the hardware according to the pin table.
6. Open `Receiver_code.ino`.
7. Upload the sketch.
8. Open the Serial Monitor at **115200 baud**.

## Serial Output

Useful startup and runtime messages include:

```text
[RX] Starting...
[LoRa] Initialized
[LoRa] Config complete
[RX] Listening...
```

If the radio stops receiving packets for 30 seconds, the firmware performs an automatic LoRa reset.

```text
[WATCHDOG] No packets for 30s - resetting LoRa
```

## Behavior and Limitations

- LoRa packet data is plain text and has no authentication or encryption.
- Packet IDs are deduplicated only in memory; they reset after power loss or restart.
- The receiver is intended for basic relay control and should not directly control safety-critical equipment.
- The configured 433 MHz band may require an appropriate license or regulatory compliance in your region.
- Antenna disconnection at full TX power can damage some LoRa modules.
