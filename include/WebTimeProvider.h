#ifndef WEB_TIME_PROVIDER_H
#define WEB_TIME_PROVIDER_H

#include "TimeProvider.h"
#include <ESP8266WiFi.h>
#include <ESP8266WebServer.h>
#include "Config.h"
#include "WiFiManager.h"
#include "CountdownTimer.h"

// Forward declarations
class SettingsManager;
class MatrixDisplay;
class NtpTimeProvider;
class ConnectivityManager;

/**
 * WebTimeProvider - Set time via web interface with WiFi configuration
 */
class WebTimeProvider : public ITimeProvider {
public:
    WebTimeProvider(WiFiManager* wifiManager);
    ~WebTimeProvider();
    
    bool begin() override;
    bool synchronize(BinaryClockCore& clock) override;
    bool isAvailable() override;
    bool hasPendingTime() const override { return _newTimeAvailable; }
    String getName() const override { return "Web"; }
    void update() override;
    
    void setClockReference(BinaryClockCore* clock) { _clockRef = clock; }
    void setSettingsManager(SettingsManager* settings) { _settings = settings; }
    void setDisplay(MatrixDisplay* display) { _display = display; }
    void setNtpProvider(NtpTimeProvider* ntp) { _ntpProvider = ntp; }
    void setConnectivityManager(ConnectivityManager* conn) { _connectivity = conn; }
    void setTimer(CountdownTimer* timer) { _timer = timer; }
    
    // Check if there are connected clients
    bool hasActiveClients() const { return _lastClientRequest > 0 && 
                                           (millis() - _lastClientRequest) < WIFI_CLIENT_TIMEOUT_MS; }
    
private:
    ESP8266WebServer* _server;
    BinaryClockCore* _clockRef;
    WiFiManager* _wifiManager;
    SettingsManager* _settings;
    MatrixDisplay* _display;
    NtpTimeProvider* _ntpProvider;
    ConnectivityManager* _connectivity;
    CountdownTimer* _timer;
    bool _serverRunning;
    unsigned long _lastClientRequest;
    
    // New time values from web form
    bool _newTimeAvailable;
    uint8_t _newHour;
    uint8_t _newMinute;
    uint8_t _newSecond;
    
    // Web handlers
    void handleRoot();
    void handleSetTime();
    void handleStartTimer();
    void handleCancelTimer();
    void handleWiFiConfig();
    void handleAddNetwork();
    void handleRemoveNetwork();
    void handleScanNetworks();
    void handleReconnect();
    void handleRecheck();
    void handleCaptiveRedirect();
    bool isRequestForUs();
    void handleSettings();
    void handleSaveSettings();
    void handleNotFound();
    
    // HTML generation
    String generateMainPage();
    String generateWiFiPage();
    String generateSettingsPage();
    String generateNavBar();
    String generateStyle();
    String generateConnectionStatus();
    String generateTimerCard();
};

#endif // WEB_TIME_PROVIDER_H
