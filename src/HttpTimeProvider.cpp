#include "HttpTimeProvider.h"
#include "ConnectivityManager.h"
#include "NtpTimeProvider.h"
#include "WiFiManager.h"
#include "SettingsManager.h"
#include "TimeZoneRules.h"

HttpTimeProvider::HttpTimeProvider(ConnectivityManager* conn, NtpTimeProvider* ntp, WiFiManager* wifi)
    : _conn(conn), _ntp(ntp), _wifi(wifi), _settings(nullptr), _syncedOnce(false), _lastSync(0) {
}

bool HttpTimeProvider::isAvailable() {
    if (!_conn || !_conn->isOnline()) return false;
    if (!_conn->hasHttpTime(HTTP_TIME_MAX_AGE_MS)) return false;
    if (_ntp && _ntp->consecutiveFailures() < NTP_FAILS_BEFORE_HTTP) return false;
    if (_syncedOnce && (millis() - _lastSync) < NTP_UPDATE_INTERVAL) return false;
    return true;
}

bool HttpTimeProvider::synchronize(BinaryClockCore& clock) {
    if (!isAvailable()) return false;

    int32_t offset = _settings ? _settings->getTimezoneOffset() : DEFAULT_TIMEZONE_OFFSET;
    uint32_t local = tzrules::localSecondsOfDay(offset, _conn->httpTimeUtcEpoch());

    uint8_t h = local / 3600;
    uint8_t m = (local / 60) % 60;
    uint8_t s = local % 60;
    clock.setTime(h, m, s);

    _syncedOnce = true;
    _lastSync = millis();
    if (_wifi) _wifi->setNtpSynced(true);   // lets WiFi power saving engage

    Serial.printf_P(PSTR("Time synchronized from HTTP Date header: %02u:%02u:%02u\n"), (unsigned)h, (unsigned)m, (unsigned)s);
    return true;
}
