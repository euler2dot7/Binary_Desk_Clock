#include "ConnectivityManager.h"

static const char USER_AGENT[] = "Mozilla/5.0 (X11; Linux x86_64; rv:109.0) Gecko/20100101 Firefox/109.0";

ConnectivityManager::ConnectivityManager(WiFiManager* wifi)
    : _wifi(wifi), _state(CONN_OFFLINE), _seenGeneration(0), _stateSince(0), _nextActionAt(0),
      _lastProbeAt(0), _loginAttempts(0), _probeAlt(false), _redirects(0),
      _tlsMflnChecked(false), _tlsMfln(false),
      _client(nullptr), _tls(false), _isProbe(false), _wantBody(false), _xPhase(X_IDLE),
      _xDeadline(0), _httpCode(0), _contentLength(-1), _bodyRead(0), _lineLen(0),
      _dateValid(false), _dateEpoch(0), _dateAt(0) {
    _line[0] = _location[0] = _cookies[0] = 0;
    _pageUrl[0] = _actionUrl[0] = _body[0] = _login[0] = _err[0] = 0;
}

ConnectivityManager::~ConnectivityManager() {
    closeRequest();
}

void ConnectivityManager::begin() {
    randomSeed(ESP.random());
    enterState(CONN_OFFLINE);
}

// ---------------------------------------------------------------------------
// State machine
// ---------------------------------------------------------------------------
const char* ConnectivityManager::stateName() const {
    switch (_state) {
    case CONN_OFFLINE:       return "No station link";
    case CONN_PROBING:       return "Checking internet...";
    case CONN_ONLINE:        return "Online";
    case CONN_NO_INTERNET:   return "No internet (probe unanswered)";
    case CONN_CAPTIVE:       return "Captive portal blocking";
    case CONN_PORTAL_FETCH:  return "Portal login: loading page";
    case CONN_PORTAL_POST:   return "Portal login: accepting terms";
    case CONN_PORTAL_STAGE2: return "Portal login: confirming";
    case CONN_PORTAL_VERIFY: return "Portal login: verifying";
    case CONN_LOGIN_FAILED:  return "Portal login failed, will retry";
    }
    return "?";
}

static const char* shortName(ConnState s) {
    switch (s) {
    case CONN_OFFLINE:       return "OFFLINE";
    case CONN_PROBING:       return "PROBING";
    case CONN_ONLINE:        return "ONLINE";
    case CONN_NO_INTERNET:   return "NO_INTERNET";
    case CONN_CAPTIVE:       return "CAPTIVE";
    case CONN_PORTAL_FETCH:  return "PORTAL_FETCH";
    case CONN_PORTAL_POST:   return "PORTAL_POST";
    case CONN_PORTAL_STAGE2: return "PORTAL_STAGE2";
    case CONN_PORTAL_VERIFY: return "PORTAL_VERIFY";
    case CONN_LOGIN_FAILED:  return "LOGIN_FAILED";
    }
    return "?";
}

void ConnectivityManager::enterState(ConnState s, unsigned long delayMs) {
    if (s != _state) {
        Serial.printf_P(PSTR("[CONN] %s -> %s (free heap %u)\n"), shortName(_state), shortName(s), ESP.getFreeHeap());
    }
    _state = s;
    _stateSince = millis();
    _nextActionAt = _stateSince + delayMs;
}

void ConnectivityManager::setError(const char* e) {
    strncpy(_err, e, sizeof(_err) - 1);
    _err[sizeof(_err) - 1] = 0;
}

void ConnectivityManager::forceRecheck() {
    if (!_wifi->isConnected()) return;
    closeRequest();
    _loginAttempts = 0;
    _probeAlt = false;
    enterState(CONN_PROBING);
}

void ConnectivityManager::update() {
    if (!_wifi->isConnected()) {
        if (_state != CONN_OFFLINE) {
            closeRequest();
            enterState(CONN_OFFLINE);
        }
        return;
    }

    uint32_t gen = _wifi->connectionGeneration();
    if (gen != _seenGeneration) {
        // New association (boot, reconnect, hourly wake): portal sessions do not survive it.
        _seenGeneration = gen;
        _loginAttempts = 0;
        _probeAlt = false;
        closeRequest();
        Serial.printf_P(PSTR("[CONN] link up on %s, probing shortly\n"), WiFi.SSID().c_str());
        enterState(CONN_PROBING, 2000);
        return;
    }

    if (_xPhase == X_HEADERS || _xPhase == X_BODY) {
        pumpResponse();
        if (_xPhase == X_HEADERS || _xPhase == X_BODY) return;   // still receiving
    }

    switch (_state) {
    case CONN_OFFLINE:
        enterState(CONN_PROBING, 1000);
        break;

    case CONN_PROBING:
    case CONN_PORTAL_VERIFY:
        if (_xPhase == X_IDLE) {
            if (due()) startProbe();
        } else {
            onProbeResult(_state == CONN_PORTAL_VERIFY);
        }
        break;

    case CONN_PORTAL_FETCH:
        if (_xPhase == X_IDLE) {
            if (due() && !startRequest(_pageUrl, false, nullptr, nullptr, true)) {
                loginFailed("portal page unreachable");
            }
        } else {
            onFetchResult();
        }
        break;

    case CONN_PORTAL_POST:
    case CONN_PORTAL_STAGE2:
        if (_xPhase == X_IDLE) {
            if (due() && !startRequest(_actionUrl, true, _body, _pageUrl, true)) {
                loginFailed("portal post unreachable");
            }
        } else {
            onPostResult(_state == CONN_PORTAL_STAGE2);
        }
        break;

    case CONN_ONLINE:
        if (millis() - _lastProbeAt >= CONN_RECHECK_MS) {
            enterState(CONN_PROBING);
        }
        break;

    case CONN_NO_INTERNET:
    case CONN_CAPTIVE:
    case CONN_LOGIN_FAILED:
        if (due()) enterState(CONN_PROBING);
        break;
    }
}

// ---------------------------------------------------------------------------
// Probe
// ---------------------------------------------------------------------------
void ConnectivityManager::startProbe() {
    char url[40];
    snprintf(url, sizeof(url), "http://%s/", _probeAlt ? CONN_PROBE_HOST_ALT : CONN_PROBE_HOST);
    if (!startRequest(url, false, nullptr, nullptr, false)) {
        _xPhase = X_ERROR;   // handled as "no reply" on the next update()
    }
    _isProbe = true;
}

void ConnectivityManager::onProbeResult(bool verifying) {
    const char* host = _probeAlt ? CONN_PROBE_HOST_ALT : CONN_PROBE_HOST;
    httputil::ProbeVerdict v = (_xPhase == X_ERROR)
        ? httputil::PROBE_NO_REPLY
        : httputil::classifyProbe(_httpCode, _location, host);
    int code = _httpCode;
    char location[portal::ACTION_LEN];
    strncpy(location, _location, sizeof(location));
    location[sizeof(location) - 1] = 0;
    closeRequest();
    _lastProbeAt = millis();

    switch (v) {
    case httputil::PROBE_ONLINE:
        Serial.printf_P(PSTR("[CONN] probe %s -> %d, internet OK\n"), host, code);
        _loginAttempts = 0;
        _probeAlt = false;
        enterState(CONN_ONLINE);
        return;

    case httputil::PROBE_NO_REPLY:
        Serial.printf_P(PSTR("[CONN] probe %s: %s\n"), host, _err);
        if (verifying) {
            loginFailed("no reply after login");
            return;
        }
        if (!_probeAlt) {
            _probeAlt = true;                 // try the other IP before giving up
            enterState(CONN_PROBING, 500);
            return;
        }
        _probeAlt = false;
        enterState(CONN_NO_INTERNET, CONN_NO_REPLY_RETRY_MS);
        return;

    case httputil::PROBE_CAPTIVE:
        Serial.printf_P(PSTR("[CONN] probe %s -> %d redirected to %s: captive portal\n"), host, code, location);
        if (verifying) {
            loginFailed("still captive after login");
            return;
        }
        if (location[0]) {
            strncpy(_pageUrl, location, sizeof(_pageUrl));
            _pageUrl[sizeof(_pageUrl) - 1] = 0;
        } else {
            // Portal served its page inline: the form posts relative to the probe URL
            snprintf(_pageUrl, sizeof(_pageUrl), "http://%s/", host);
        }
        if (!beginLogin()) {
            enterState(CONN_CAPTIVE, CONN_CAPTIVE_RETRY_MS);
        }
        return;
    }
}

// ---------------------------------------------------------------------------
// Portal login
// ---------------------------------------------------------------------------
void ConnectivityManager::makeLogin(const WiFiNetwork* net) {
    if (net && net->portalLogin[0]) {
        strncpy(_login, net->portalLogin, sizeof(_login) - 1);
        _login[sizeof(_login) - 1] = 0;
        return;
    }
    // Random e-mail-looking login, like the desktop script does
    int userLen = 8 + random(5);
    int domLen = 6 + random(5);
    int i = 0;
    for (int k = 0; k < userLen; k++) _login[i++] = (char)('a' + random(26));
    _login[i++] = '@';
    for (int k = 0; k < domLen; k++) _login[i++] = (char)('a' + random(26));
    strcpy(&_login[i], ".com");
}

bool ConnectivityManager::beginLogin() {
    // Portal v2 only asks to accept the terms, so every saved network gets the
    // automatic login; the per-network credentials are used only if asked for.
    if (_loginAttempts >= CONN_MAX_LOGIN_ATTEMPTS) {
        setError("login attempts exhausted");
        Serial.println(F("[CONN] portal login attempts exhausted for this association"));
        return false;
    }
    if (!_pageUrl[0]) {
        setError("portal without redirect");
        Serial.println(F("[CONN] portal served its page inline without a redirect; cannot log in"));
        return false;
    }
    makeLogin(_wifi->currentNetwork());
    _redirects = 0;
    _cookies[0] = 0;
    Serial.printf_P(PSTR("[CONN] portal login attempt %u/%u\n"),
                  (unsigned)_loginAttempts + 1, (unsigned)CONN_MAX_LOGIN_ATTEMPTS);
    enterState(CONN_PORTAL_FETCH);
    return true;
}

void ConnectivityManager::onFetchResult() {
    if (_xPhase == X_ERROR) {
        closeRequest();
        loginFailed("portal page fetch failed");
        return;
    }
    int code = _httpCode;
    if (code >= 300 && code < 400 && _location[0]) {
        char next[portal::ACTION_LEN];
        httputil::resolveUrl(_pageUrl, _location, next, sizeof(next));
        closeRequest();
        if (++_redirects > 3) { loginFailed("too many redirects"); return; }
        Serial.printf_P(PSTR("[CONN] portal redirect -> %s\n"), next);
        strncpy(_pageUrl, next, sizeof(_pageUrl));
        _pageUrl[sizeof(_pageUrl) - 1] = 0;
        _nextActionAt = millis();
        return;   // stays in CONN_PORTAL_FETCH, next update() re-issues the GET
    }
    _parser.finish();
    closeRequest();
    if (code < 200 || code >= 300) {
        Serial.printf_P(PSTR("[CONN] portal page returned HTTP %d\n"), code);
    }
    if (!_parser.hasForm()) {
        // Like the desktop script: no form usually means we are already let through
        Serial.println(F("[CONN] no form on portal page, re-checking"));
        setError("no form on portal page");
        enterState(CONN_PORTAL_VERIFY);
        return;
    }
    const portal::Form& f = _parser.form();
    Serial.printf_P(PSTR("[CONN] portal form: %s %s with %u fields\n"), f.post ? "POST" : "GET", f.action, f.count);
    for (uint8_t i = 0; i < f.count; i++) {
        Serial.printf_P(PSTR("[CONN]   %s (%s)\n"), f.inputs[i].name, f.inputs[i].type);
    }
    _parser.fill(_login, portalPassword());
    if (!_parser.buildBody(_body, sizeof(_body))) { loginFailed("form too large"); return; }
    httputil::resolveUrl(_pageUrl, f.action, _actionUrl, sizeof(_actionUrl));
    enterState(CONN_PORTAL_POST);
}

void ConnectivityManager::onPostResult(bool stage2) {
    if (_xPhase == X_ERROR) {
        closeRequest();
        loginFailed(stage2 ? "confirm post failed" : "login post failed");
        return;
    }
    int code = _httpCode;
    _parser.finish();
    bool hasStage2 = !stage2 && _parser.isSecondStage();
    closeRequest();
    Serial.printf_P(PSTR("[CONN] portal %s -> HTTP %d%s\n"), stage2 ? "confirm" : "login", code,
                  hasStage2 ? ", second-stage form present" : "");

    if (hasStage2) {
        _parser.fill(_login, portalPassword());
        if (!_parser.buildBody(_body, sizeof(_body))) { loginFailed("form too large"); return; }
        char next[portal::ACTION_LEN];
        httputil::resolveUrl(_actionUrl, _parser.form().action, next, sizeof(next));
        strncpy(_pageUrl, _actionUrl, sizeof(_pageUrl));      // Referer for the confirm POST
        _pageUrl[sizeof(_pageUrl) - 1] = 0;
        strncpy(_actionUrl, next, sizeof(_actionUrl));
        _actionUrl[sizeof(_actionUrl) - 1] = 0;
        enterState(CONN_PORTAL_STAGE2);
        return;
    }
    // Give the firewall a moment to install the authorization, then verify.
    enterState(CONN_PORTAL_VERIFY, 3000);
}

const char* ConnectivityManager::portalPassword() const {
    const WiFiNetwork* net = _wifi->currentNetwork();
    return (net && net->portalEnabled) ? net->portalPassword : "";
}

void ConnectivityManager::loginFailed(const char* reason) {
    setError(reason);
    _loginAttempts++;
    Serial.printf_P(PSTR("[CONN] portal login failed (%s), attempt %u/%u\n"),
                  reason, (unsigned)_loginAttempts, (unsigned)CONN_MAX_LOGIN_ATTEMPTS);
    if (_loginAttempts < CONN_MAX_LOGIN_ATTEMPTS) {
        unsigned long backoff = CONN_LOGIN_BACKOFF_MS << (_loginAttempts - 1);
        enterState(CONN_LOGIN_FAILED, backoff);
    } else {
        enterState(CONN_CAPTIVE, CONN_CAPTIVE_RETRY_MS);
    }
}

// ---------------------------------------------------------------------------
// HTTP exchange (HTTP/1.0 + Connection: close => no chunked encoding)
// ---------------------------------------------------------------------------
bool ConnectivityManager::startRequest(const char* url, bool post, const char* body,
                                       const char* referer, bool wantBody) {
    closeRequest();
    httputil::Url u;
    if (!httputil::parseUrl(url, u)) { setError("bad url"); return false; }

    if (u.https) {
        if (!_tlsMflnChecked) {
            _tlsMfln = BearSSL::WiFiClientSecure::probeMaxFragmentLength(u.host, u.port, CONN_TLS_SMALL_RX);
            _tlsMflnChecked = true;
            Serial.printf_P(PSTR("[CONN] TLS server %s MFLN: %s\n"), u.host, _tlsMfln ? "yes" : "no");
        }
        uint16_t rx = _tlsMfln ? CONN_TLS_SMALL_RX : CONN_TLS_LARGE_RX;
        uint32_t block = ESP.getMaxFreeBlockSize();
        if (block < (uint32_t)rx + CONN_TLS_MIN_FREE_BLOCK) {
            setError("heap too low for TLS");
            Serial.printf_P(PSTR("[CONN] largest free block %u < %u needed for TLS\n"), block, rx + CONN_TLS_MIN_FREE_BLOCK);
            return false;
        }
        BearSSL::WiFiClientSecure* sc = new BearSSL::WiFiClientSecure();
        sc->setInsecure();                 // portal certs are often self-signed
        sc->setBufferSizes(rx, 512);
        _client = sc;
        _tls = true;
    } else {
        _client = new WiFiClient();
        _tls = false;
    }
    _client->setTimeout(CONN_HTTP_TIMEOUT_MS);

    Serial.printf_P(PSTR("[CONN] %s %s\n"), post ? "POST" : "GET", url);
    if (!_client->connect(u.host, u.port)) {
        if (_tls) {
            char e[80];
            static_cast<BearSSL::WiFiClientSecure*>(_client)->getLastSSLError(e, sizeof(e));
            Serial.printf_P(PSTR("[CONN] TLS connect failed: %s\n"), e);
        }
        setError("connect failed");
        closeRequest();
        return false;
    }

    String req;
    req.reserve(640);
    req += post ? "POST " : "GET ";
    req += u.path;
    req += " HTTP/1.0\r\nHost: ";
    req += u.host;
    bool defaultPort = (u.https && u.port == 443) || (!u.https && u.port == 80);
    if (!defaultPort) { req += ':'; req += u.port; }
    req += "\r\nUser-Agent: ";
    req += USER_AGENT;
    req += "\r\nAccept: text/html,*/*\r\nConnection: close\r\n";
    if (_cookies[0]) { req += "Cookie: "; req += _cookies; req += "\r\n"; }
    if (referer && referer[0]) {
        req += "Referer: "; req += referer; req += "\r\n";
        httputil::Url r;
        if (httputil::parseUrl(referer, r)) {
            char origin[96];
            httputil::originOf(r, origin, sizeof(origin));
            req += "Origin: "; req += origin; req += "\r\n";
        }
    }
    size_t bodyLen = (post && body) ? strlen(body) : 0;
    if (post) {
        req += "Content-Type: application/x-www-form-urlencoded\r\nContent-Length: ";
        req += bodyLen;
        req += "\r\n";
    }
    req += "\r\n";
    _client->write((const uint8_t*)req.c_str(), req.length());
    if (bodyLen) _client->write((const uint8_t*)body, bodyLen);

    _xPhase = X_HEADERS;
    _xDeadline = millis() + CONN_HTTP_TIMEOUT_MS;
    _isProbe = false;
    _wantBody = wantBody;
    _httpCode = 0;
    _contentLength = -1;
    _bodyRead = 0;
    _lineLen = 0;
    _location[0] = 0;
    if (wantBody) _parser.reset();
    return true;
}

void ConnectivityManager::pumpResponse() {
    if (!_client) { setError("no client"); _xPhase = X_ERROR; return; }
    int budget = 512;   // bytes per loop() pass keeps the clock ticking
    while (budget-- > 0) {
        int c = _client->read();
        if (c < 0) {
            if (!_client->connected()) {
                // Server closed the connection: fine once the headers (and body, if any) arrived
                if (_xPhase == X_BODY || (_xPhase == X_HEADERS && _httpCode > 0 && !_wantBody)) {
                    _xPhase = X_DONE;
                } else {
                    setError("connection closed early");
                    _xPhase = X_ERROR;
                }
                return;
            }
            if ((long)(millis() - _xDeadline) > 0) {
                if (_xPhase == X_BODY && _bodyRead > 0) {
                    _xPhase = X_DONE;
                } else {
                    setError("response timeout");
                    _xPhase = X_ERROR;
                }
            }
            return;
        }
        if (_xPhase == X_HEADERS) {
            if (c == '\n') {
                handleHeaderLine();
                _lineLen = 0;
                if (_xPhase != X_HEADERS) return;
            } else if (c != '\r' && _lineLen < sizeof(_line) - 1) {
                _line[_lineLen++] = (char)c;
            }
        } else if (_xPhase == X_BODY) {
            char ch = (char)c;
            if (_wantBody) _parser.feed(&ch, 1);
            _bodyRead++;
            if (_contentLength >= 0 && _bodyRead >= _contentLength) {
                _xPhase = X_DONE;
                return;
            }
        }
    }
}

void ConnectivityManager::handleHeaderLine() {
    _line[_lineLen] = 0;
    if (_lineLen == 0) {   // blank line: end of headers
        if (_httpCode >= 300 && _httpCode < 400) { _xPhase = X_DONE; return; }   // body not needed
        if (!_wantBody) { _xPhase = X_DONE; return; }
        _xPhase = X_BODY;
        return;
    }
    if (_httpCode == 0) {   // status line
        if (strncmp(_line, "HTTP/", 5) == 0) {
            const char* sp = strchr(_line, ' ');
            _httpCode = sp ? atoi(sp + 1) : 0;
        }
        if (_httpCode == 0) { setError("bad status line"); _xPhase = X_ERROR; }
        return;
    }
    const char* colon = strchr(_line, ':');
    if (!colon) return;
    size_t nameLen = colon - _line;
    const char* value = colon + 1;
    while (*value == ' ' || *value == '\t') value++;

    if (httputil::ieqn(_line, "Location", nameLen)) {
        strncpy(_location, value, sizeof(_location) - 1);
        _location[sizeof(_location) - 1] = 0;
    } else if (httputil::ieqn(_line, "Date", nameLen)) {
        uint32_t epoch;
        if (_isProbe && httputil::parseHttpDateEpoch(value, epoch)) {
            _dateEpoch = epoch;
            _dateAt = millis();
            _dateValid = true;
        }
    } else if (httputil::ieqn(_line, "Content-Length", nameLen)) {
        _contentLength = atol(value);
    } else if (httputil::ieqn(_line, "Set-Cookie", nameLen)) {
        addCookie(value);
    }
}

void ConnectivityManager::addCookie(const char* setCookie) {
    // Keep "name=value" only; replace an existing cookie with the same name.
    char pair[96];
    size_t n = 0;
    while (setCookie[n] && setCookie[n] != ';' && n < sizeof(pair) - 1) { pair[n] = setCookie[n]; n++; }
    pair[n] = 0;
    const char* eq = strchr(pair, '=');
    if (!eq) return;
    size_t nameLen = eq - pair;

    // Drop existing cookie with this name
    char rebuilt[sizeof(_cookies)] = "";
    char* save = nullptr;
    for (char* tok = strtok_r(_cookies, ";", &save); tok; tok = strtok_r(nullptr, ";", &save)) {
        while (*tok == ' ') tok++;
        if (strncmp(tok, pair, nameLen) == 0 && tok[nameLen] == '=') continue;
        if (rebuilt[0]) httputil::appendStr(rebuilt, sizeof(rebuilt), "; ");
        httputil::appendStr(rebuilt, sizeof(rebuilt), tok);
    }
    if (rebuilt[0]) httputil::appendStr(rebuilt, sizeof(rebuilt), "; ");
    httputil::appendStr(rebuilt, sizeof(rebuilt), pair);
    strncpy(_cookies, rebuilt, sizeof(_cookies));
    _cookies[sizeof(_cookies) - 1] = 0;
}

void ConnectivityManager::closeRequest() {
    if (_client) {
        _client->stop();
        delete _client;
        _client = nullptr;
    }
    _tls = false;
    _xPhase = X_IDLE;
}

// ---------------------------------------------------------------------------
// HTTP Date as a time source
// ---------------------------------------------------------------------------
bool ConnectivityManager::hasHttpTime(unsigned long maxAgeMs) const {
    return _dateValid && (millis() - _dateAt) < maxAgeMs;
}

uint32_t ConnectivityManager::httpTimeUtcEpoch() const {
    unsigned long elapsed = (millis() - _dateAt) / 1000UL;
    return _dateEpoch + elapsed;
}
