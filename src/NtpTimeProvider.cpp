#include "NtpTimeProvider.h"
#include "SettingsManager.h"
#include "ConnectivityManager.h"
#include "TimeZoneRules.h"

NtpTimeProvider::NtpTimeProvider(WiFiManager* wifiManager) 
    : _udp(nullptr), _ntpClient(nullptr), _wifiManager(wifiManager), _settings(nullptr), _conn(nullptr),
      _syncedOnce(false), _forceSyncRequested(false), _failCount(0),
      _lastSyncAttempt(0), _lastSuccessfulSync(0) {
}

NtpTimeProvider::~NtpTimeProvider() {
    if (_ntpClient) delete _ntpClient;
    if (_udp) delete _udp;
}

bool NtpTimeProvider::begin() {
    _udp = new WiFiUDP();
    // NTPClient works in UTC; the local offset (incl. summer time) is applied per sync
    _ntpClient = new NTPClient(*_udp, NTP_SERVER, 0, NTP_UPDATE_INTERVAL);
    _ntpClient->begin();
    return true;
}

void NtpTimeProvider::updateTimezoneOffset(int32_t offset) {
    // The offset is read from the settings on every sync; just re-sync soon.
    (void)offset;
}

bool NtpTimeProvider::networkReady() {
    // With a ConnectivityManager, "associated" is not enough: wait until the
    // captive portal (if any) has been passed.
    if (_conn) return _conn->isOnline();
    return _wifiManager->isConnected();
}

bool NtpTimeProvider::synchronize(BinaryClockCore& clock) {
    if (!networkReady()) {
        return false;
    }
    
    // Only sync if needed
    if (!needsSync() && !_forceSyncRequested) {
        return false;
    }
    
    _lastSyncAttempt = millis();
    _forceSyncRequested = false;
    
    Serial.println(F("Synchronizing time with NTP..."));
    
    if (_ntpClient->forceUpdate()) {
        uint32_t utc = _ntpClient->getEpochTime();
        int32_t base = _settings ? _settings->getTimezoneOffset() : DEFAULT_TIMEZONE_OFFSET;
        uint32_t local = tzrules::localSecondsOfDay(base, utc);
        int hours = local / 3600;
        int minutes = (local / 60) % 60;
        int seconds = local % 60;
        Serial.printf_P(PSTR("NTP UTC epoch %lu, offset %ld s%s\n"), (unsigned long)utc,
                        (long)tzrules::effectiveOffset(base, utc),
                        tzrules::euSummerTime(utc) && tzrules::usesEuSummerTime(base) ? " (summer time)" : "");
        
        clock.setTime(hours, minutes, seconds);
        _syncedOnce = true;
        _failCount = 0;
        _lastSuccessfulSync = millis();
        
        // Notify WiFi manager that NTP synced
        _wifiManager->setNtpSynced(true);
        
        Serial.print(F("Time synchronized: "));
        Serial.print(hours); Serial.print(F(":"));
        Serial.print(minutes); Serial.print(F(":"));
        Serial.println(seconds);
        
        return true;
    } else {
        if (_failCount < 255) _failCount++;
        Serial.print(F("NTP update failed ("));
        Serial.print(_failCount);
        Serial.println(F(" in a row) - will retry later"));
        return false;
    }
}

bool NtpTimeProvider::isAvailable() {
    return networkReady();
}

void NtpTimeProvider::update() {
    // Nothing to do in update - sync is handled by synchronize()
}

bool NtpTimeProvider::needsSync() const {
    if (_lastSyncAttempt == 0) {
        return true;  // Never tried
    }
    if (!_syncedOnce || _failCount > 0) {
        return (millis() - _lastSyncAttempt) >= RETRY_INTERVAL_MS;
    }
    return (millis() - _lastSyncAttempt) >= SYNC_INTERVAL_MS;
}

bool NtpTimeProvider::needsHourlySync() const {
    if (!_syncedOnce) return true;
    return (millis() - _lastSuccessfulSync) >= SYNC_INTERVAL_MS;
}
