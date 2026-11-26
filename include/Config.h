#ifndef CONFIG_H
#define CONFIG_H

// ============================================================================
// HARDWARE PIN CONFIGURATION
// ============================================================================
// MAX7219 LED Matrix connections
#define MAX7219_DIN_PIN   14  // D5 on NodeMCU
#define MAX7219_CLK_PIN   13  // D7 on NodeMCU
#define MAX7219_CS_PIN    12  // D6 on NodeMCU (configurable)
#define MAX7219_DEVICES   1   // Number of 8x8 matrix modules

// Button configuration
#define BOOT_BUTTON_PIN   0   // GPIO0 - BOOT/FLASH button on devkit

// ============================================================================
// BUTTON TIMING CONFIGURATION
// ============================================================================
#define BUTTON_DEBOUNCE_MS      50    // Debounce delay
#define BUTTON_SHORT_PRESS_MS   800   // < 800ms = short press
#define BUTTON_LONG_PRESS_MS    2000  // >= 2000ms = long press
#define BUTTON_DOUBLE_CLICK_MS  600   // Max time between clicks for double-click

// Number of times to scroll the time on short press
#define SCROLL_REPEAT_COUNT     2

// ============================================================================
// DISPLAY CONFIGURATION
// ============================================================================
// Binary clock column mapping (0-7):
// Col 0-1: Hours (tens, units)
// Col 3-4: Minutes (tens, units)
// Col 6-7: Seconds (tens, units)
// Row 0, col 2: station link indicator; row 0, col 5: internet/online indicator

#define SHOW_SECONDS true  // Set false to hide seconds display

// Scrolling text speed
#define SCROLL_SPEED_MS 75  // Delay between scroll steps

// Countdown timer: how long the alarm animation runs when it ends
#define TIMER_ALARM_DURATION_MS 30000UL
#define TIMER_ALARM_FRAME_MS    80     // animation frame period

// Default brightness (0-15)
#define DEFAULT_BRIGHTNESS 4

// ============================================================================
// WIFI CONFIGURATION
// ============================================================================
// Access Point settings (always running)
#define AP_SSID         "BinaryClock"
#define AP_PASSWORD     "12345678"    // Min 8 characters
#define AP_CHANNEL      1
#define DNS_PORT        53            // Captive-portal DNS for the clock's own AP

// WiFi connection timeout per network (non-blocking state machine)
#define WIFI_TIMEOUT_MS 15000  // 15 seconds

// Delay between station connection rounds when no saved network is reachable
#define WIFI_RETRY_MIN_MS   30000    // 30 s, doubles on each failed round...
#define WIFI_RETRY_MAX_MS   300000   // ...up to 5 minutes

// Maximum saved networks
#define MAX_WIFI_NETWORKS 5

// Network seeded on first boot (empty EEPROM); empty = none. Removing it from
// the web UI is permanent; it is not re-added while a network list exists in EEPROM.
#define DEFAULT_WIFI_SSID     ""
#define DEFAULT_WIFI_PASSWORD ""

// WiFi power saving - turn off after NTP sync if no activity
#define WIFI_IDLE_TIMEOUT_MS     180000  // 3 minutes inactivity
#define WIFI_CLIENT_TIMEOUT_MS   180000  // 3 minutes after client disconnect
#define WIFI_HOURLY_SYNC_ENABLED true    // Enable hourly NTP sync

// ============================================================================
// CONNECTIVITY / CAPTIVE PORTAL CONFIGURATION
// ============================================================================
// IP-only probe targets: no DNS involved. The real servers answer with a
// redirect to themselves over HTTPS; a captive portal redirects elsewhere.
#define CONN_PROBE_HOST         "1.1.1.1"
#define CONN_PROBE_HOST_ALT     "8.8.8.8"
#define CONN_HTTP_TIMEOUT_MS    8000     // Per request
#define CONN_RECHECK_MS         600000   // Re-probe while online every 10 min
#define CONN_NO_REPLY_RETRY_MS  30000    // Re-probe when nothing answered
#define CONN_CAPTIVE_RETRY_MS   600000   // Re-probe when captive and cannot log in
#define CONN_MAX_LOGIN_ATTEMPTS 3        // Per station association
#define CONN_LOGIN_BACKOFF_MS   60000    // First retry delay, doubles per attempt
#define CONN_TLS_MIN_FREE_BLOCK 6000     // Heap headroom required on top of the TLS RX buffer
#define CONN_TLS_SMALL_RX       1024     // RX buffer when the server supports MFLN
#define CONN_TLS_LARGE_RX       16384    // RX buffer otherwise (TLS max record)

// HTTP Date header fallback for time sync (when NTP/UDP is filtered)
#define HTTP_TIME_MAX_AGE_MS    900000   // Use a Date header captured within 15 min
#define NTP_FAILS_BEFORE_HTTP   2        // Consecutive NTP failures before HTTP time is used

// ============================================================================
// TIME PERSISTENCE (see TimeStore.h)
// ============================================================================
#define TIME_SAVE_INTERVAL_MS 5000   // Save the time this often once it is known
#define TIME_STORE_SECTORS    16     // Flash sectors in the save ring (64 KB)

// Scroll the time in decimal (HH:MM:SS) every N minutes, aligned to the clock
// (10 => hh:00, hh:10, ...). 0 = off. Changeable on the web Settings page.
#define DEFAULT_TIME_DISPLAY_INTERVAL 10
#define MAX_TIME_DISPLAY_INTERVAL     1440

// ============================================================================
// NTP CONFIGURATION
// ============================================================================
#define NTP_SERVER "pool.ntp.org"

// Default timezone offset in seconds (Rome UTC+1)
#define DEFAULT_TIMEZONE_OFFSET 3600  // UTC+1 for Rome (CET - winter time)

#define NTP_UPDATE_INTERVAL 3600000  // Update every hour (ms)

// ============================================================================
// WEB SERVER CONFIGURATION
// ============================================================================
#define WEB_SERVER_PORT 80

// ============================================================================
// SERIAL CONFIGURATION
// ============================================================================
#define SERIAL_BAUD 115200

// ============================================================================
// TIME PROVIDERS
// ============================================================================
#define MAX_TIME_PROVIDERS 6

// ============================================================================
// EEPROM CONFIGURATION
// ============================================================================
// Layout (v2, magic 0xBD):
//   0          magic
//   1          saved network count
//   2..971     up to 5 x WiFiNetwork (194 bytes each)
//   1024..     ClockSettings
// Bumping EEPROM_MAGIC invalidates saved networks on the first boot after flashing.
#define EEPROM_SIZE 2048
#define EEPROM_MAGIC 0xBD
#define EEPROM_MAGIC_ADDR 0
#define EEPROM_NETWORK_COUNT_ADDR 1
#define EEPROM_NETWORKS_START 2
// Settings storage (after networks)
#define EEPROM_SETTINGS_ADDR 1024
#define EEPROM_SETTINGS_MAGIC    0xD0   // v2: + timeDisplayInterval
#define EEPROM_SETTINGS_MAGIC_V1 0xCF   // brightness + timezone only (migrated on load)

#endif // CONFIG_H
