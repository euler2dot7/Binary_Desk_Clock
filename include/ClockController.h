#ifndef CLOCK_CONTROLLER_H
#define CLOCK_CONTROLLER_H

#include <Arduino.h>
#include "BinaryClockCore.h"
#include "MatrixDisplay.h"
#include "ButtonHandler.h"
#include "TimeProvider.h"
#include "Config.h"
#include "TimeStore.h"
#include "CountdownTimer.h"

// Forward declarations
class WiFiManager;
class SettingsManager;
class NtpTimeProvider;
class ConnectivityManager;

/**
 * ClockController - Main coordinator for binary clock
 * 
 * Responsibilities:
 * - Coordinate all components (clock, display, button, providers)
 * - Manage state machine (normal display, scrolling text, setup mode)
 * - Handle periodic updates (second tick, display refresh)
 * - Manage WiFi power based on activity
 */

enum ClockState {
    STATE_NORMAL,         // Normal binary clock display
    STATE_SCROLLING,      // Showing scrolling time text
    STATE_SETUP,          // In setup mode
    STATE_SHOW_IP         // Showing IP address
};

class ClockController {
public:
    ClockController();
    ~ClockController();
    
    bool begin();
    void update();
    
    // Add time providers
    void addProvider(ITimeProvider* provider);
    
    // Set references
    void setWiFiManager(WiFiManager* wifi) { _wifiManager = wifi; }
    void setSettingsManager(SettingsManager* settings) { _settings = settings; }
    void setNtpProvider(NtpTimeProvider* ntp) { _ntpProvider = ntp; }
    void setConnectivityManager(ConnectivityManager* conn) { _connectivity = conn; }
    
    // Get clock reference for providers that need it
    BinaryClockCore* getClock() { return _clock; }
    MatrixDisplay* getDisplay() { return _display; }
    ButtonHandler* getButton() { return _button; }
    CountdownTimer* getTimer() { return &_timer; }
    
private:
    BinaryClockCore* _clock;
    MatrixDisplay* _display;
    ButtonHandler* _button;
    WiFiManager* _wifiManager;
    SettingsManager* _settings;
    NtpTimeProvider* _ntpProvider;
    ConnectivityManager* _connectivity;
    
    ITimeProvider* _providers[MAX_TIME_PROVIDERS];
    uint8_t _providerCount;
    
    ClockState _state;
    unsigned long _lastSecondUpdate;
    unsigned long _lastDisplayUpdate;
    unsigned long _lastProviderCheck;
    unsigned long _lastButtonActivity;
    unsigned long _lastHourCheck;
    uint8_t _lastHour;

    // Time persistence: saved every TIME_SAVE_INTERVAL_MS once the time is known
    TimeStore _timeStore;
    bool _timeKnown;
    unsigned long _lastTimeSave;
    uint16_t _lastShownMinute;   // minute-of-day of the last periodic time display check

    // Countdown timer (set via serial / web) and its finished animation
    CountdownTimer _timer;
    bool _alarmShown;            // animation was on screen during the last pass
    unsigned long _lastAlarmFrame;
    uint32_t _alarmFrame;
    
    static const unsigned long PROVIDER_CHECK_INTERVAL = 10000; // Check every 10 seconds
    
    void handleNormalMode();
    void handleScrollingMode();
    void handleSetupMode();
    void handleShowIP();
    bool handleTimerAlarm();
    
    void updateClock();
    void updateDisplay();
    void tryProviderSync();
    void checkWiFiPowerManagement();
    void checkHourlySync();
    void showScrollingTime();  // Show scrolling time once
    void restoreSavedTime();
    void onTimeSynced(const String& source);
    void checkPeriodicTimeDisplay();
    void saveTimePeriodically();
};

#endif // CLOCK_CONTROLLER_H
