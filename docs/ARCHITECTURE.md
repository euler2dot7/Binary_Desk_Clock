# Architecture

## System Overview

```
┌─────────────────────────────────────────────────────────────┐
│                        main.cpp                              │
│                    (initialization)                          │
└─────────────────────────┬───────────────────────────────────┘
                          │
                          ▼
┌─────────────────────────────────────────────────────────────┐
│                   ClockController                            │
│              (state machine, coordination)                   │
├─────────────┬─────────────┬─────────────┬───────────────────┤
│             │             │             │                    │
▼             ▼             ▼             ▼                    │
┌───────┐ ┌────────┐ ┌───────────┐ ┌─────────────┐            │
│Button │ │Matrix  │ │WiFi       │ │Settings     │            │
│Handler│ │Display │ │Manager    │ │Manager      │            │
└───────┘ └────────┘ └─────┬─────┘ └─────────────┘            │
                           │                                   │
                           ▼                                   │
                 ┌──────────────────┐                          │
                 │ Connectivity     │ probe / captive portal   │
                 │ Manager          │ login state machine      │
                 └────────┬─────────┘                          │
                          │ isOnline(), HTTP Date              │
                          ▼                                    │
              ┌──────────────────────┐                        │
              │   Time Providers     │◄────────────────────────┘
              │  (ITimeProvider)     │
              ├──────────────────────┤
              │ • NtpTimeProvider    │
              │ • HttpTimeProvider   │
              │ • WebTimeProvider    │
              │ • SerialTimeProvider │
              │ • ButtonTimeProvider │
              └──────────────────────┘
                          │
                          ▼
              ┌──────────────────────┐
              │   BinaryClockCore    │
              │  (time conversion)   │
              └──────────────────────┘
```

## Components

### ClockController

Main state machine coordinating all components.

**States:**
- `STATE_NORMAL` - Display binary clock
- `STATE_SCROLLING` - Scroll time text
- `STATE_SETUP` - Manual time configuration
- `STATE_SHOW_IP` - Display IP address

**Responsibilities:**
- Process button events
- Manage WiFi power state
- Coordinate time providers
- Update display

### BinaryClockCore

Pure logic component for time handling.

```cpp
void setTime(uint8_t h, uint8_t m, uint8_t s);
void tick();  // Called every second
uint8_t* getBinaryDisplay();  // Returns 8-byte array
```

**Binary encoding:**
- 6 columns (H H M M S S)
- Each column: 4 bits BCD (rows 0-3)
- Bit 0 = value 8, Bit 3 = value 1

### MatrixDisplay

Hardware abstraction for MAX7219.

```cpp
void init();
void setBrightness(uint8_t level);  // 0-15
void showBinaryTime(uint8_t* data);
void showScrollingText(const char* text);
void showSetupDigit(uint8_t digit, uint8_t pos);
void showBrightnessLevel(uint8_t level);
void clear();
```

Uses MD_Parola for scrolling text with 180° rotation.

### ButtonHandler

Debounced button input with event detection.

**Events:**
- `BUTTON_NONE`
- `BUTTON_SHORT_PRESS` (<800ms)
- `BUTTON_LONG_PRESS` (>2000ms)
- `BUTTON_DOUBLE_CLICK` (<600ms between clicks)

### WiFiManager

Dual-mode WiFi management.

**Features:**
- AP mode always active, with a wildcard `DNSServer` so the AP acts as a
  captive portal (joining devices are sent to the config page)
- STA mode driven by a non-blocking state machine:
  `IDLE -> SCANNING -> CONNECTING -> CONNECTED`, with `WAIT_RETRY`
  (30 s doubling to 5 min) between failed rounds. Saved networks are tried
  in list order among those seen in the scan.
- Multi-network support (5 saved), each with optional captive-portal
  credentials (`portalEnabled`, `portalLogin`, `portalPassword`)
- `connectionGeneration()` increments on every new association so
  dependants know a portal session must be re-established
- Power management (enable/disable), activity tracking

```cpp
void begin();
void update();                 // pumps DNS + station state machine
void requestReconnect();
void enableWiFi();
void disableWiFi();
bool isConnected();            // state machine owns the link
const WiFiNetwork* currentNetwork();
uint32_t connectionGeneration();
IPAddress getStationIP();
```

### ConnectivityManager

Answers "is the internet actually reachable?" and logs in to captive portals.

- Probe: `GET http://1.1.1.1/` (fallback `8.8.8.8`) over HTTP/1.0 with
  `Connection: close`. A redirect to the same host is ONLINE, a redirect
  elsewhere is CAPTIVE, no answer is NO_INTERNET.
- Login (only when the current saved network has `portalEnabled`):
  `PORTAL_FETCH` (GET the redirect target over TLS, `setInsecure`) ->
  `PORTAL_POST` (form filled by `PortalFormParser`) -> `PORTAL_STAGE2`
  (pfSense "accept" form if present) -> `PORTAL_VERIFY` (probe again).
  Cookies from `Set-Cookie` are replayed. Up to 3 attempts per association
  with 1/2/4 min backoff, then `CAPTIVE` and a re-probe every 10 min.
- Re-probes every 10 min while ONLINE; re-arms on every new association.
- Captures the probe's `Date` header for `HttpTimeProvider`.
- TLS memory: probes MFLN once and uses a 1 KB RX buffer if the server
  supports it, else 16 KB; skips the attempt when the largest free heap
  block is too small.
- All steps are non-blocking except the TCP/TLS `connect()` itself.

`include/PortalFormParser.h` and `include/HttpUtils.h` are header-only and
Arduino-free; `test/test_native` exercises them on the host with the
captured portal page.

### SettingsManager

EEPROM persistence for user settings.

**Stored data (address 1024, `ClockSettings`):**
- Magic byte (0xCF)
- Brightness (0-15)
- Timezone offset (seconds, int32)
- Timezone name (32 chars)

```cpp
void load();
void save();
void setBrightness(uint8_t b);
uint8_t getBrightness();
void setTimezoneOffset(int32_t seconds);
int32_t getTimezoneOffset();
```

### Time Providers

All implement `ITimeProvider` interface:

```cpp
class ITimeProvider {
public:
    virtual bool begin() = 0;
    virtual bool synchronize(BinaryClockCore& clock) = 0;
    virtual bool isAvailable() = 0;
    virtual String getName() const = 0;
    virtual void update() {}
};
```

**NtpTimeProvider:**
- Syncs via NTP (pool.ntp.org)
- Available only when `ConnectivityManager::isOnline()` (portal passed)
- Uses timezone from SettingsManager
- Auto-retry on failure (1 min), counts consecutive failures

**HttpTimeProvider:**
- Uses the `Date` header captured by the connectivity probe
- Only when online, NTP has failed twice in a row and the header is < 15 min old

**WebTimeProvider:**
- ESP8266WebServer on port 80
- Pages: /, /wifi, /settings
- Handles POST for time/config

**SerialTimeProvider:**
- Command: `SET HH:MM:SS`
- 115200 baud

**ButtonTimeProvider:**
- Manual setup mode
- Fields: H → M → S → Brightness
- 1 min timeout

## Data Flow

### Time Update

```
TimeProvider.hasNewTime()
        │
        ▼
ClockController.getTime()
        │
        ▼
BinaryClockCore.setTime()
        │
        ▼
BinaryClockCore.getBinaryDisplay()
        │
        ▼
MatrixDisplay.showBinaryTime()
```

### Button Event

```
ButtonHandler.getEvent()
        │
        ▼
ClockController.handleButton()
        │
        ├── SHORT_PRESS → showScrollingTime()
        ├── DOUBLE_CLICK → showIP()
        └── LONG_PRESS → enterSetupMode()
```

### WiFi Power Management

```
NTP sync success
        │
        ▼
Start 3 min timer
        │
        ▼ (no button/web activity)
WiFiManager.disableWiFi()
        │
        ▼ (button press)
WiFiManager.enableWiFi()
```

## Memory Map

### EEPROM Layout (2048 bytes, layout v2)

| Address | Size | Content |
|---------|------|---------|
| 0 | 1 | Magic (0xBD) |
| 1 | 1 | Saved network count |
| 2-195 | 194 | WiFi network 1 |
| 196-389 | 194 | WiFi network 2 |
| 390-583 | 194 | WiFi network 3 |
| 584-777 | 194 | WiFi network 4 |
| 778-971 | 194 | WiFi network 5 |
| 1024-1063 | 40 | ClockSettings |

### WiFiNetwork record (194 bytes)

```
char ssid[32];
char password[64];
bool enabled;
bool portalEnabled;
char portalLogin[64];     // empty => random e-mail per attempt
char portalPassword[32];
```

## Pin Configuration

```cpp
#define MAX7219_DIN_PIN   14  // D5
#define MAX7219_CLK_PIN   13  // D7
#define MAX7219_CS_PIN    12  // D6
#define BOOT_BUTTON_PIN   0   // BOOT
```

## Timing Constants

```cpp
#define BUTTON_DEBOUNCE_MS      50
#define BUTTON_SHORT_PRESS_MS   800
#define BUTTON_LONG_PRESS_MS    2000
#define BUTTON_DOUBLE_CLICK_MS  600
#define WIFI_IDLE_TIMEOUT_MS    180000  // 3 min
#define SETUP_TIMEOUT_MS        60000   // 1 min
#define WIFI_TIMEOUT_MS         15000   // per network join attempt
#define WIFI_RETRY_MIN_MS       30000   // station retry backoff, doubles to
#define WIFI_RETRY_MAX_MS       300000  //   5 min
#define CONN_HTTP_TIMEOUT_MS    8000    // per HTTP request
#define CONN_RECHECK_MS         600000  // re-probe while online
#define CONN_MAX_LOGIN_ATTEMPTS 3       // per association
```

## Build Dependencies

```ini
lib_deps = 
    majicdesigns/MD_MAX72XX@^3.5.1
    majicdesigns/MD_Parola@^3.7.3
    arduino-libraries/NTPClient@^3.2.1
```
