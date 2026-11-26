#ifndef WIFI_MANAGER_H
#define WIFI_MANAGER_H

#include <Arduino.h>
#include <ESP8266WiFi.h>
#include <DNSServer.h>
#include <EEPROM.h>
#include "Config.h"

#define SSID_MAX_LEN          32
#define PASS_MAX_LEN          64
#define PORTAL_LOGIN_MAX_LEN  64
#define PORTAL_PASS_MAX_LEN   32

/**
 * One saved station network. Stored verbatim in EEPROM (194 bytes).
 */
struct WiFiNetwork {
    char ssid[SSID_MAX_LEN];
    char password[PASS_MAX_LEN];
    bool enabled;
    bool portalEnabled;                       // network sits behind a captive portal
    char portalLogin[PORTAL_LOGIN_MAX_LEN];   // empty => random e-mail per login attempt
    char portalPassword[PORTAL_PASS_MAX_LEN]; // "guest Wi-Fi password" asked by the portal
};

enum StaState : uint8_t {
    STA_IDLE,        // nothing in progress (no saved networks, or about to scan)
    STA_SCANNING,    // async scan running
    STA_CONNECTING,  // WiFi.begin() issued, waiting for an IP
    STA_CONNECTED,   // associated with an IP
    STA_WAIT_RETRY   // backing off before the next scan
};

/**
 * WiFiManager - AP + station management.
 *
 * The AP is always up while WiFi is enabled and doubles as a captive portal
 * (wildcard DNS answering with the AP IP) so phones open the config page.
 * The station side is a non-blocking state machine driven from update():
 * scan -> pick the first enabled saved network in range (list order is the
 * priority) -> connect -> connected, with exponential backoff between rounds.
 */
class WiFiManager {
public:
    WiFiManager();

    void begin();
    void update();

    // WiFi power management
    void enableWiFi();
    void disableWiFi();
    bool isWiFiEnabled() const { return _wifiEnabled; }

    // Access Point (always runs when WiFi enabled)
    void startAP();
    void stopAP();

    // Station state machine
    void requestReconnect();              // drop the current link and start a new round now
    bool isConnected();
    StaState staState() const { return _staState; }
    const char* staStateName() const;
    const WiFiNetwork* currentNetwork() const;   // saved entry we are connected through, or nullptr
    uint32_t connectionGeneration() const { return _generation; }  // bumps on every new association

    IPAddress getStationIP();
    IPAddress getAPIP();

    // Network management
    bool addNetwork(const char* ssid, const char* password,
                    bool portalEnabled = false,
                    const char* portalLogin = "",
                    const char* portalPassword = "");
    bool removeNetwork(int index);
    int getNetworkCount();
    WiFiNetwork* getNetwork(int index);

    // Save/Load from EEPROM
    void saveNetworks();
    void loadNetworks();

    // Scan helpers for the web UI
    int scanNetworks();
    String getScannedSSID(int index);
    int getScannedRSSI(int index);

    // Activity tracking for power management
    void recordActivity();
    void recordClientActivity();
    unsigned long getLastActivityTime() const { return _lastActivityTime; }
    unsigned long getLastClientActivityTime() const { return _lastClientActivity; }
    bool hasConnectedClients() const;
    bool shouldDisableWiFi() const;

    // Time sync tracking (NTP or HTTP date)
    void setNtpSynced(bool synced) { _ntpSynced = synced; }
    bool isNtpSynced() const { return _ntpSynced; }

private:
    WiFiNetwork _networks[MAX_WIFI_NETWORKS];
    int _networkCount;
    bool _apRunning;
    bool _wifiEnabled;
    bool _ntpSynced;

    unsigned long _lastActivityTime;
    unsigned long _lastClientActivity;

    DNSServer _dns;

    // station state machine
    StaState _staState;
    unsigned long _staSince;
    unsigned long _retryAt;
    unsigned long _retryDelay;
    int8_t _candidate;        // index of the saved network being tried
    int8_t _connectedIndex;   // index of the saved network we are connected to, -1 if none
    uint8_t _availableMask;   // saved networks seen in the last scan (bit per index)
    uint32_t _generation;

    void clearNetworks();
    void staUpdate();
    void startScan();
    void tryNextCandidate();
    void waitRetry();
    static void copyField(char* dst, size_t dstLen, const char* src);
};

#endif // WIFI_MANAGER_H
