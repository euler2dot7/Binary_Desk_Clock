#include "WiFiManager.h"

WiFiManager::WiFiManager()
    : _networkCount(0), _apRunning(false), _wifiEnabled(false), _ntpSynced(false),
      _lastActivityTime(0), _lastClientActivity(0),
      _staState(STA_IDLE), _staSince(0), _retryAt(0), _retryDelay(WIFI_RETRY_MIN_MS),
      _candidate(-1), _connectedIndex(-1), _availableMask(0), _generation(0) {
    clearNetworks();
}

void WiFiManager::begin() {
    // EEPROM.begin() is done once in main.cpp before SettingsManager/WiFiManager.
    loadNetworks();

    WiFi.persistent(false);        // don't wear flash on every WiFi.begin()
    WiFi.setAutoConnect(false);    // don't let the SDK join the last AP by itself at boot
    WiFi.setAutoReconnect(false);  // the state machine owns reconnection

    enableWiFi();
}

void WiFiManager::update() {
    if (_apRunning) {
        _dns.processNextRequest();
        if (WiFi.softAPgetStationNum() > 0) {
            recordClientActivity();
        }
    }
    staUpdate();
}

// ---------------------------------------------------------------------------
// Power / AP
// ---------------------------------------------------------------------------
void WiFiManager::enableWiFi() {
    if (_wifiEnabled) return;

    Serial.println(F("Enabling WiFi..."));
    WiFi.forceSleepWake();
    delay(1);
    _wifiEnabled = true;
    _lastActivityTime = millis();

    startAP();

    // Station connection happens asynchronously in update()
    _staState = STA_IDLE;
    _connectedIndex = -1;
    _retryDelay = WIFI_RETRY_MIN_MS;
}

void WiFiManager::disableWiFi() {
    if (!_wifiEnabled) return;

    Serial.println(F("Disabling WiFi to save power..."));

    stopAP();
    WiFi.disconnect(true);
    WiFi.mode(WIFI_OFF);
    WiFi.forceSleepBegin();

    _wifiEnabled = false;
    _apRunning = false;
    _staState = STA_IDLE;
    _connectedIndex = -1;
}

void WiFiManager::startAP() {
    if (_apRunning) return;

    Serial.println(F("Starting Access Point..."));
    WiFi.mode(WIFI_AP_STA);
    WiFi.softAP(AP_SSID, AP_PASSWORD, AP_CHANNEL);
    _apRunning = true;

    // Captive-portal DNS: every name resolves to the clock so phones open the config page.
    _dns.setErrorReplyCode(DNSReplyCode::NoError);
    _dns.start(DNS_PORT, "*", WiFi.softAPIP());

    Serial.print(F("AP Started: "));
    Serial.println(AP_SSID);
    Serial.print(F("AP IP: "));
    Serial.println(WiFi.softAPIP());
}

void WiFiManager::stopAP() {
    if (!_apRunning) return;

    _dns.stop();
    WiFi.softAPdisconnect(true);
    _apRunning = false;
    Serial.println(F("AP stopped"));
}

// ---------------------------------------------------------------------------
// Station state machine
// ---------------------------------------------------------------------------
void WiFiManager::requestReconnect() {
    if (!_wifiEnabled) {
        enableWiFi();
        return;
    }
    Serial.println(F("Station: reconnect requested"));
    WiFi.disconnect(false);
    _connectedIndex = -1;
    _retryDelay = WIFI_RETRY_MIN_MS;
    _staState = STA_IDLE;
}

void WiFiManager::staUpdate() {
    if (!_wifiEnabled) return;
    unsigned long now = millis();

    switch (_staState) {
    case STA_IDLE:
        if (_networkCount == 0) return;
        startScan();
        break;

    case STA_SCANNING: {
        int n = WiFi.scanComplete();
        if (n == WIFI_SCAN_RUNNING) {
            if (now - _staSince > 20000) {
                Serial.println(F("Station: scan timed out"));
                waitRetry();
            }
            return;
        }
        if (n < 0) {
            Serial.println(F("Station: scan failed"));
            waitRetry();
            return;
        }
        _availableMask = 0;
        for (int i = 0; i < _networkCount && i < 8; i++) {
            if (!_networks[i].enabled) continue;
            for (int j = 0; j < n; j++) {
                if (WiFi.SSID(j) == _networks[i].ssid) {
                    _availableMask |= (uint8_t)(1 << i);
                    break;
                }
            }
        }
        // Results are left in place so the web UI can show them; the next scan replaces them.
        if (_availableMask == 0) {
            Serial.println(F("Station: no saved network in range"));
            waitRetry();
            return;
        }
        _candidate = -1;
        tryNextCandidate();
        break;
    }

    case STA_CONNECTING: {
        wl_status_t st = WiFi.status();
        if (st == WL_CONNECTED) {
            _staState = STA_CONNECTED;
            _connectedIndex = _candidate;
            _generation++;
            _retryDelay = WIFI_RETRY_MIN_MS;
            _lastActivityTime = now;
            Serial.print(F("Station: connected to "));
            Serial.print(WiFi.SSID());
            Serial.print(F(", IP "));
            Serial.println(WiFi.localIP());
            return;
        }
        bool hardFail = (st == WL_CONNECT_FAILED || st == WL_WRONG_PASSWORD || st == WL_NO_SSID_AVAIL)
                        && (now - _staSince > 3000);
        if (hardFail || now - _staSince > WIFI_TIMEOUT_MS) {
            Serial.print(F("Station: could not join "));
            Serial.print(_networks[_candidate].ssid);
            Serial.print(F(" (status "));
            Serial.print((int)st);
            Serial.println(F(")"));
            tryNextCandidate();
        }
        break;
    }

    case STA_CONNECTED:
        if (WiFi.status() != WL_CONNECTED) {
            Serial.println(F("Station: link lost"));
            _connectedIndex = -1;
            _staState = STA_WAIT_RETRY;
            _retryAt = now + 5000;
        }
        break;

    case STA_WAIT_RETRY:
        if ((long)(now - _retryAt) >= 0) {
            _staState = STA_IDLE;
        }
        break;
    }
}

void WiFiManager::startScan() {
    Serial.println(F("Station: scanning for saved networks..."));
    WiFi.scanNetworks(true, false);
    _staState = STA_SCANNING;
    _staSince = millis();
}

void WiFiManager::tryNextCandidate() {
    for (int i = _candidate + 1; i < _networkCount && i < 8; i++) {
        if (!(_availableMask & (1 << i))) continue;
        _candidate = (int8_t)i;
        Serial.print(F("Station: joining "));
        Serial.println(_networks[i].ssid);
        WiFi.begin(_networks[i].ssid, _networks[i].password[0] ? _networks[i].password : nullptr);
        _staSince = millis();
        _staState = STA_CONNECTING;
        return;
    }
    Serial.println(F("Station: all reachable networks failed"));
    waitRetry();
}

void WiFiManager::waitRetry() {
    _staState = STA_WAIT_RETRY;
    _retryAt = millis() + _retryDelay;
    Serial.print(F("Station: next attempt in "));
    Serial.print(_retryDelay / 1000);
    Serial.println(F("s"));
    _retryDelay *= 2;
    if (_retryDelay > WIFI_RETRY_MAX_MS) _retryDelay = WIFI_RETRY_MAX_MS;
}

const char* WiFiManager::staStateName() const {
    switch (_staState) {
    case STA_IDLE:       return _networkCount == 0 ? "no saved networks" : "idle";
    case STA_SCANNING:   return "scanning";
    case STA_CONNECTING: return "connecting";
    case STA_CONNECTED:  return "connected";
    case STA_WAIT_RETRY: return "waiting to retry";
    }
    return "?";
}

const WiFiNetwork* WiFiManager::currentNetwork() const {
    if (_staState != STA_CONNECTED || _connectedIndex < 0 || _connectedIndex >= _networkCount) {
        return nullptr;
    }
    return &_networks[_connectedIndex];
}

bool WiFiManager::isConnected() {
    // "Connected" means the state machine owns the link. The SDK can auto-join
    // an AP on its own at boot; that link is not usable for portal login until
    // we have re-established it through a saved entry.
    return _staState == STA_CONNECTED && WiFi.status() == WL_CONNECTED;
}

IPAddress WiFiManager::getStationIP() {
    return WiFi.localIP();
}

IPAddress WiFiManager::getAPIP() {
    return WiFi.softAPIP();
}

// ---------------------------------------------------------------------------
// Saved networks
// ---------------------------------------------------------------------------
void WiFiManager::copyField(char* dst, size_t dstLen, const char* src) {
    if (!src) src = "";
    strncpy(dst, src, dstLen - 1);
    dst[dstLen - 1] = '\0';
}

bool WiFiManager::addNetwork(const char* ssid, const char* password,
                             bool portalEnabled, const char* portalLogin, const char* portalPassword) {
    if (!ssid || !ssid[0]) return false;

    int idx = -1;
    for (int i = 0; i < _networkCount; i++) {
        if (strcmp(_networks[i].ssid, ssid) == 0) { idx = i; break; }
    }
    if (idx < 0) {
        if (_networkCount >= MAX_WIFI_NETWORKS) {
            Serial.println(F("Network list full"));
            return false;
        }
        idx = _networkCount++;
        memset(&_networks[idx], 0, sizeof(WiFiNetwork));
        copyField(_networks[idx].ssid, SSID_MAX_LEN, ssid);
    }

    WiFiNetwork& net = _networks[idx];
    copyField(net.password, PASS_MAX_LEN, password);
    net.enabled = true;
    net.portalEnabled = portalEnabled;
    copyField(net.portalLogin, PORTAL_LOGIN_MAX_LEN, portalEnabled ? portalLogin : "");
    copyField(net.portalPassword, PORTAL_PASS_MAX_LEN, portalEnabled ? portalPassword : "");

    saveNetworks();
    Serial.print(F("Network saved: "));
    Serial.print(ssid);
    Serial.println(portalEnabled ? " (captive portal)" : "");

    if (_staState != STA_CONNECTED) {
        requestReconnect();
    }
    return true;
}

bool WiFiManager::removeNetwork(int index) {
    if (index < 0 || index >= _networkCount) {
        return false;
    }
    bool removingCurrent = (index == _connectedIndex);
    for (int i = index; i < _networkCount - 1; i++) {
        _networks[i] = _networks[i + 1];
    }
    _networkCount--;
    memset(&_networks[_networkCount], 0, sizeof(WiFiNetwork));
    if (_connectedIndex > index) _connectedIndex--;

    saveNetworks();
    if (removingCurrent) requestReconnect();
    return true;
}

int WiFiManager::getNetworkCount() {
    return _networkCount;
}

WiFiNetwork* WiFiManager::getNetwork(int index) {
    if (index < 0 || index >= _networkCount) {
        return nullptr;
    }
    return &_networks[index];
}

void WiFiManager::saveNetworks() {
    EEPROM.write(EEPROM_MAGIC_ADDR, EEPROM_MAGIC);
    EEPROM.write(EEPROM_NETWORK_COUNT_ADDR, _networkCount);

    int addr = EEPROM_NETWORKS_START;
    for (int i = 0; i < _networkCount; i++) {
        EEPROM.put(addr, _networks[i]);
        addr += sizeof(WiFiNetwork);
    }

    EEPROM.commit();
    Serial.println(F("Networks saved to EEPROM"));
}

void WiFiManager::loadNetworks() {
    if (EEPROM.read(EEPROM_MAGIC_ADDR) != EEPROM_MAGIC) {
        Serial.println(F("No saved networks found in EEPROM (or layout changed)"));
        _networkCount = 0;
        if (DEFAULT_WIFI_SSID[0]) {
            Serial.println(F("Adding default network " DEFAULT_WIFI_SSID));
            WiFiNetwork& net = _networks[0];
            memset(&net, 0, sizeof(net));
            copyField(net.ssid, SSID_MAX_LEN, DEFAULT_WIFI_SSID);
            copyField(net.password, PASS_MAX_LEN, DEFAULT_WIFI_PASSWORD);
            net.enabled = true;
            _networkCount = 1;
            saveNetworks();
        }
        return;
    }

    _networkCount = EEPROM.read(EEPROM_NETWORK_COUNT_ADDR);
    if (_networkCount > MAX_WIFI_NETWORKS) {
        _networkCount = 0;
        return;
    }

    int addr = EEPROM_NETWORKS_START;
    for (int i = 0; i < _networkCount; i++) {
        EEPROM.get(addr, _networks[i]);
        // Defensive termination in case of a corrupt record
        _networks[i].ssid[SSID_MAX_LEN - 1] = '\0';
        _networks[i].password[PASS_MAX_LEN - 1] = '\0';
        _networks[i].portalLogin[PORTAL_LOGIN_MAX_LEN - 1] = '\0';
        _networks[i].portalPassword[PORTAL_PASS_MAX_LEN - 1] = '\0';
        addr += sizeof(WiFiNetwork);
    }

    Serial.print(F("Loaded "));
    Serial.print(_networkCount);
    Serial.println(F(" networks from EEPROM"));
}

int WiFiManager::scanNetworks() {
    return WiFi.scanNetworks();
}

String WiFiManager::getScannedSSID(int index) {
    return WiFi.SSID(index);
}

int WiFiManager::getScannedRSSI(int index) {
    return WiFi.RSSI(index);
}

void WiFiManager::clearNetworks() {
    for (int i = 0; i < MAX_WIFI_NETWORKS; i++) {
        memset(&_networks[i], 0, sizeof(WiFiNetwork));
    }
    _networkCount = 0;
}

// ---------------------------------------------------------------------------
// Activity / power management
// ---------------------------------------------------------------------------
void WiFiManager::recordActivity() {
    _lastActivityTime = millis();
}

void WiFiManager::recordClientActivity() {
    _lastClientActivity = millis();
}

bool WiFiManager::hasConnectedClients() const {
    return _apRunning && WiFi.softAPgetStationNum() > 0;
}

bool WiFiManager::shouldDisableWiFi() const {
    if (!_wifiEnabled) return false;
    if (!_ntpSynced) return false;  // Keep WiFi until the time has been synced once
    if (hasConnectedClients()) {
        return (millis() - _lastClientActivity) >= WIFI_CLIENT_TIMEOUT_MS;
    }
    return (millis() - _lastActivityTime) >= WIFI_IDLE_TIMEOUT_MS;
}
