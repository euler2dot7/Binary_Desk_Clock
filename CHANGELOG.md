# Changelog

## [1.2.0] - 2026-10-07

### Added
- An optional default network (`DEFAULT_WIFI_SSID` in `Config.h`) is seeded on
  first boot (empty EEPROM); edit or remove it from `/wifi` — a removed default
  is not re-added
- EU summer time for the UTC+0/+1/+2 zones (last Sunday of March/October at
  01:00 UTC), applied to NTP and HTTP `Date` time; the HTTP fallback now
  parses the full date

### Changed
- Captive-portal login handles terms-only portals (`termsOfUse` + hidden
  `connect=true`, then the pfSense "accept" form), so every saved network
  logs in automatically.
  Portal login/password are optional and sent only if the portal asks for them.
- Empty portal password keeps the served field value; radio buttons are ticked
- Portal page served inline (no redirect) is handled; a portal page without a
  form is re-probed instead of counted as a failure

## [1.1.0] - 2026-09-21

### Features
- Captive-portal login for saved networks flagged "has captive portal"
  (pfSense style: probe, fetch form, post credentials, post "accept",
  verify), with random or fixed portal login and per-network portal password
- Internet reachability probe (`http://1.1.1.1/`); NTP waits for it
- HTTP `Date` header fallback time source when NTP/UDP is filtered
- The clock's own AP is a captive portal (wildcard DNS + redirect), so the
  config page opens automatically when a device joins
- Station connection is a non-blocking state machine with scan, priority by
  list order and exponential backoff; the clock keeps ticking while connecting
- Connection/internet status on the web pages, "Re-check internet" button
- Link/online indicator dots on the matrix top row (columns 2 and 5)
- Host-side unit tests (`pio test -e native`) for the form parser and URL helpers

### Fixes
- EEPROM layout: saved networks no longer overlap the settings block
  (networks 2..971, settings at 1024, EEPROM size 2048). Saved networks are
  reset once after flashing.
- Seconds are no longer lost during blocking operations (scrolling text)
- NTP retry interval is honoured after a failed sync

## [1.0.0] - 2024

### Features
- Binary clock display (BCD format)
- WiFi AP mode (BinaryClock network)
- NTP time synchronization
- Web interface (time, WiFi config, settings)
- Button controls (short, long, double-click)
- Manual time setup mode
- Brightness control (0-15, stored in EEPROM)
- Timezone configuration (stored in EEPROM)
- WiFi power management (auto-off after 3 min)
- Scrolling time display
- IP address display on double-click
- Setup timeout (1 min auto-exit)
