#ifndef CONNECTIVITY_MANAGER_H
#define CONNECTIVITY_MANAGER_H

#include <Arduino.h>
#include <ESP8266WiFi.h>
#include <WiFiClientSecure.h>
#include "Config.h"
#include "WiFiManager.h"
#include "PortalFormParser.h"
#include "HttpUtils.h"

/**
 * ConnectivityManager - "is the internet really reachable?" plus captive-portal login.
 *
 * Being associated with an access point is not enough on guest networks: a
 * captive portal intercepts traffic until you log in. This component probes
 * an IP-only URL through the station link, detects the portal and runs the
 * pfSense-style login flow (GET portal page -> POST form -> POST "accept"
 * form -> re-probe). Many portals only ask to accept the terms; credentials
 * saved for the network are sent only if a field asks for them.
 *
 * Everything is a non-blocking state machine pumped from update(); only the
 * TCP/TLS connect() call blocks, for at most a few seconds.
 */
enum ConnState : uint8_t {
    CONN_OFFLINE,        // no station link
    CONN_PROBING,        // checking whether the internet answers
    CONN_ONLINE,         // probe passed
    CONN_NO_INTERNET,    // associated, but nothing answered the probe
    CONN_CAPTIVE,        // portal detected and we cannot / will not log in
    CONN_PORTAL_FETCH,   // GET portal page
    CONN_PORTAL_POST,    // POST login form
    CONN_PORTAL_STAGE2,  // POST pfSense "accept" form
    CONN_PORTAL_VERIFY,  // re-probe after login
    CONN_LOGIN_FAILED    // waiting before another login attempt
};

class ConnectivityManager {
public:
    explicit ConnectivityManager(WiFiManager* wifi);
    ~ConnectivityManager();

    void begin();
    void update();

    bool isOnline() const { return _state == CONN_ONLINE; }
    ConnState state() const { return _state; }
    const char* stateName() const;
    const char* lastError() const { return _err; }
    uint8_t loginAttempts() const { return _loginAttempts; }

    /** Probe again now (web UI button). */
    void forceRecheck();

    /** UTC epoch from the last probe's Date header, corrected for elapsed time. */
    bool hasHttpTime(unsigned long maxAgeMs) const;
    uint32_t httpTimeUtcEpoch() const;

private:
    enum XPhase : uint8_t { X_IDLE, X_HEADERS, X_BODY, X_DONE, X_ERROR };

    WiFiManager* _wifi;
    ConnState _state;
    uint32_t _seenGeneration;
    unsigned long _stateSince;
    unsigned long _nextActionAt;
    unsigned long _lastProbeAt;
    uint8_t _loginAttempts;
    bool _probeAlt;
    uint8_t _redirects;
    bool _tlsMflnChecked;
    bool _tlsMfln;

    // current HTTP exchange
    WiFiClient* _client;
    bool _tls;
    bool _isProbe;
    bool _wantBody;
    XPhase _xPhase;
    unsigned long _xDeadline;
    int _httpCode;
    long _contentLength;
    long _bodyRead;
    char _line[224];
    uint16_t _lineLen;
    char _location[portal::ACTION_LEN];
    char _cookies[160];

    // HTTP Date capture (probe responses only)
    bool _dateValid;
    uint32_t _dateEpoch;
    unsigned long _dateAt;

    // portal login context
    char _pageUrl[portal::ACTION_LEN];
    char _actionUrl[portal::ACTION_LEN];
    char _body[512];
    char _login[PORTAL_LOGIN_MAX_LEN];
    portal::FormParser _parser;
    char _err[40];

    void enterState(ConnState s, unsigned long delayMs = 0);
    bool due() const { return (long)(millis() - _nextActionAt) >= 0; }
    void setError(const char* e);

    bool startRequest(const char* url, bool post, const char* body, const char* referer, bool wantBody);
    void pumpResponse();
    void handleHeaderLine();
    void addCookie(const char* setCookie);
    void closeRequest();

    void startProbe();
    void onProbeResult(bool verifying);
    bool beginLogin();
    void onFetchResult();
    void onPostResult(bool stage2);
    void loginFailed(const char* reason);
    void makeLogin(const WiFiNetwork* net);
    const char* portalPassword() const;
};

#endif // CONNECTIVITY_MANAGER_H
