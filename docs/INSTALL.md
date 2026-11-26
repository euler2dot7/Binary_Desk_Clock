# Installation Guide

## Prerequisites

- ESP8266 board (NodeMCU/ESP-12E)
- USB cable
- PlatformIO

---

## PlatformIO Installation

### Windows

**Option 1: VS Code Extension**
1. Install [VS Code](https://code.visualstudio.com/)
2. Open Extensions (Ctrl+Shift+X)
3. Search "PlatformIO IDE"
4. Install
5. Restart VS Code

**Option 2: CLI**
```powershell
pip install platformio
```

Add to PATH: `%USERPROFILE%\.platformio\penv\Scripts`

### Ubuntu/Debian

```bash
# Install Python pip
sudo apt update
sudo apt install python3-pip python3-venv

# Install PlatformIO
pip3 install platformio

# Add to PATH
echo 'export PATH="$HOME/.platformio/penv/bin:$PATH"' >> ~/.bashrc
source ~/.bashrc

# USB permissions
sudo usermod -aG dialout $USER
# Logout and login again
```

### Arch Linux

```bash
# From AUR
yay -S platformio

# Or via pip
sudo pacman -S python-pip
pip install platformio

# USB permissions
sudo usermod -aG uucp $USER
# Logout and login again
```

---

## Project Setup

### Clone

```bash
git clone https://github.com/user/bin_desk_clock.git
cd bin_desk_clock
```

### Build

```bash
pio run
```

### Upload

Connect ESP8266 via USB.

**Linux:**
```bash
pio run --target upload --upload-port /dev/ttyUSB0
```

**Windows:**
```powershell
pio run --target upload --upload-port COM3
```

Find port:
- Linux: `ls /dev/ttyUSB*`
- Windows: Device Manager → Ports

### Monitor Serial

```bash
pio device monitor -b 115200
```

---

## Troubleshooting

### Permission denied (Linux)

```bash
sudo chmod 666 /dev/ttyUSB0
# Or add user to dialout/uucp group
```

### Upload fails

1. Hold BOOT button while uploading
2. Check USB cable (data cable, not charge-only)
3. Install CH340/CP2102 driver

### Driver Installation

**CH340 (Windows):**
Download from [manufacturer](http://www.wch-ic.com/downloads/CH341SER_EXE.html)

**CP2102 (Windows):**
Download from [Silicon Labs](https://www.silabs.com/developers/usb-to-uart-bridge-vcp-drivers)

**Linux:** Usually auto-detected. If not:
```bash
sudo modprobe ch341
sudo modprobe cp210x
```

---

## VS Code Integration

1. Open project folder in VS Code
2. PlatformIO toolbar appears at bottom
3. Click ✓ to build
4. Click → to upload
5. Click 🔌 to monitor

---

## Configuration

Edit `include/Config.h` before building:

```cpp
#define AP_SSID         "BinaryClock"
#define AP_PASSWORD     "12345678"
#define DEFAULT_BRIGHTNESS 4
```
