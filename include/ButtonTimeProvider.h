#ifndef BUTTON_TIME_PROVIDER_H
#define BUTTON_TIME_PROVIDER_H

#include "TimeProvider.h"
#include "ButtonHandler.h"
#include "MatrixDisplay.h"

// Forward declaration
class SettingsManager;

/**
 * ButtonTimeProvider - Manual time setup using button
 * 
 * Setup mode navigation:
 * - Long press from normal mode: Enter setup (handled by controller)
 * - Short press in setup: Increment current field
 * - Long press in setup: Move to next field (Hours -> Minutes -> Seconds -> Brightness -> Exit)
 */

enum SetupField {
    SETUP_HOURS,
    SETUP_MINUTES,
    SETUP_SECONDS,
    SETUP_BRIGHTNESS,
    SETUP_DONE
};

class ButtonTimeProvider : public ITimeProvider {
public:
    ButtonTimeProvider(ButtonHandler* buttonHandler, MatrixDisplay* display);
    
    bool begin() override;
    bool synchronize(BinaryClockCore& clock) override;
    bool isAvailable() override;
    String getName() const override { return "Button"; }
    void update() override;
    
    bool isInSetupMode() const { return _inSetupMode; }
    
    // Start setup mode with current time
    void startSetup(const TimeData& currentTime);
    
    // Set settings manager reference
    void setSettingsManager(SettingsManager* settings) { _settings = settings; }
    
    // Get brightness after setup
    uint8_t getSetupBrightness() const { return _setupBrightness; }
    bool hasBrightnessChanged() const { return _brightnessChanged; }
    void clearBrightnessChanged() { _brightnessChanged = false; }
    
private:
    ButtonHandler* _button;
    MatrixDisplay* _display;
    SettingsManager* _settings;
    bool _inSetupMode;
    bool _setupComplete;
    bool _brightnessChanged;
    
    SetupField _currentField;
    uint8_t _setupHour;
    uint8_t _setupMinute;
    uint8_t _setupSecond;
    uint8_t _setupBrightness;
    
    unsigned long _lastBlinkTime;
    unsigned long _lastSetupActivity;
    bool _blinkState;
    
    static const unsigned long SETUP_TIMEOUT_MS = 60000;  // 1 minute
    
    void exitSetupMode();
    void incrementField();
    void nextField();
    void updateSetupDisplay();
};

#endif // BUTTON_TIME_PROVIDER_H
