#include "WebTimeProvider.h"
#include "SettingsManager.h"
#include "MatrixDisplay.h"
#include "NtpTimeProvider.h"
#include "ConnectivityManager.h"

WebTimeProvider::WebTimeProvider(WiFiManager* wifiManager)
    : _server(nullptr), _clockRef(nullptr), _wifiManager(wifiManager),
      _settings(nullptr), _display(nullptr), _ntpProvider(nullptr), _connectivity(nullptr),
      _timer(nullptr), _serverRunning(false), _lastClientRequest(0), _newTimeAvailable(false),
      _newHour(0), _newMinute(0), _newSecond(0) {
}

WebTimeProvider::~WebTimeProvider() {
    if (_server) {
        _server->stop();
        delete _server;
    }
}

bool WebTimeProvider::begin() {
    _server = new ESP8266WebServer(WEB_SERVER_PORT);
    
    // Time routes
    _server->on("/", HTTP_GET, [this]() { handleRoot(); });
    _server->on("/settime", HTTP_POST, [this]() { handleSetTime(); });
    _server->on("/timer", HTTP_POST, [this]() { handleStartTimer(); });
    _server->on("/timer/cancel", HTTP_POST, [this]() { handleCancelTimer(); });
    
    // WiFi routes
    _server->on("/wifi", HTTP_GET, [this]() { handleWiFiConfig(); });
    _server->on("/wifi/add", HTTP_POST, [this]() { handleAddNetwork(); });
    _server->on("/wifi/remove", HTTP_POST, [this]() { handleRemoveNetwork(); });
    _server->on("/wifi/scan", HTTP_GET, [this]() { handleScanNetworks(); });
    _server->on("/wifi/reconnect", HTTP_POST, [this]() { handleReconnect(); });
    _server->on("/wifi/recheck", HTTP_POST, [this]() { handleRecheck(); });
    
    // Captive-portal detection URLs used by phones/laptops joining our AP:
    // answer with a redirect so the OS pops up the config page.
    const char* probes[] = { "/generate_204", "/gen_204", "/hotspot-detect.html",
                             "/library/test/success.html", "/connecttest.txt", "/ncsi.txt",
                             "/redirect", "/canonical.html", "/success.txt", "/fwlink" };
    for (const char* path : probes) {
        _server->on(path, [this]() { handleCaptiveRedirect(); });
    }
    
    // Settings routes
    _server->on("/settings", HTTP_GET, [this]() { handleSettings(); });
    _server->on("/settings/save", HTTP_POST, [this]() { handleSaveSettings(); });
    
    _server->onNotFound([this]() { handleNotFound(); });
    
    _server->begin();
    _serverRunning = true;
    
    Serial.print(F("Web server started on AP: http://"));
    Serial.println(_wifiManager->getAPIP());
    if (_wifiManager->isConnected()) {
        Serial.print(F("Also on Station: http://"));
        Serial.println(_wifiManager->getStationIP());
    }
    
    return true;
}

bool WebTimeProvider::synchronize(BinaryClockCore& clock) {
    if (_newTimeAvailable) {
        clock.setTime(_newHour, _newMinute, _newSecond);
        _newTimeAvailable = false;
        Serial.print(F("Time set via web to: "));
        Serial.print(_newHour); Serial.print(F(":"));
        Serial.print(_newMinute); Serial.print(F(":"));
        Serial.println(_newSecond);
        return true;
    }
    return false;
}

bool WebTimeProvider::isAvailable() {
    return _newTimeAvailable;
}

void WebTimeProvider::update() {
    if (_serverRunning && _server) {
        _server->handleClient();
    }
}

String WebTimeProvider::generateStyle() {
    return F(R"(
        <style>
            * { box-sizing: border-box; }
            body { font-family: Arial, sans-serif; margin: 0; padding: 20px; background: #1a1a2e; color: #eee; }
            .container { max-width: 600px; margin: 0 auto; }
            h1 { color: #0f0; text-align: center; }
            h2 { color: #0f0; border-bottom: 1px solid #0f0; padding-bottom: 10px; }
            .card { background: #16213e; padding: 20px; border-radius: 8px; margin-bottom: 20px; }
            .current-time { font-size: 3em; color: #0f0; text-align: center; font-family: monospace; }
            input[type="number"], input[type="text"], input[type="password"], select {
                width: 100%; padding: 10px; margin: 5px 0 15px 0; background: #0f3460;
                border: 1px solid #0f0; color: #fff; border-radius: 4px; font-size: 1em;
            }
            input[type="number"] { width: 80px; text-align: center; }
            input[type="range"] { width: 100%; margin: 10px 0; }
            button, .btn { background: #0f0; color: #000; border: none; padding: 12px 24px;
                font-size: 1em; cursor: pointer; border-radius: 4px; margin: 5px; }
            button:hover, .btn:hover { background: #0a0; }
            .btn-danger { background: #e94560; }
            .btn-danger:hover { background: #c73e54; }
            .nav { display: flex; justify-content: center; margin-bottom: 20px; flex-wrap: wrap; }
            .nav a { color: #0f0; text-decoration: none; padding: 10px 15px; margin: 3px;
                border: 1px solid #0f0; border-radius: 4px; }
            .nav a:hover, .nav a.active { background: #0f0; color: #000; }
            .network-item { display: flex; justify-content: space-between; align-items: center;
                padding: 10px; background: #0f3460; margin: 5px 0; border-radius: 4px; }
            .signal { color: #0f0; }
            .status { padding: 10px; border-radius: 4px; margin: 10px 0; }
            .status-ok { background: #0f03; border: 1px solid #0f0; }
            .status-warn { background: #ff03; border: 1px solid #ff0; color: #ff0; }
            label { color: #aaa; display: block; margin-top: 10px; }
            .time-inputs { display: flex; justify-content: center; gap: 10px; align-items: center; }
            .time-inputs span { font-size: 2em; color: #0f0; }
            .brightness-value { text-align: center; font-size: 1.5em; color: #0f0; }
            .tz-info { font-size: 0.9em; color: #888; margin-top: 5px; }
            .tag { font-size: 0.8em; color: #0f0; border: 1px solid #0f0; border-radius: 3px; padding: 1px 5px; margin-left: 6px; }
            label.check { display: flex; align-items: center; gap: 8px; color: #eee; }
            label.check input { width: auto; margin: 0; }
        </style>
    )");
}

String WebTimeProvider::generateNavBar() {
    return F(R"(
        <div class="nav">
            <a href="/">Clock</a>
            <a href="/wifi">WiFi</a>
            <a href="/settings">Settings</a>
        </div>
    )");
}

String WebTimeProvider::generateMainPage() {
    _lastClientRequest = millis();
    _wifiManager->recordClientActivity();
    
    String html = "<!DOCTYPE html><html><head>";
    html += F("<title>Binary Clock</title>");
    html += F("<meta name='viewport' content='width=device-width, initial-scale=1'>");
    html += generateStyle();
    html += F("</head><body><div class='container'>");
    html += F("<h1>Binary Clock</h1>");
    html += generateNavBar();
    
    // Current time card
    html += F("<div class='card'>");
    html += F("<h2>Current Time</h2>");
    if (_clockRef) {
        TimeData t = _clockRef->getTime();
        char buf[16];
        snprintf(buf, sizeof(buf), "%02d:%02d:%02d", t.hour, t.minute, t.second);
        html += "<div class='current-time'>" + String(buf) + "</div>";
    }
    if (_settings) {
        html += "<p style='text-align:center;color:#888'>Timezone: " + _settings->getTimezoneName() + "</p>";
    }
    html += F("</div>");
    
    // Set time card
    html += F("<div class='card'>");
    html += F("<h2>Set Time</h2>");
    html += F("<form action='/settime' method='POST'>");
    html += F("<div class='time-inputs'>");
    html += F("<input type='number' name='hour' min='0' max='23' value='12' required>");
    html += F("<span>:</span>");
    html += F("<input type='number' name='minute' min='0' max='59' value='0' required>");
    html += F("<span>:</span>");
    html += F("<input type='number' name='second' min='0' max='59' value='0' required>");
    html += F("</div><br>");
    html += F("<center><button type='submit'>Set Time</button></center>");
    html += F("</form></div>");
    
    html += generateTimerCard();
    
    // Connection status
    html += F("<div class='card'>");
    html += F("<h2>Connection Status</h2>");
    html += "<p><strong>AP Mode:</strong> " + String(AP_SSID) + " (IP: " + _wifiManager->getAPIP().toString() + ")</p>";
    html += generateConnectionStatus();
    html += F("</div>");
    
    html += F("</div></body></html>");
    return html;
}

String WebTimeProvider::generateTimerCard() {
    if (_timer == nullptr) return String();
    unsigned long now = millis();
    String html = F("<div class='card'><h2>Timer</h2>");
    
    if (_timer->isRunning()) {
        uint32_t left = _timer->remainingSeconds(now);
        html += F("<div class='current-time' id='tleft'></div>");
        html += F("<form action='/timer/cancel' method='POST'><center>"
                  "<button type='submit' class='btn-danger'>Cancel Timer</button></center></form>");
        // Count down in the browser; reload when it reaches zero
        html += "<script>var tl=" + String(left) + F(",te=Date.now()+tl*1000;"
                "function tt(){var s=Math.max(0,Math.round((te-Date.now())/1000));"
                "var h=Math.floor(s/3600),m=Math.floor(s/60)%60,x=s%60;"
                "document.getElementById('tleft').textContent=(h?h+':':'')+(m<10&&h?'0':'')+m+':'+(x<10?'0':'')+x;"
                "if(s<=0){setTimeout(function(){location.reload();},1500);}else setTimeout(tt,250);}tt();</script>");
    } else if (_timer->isRinging(now)) {
        html += F("<p class='status status-warn' style='text-align:center'>Time is up!</p>");
        html += F("<form action='/timer/cancel' method='POST'><center>"
                  "<button type='submit' class='btn-danger'>Stop Alarm</button></center></form>");
    }
    
    html += F("<form action='/timer' method='POST'>"
              "<div class='time-inputs'>"
              "<input type='number' name='h' min='0' max='23' value='0' title='hours'>"
              "<span>:</span>"
              "<input type='number' name='m' min='0' max='59' value='5' title='minutes'>"
              "<span>:</span>"
              "<input type='number' name='s' min='0' max='59' value='0' title='seconds'>"
              "</div><br><center><button type='submit'>Start Timer</button></center></form>"
              "<center>");
    const uint16_t presets[] = {1, 5, 10, 15, 25, 60};
    for (uint16_t p : presets) {
        html += "<form action='/timer' method='POST' style='display:inline'>"
                "<input type='hidden' name='duration' value='" + String(p) + "m'>"
                "<button type='submit'>" + String(p) + " min</button></form>";
    }
    html += F("</center><h2>Alarm at time</h2>"
              "<form action='/timer' method='POST'><center>"
              "<input type='time' name='at' step='1' required style='width:auto;padding:10px;background:#0f3460;"
              "border:1px solid #0f0;color:#fff;border-radius:4px;font-size:1.2em'>"
              "<button type='submit'>Set Alarm</button></center></form>");
    html += F("<p class='tz-info' style='text-align:center'>"
              "When it ends the matrix animates for 30 s; press the button to stop it.</p></div>");
    return html;
}

void WebTimeProvider::handleStartTimer() {
    _lastClientRequest = millis();
    _wifiManager->recordClientActivity();
    if (_timer == nullptr) {
        _server->send(503, "text/plain", "Timer not available");
        return;
    }
    
    uint32_t seconds = 0;
    bool ok;
    if (_server->hasArg("at")) {
        uint32_t target;
        ok = _clockRef != nullptr &&
             CountdownTimer::parseClockTime(_server->arg("at").c_str(), target);
        if (ok) {
            TimeData t = _clockRef->getTime();
            seconds = CountdownTimer::secondsUntil(
                (uint32_t)t.hour * 3600 + t.minute * 60 + t.second, target);
        }
    } else if (_server->hasArg("duration")) {
        ok = CountdownTimer::parseDuration(_server->arg("duration").c_str(), seconds);
    } else {
        long h = _server->arg("h").toInt();
        long m = _server->arg("m").toInt();
        long s = _server->arg("s").toInt();
        ok = h >= 0 && h <= 23 && m >= 0 && m <= 59 && s >= 0 && s <= 59;
        seconds = (uint32_t)(h * 3600 + m * 60 + s);
    }
    if (!ok || !_timer->start(seconds, millis())) {
        _server->send(400, "text/plain", "Invalid timer duration or alarm time");
        return;
    }
    Serial.print(F("Timer started via web: "));
    Serial.print(seconds);
    Serial.println(F(" s"));
    _server->sendHeader("Location", "/");
    _server->send(303);
}

void WebTimeProvider::handleCancelTimer() {
    _lastClientRequest = millis();
    _wifiManager->recordClientActivity();
    if (_timer) {
        _timer->cancel();
        Serial.println(F("Timer cancelled via web"));
    }
    _server->sendHeader("Location", "/");
    _server->send(303);
}

String WebTimeProvider::generateWiFiPage() {
    _lastClientRequest = millis();
    _wifiManager->recordClientActivity();
    
    String html = "<!DOCTYPE html><html><head>";
    html += F("<title>WiFi Configuration</title>");
    html += F("<meta name='viewport' content='width=device-width, initial-scale=1'>");
    html += generateStyle();
    html += F("</head><body><div class='container'>");
    html += F("<h1>WiFi Configuration</h1>");
    html += generateNavBar();
    
    // Connection status
    html += F("<div class='card'>");
    html += F("<h2>Status</h2>");
    html += "<p><strong>AP:</strong> " + String(AP_SSID) + " (always on when WiFi enabled)</p>";
    html += generateConnectionStatus();
    html += F("<div style='display:flex;flex-wrap:wrap'>");
    html += F("<form action='/wifi/reconnect' method='POST' style='margin-top:10px'>");
    html += F("<button type='submit'>Reconnect</button>");
    html += F("</form>");
    html += F("<form action='/wifi/recheck' method='POST' style='margin-top:10px'>");
    html += F("<button type='submit'>Re-check internet</button>");
    html += F("</form></div></div>");
    
    // Saved networks
    html += F("<div class='card'>");
    html += "<h2>Saved Networks (" + String(_wifiManager->getNetworkCount()) + "/" + String(MAX_WIFI_NETWORKS) + ")</h2>";
    
    for (int i = 0; i < _wifiManager->getNetworkCount(); i++) {
        WiFiNetwork* net = _wifiManager->getNetwork(i);
        if (net) {
            html += F("<div class='network-item'>");
            html += "<span>" + String(net->ssid);
            if (net->portalEnabled) {
                html += F(" <span class='tag'>portal");
                if (net->portalLogin[0]) html += ": " + String(net->portalLogin);
                html += F("</span>");
            }
            html += F("</span>");
            html += F("<form action='/wifi/remove' method='POST' style='margin:0'>");
            html += "<input type='hidden' name='index' value='" + String(i) + "'>";
            html += F("<button type='submit' class='btn-danger'>Remove</button>");
            html += F("</form></div>");
        }
    }
    
    if (_wifiManager->getNetworkCount() == 0) {
        html += F("<p style='color:#888'>No saved networks</p>");
    }
    html += F("</div>");
    
    // Add network
    html += F("<div class='card'>");
    html += F("<h2>Add Network</h2>");
    html += F("<form action='/wifi/add' method='POST'>");
    html += F("<label>SSID:</label>");
    html += F("<input type='text' name='ssid' required maxlength='31'>");
    html += F("<label>Password (leave empty for an open network):</label>");
    html += F("<input type='password' name='password' maxlength='63'>");
    html += F("<label class='check'><input type='checkbox' name='portal' value='1' onchange='togglePortal(this)'> Portal asks for credentials (terms-only portals are accepted automatically)</label>");
    html += F("<div id='portal' style='display:none'>");
    html += F("<label>Portal login (e-mail, only if asked; empty = random each time):</label>");
    html += F("<input type='text' name='portal_login' maxlength='63'>");
    html += F("<label>Portal password (only if the portal asks for one):</label>");
    html += F("<input type='password' name='portal_password' maxlength='31'>");
    html += F("</div>");
    html += F("<button type='submit'>Save Network</button>");
    html += F("</form></div>");
    html += F("<script>function togglePortal(c){document.getElementById('portal').style.display=c.checked?'block':'none';}</script>");
    
    // Scan networks
    html += F("<div class='card'>");
    html += F("<h2>Available Networks</h2>");
    html += F("<form action='/wifi/scan' method='GET'>");
    html += F("<button type='submit'>Scan</button>");
    html += F("</form>");
    
    int n = WiFi.scanComplete();
    if (n > 0) {
        for (int i = 0; i < n; i++) {
            int rssi = WiFi.RSSI(i);
            String signal = rssi > -50 ? "Strong" : (rssi > -70 ? "Good" : "Weak");
            html += F("<div class='network-item'>");
            html += "<span>" + WiFi.SSID(i) + "</span>";
            html += "<span class='signal'>" + signal + " (" + String(rssi) + "dBm)</span>";
            html += F("</div>");
        }
        WiFi.scanDelete();
    }
    html += F("</div>");
    
    html += F("</div></body></html>");
    return html;
}

String WebTimeProvider::generateSettingsPage() {
    _lastClientRequest = millis();
    _wifiManager->recordClientActivity();
    
    String html = "<!DOCTYPE html><html><head>";
    html += F("<title>Settings</title>");
    html += F("<meta name='viewport' content='width=device-width, initial-scale=1'>");
    html += generateStyle();
    html += F("<script>");
    html += F("function updateBrightness(val) { document.getElementById('bval').innerText = val; }");
    html += F("</script>");
    html += F("</head><body><div class='container'>");
    html += F("<h1>Settings</h1>");
    html += generateNavBar();
    
    html += F("<form action='/settings/save' method='POST'>");
    
    // Brightness
    html += F("<div class='card'>");
    html += F("<h2>Display Brightness</h2>");
    uint8_t brightness = _settings ? _settings->getBrightness() : DEFAULT_BRIGHTNESS;
    html += "<input type='range' name='brightness' min='0' max='15' value='" + String(brightness) + "' ";
    html += F("oninput='updateBrightness(this.value)'>");
    html += "<div class='brightness-value' id='bval'>" + String(brightness) + "</div>";
    html += F("</div>");

    // Periodic decimal time display
    html += F("<div class='card'>");
    html += F("<h2>Decimal Time Display</h2>");
    html += F("<label>Scroll the time as HH:MM:SS every N minutes (0 = off):</label>");
    uint16_t interval = _settings ? _settings->getTimeDisplayInterval() : DEFAULT_TIME_DISPLAY_INTERVAL;
    html += "<input type='number' name='time_display_interval' min='0' max='" + String(MAX_TIME_DISPLAY_INTERVAL) +
            "' value='" + String(interval) + "'>";
    html += F("<div class='tz-info'>Aligned to the clock: 10 shows at hh:00, hh:10, hh:20 ...</div>");
    html += F("</div>");
    
    // Timezone
    html += F("<div class='card'>");
    html += F("<h2>Timezone</h2>");
    html += F("<label>Select Timezone:</label>");
    html += F("<select name='timezone'>");
    
    int32_t currentOffset = _settings ? _settings->getTimezoneOffset() : DEFAULT_TIMEZONE_OFFSET;
    
    // Common timezones
    struct TZ { const char* name; int32_t offset; };
    TZ timezones[] = {
        {"UTC-12:00 (Baker Island)", -43200},
        {"UTC-11:00 (Samoa)", -39600},
        {"UTC-10:00 (Hawaii)", -36000},
        {"UTC-09:00 (Alaska)", -32400},
        {"UTC-08:00 (Pacific Time)", -28800},
        {"UTC-07:00 (Mountain Time)", -25200},
        {"UTC-06:00 (Central Time)", -21600},
        {"UTC-05:00 (Eastern Time)", -18000},
        {"UTC-04:00 (Atlantic Time)", -14400},
        {"UTC-03:00 (Buenos Aires)", -10800},
        {"UTC-02:00 (Mid-Atlantic)", -7200},
        {"UTC-01:00 (Azores)", -3600},
        {"UTC+00:00 (London, Dublin, Lisbon) + EU summer time", 0},
        {"UTC+01:00 (Rome, Paris, Berlin) + EU summer time", 3600},
        {"UTC+02:00 (Athens, Helsinki, Kyiv) + EU summer time", 7200},
        {"UTC+03:00 (Moscow, Istanbul)", 10800},
        {"UTC+04:00 (Dubai)", 14400},
        {"UTC+05:00 (Karachi)", 18000},
        {"UTC+05:30 (Mumbai)", 19800},
        {"UTC+06:00 (Dhaka)", 21600},
        {"UTC+07:00 (Bangkok)", 25200},
        {"UTC+08:00 (Singapore, Beijing)", 28800},
        {"UTC+09:00 (Tokyo, Seoul)", 32400},
        {"UTC+10:00 (Sydney)", 36000},
        {"UTC+11:00 (Solomon Islands)", 39600},
        {"UTC+12:00 (Auckland)", 43200}
    };
    
    for (int i = 0; i < 26; i++) {
        String selected = (timezones[i].offset == currentOffset) ? " selected" : "";
        html += "<option value='" + String(timezones[i].offset) + "'" + selected + ">";
        html += String(timezones[i].name) + "</option>";
    }
    
    html += F("</select>");
    html += "<div class='tz-info'>Current: " + (_settings ? _settings->getTimezoneName() : "Europe/Rome") + "</div>";
    html += F("</div>");
    
    // Save button
    html += F("<div class='card'>");
    html += F("<center><button type='submit'>Save Settings</button></center>");
    html += F("</div>");
    
    html += F("</form>");
    html += F("</div></body></html>");
    return html;
}

void WebTimeProvider::handleRoot() {
    _server->send(200, "text/html", generateMainPage());
}

void WebTimeProvider::handleSetTime() {
    _lastClientRequest = millis();
    _wifiManager->recordClientActivity();
    
    if (_server->hasArg("hour") && _server->hasArg("minute") && _server->hasArg("second")) {
        _newHour = _server->arg("hour").toInt();
        _newMinute = _server->arg("minute").toInt();
        _newSecond = _server->arg("second").toInt();
        _newTimeAvailable = true;
        
        _server->sendHeader("Location", "/");
        _server->send(303);
    } else {
        _server->send(400, "text/plain", "Missing parameters");
    }
}

void WebTimeProvider::handleWiFiConfig() {
    _server->send(200, "text/html", generateWiFiPage());
}

void WebTimeProvider::handleAddNetwork() {
    _lastClientRequest = millis();
    _wifiManager->recordClientActivity();
    
    if (_server->hasArg("ssid")) {
        String ssid = _server->arg("ssid");
        String password = _server->hasArg("password") ? _server->arg("password") : "";
        
        bool portal = _server->hasArg("portal");
        String portalLogin = _server->hasArg("portal_login") ? _server->arg("portal_login") : "";
        String portalPassword = _server->hasArg("portal_password") ? _server->arg("portal_password") : "";
        portalLogin.trim();
        
        if (_wifiManager->addNetwork(ssid.c_str(), password.c_str(), portal,
                                     portalLogin.c_str(), portalPassword.c_str())) {
            _server->sendHeader("Location", "/wifi");
            _server->send(303);
        } else {
            _server->send(500, "text/plain", "Failed to add network");
        }
    } else {
        _server->send(400, "text/plain", "Missing SSID");
    }
}

void WebTimeProvider::handleRemoveNetwork() {
    _lastClientRequest = millis();
    _wifiManager->recordClientActivity();
    
    if (_server->hasArg("index")) {
        int index = _server->arg("index").toInt();
        _wifiManager->removeNetwork(index);
    }
    _server->sendHeader("Location", "/wifi");
    _server->send(303);
}

void WebTimeProvider::handleScanNetworks() {
    _lastClientRequest = millis();
    _wifiManager->recordClientActivity();
    
    WiFi.scanNetworks(true);  // Async scan
    delay(100);
    _server->sendHeader("Location", "/wifi");
    _server->send(303);
}

void WebTimeProvider::handleReconnect() {
    _lastClientRequest = millis();
    _wifiManager->recordClientActivity();
    
    _server->send(200, "text/html", "<html><body style='background:#1a1a2e;color:#0f0;text-align:center;padding:50px'><h2>Reconnecting...</h2><script>setTimeout(function(){window.location='/wifi';},8000);</script></body></html>");
    _wifiManager->requestReconnect();
}

void WebTimeProvider::handleRecheck() {
    _lastClientRequest = millis();
    _wifiManager->recordClientActivity();
    
    if (_connectivity) {
        _connectivity->forceRecheck();
    }
    _server->send(200, "text/html", "<html><body style='background:#1a1a2e;color:#0f0;text-align:center;padding:50px'><h2>Checking internet...</h2><script>setTimeout(function(){window.location='/wifi';},6000);</script></body></html>");
}

bool WebTimeProvider::isRequestForUs() {
    String host = _server->hostHeader();
    int colon = host.indexOf(':');
    if (colon >= 0) host = host.substring(0, colon);
    return host == _wifiManager->getAPIP().toString() ||
           host == _wifiManager->getStationIP().toString() ||
           host.length() == 0;
}

void WebTimeProvider::handleCaptiveRedirect() {
    // Send the joining device to the config page (our AP is itself a "captive portal")
    _server->sendHeader("Location", "http://" + _wifiManager->getAPIP().toString() + "/", true);
    _server->sendHeader("Cache-Control", "no-cache");
    _server->send(302, "text/plain", "");
}

String WebTimeProvider::generateConnectionStatus() {
    String html;
    if (_wifiManager->isConnected()) {
        bool online = _connectivity && _connectivity->isOnline();
        html += String("<div class='status ") + (online ? "status-ok" : "status-warn") + "'>";
        html += "Connected: " + WiFi.SSID() + "<br>IP: " + _wifiManager->getStationIP().toString();
        const WiFiNetwork* net = _wifiManager->currentNetwork();
        if (net && net->portalEnabled) html += F(" <span class='tag'>portal</span>");
        if (_connectivity) {
            html += "<br>Internet: " + String(_connectivity->stateName());
            if (!online && _connectivity->lastError()[0]) {
                html += " <span style='color:#888'>(" + String(_connectivity->lastError()) + ")</span>";
            }
        }
        html += F("</div>");
    } else {
        html += "<div class='status status-warn'>Not connected to any WiFi network (" + String(_wifiManager->staStateName()) + ")</div>";
    }
    return html;
}

void WebTimeProvider::handleSettings() {
    _server->send(200, "text/html", generateSettingsPage());
}

void WebTimeProvider::handleSaveSettings() {
    _lastClientRequest = millis();
    _wifiManager->recordClientActivity();
    
    if (_settings) {
        // Brightness
        if (_server->hasArg("brightness")) {
            uint8_t brightness = _server->arg("brightness").toInt();
            _settings->setBrightness(brightness);
            if (_display) {
                _display->setBrightness(brightness);
            }
            Serial.print(F("Brightness set to: "));
            Serial.println(brightness);
        }
        
        // Periodic decimal time display
        if (_server->hasArg("time_display_interval")) {
            long minutes = _server->arg("time_display_interval").toInt();
            if (minutes < 0) minutes = 0;
            _settings->setTimeDisplayInterval((uint16_t)(minutes > MAX_TIME_DISPLAY_INTERVAL ? MAX_TIME_DISPLAY_INTERVAL : minutes));
            Serial.print(F("Time display interval set to: "));
            Serial.print(_settings->getTimeDisplayInterval());
            Serial.println(F(" min"));
        }

        // Timezone
        if (_server->hasArg("timezone")) {
            int32_t offset = _server->arg("timezone").toInt();
            _settings->setTimezoneOffset(offset);
            
            // Set timezone name based on offset
            const char* tzName = "Custom";
            if (offset == 3600) tzName = "Europe/Rome";
            else if (offset == 0) tzName = "UTC";
            else if (offset == -18000) tzName = "America/New_York";
            else if (offset == -28800) tzName = "America/Los_Angeles";
            else if (offset == 32400) tzName = "Asia/Tokyo";
            else if (offset == 28800) tzName = "Asia/Shanghai";
            
            _settings->setTimezoneName(tzName);
            
            // Update NTP provider
            if (_ntpProvider) {
                _ntpProvider->updateTimezoneOffset(offset);
                _ntpProvider->forceSync();  // Re-sync with new timezone
            }
            
            Serial.print(F("Timezone set to: "));
            Serial.print(tzName);
            Serial.print(F(" ("));
            Serial.print(offset);
            Serial.println(F("s)"));
        }
        
        _settings->save();
    }
    
    _server->sendHeader("Location", "/settings");
    _server->send(303);
}

void WebTimeProvider::handleNotFound() {
    if (!isRequestForUs()) {
        handleCaptiveRedirect();   // OS connectivity check against some other host
        return;
    }
    _server->send(404, "text/plain", "Not Found");
}
