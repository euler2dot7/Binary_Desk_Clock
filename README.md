# Binary Desk Clock

[![CI](https://github.com/euler2dot7/Binary_Desk_Clock/actions/workflows/ci.yml/badge.svg)](https://github.com/euler2dot7/Binary_Desk_Clock/actions/workflows/ci.yml)
[![License: GPL v3+](https://img.shields.io/badge/license-GPL--3.0--or--later-blue.svg)](LICENSE)
[![PlatformIO](https://img.shields.io/badge/PlatformIO-ESP8266-orange.svg)](https://platformio.org/)

A desk clock that shows the time in binary on an 8×8 LED matrix, driven by an ESP8266.
It sets itself over Wi-Fi (NTP), is configured from a web page served by the clock itself,
and also works as a countdown timer and alarm.

## Features

- **Binary time** in BCD: one column per digit of hours, minutes and seconds.
- **Automatic time** from NTP. If NTP (UDP) is blocked, the time is taken from the `Date`
  header of an HTTP reply. EU summer time is applied for the UTC+0/+1/+2 zones.
- **Up to 5 Wi-Fi networks**, tried in order of priority. The clock keeps ticking while it connects.
- **Captive portals**: on guest networks that show an "accept the terms" page (pfSense style),
  the clock logs in by itself, and logs in again when the session expires.
- **Web configuration** from any phone: the clock opens its own access point, and the
  configuration page pops up automatically when you join it.
- **Countdown timer and alarm**, from the web page or from a computer over USB.
- **Button** for showing the time as scrolling text, showing the IP address and setting the time by hand.
- **Power saving**: Wi-Fi turns off after 3 minutes of inactivity and wakes up every hour to re-sync.
- Settings are kept in EEPROM.

## Hardware

- ESP8266 board (NodeMCU v2 / ESP-12E)
- MAX7219 8×8 LED matrix module
- The board's BOOT button (GPIO 0)

| MAX7219 | NodeMCU | GPIO |
|---------|---------|------|
| VCC     | VIN (5 V) | –  |
| GND     | GND     | –    |
| DIN     | D5      | 14   |
| CS      | D6      | 12   |
| CLK     | D7      | 13   |

## Reading the clock

```
Column:   0    1    2    3    4    5
          H    H    M    M    S    S
         tens ones tens ones tens ones

Row 0:    8    8    8    8    8    8
Row 1:    4    4    4    4    4    4
Row 2:    2    2    2    2    2    2
Row 3:    1    1    1    1    1    1
```

Add up the lit values in each column. Two status dots in the top row show the
connection: column 2 = connected to Wi-Fi, column 5 = internet reachable.

## Getting started

Requires [PlatformIO](https://platformio.org/) (see [docs/INSTALL.md](docs/INSTALL.md)).

```bash
git clone https://github.com/euler2dot7/Binary_Desk_Clock.git
cd Binary_Desk_Clock
pio run --target upload        # build and flash
pio device monitor             # serial log, 115200 baud
```

Then:

1. Join the clock's Wi-Fi **`BinaryClock`** (password `12345678`); the configuration page opens
   by itself (otherwise go to http://192.168.4.1).
2. On **/wifi**, add your network.
3. The clock connects, syncs the time and lights both status dots.

## Web interface

| Page | What it does |
|------|--------------|
| `/` | Current time, set the time by hand, connection status, timer and alarm |
| `/wifi` | Saved networks, captive-portal options, reconnect |
| `/settings` | Brightness and time zone |

**Networks with a captive portal.** Add the network as usual. If its portal only asks to
accept the terms of use, nothing else is needed. If it also asks for credentials, tick
**Portal asks for credentials** and fill in the e-mail (leave it empty for a random one)
and the password shown on the portal. The login steps are logged on the serial port as
`[CONN] ...` lines.

## Button

| Press | Action |
|-------|--------|
| Short (< 0.8 s) | Scroll the time as text |
| Double click | Show the IP address |
| Long (> 2 s) | Setup mode: short press = +1, long press = next field (hours → minutes → seconds → brightness) |

Setup mode exits by itself after one minute without presses.

## Timer and alarm

Start a countdown from the web page (presets 1, 5, 10, 15, 25, 60 min, or any time) or over USB.
While it runs, the bottom row of LEDs shrinks like a progress bar; at the end the matrix plays an
animation for 30 seconds, which any button press stops.

```bash
tools/sync_time.sh             # set the clock to the computer's time
tools/sync_time.sh --check     # only show the difference
tools/sync_time.sh --timer 5m  # also 90, 1h30m, 5:30, 1:00:00
tools/sync_time.sh --alarm 07:30
tools/sync_time.sh --timer-status
tools/sync_time.sh --cancel-timer
```

`tools/sync_time.sh` creates a Python virtual environment in `.venv/` on first run.
The raw serial commands are `TIMER <duration>`, `TIMER AT HH:MM`, `TIMER` and `TIMER CANCEL`.

## Tests

The parts that do not depend on Arduino (portal form parser, URL and HTTP helpers,
time zone rules, timer, time storage) have unit tests that run on the computer:

```bash
pio test -e native
```

## Documentation

- [Installation guide](docs/INSTALL.md)
- [Architecture](docs/ARCHITECTURE.md)
- [Changelog](CHANGELOG.md)

Every push is tested and built on GitHub; the firmware (`firmware.bin`) can be downloaded from the
latest [CI run](https://github.com/euler2dot7/Binary_Desk_Clock/actions/workflows/ci.yml).

## License

[GPL-3.0-or-later](LICENSE): free software; you can redistribute it and/or modify it under the terms of
the GNU General Public License, version 3 or (at your option) any later version.
