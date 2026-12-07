# Arduino DS3231 RTC Time Setter

Syncs a DS3231 Real-Time Clock (RTC) module connected to an Arduino with your Windows system clock over USB serial using PowerShell.

## Files

- `sketch_nov30a/sketch_nov30a.ino` — Arduino sketch using `Wire.h` only (no `RTClib` required).
- `set_rtc_time.ps1` — PowerShell script that auto-detects the Arduino COM port, arms the target time, and triggers the write on an exact second boundary.

## Wiring (Arduino Uno / Nano)

| DS3231 | Arduino |
| ------ | ------- |
| SDA    | A4      |
| SCL    | A5      |
| VCC    | 5V / 3.3V |
| GND    | GND     |

## Usage

1. Open `sketch_nov30a/sketch_nov30a.ino` in the Arduino IDE and upload it to your board.
2. Close the Arduino IDE Serial Monitor (so the COM port is free).
3. Run the PowerShell script from the repository folder:

```powershell
.\set_rtc_time.ps1
```

### Optional Parameters

- `-Port COM5` — Manually specify the COM port instead of auto-scanning USB serial ports.
- `-Baud 115200` — Serial baud rate (default `115200`).
- `-AdvanceSec 2` — Number of seconds ahead of Windows time to set the RTC (default `2`).

## Serial Protocol (`115200` baud)

- `?` — Prints `READY` and the DS3231 status (`OSF` flag).
- `Tyyyy-mm-dd hh:mm:ss` — Stages the target timestamp and replies `ARMED`.
- `!` — Writes the staged timestamp to the DS3231 immediately and replies `SET OK`.
