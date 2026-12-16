# Smart Helmet for Safety Monitoring using STM32

A low-cost smart helmet prototype on the **STM32F303RE** (Nucleo, Cortex-M4) for low-visibility and hazardous work: caving, mining, firefighting, rescue.

- Switches an LED headlamp on automatically when it gets dark (LDR + ADC).
- Detects sudden impacts with a vibration sensor and sounds a buzzer.
- Streams live readings over Bluetooth (HC-05) to a phone or PC.

![Prototype](docs/images/implementation.png)

## Features

| Feature | How it works |
|---|---|
| Auto headlamp | LDR voltage divider read by ADC1 (12-bit, continuous). Filtered, with hysteresis so the lamp does not flicker near the threshold. |
| Impact alert | Vibration sensor DO pin is polled every loop pass. An impact starts a 2 s buzzer alarm; further impacts extend it. |
| Wireless monitoring | One text line over USART1 / HC-05 (9600 8N1) every 500 ms, plus an immediate line on each new impact. |
| Non-blocking main loop | No `HAL_Delay()` in the loop. Buzzer timing uses the HAL tick, so the LDR keeps being read during an alarm. |

## Hardware

- STM32F303RE Nucleo board
- LDR (PGM5516) + 10 kΩ resistor as a voltage divider
- Vibration sensor module (SW-420 / SW-18010P type, with digital output `DO`)
- HC-05 Bluetooth module
- LED + 330 Ω resistor, active buzzer

### Pin map

| Signal | Pin | Peripheral / mode |
|---|---|---|
| LDR divider | PA0 | ADC1 channel 1 |
| Vibration sensor `DO` | PA1 | GPIO input, no pull |
| HC-05 RX (STM32 TX) | PA9 | USART1 TX |
| HC-05 TX (STM32 RX) | PA10 | USART1 RX |
| Buzzer | PB1 | GPIO output |
| LED | PB4 | GPIO output |

Wiring and block diagrams: [`docs/images/circuit_diagram.png`](docs/images/circuit_diagram.png), [`docs/images/block_diagram.png`](docs/images/block_diagram.png).

> **Check the HC-05 levels.** The module's RX pin is usually fine at 3.3 V, but if the module runs from 5 V, confirm its TX output reaches the STM32 within the 3.3 V logic range and use a divider on any 5 V signal into the board.

## Firmware

- Toolchain: STM32CubeIDE, STM32 HAL, Embedded C.
- Source: [`Core/Src/main.c`](Core/Src/main.c). Peripheral setup (clock, ADC1, USART1, GPIO) is CubeMX-generated. All application code lives inside `USER CODE` blocks, so regenerating from CubeMX will not delete it.
- Tunables are `#define`s at the top of `main.c`:

| Macro | Default | Meaning |
|---|---|---|
| `LDR_DARK_ON_COUNTS` | 800 | Lamp turns on when darkness exceeds this (ADC counts, 0–4095) |
| `LDR_DARK_OFF_COUNTS` | 700 | Lamp turns off when darkness falls below this |
| `LDR_DARK_IS_HIGH` | 1 | `1`: ADC value rises in the dark. `0`: it falls in the dark |
| `BUZZER_ON_MS` | 2000 | Alarm duration |
| `REPORT_PERIOD_MS` | 500 | Bluetooth report interval |

### Calibrating the light threshold

1. Connect over Bluetooth (below) and read the `LDR:` value in room light.
2. Cover the LDR. If the number goes **up**, keep `LDR_DARK_IS_HIGH 1`. If it goes **down**, set it to `0`.
3. Set `LDR_DARK_ON_COUNTS` between the bright and dark readings, and `LDR_DARK_OFF_COUNTS` a little on the bright side of it.

### Build and flash

1. Create a CubeIDE project for the Nucleo-F303RE with: ADC1 IN1 (PA0) continuous mode, USART1 asynchronous at 9600 (PA9/PA10), PA1 GPIO input, PB1 and PB4 GPIO output.
2. Replace the generated `Core/Src/main.c` with this repo's version.
3. Build and flash.

## Bluetooth output

Pair the HC-05 (default PIN usually `1234` or `0000`), open a serial terminal at 9600 baud, and you will see:

```
LDR: 1234 | LED: 1 | Vibration: 0 | Impacts: 3
```

## How it works

1. ADC1 free-runs on the LDR channel. Each sample is low-pass filtered.
2. The filtered value is compared against the on/off thresholds to drive the LED.
3. The vibration pin is read every pass. A high level starts (or extends) the buzzer timer and counts one impact.
4. A status line is sent every `REPORT_PERIOD_MS`, and immediately on a new impact.

## Known limitations

- Vibration is polled, not interrupt-driven. Very short pulses can be missed while a UART report is being sent (about 30 ms at 9600 baud). An EXTI interrupt on PA1 is the next step.
- The vibration sensor is a binary shock switch. It cannot tell a bump from a serious collision.
- The sensor module's sensitivity is set by its onboard potentiometer.
- No battery management. The prototype is powered externally.
- The helmet is not certified safety equipment. This is a student prototype.

## Future improvements

- EXTI interrupt for vibration, with UART over DMA or interrupt.
- MEMS accelerometer for impact severity classification.
- Battery management system (BMS).
- GPS-based emergency alert.

## Authors

Shiv Nadar University, B.Tech ECE, Embedded Systems and Hardware course project.
