#ifndef NTP_TIME_PROVIDER_H
#define NTP_TIME_PROVIDER_H

#include "TimeProvider.h"
#include <ESP8266WiFi.h>
#include <WiFiUdp.h>
#include <NTPClient.h>
#include "Config.h"
#include "WiFiManager.h"

// Forward declarations
class SettingsManager;
class ConnectivityManager;

/**
 * NtpTimeProvider - Synchronize time via NTP
 * Uses existing WiFi connection from WiFiManager; only attempts a sync when
 * ConnectivityManager reports the internet as reachable (captive portal passed).
 */
class NtpTimeProvider : public ITimeProvider {
public:
    NtpTimeProvider(WiFiManager* wifiManager);
    ~NtpTimeProvider();
    
    bool begin() override;
    bool synchronize(BinaryClockCore& clock) override;
    bool isAvailable() override;
    String getName() const override { return "NTP"; }
    void update() override;
    
    bool needsSync() const;
    bool needsHourlySync() const;
    void forceSync() { _forceSyncRequested = true; }
    
    void setSettingsManager(SettingsManager* settings) { _settings = settings; }
    void setConnectivityManager(ConnectivityManager* conn) { _conn = conn; }
    void updateTimezoneOffset(int32_t offset);

    uint8_t consecutiveFailures() const { return _failCount; }
    
private:
    WiFiUDP* _udp;
    NTPClient* _ntpClient;
    WiFiManager* _wifiManager;
    SettingsManager* _settings;
    ConnectivityManager* _conn;
    bool _syncedOnce;
    bool _forceSyncRequested;
    uint8_t _failCount;
    unsigned long _lastSyncAttempt;
    unsigned long _lastSuccessfulSync;
    static const unsigned long SYNC_INTERVAL_MS = 3600000; // 1 hour
    static const unsigned long RETRY_INTERVAL_MS = 60000;  // 1 minute on failure

    bool networkReady();
};

#endif // NTP_TIME_PROVIDER_H
