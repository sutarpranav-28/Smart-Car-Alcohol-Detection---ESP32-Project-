# Smart Vehicle Alcohol Detection & Driver Safety System

An ESP32 prototype that monitors alcohol vapour, object detection and vibration, then warns through a buzzer, LED and LCD. A servo stands in for the vehicle's motor and stops when it is unsafe to continue.

## Features

- **Alcohol monitoring:** shows a relative level from 0 to 100%. The alert starts at 30% and clears below 20%, which prevents flickering.
- **Motor cut-off:** the servo stops during an alcohol alert or while the IR sensor detects something.
- **Vibration alert:** a detected hit sounds the buzzer for 1 second and shows `V:HIT`.
- **Visual status:** the LED is blue normally and red during an IR detection or alcohol alert.
- **Live LCD:** alcohol level, IR, motor and vibration status on one 16x2 screen.
- **Responsive loop:** uses `millis()` timing for monitoring after startup.

## Components

- ESP32 development board
- MQ3 alcohol sensor
- IR sensor
- Vibration sensor
- SG90 servo motor
- 16x2 I2C LCD
- Buzzer
- RGB LED (common cathode by default)
- Resistors: 10 kΩ, 20 kΩ and 2 × 220 Ω
- Breadboard and jumper wires

## Wiring

| Component | Component pin | ESP32 connection |
|---|---|---|
| MQ3 | VCC / GND | VIN (5 V) / GND |
| MQ3 | AO | GPIO34 through the voltage divider below |
| IR sensor | VCC / GND / OUT | 3V3 / GND / GPIO27 |
| Vibration sensor | + / − / S | 3V3 / GND / GPIO26 |
| Servo | Red / Brown / Orange | VIN (5 V) / GND / GPIO18 |
| LCD | VCC / GND | VIN (5 V) / GND |
| LCD | SDA / SCL | GPIO21 / GPIO22 |
| Buzzer | + / − | GPIO25 / GND |
| RGB LED | Red (via 220 Ω) | GPIO32 |
| RGB LED | Blue (via 220 Ω) | GPIO33 |
| RGB LED | Long leg | GND |

**MQ3 voltage divider:** connect AO to GPIO34 through 10 kΩ, and GPIO34 to GND through 20 kΩ. This keeps the signal within the ESP32's input range.

All grounds must be connected together.

## Getting Started

1. Install the [Arduino IDE](https://www.arduino.cc/en/software) and the **esp32** board package by Espressif.
2. In the Library Manager, install **LiquidCrystal I2C** (Frank de Brabander) and **ESP32Servo**.
3. Open `Alcohol_detection_system.ino`. It must sit in a folder named `Alcohol_detection_system`.
4. Select your ESP32 board and port, then upload.
5. Keep the air around the MQ3 clean during the 30-second warm-up and calibration.
6. A short beep means calibration is done. Open the Serial Monitor at **115200 baud** to see live readings.

The LCD's I2C address is detected automatically, assuming it is the first device found on the bus.

## How It Works

| Condition | Buzzer | LED | Servo |
|---|---|---|---|
| Normal | Off | Blue | Rotating |
| Object detected by IR | 1 s beep | Red | Stopped while detected |
| Alcohol alert | On until the alert clears | Red | Stopped |
| Vibration hit | 1 s | No change | No change |

Sample LCD output:

```
Alcohol:  5% OK
IR:N M:RUN V:OK
```

## Configuration

These constants are at the top of the sketch.

| Constant | Default | Purpose |
|---|---|---|
| `ALERT_PERCENT` | 30 | Level that starts the alcohol alert |
| `RELEASE_PERCENT` | 20 | Level below which the alert clears |
| `FULL_SCALE_DELTA` | 1000 | Rise above baseline treated as 100% |
| `WARMUP_SECONDS` | 30 | MQ3 warm-up time (60+ improves accuracy) |
| `STOP_MOTOR_ON_ALCOHOL` | true | Stop the servo during an alcohol alert |
| `RED_LED_ON_ALCOHOL` | true | Turn the LED red during an alcohol alert |
| `LED_COMMON_ANODE` | false | Set to true for a common-anode LED (long leg to 3V3) |

## Limitations

- The percentage is a relative sensor reading, **not blood alcohol concentration (BAC)**.
- Vibration is ignored while the buzzer is on and for 400 ms afterwards, to avoid false triggers. This includes the whole duration of an alcohol alert.
- This is an educational prototype and is not suitable for use in a real vehicle.

## Project Picture's
![Project circuit](C:\Users\Prapti Sutar\Videos\Esp32 Project Picture.png)
