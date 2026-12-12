# BOARD — ESP32-S3 Super Mini

Reference board for this firmware.

- Listing: <https://www.amazon.com/dp/B0GY3M83NL> (10-pack)
- Board label: ESP32-S3 Super Mini
- SoC: ESP32-S3 (Xtensa LX7)

## Components

| Component | Part |
|---|---|
| Motor | NEMA 11 <https://www.amazon.com/dp/B0FHHSVXQ7> |
| Driver | TMC2209 <https://www.amazon.com/gp/aw/d/B08WZFK9KT> |
| Step-down | LM2596 <https://www.amazon.com/gp/aw/d/B0GZ524QTV> |

The microcontroller is the ESP32-S3 Super Mini above. 12 V feeds the TMC2209 and
the ESP; the ESP is also powered over USB, or from 5 V stepped down from the 12 V
rail. The 12 V rail is sensed by probing the TMC2209 over UART once a second — a
missing response means the rail is down.

## SoC — ESP32-S3

| Property | Value |
|---|---|
| CPU | Xtensa LX7, dual-core, up to 240 MHz |
| SRAM | 512 KB (listing says 400 KB) |
| ROM | 384 KB |
| Flash | 4 MB, onboard (FH4, no PSRAM) |
| Wi-Fi | 802.11 b/g/n, 2.4 GHz (Station + SoftAP) |
| Bluetooth | Bluetooth 5 (LE) |
| Security | AES-128/256, RSA, SHA, secure boot, flash encryption |
| USB | Native USB OTG (Full-Speed) + USB Serial/JTAG, shared pins GPIO19 (D-) / GPIO20 (D+) |

## Interfaces

I2C, SPI, UART, I2S, PWM and ADC — available on the broken-out GPIOs.

## Pinout (front, USB connector up)

| Left side | Function | Right side | Function |
|---|---|---|---|
| TX | UART0 TX | 5V | 5 V power |
| RX | UART0 RX | GND | Ground |
| GP1 | SPI, I2C, ADC, I2S, PWM, UART | 3V3 (OUT) | 3.3 V output |
| GP2 | SPI, I2C, ADC, I2S, PWM, UART | GP13 | SPI, I2C, ADC, I2S, PWM, UART |
| GP3 | SPI, I2C, ADC, I2S, PWM, UART | GP12 | SPI, I2C, ADC, I2S, PWM, UART |
| GP4 | SPI, I2C, ADC, I2S, PWM, UART | GP11 | SPI, I2C, ADC, I2S, PWM, UART |
| GP5 | SPI, I2C, ADC, I2S, PWM, UART | GP10 | SPI, I2C, ADC, I2S, PWM, UART |
| GP6 | SPI, I2C, ADC, I2S, PWM, UART | GP9 | SPI, I2C, ADC, I2S, PWM, UART |
| GP7 | SPI, I2C, ADC, I2S, PWM, UART | GP8 | SPI, I2C, ADC, I2S, PWM, UART |

Broken-out GPIOs: GP1–GP13 (plus UART0 TX/RX). The native USB D+/D- pins
(GPIO19/20) are not broken out; they are wired to the USB-C connector.

## Notes / discrepancies vs. datasheet

- The Amazon bullet says "single-core @ 160 MHz"; the ESP32-S3 is dual-core @ up to
  240 MHz. 160 MHz is the ESP-IDF default CPU frequency, not a limit.
- The bullet says 400 KB SRAM; the ESP32-S3 has 512 KB SRAM.
- Flash is 4 MB (FH4), no PSRAM.

## Firmware relevance

- TMC2209 (single-wire UART + EN): EN=GPIO7, TX=GPIO6 (1 kΩ to PDN_UART),
  RX=GPIO5, STEP=GPIO2, DIR=GPIO1.
- Focuser enable button: push-to-GND on `BUTTON_FOCUSER_ENABLE_GPIO`.
- Temperature sensor (DS18B20-compatible 1-wire): DQ on `DS18B20_GPIO`.
- Status LED: onboard RGB (WS2812) on `LED_GPIO`, driven via RMT (green = enabled
  and healthy, blue = disabled, green beacon = fault, blue beacon = temperature
  fault).
- USB Ethernet (NCM): native USB on the USB-C connector (GPIO19/20), driven by
  TinyUSB; the host sees a network adapter (device static IP 192.168.8.1).
- Flash size: 4 MB → `CONFIG_ESPTOOLPY_FLASHSIZE="4MB"`.
