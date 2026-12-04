# STM32 Signal Generator

A function generator built on the STM32F446RE. The on-chip 12-bit DAC produces four waveforms, push buttons select the waveform and amplitude, a potentiometer sets the speed, and a 16x2 I2C LCD shows the live settings.

## Features
- Triangle, square (50 % duty), rising sawtooth and falling sawtooth waveforms
- Amplitude from 0 to about 3.2 V in 400-count DAC steps
- Adjustable period, about 0.2 s to 2.6 s (about 0.4 Hz to 5 Hz)
- Measured period and frequency, averaged over the last 5 periods
- Interrupt-driven buttons with software debounce
- Run indicator LED

## Hardware
- STM32F446RETx
- 16x2 character LCD with PCF8574 I2C backpack (address `0x27`)
- 10 kΩ potentiometer
- 5 push buttons with 10 kΩ external pull-down resistors
- LED with 330 Ω resistor
- Oscilloscope to observe the output

## Wiring
![Wiring schematic](docs/schematic.png)

| Pin  | Function |
|------|----------|
| PA4  | DAC output (signal) |
| PA1  | Potentiometer (ADC1_IN1) |
| PB8  | LCD SCL (I2C1) |
| PB9  | LCD SDA (I2C1) |
| PA5  | Run LED |
| PB0  | Start / stop |
| PA10 | Next waveform |
| PB5  | Previous waveform |
| PB3  | Amplitude up |
| PB4  | Amplitude down |

Buttons connect the pin to 3V3 (rising-edge interrupt).

## LCD layout
The labels are in Azerbaijani.

| Label | Meaning |
|-------|---------|
| SIQ | Waveform |
| ZAM | Period (s) |
| TEZ | Frequency (Hz) |
| AMP | Amplitude (V) |

Waveform codes: `UCB` triangle, `PWM` square, `TMI` rising sawtooth, `DMI` falling sawtooth.

## Build and flash
1. Clone the repository.
2. Open `siqnal_generatoru.ioc` in STM32CubeIDE / STM32CubeMX (firmware package STM32Cube FW_F4 V1.28.3) and generate code. This restores the `Drivers/` folder.
3. Import the project into STM32CubeIDE, build it, and flash it with an ST-LINK.

If the LCD stays blank, check the I2C address in `Core/Inc/lcd_i2c.h` (some backpacks use `0x3F`).

## How it works
Each period is split into 100 samples. For every sample the firmware computes the DAC value for the selected waveform and waits for a delay set by the potentiometer, so the frequency is the same for all waveforms and does not depend on amplitude.

## Project structure
```
Core/Src/main.c       application logic
Core/Src/lcd_i2c.c    HD44780 LCD driver over I2C
Core/Inc/             headers
docs/schematic.png    wiring diagram
siqnal_generatoru.ioc CubeMX configuration
```

## Limitations and next steps
- Timing relies on `HAL_Delay`, which limits the output to a few hertz, and LCD updates add a short pause between periods.
- Planned: timer-triggered DAC with DMA for higher, more accurate frequencies and a sine waveform.

## Author
Said Abilzade ([@saidabilzade](https://github.com/saidabilzade))
