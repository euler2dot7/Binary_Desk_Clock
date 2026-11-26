#include "ClockController.h"
#include "ButtonTimeProvider.h"
#include "WiFiManager.h"
#include "SettingsManager.h"
#include "NtpTimeProvider.h"
#include "ConnectivityManager.h"

ClockController::ClockController() 
    : _clock(nullptr), _display(nullptr), _button(nullptr),
      _wifiManager(nullptr), _settings(nullptr), _ntpProvider(nullptr), _connectivity(nullptr),
      _providerCount(0), _state(STATE_NORMAL),
      _lastSecondUpdate(0), _lastDisplayUpdate(0), _lastProviderCheck(0),
      _lastButtonActivity(0), _lastHourCheck(0), _lastHour(255),
      _timeKnown(false), _lastTimeSave(0), _lastShownMinute(0xFFFF),
      _timer(TIMER_ALARM_DURATION_MS), _alarmShown(false), _lastAlarmFrame(0), _alarmFrame(0) {
    
    for (int i = 0; i < MAX_TIME_PROVIDERS; i++) {
        _providers[i] = nullptr;
    }
}

ClockController::~ClockController() {
    if (_clock) delete _clock;
    if (_display) delete _display;
    if (_button) delete _button;
}

bool ClockController::begin() {
    Serial.println(F("Initializing Binary Clock..."));
    
    // Create components
    _clock = new BinaryClockCore();
    _display = new MatrixDisplay();
    _button = new ButtonHandler(BOOT_BUTTON_PIN);
    
    // Initialize hardware
    if (!_display->begin()) {
        Serial.println(F("ERROR: Display initialization failed"));
        return false;
    }
    
    // Set brightness from settings
    if (_settings) {
        _display->setBrightness(_settings->getBrightness());
    }
    
    _button->begin();
    _lastButtonActivity = millis();
    
    // Initialize all providers
    for (uint8_t i = 0; i < _providerCount; i++) {
        if (_providers[i] != nullptr) {
            Serial.print(F("Initializing provider: "));
            Serial.println(_providers[i]->getName());
            _providers[i]->begin();
        }
    }
    
    // Resume from the last saved time, then let the providers override it
    restoreSavedTime();
    tryProviderSync();
    
    // Initial display
    updateDisplay();
    
    Serial.println(F("Binary Clock initialized successfully"));
    return true;
}

void ClockController::addProvider(ITimeProvider* provider) {
    if (_providerCount < MAX_TIME_PROVIDERS) {
        _providers[_providerCount++] = provider;
    } else {
        Serial.println(F("ERROR: too many time providers"));
    }
}

void ClockController::update() {
    // Catch up on seconds missed while blocked (scrolling text, scans) before
    // anything reads the time, e.g. a serial GET queued during the scroll
    updateClock();

    // Update button state
    _button->update();
    
    // Update WiFi manager
    if (_wifiManager) {
        _wifiManager->update();
    }
    
    // Probe the internet / log in to captive portals (non-blocking)
    if (_connectivity) {
        _connectivity->update();
    }
    
    // Update all providers (for serial/web polling)
    for (uint8_t i = 0; i < _providerCount; i++) {
        if (_providers[i] != nullptr) {
            _providers[i]->update();
        }
    }
    
    // A time typed in by the user (serial / web) is applied right away
    for (uint8_t i = 0; i < _providerCount; i++) {
        if (_providers[i] != nullptr && _providers[i]->hasPendingTime() &&
            _providers[i]->synchronize(*_clock)) {
            onTimeSynced(_providers[i]->getName());
        }
    }

    // Check if ButtonTimeProvider is in setup mode
    ButtonTimeProvider* buttonProvider = nullptr;
    for (uint8_t i = 0; i < _providerCount; i++) {
        if (_providers[i] != nullptr && _providers[i]->getName() == "Button") {
            buttonProvider = static_cast<ButtonTimeProvider*>(_providers[i]);
            break;
        }
    }
    
    // If in setup mode, let provider handle everything
    if (buttonProvider && buttonProvider->isInSetupMode()) {
        _state = STATE_SETUP;
        // Check if setup completed (time was synced)
        if (buttonProvider->synchronize(*_clock)) {
            // Save brightness if changed
            if (buttonProvider->hasBrightnessChanged() && _settings) {
                _settings->setBrightness(buttonProvider->getSetupBrightness());
                _settings->save();
                buttonProvider->clearBrightnessChanged();
            }
            _state = STATE_NORMAL;
            _timeKnown = true;
            _lastSecondUpdate = millis();
            // Show scrolling time after setup complete
            showScrollingTime();
            updateDisplay();
        }
        return;
    }
    
    // Check providers periodically, not every loop
    if (millis() - _lastProviderCheck >= PROVIDER_CHECK_INTERVAL) {
        tryProviderSync();
        _lastProviderCheck = millis();
    }
    
    // Check hourly NTP sync
    checkHourlySync();
    
    // Check WiFi power management
    checkWiFiPowerManagement();
    
    // Countdown finished: the animation takes over the display for a while
    if (handleTimerAlarm()) {
        return;
    }
    
    // Handle current state
    switch (_state) {
        case STATE_NORMAL:
            handleNormalMode();
            break;
            
        case STATE_SCROLLING:
            handleScrollingMode();
            break;
            
        case STATE_SETUP:
            // Setup complete, return to normal
            _state = STATE_NORMAL;
            updateDisplay();
            break;
            
        case STATE_SHOW_IP:
            handleShowIP();
            break;
    }
}

void ClockController::handleNormalMode() {
    // Check for button events
    ButtonEvent event = _button->getEvent();
    
    if (event != BUTTON_NONE) {
        _lastButtonActivity = millis();
        
        // Enable WiFi on any button press
        if (_wifiManager && !_wifiManager->isWiFiEnabled()) {
            Serial.println(F("Button pressed - enabling WiFi"));
            _wifiManager->enableWiFi();
        }
        _wifiManager->recordActivity();
    }
    
    if (event == BUTTON_SHORT_PRESS) {
        _state = STATE_SCROLLING;
        Serial.println(F("Entering scrolling mode"));
        return;
    }
    
    if (event == BUTTON_DOUBLE_CLICK) {
        _state = STATE_SHOW_IP;
        Serial.println(F("Showing IP address"));
        return;
    }
    
    if (event == BUTTON_LONG_PRESS) {
        // Find and activate ButtonTimeProvider setup mode
        for (uint8_t i = 0; i < _providerCount; i++) {
            if (_providers[i] != nullptr && _providers[i]->getName() == "Button") {
                ButtonTimeProvider* bp = static_cast<ButtonTimeProvider*>(_providers[i]);
                bp->startSetup(_clock->getTime());
                _state = STATE_SETUP;
                Serial.println(F("Entering setup mode"));
                return;
            }
        }
    }
    
    // Update clock every second
    updateClock();
    checkPeriodicTimeDisplay();
    
    // Update display periodically
    if (millis() - _lastDisplayUpdate >= 100) {
        updateDisplay();
        _lastDisplayUpdate = millis();
    }
}

bool ClockController::handleTimerAlarm() {
    unsigned long now = millis();
    if (_timer.poll(now)) {
        Serial.println(F("TIMER DONE"));
        _alarmFrame = 0;
        _lastAlarmFrame = now - TIMER_ALARM_FRAME_MS;   // draw right away
    }
    bool ringing = _state == STATE_NORMAL && _timer.isRinging(now);
    if (!ringing) {
        if (_alarmShown) {
            _alarmShown = false;
            Serial.println(F("Timer alarm ended"));
            updateDisplay();
        }
        return false;
    }
    _alarmShown = true;

    // Any button press silences the alarm
    if (_button->getEvent() != BUTTON_NONE) {
        _lastButtonActivity = now;
        _timer.cancel();
        Serial.println(F("Timer alarm stopped by button"));
        return true;   // next pass restores the clock
    }

    updateClock();
    if (now - _lastAlarmFrame >= TIMER_ALARM_FRAME_MS) {
        _lastAlarmFrame = now;
        _display->showAlarmFrame(_alarmFrame++);
    }
    return true;
}

void ClockController::handleScrollingMode() {
    // Show scrolling time in normal format (HH:MM:SS)
    String timeStr = _clock->getTimeString();
    
    Serial.print(F("Scrolling time: "));
    Serial.println(timeStr);
    
    // Scroll the time across the display
    for (int i = 0; i < SCROLL_REPEAT_COUNT; i++) {
        _display->showScrollingText(timeStr);
    }
    
    // Return to normal mode
    _state = STATE_NORMAL;
    Serial.println(F("Returning to normal mode"));
    updateDisplay();
}

void ClockController::handleSetupMode() {
    // Setup is handled by ButtonTimeProvider
    // This is called when setup completes
    _state = STATE_NORMAL;
    updateDisplay();
}

void ClockController::handleShowIP() {
    String ipStr;
    
    if (_wifiManager && _wifiManager->isConnected()) {
        // Show connected WiFi IP
        ipStr = _wifiManager->getStationIP().toString();
        Serial.print(F("Showing connected IP: "));
    } else if (_wifiManager) {
        // Show AP IP
        ipStr = _wifiManager->getAPIP().toString();
        Serial.print(F("Showing AP IP: "));
    } else {
        ipStr = "No WiFi";
    }
    
    Serial.println(ipStr);
    
    // Scroll the IP address
    _display->showScrollingText(ipStr);
    
    // Return to normal mode
    _state = STATE_NORMAL;
    updateDisplay();
}

void ClockController::updateClock() {
    // Catch up on every whole second that elapsed, so a blocking call
    // (scrolling text, TCP connect) does not lose time.
    while (millis() - _lastSecondUpdate >= 1000) {
        _clock->incrementSecond();
        _lastSecondUpdate += 1000;
    }
    saveTimePeriodically();
}

void ClockController::restoreSavedTime() {
    uint8_t h, m, s;
    if (!_timeStore.begin(h, m, s)) return;
    // Add the time since the save that we can account for: the boot itself
    // (time spent powered off is unknown; NTP fixes it once online).
    uint32_t t = (uint32_t)h * 3600 + (uint32_t)m * 60 + s + millis() / 1000;
    t %= 86400;
    _clock->setTime(t / 3600, (t / 60) % 60, t % 60);
    _lastSecondUpdate = millis();
    _timeKnown = true;
    _lastTimeSave = millis();
    Serial.print(F("Time restored from flash: "));
    Serial.println(_clock->getTimeString());
}

void ClockController::saveTimePeriodically() {
    if (!_timeKnown || millis() - _lastTimeSave < TIME_SAVE_INTERVAL_MS) return;
    _lastTimeSave = millis();
    TimeData t = _clock->getTime();
    _timeStore.save(t.hour, t.minute, t.second);
}

void ClockController::updateDisplay() {
    if (_state == STATE_NORMAL) {
        BinaryTime bt = _clock->getBinaryTime();
        _display->renderBinaryTime(bt);
        bool linked = _wifiManager && _wifiManager->isConnected();
        bool online = _connectivity && _connectivity->isOnline();
        _display->showLinkStatus(linked, online);
        if (_timer.isRunning()) {
            _display->showTimerProgress((uint8_t)_timer.remainingScaled(millis(), 8));
        }
    }
}

void ClockController::tryProviderSync() {
    for (uint8_t i = 0; i < _providerCount; i++) {
        if (_providers[i] != nullptr && _providers[i]->isAvailable()) {
            // Skip ButtonTimeProvider unless in setup mode
            if (_providers[i]->getName() == "Button") {
                continue;  // Button only syncs after setup
            }
            if (_providers[i]->synchronize(*_clock)) {
                onTimeSynced(_providers[i]->getName());
            }
        }
    }
}

void ClockController::onTimeSynced(const String& source) {
    // The new time is exact "now": restart the second tick from this moment
    _lastSecondUpdate = millis();
    Serial.print(F("Time synchronized from: "));
    Serial.println(source);
    _timeKnown = true;
    TimeData t = _clock->getTime();
    _lastTimeSave = millis();
    _timeStore.save(t.hour, t.minute, t.second);   // persist right away
    _lastShownMinute = (uint16_t)t.hour * 60 + t.minute;
    showScrollingTime();
}

void ClockController::checkPeriodicTimeDisplay() {
    uint16_t interval = _settings ? _settings->getTimeDisplayInterval() : DEFAULT_TIME_DISPLAY_INTERVAL;
    if (interval == 0) return;
    TimeData t = _clock->getTime();
    uint16_t minuteOfDay = (uint16_t)t.hour * 60 + t.minute;
    if (minuteOfDay == _lastShownMinute) return;
    _lastShownMinute = minuteOfDay;
    // Aligned to the clock: every 10 min means hh:00, hh:10, hh:20 ...
    if (minuteOfDay % interval == 0) {
        Serial.print(F("Periodic time display: "));
        Serial.println(_clock->getTimeString());
        _display->showScrollingText(_clock->getTimeString());
        updateDisplay();
    }
}

void ClockController::showScrollingTime() {
    String timeStr = _clock->getTimeString();
    Serial.print(F("Showing synced time: "));
    Serial.println(timeStr);
    _display->showScrollingText(timeStr);
}

void ClockController::checkWiFiPowerManagement() {
    if (!_wifiManager) return;
    
    // Check if WiFi should be disabled
    if (_wifiManager->isWiFiEnabled() && _wifiManager->shouldDisableWiFi()) {
        unsigned long idleTime = millis() - _lastButtonActivity;
        if (idleTime >= WIFI_IDLE_TIMEOUT_MS) {
            Serial.println(F("No activity - disabling WiFi to save power"));
            _wifiManager->disableWiFi();
        }
    }
}

void ClockController::checkHourlySync() {
    if (!WIFI_HOURLY_SYNC_ENABLED) return;
    if (!_ntpProvider) return;
    
    // Get current hour
    TimeData t = _clock->getTime();
    
    // Check if hour changed
    if (t.hour != _lastHour) {
        _lastHour = t.hour;
        _lastHourCheck = millis();
        
        // Check if NTP needs sync
        if (_ntpProvider->needsHourlySync()) {
            Serial.println(F("Hourly sync - enabling WiFi for NTP"));
            
            // Enable WiFi if disabled; the station state machine reconnects and
            // ConnectivityManager re-runs the portal login. The forced NTP sync is
            // consumed as soon as the provider reports the internet reachable.
            if (_wifiManager && !_wifiManager->isWiFiEnabled()) {
                _wifiManager->enableWiFi();
            }
            
            _ntpProvider->forceSync();
        }
    }
}
