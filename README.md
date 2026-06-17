# RobotWifiController

A WiFi-controlled differential-drive robot car. Two DC motors driven by an L298N H-bridge, controlled by an **ESP8266 (NodeMCU)** over a custom WiFi network, with an **Android app** as the remote controller.

## System Architecture

```
  Android App                ESP8266 (NodeMCU)              L298N H-Bridge
+------------------+       +-------------------+         +------------------+
|  D-pad UI        | HTTP |  WiFi AP          |  GPIO   |  Motor Driver    |
|  SeekBar speed   | ---> |  HTTP Server      | ------> |  +-- Motor A (L) |
|  Command repeat  |      |  Command parser   |         |  +-- Motor B (R) |
+------------------+      |  Accel ramping    |         +------------------+
                          |  Watchdog timer   |
                          +-------------------+
```

The phone connects to the robot's WiFi AP and sends HTTP GET requests to drive the motors.

## Features

- **8-directional control** — forward, backward, left, right, and 4 diagonals
- **Variable speed** — 0–255 PWM via SeekBar
- **Acceleration ramping** — smooth speed transitions, no jerky starts
- **Watchdog safety** — robot auto-stops 350ms after last command
- **On-the-fly calibration** — motor corrections and min-PWM adjustable via HTTP
- **Command repeat** — holding a button sends commands every 150ms; release sends stop

## Hardware Requirements

| Component | Quantity | Notes |
|---|---|---|
| NodeMCU (ESP8266) | 1 | Any ESP-12E/F board |
| L298N Motor Driver | 1 | Or L293D-compatible H-bridge |
| DC Motors (2WD) | 2 | With wheels |
| Battery Pack | 1 | 7–12V for motors, 5V for NodeMCU |
| Jumper Wires | several | Female-to-female, male-to-female |

## Pin Mapping

| NodeMCU Pin | GPIO | L298N Input | Function |
|---|---|---|---|
| D1 | GPIO5 | IN1 | Right motor forward |
| D2 | GPIO4 | IN2 | Right motor backward |
| D5 | GPIO14 | ENA (PWM) | Right motor speed |
| D7 | GPIO13 | IN3 | Left motor forward |
| D8 | GPIO15 | IN4 | Left motor backward |
| D6 | GPIO12 | ENB (PWM) | Left motor speed |

PWM range: 0–1023 at 1500 Hz.

## Firmware Setup

### Arduino IDE

1. Open `RobotWifiController.ino` in Arduino IDE
2. Add ESP8266 board support: **File → Preferences → Additional Boards Manager URLs**: `http://arduino.esp8266.com/stable/package_esp8266com_index.json`
3. **Tools → Board → Boards Manager** → install `esp8266 by ESP8266 Community`
4. Select **Tools → Board → NodeMCU 1.0 (ESP-12E Module)**
5. Connect NodeMCU via USB, select the port under **Tools → Port**
6. Click **Upload**

### PlatformIO

```bash
# Create platformio.ini targeting nodemcuv2, then:
pio run --target upload
```

**Serial monitor:** 115200 baud — shows the AP IP address and motor debug logs every 250ms.

## Android App Setup

### Build from source

```bash
cd "Apps Code"
./gradlew assembleDebug
```

The debug APK will be at `app/build/outputs/apk/debug/app-debug.apk`.

### Android Studio

1. Open the `Apps Code/` directory as an Android Studio project
2. Wait for Gradle sync (Gradle 8.13 + dependencies are downloaded automatically)
3. Run on a device or emulator running **Android 7.0 (API 24)** or newer

## Usage

1. **Power** the NodeMCU + L298N + motors
2. The ESP8266 creates a WiFi network named **`RC_CAR_WIFI`** with password **`12345678`**
3. Connect your phone to `RC_CAR_WIFI`
4. Open the **WiFi Control Robot** app
5. The IP field defaults to `192.168.4.1` (the ESP8266's AP address) — change it if needed
6. Set a speed using the **SeekBar** (0–255)
7. Press and hold a **D-pad button** to drive; release to stop

## HTTP API

### GET /command

Send movement commands.

| Parameter | Type | Description |
|---|---|---|
| `dir` | string | Direction code (see table below) |
| `spd` | int | Speed 0–255 |
| `corrR` | int | (optional) Right motor correction offset |
| `corrL` | int | (optional) Left motor correction offset |
| `minPWM` | int | (optional) Minimum PWM value |

**Direction codes:**

| Code | Direction | Right Motor | Left Motor |
|---|---|---|---|
| `F` | Forward | +spd | +spd |
| `B` | Backward | -spd | -spd |
| `R` | Right (pivot) | 0 | +spd |
| `L` | Left (pivot) | +spd | 0 |
| `I` | Forward-Right | +spd × 0.707 × 0.6 | +spd × 0.707 |
| `G` | Forward-Left | +spd × 0.707 | +spd × 0.707 × 0.6 |
| `J` | Back-Right | -spd × 0.707 × 0.6 | -spd × 0.707 |
| `H` | Back-Left | -spd × 0.707 | -spd × 0.707 × 0.6 |
| `S` | Stop | 0 | 0 |

Example: `http://192.168.4.1/command?dir=F&spd=128`

### GET /calibrate

Update calibration values at runtime.

| Parameter | Type | Default | Description |
|---|---|---|---|
| `corrR` | int | -5 | PWM offset for right motor |
| `corrL` | int | +5 | PWM offset for left motor |
| `minPWM` | int | 40 | Minimum PWM to overcome motor stall |

Example: `http://192.168.4.1/calibrate?corrR=-3&corrL=4&minPWM=50`

## Configuration & Calibration

Tunable constants in `RobotWifiController.ino`:

| Constant | Default | Description |
|---|---|---|
| `correctionRight` | -5 | Right motor PWM offset |
| `correctionLeft` | +5 | Left motor PWM offset |
| `minPWM` | 40 | Minimum PWM to start moving (30–80 typical) |
| `WATCHDOG_MS` | 350 | Auto-stop timeout in ms |
| `RAMP_STEP` | 6 | Speed increment per 10ms loop (higher = more responsive, less smooth) |
| `LOOP_DELAY_MS` | 10 | Main loop delay in ms |
| `DIAG_SCALE` | 0.7071 | 1/√2, equal diagonal speed magnitude |

**Calibration tips:** If the robot veers left, increase `correctionRight` (more power to right motor) or decrease `correctionLeft`. Adjust `minPWM` to the lowest value where both motors reliably start turning.

## Safety Features

- **Watchdog timer:** If no command is received for 350ms, both motors are set to 0. This prevents runaway if the WiFi drops or the app crashes.
- **Acceleration ramping:** Speed changes are applied incrementally (`RAMP_STEP` = 6 per 10ms), so the robot accelerates and decelerates smoothly instead of jerking.
- **Release-to-stop:** The Android app sends an immediate `S` (stop) command when a button is released.

## Troubleshooting

| Problem | Likely Cause | Solution |
|---|---|---|
| Robot doesn't move | Wrong WiFi network | Connect phone to `RC_CAR_WIFI` |
| | Wrong IP | Default is `192.168.4.1` |
| | Motor wiring | Check L298N pin connections |
| | Speed too low | Increase speed above `minPWM` (40) |
| Robot veers left/right | Motor mismatch | Use `/calibrate` to adjust `corrR`/`corrL` |
| Motors don't start moving | `minPWM` too low | Increase `minPWM` until they turn reliably |
| Command not working | Firewall/network | Ensure cleartext HTTP to 192.168.4.1 is allowed |

## License

MIT
