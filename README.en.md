# STM32 cabinet environment monitor

[中文](README.md) · [Firmware](App/Task/SensorTask.c) · [Recorder](tools/record.py) · [Example capture](tests/demo.txt)

A small equipment cabinet can trap heat after the door closes. This student prototype lets a lab technician see whether the temperature stays high, distinguish invalid readings from a cool cabinet and review when conditions return to normal. The STM32F103C8T6 makes decisions locally. An optional USB serial connection lets a PC keep a CSV history without a network. No samples are backfilled while disconnected.

![Original hardware, before the display changes](https://github.com/user-attachments/assets/d9131027-49c3-449e-8b2f-25f76bf9a02f)

The thresholds are examples. The new firmware still needs a full Keil build, flashing and calibration on the target. This prototype is unsuitable for critical equipment protection.

## 1. Try it without hardware

Run from the repository root with Python 3. Replay requires only the standard library. Choose a fresh output file since the recorder appends.

~~~sh
python tools/record.py --replay tests/demo.txt --out demo.csv
python tools/oled.py 0
~~~

Read demo.csv in sequence order. In this synthetic trace, reports 1 and 2 show 40 °C while the alarm is pending. Report 3 enters HOT. At 4 the probe reads 4095, so the recorder leaves temperature blank. Reports 5 and 6 still show HOT despite the drop to 30 °C. Report 7 clears the alarm. Report 9 shows DMA_STALE and a sequence break because 8 is absent.

Replay consumes reported states. The C tests exercise the actual decision logic. received_utc is the PC reception time, which during replay is the time the script runs. START marks the first record in a session and CHANGE marks a state transition. A sequence break can mean a reset, duplicate or missing report. The recorder waits during complete silence and does not issue an offline alert.

## 2. Wiring and startup

| Part | Connection and assumptions |
|---|---|
| MCU | STM32F103C8T6, project clock configuration, SWD |
| Light divider | PA0 / ADC1 IN0. Lower voltage indicates more light. Relative percentage only |
| NTC divider | PA1 / ADC1 IN1. 10 kΩ pull-up to 3.3 V, 10 kΩ B3950 thermistor to ground. Use the same supply as the ADC reference |
| OLED | Remapped I²C1, PB8 SCL and PB9 SDA. Address 0x3C, shifted to 0x78 for HAL |
| Buttons | PB0 toggles display, PB11 toggles LED enable. Internal pull-ups, active low |
| LED | PA6 active low, enabled by default. Muting leaves status reporting active |
| UART | PA9 TX to adapter RX, PA10 RX to adapter TX, 3.3 V TTL, common ground, 115200 8N1 |

1. Open the [Keil project](MDK-ARM/RTOS_Test1.uvprojx) with the STM32F1 device pack. It targets ARMCC 5.06 with C99 and the RVDS ARM_CM3 port. Rebuild and flash via ST-Link. New algorithm headers need no extra source groups.
2. Verify that light and temperature move in the expected directions. Check the divider if using a sensor module. Confirm LED polarity and button actions.
3. Replace COM3 with the adapter port, for example /dev/ttyUSB0. Stop recording with Ctrl+C before using the control script on the same port.

~~~sh
python -m pip install pyserial
python tools/record.py --port COM3 --out events.csv
python tools/oled.py 0 --port COM3
python tools/oled.py 1 --port COM3
~~~

## 3. Scheduling and data ownership

~~~mermaid
flowchart LR
    ADC1 --> DMA --> ISR[Half/full callbacks] --> SensorTask
    SensorTask --> LED
    SensorTask -->|4 items| ScreenTask --> OLED
    SensorTask -->|10 items| CommTask --> UART --> CSV
    InputTask --> g_ctrl
    RX[UART RX] --> g_ctrl
    g_ctrl --> SensorTask
    g_ctrl --> ScreenTask
~~~

| Task | CMSIS priority / stack bytes | Behavior |
|---|---|---|
| InputTask | 40 / 512 | Poll every 20 ticks. Require more than 20 stable ticks |
| SensorTask | 32 / 512 | Read latest means every 500 ticks at 1 kHz. Drive LED before posting |
| CommTask | 24 / 1024 | Wait for samples, format into a bounded buffer, transmit with a 100 ms timeout |
| ScreenTask | 16 / 512 | Wait for samples. Clear once when disabled and keep draining the queue |

[AD.c](Hardware/AD.c) splits 40 circular DMA halfwords into two halves of ten light/NTC pairs each. Each callback averages the completed half and packs both means into an aligned 32-bit word. A generation counter indicates progress. Each report uses the latest block, not an average over the entire reporting period. Measure worst-case interrupt latency before deployment to ensure DMA cannot overwrite the completed half during processing. The counter and packed word are separate reads and can differ by one callback at a boundary.

The old queues copied 12 bytes from smaller objects. Both queues now use sizeof with a [12-byte layout check](App/Task/sensor.h) matching CubeMX. Review freertos.c after regeneration. When a queue fills, the new report is dropped for that consumer. Inspect screenDrops, commDrops and txErrors in the debugger. LED decisions do not depend on rendering. The existing OLED driver still uses an unbounded I²C wait.

## 4. Measurement and alarm policy

[monitor.h](App/Task/monitor.h) interpolates between 19 ADC codes in 5 °C increments. The model uses R = 10000 × ADC / (4095 − ADC) and 1/T = 1/298.15 + ln(R/10000)/3950 with T in kelvin. The MCU uses integer tenths of a degree Celsius. A dark closed cabinet is expected, so light alone never triggers an alarm.

| Code | State | Rule |
|---|---|---|
| 0 | NORMAL | No latched high temperature, including pending confirmation |
| 1 | HOT | Enter after three consecutive readings ≥35.0 °C. Clear after three ≤32.0 °C. An intermediate value resets the count and preserves the latch |
| 2 | ADC_INIT | Calibration or DMA startup failed. Inspect and reset the board |
| 3 | DMA_STALE | No generation change since the previous read. Reevaluate when updates resume |
| 4 | NTC_RANGE | Outside 462–3495. A wiring fault or an out-of-model temperature is possible |

A fault takes precedence immediately, resets the consecutive count and preserves the hot latch. An enabled LED lights for any nonzero status. With regular scheduling and sustained heat, confirmation takes about 1–1.5 s after crossing, excluding probe lag. Display blanking leaves monitoring active. There is no active buzzer integration, network link or local storage.

## 5. Wire format

The new uplink replaces the earlier text format. Update existing PC parsers. Each ASCII line ends with CR LF.

~~~text
ENV1,3,1419,400,46,1,1
~~~

Fields are version, unsigned 32-bit sample sequence, raw NTC mean, temperature in tenths of °C, relative light percentage, status and LED enable. For statuses 2 and 3 the sensor fields are invalid. Status 4 invalidates temperature. The firmware uses zero placeholders and the recorder blanks invalid temperature and light columns. There is no uplink checksum. Range checks cannot catch all corruption.

Send display controls as five binary bytes without extra delimiters.

| Format | Off | On |
|---|---|---|
| Legacy | AA 00 FF 0D 0A | AA 01 FF 0D 0A |
| CRC-8 | A5 00 59 0D 0A | A5 01 5E 0D 0A |

The [parser](Hardware/control_rx.h) commits only complete commands. CRC-8/SMBUS covers the first two bytes with polynomial 0x07, initial and final XOR values zero, no reflection. A gap of at least 50 ms discards partial input on the next byte. A mismatched byte can start a new frame. There is no acknowledgment or authentication. Legacy commands cannot detect a flip between valid states.

## 6. Validation

~~~sh
gcc -std=c11 -Wall -Wextra -Werror -IHardware tests/control_test.c -o rx_test
./rx_test
gcc -std=c11 -Wall -Wextra -Werror -IApp/Task tests/monitor_test.c -lm -o monitor_test
./monitor_test
python tests/replay.py
~~~

Use .exe suffixes on Windows. Replay tests deliberately inject two malformed lines. See the [workflow](.github/workflows/uart.yml).

- Host tests cover 5,098 invalid single-byte substitutions with recovery, 16 truncation cases, concatenation, timeout and tick wrap.
- All 4,096 ADC codes were scanned. Maximum deviation from the ideal model within range was 0.16749 °C. This excludes component tolerances, thermal coupling, reference and ADC errors.
- ARM GCC compiled SensorTask, CommTask, ScreenTask, AD, Serial and app_state individually. Full Keil linking, stack margins and endurance remain unverified.
- For bench acceptance, substitute a variable resistor for the probe. Simulate 25, 40, 33 and 30 °C and save the CSV. Repeat with the display off. Disconnect and reconnect the probe, toggle LED enable and inspect drop counters and stack margins. Record the firmware revision and test duration.
