#ifndef HTTP_TIME_PROVIDER_H
#define HTTP_TIME_PROVIDER_H

#include "TimeProvider.h"
#include "Config.h"

class ConnectivityManager;
class NtpTimeProvider;
class WiFiManager;
class SettingsManager;

/**
 * HttpTimeProvider - fallback time source from the Date header of the
 * connectivity probe. Used only when we are online but NTP keeps failing
 * (guest networks often filter UDP/123 even after the portal login).
 * Accuracy is about one second, plenty for a desk clock.
 */
class HttpTimeProvider : public ITimeProvider {
public:
    HttpTimeProvider(ConnectivityManager* conn, NtpTimeProvider* ntp, WiFiManager* wifi);

    bool begin() override { return true; }
    bool synchronize(BinaryClockCore& clock) override;
    bool isAvailable() override;
    String getName() const override { return "HTTP"; }

    void setSettingsManager(SettingsManager* settings) { _settings = settings; }

private:
    ConnectivityManager* _conn;
    NtpTimeProvider* _ntp;
    WiFiManager* _wifi;
    SettingsManager* _settings;
    bool _syncedOnce;
    unsigned long _lastSync;
};

#endif // HTTP_TIME_PROVIDER_H
